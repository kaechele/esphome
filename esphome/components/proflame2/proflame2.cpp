#include "proflame2.h"

#include <cstring>

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/progmem.h"

namespace esphome::proflame2 {

ESPHOME_LOG_TAG(TAG, "proflame2");

static constexpr uint32_t COMMAND_DELAY_MS = 50;
static constexpr uint32_t RECEIVE_TIMEOUT_MS = 250;

static constexpr uint8_t TYPE_SET = 0x5d;
static constexpr uint8_t TYPE_GET = 0x5e;
// An answer's type is the request's type XORed with RESPONSE_XOR, e.g. 0x5D becomes 0xAD
static constexpr uint8_t RESPONSE_XOR = 0xf0;
static constexpr uint8_t TYPE_SET_RESPONSE = TYPE_SET ^ RESPONSE_XOR;
static constexpr uint8_t TYPE_GET_RESPONSE = TYPE_GET ^ RESPONSE_XOR;

static constexpr uint8_t REG_CONTROL = 0x16;
// Bits of dirty_, verify_ and poll_
static constexpr uint8_t REQ_CONTROL = 1 << 0;
static constexpr uint8_t REQ_STATE_1 = 1 << 1;
static constexpr uint8_t REQ_STATE_2 = 1 << 2;
static constexpr uint8_t REQ_STATES = REQ_STATE_1 | REQ_STATE_2;

// Packet layout: type, 3 payload bytes, register, XOR checksum. State registers use the middle payload byte.
static constexpr size_t PKT_TYPE = 0;
static constexpr size_t PKT_VALUE = 2;
static constexpr size_t PKT_REG = 4;
static constexpr size_t PKT_CHECKSUM = 5;

// Payloads of the control register. Their bits are not understood, so they are used verbatim.
static constexpr std::array<uint8_t, 3> CTRL_EXTERNAL{0x00, 0x00, 0x00};
static constexpr std::array<uint8_t, 3> CTRL_UART{0xc1, 0xa0, 0x00};

// Register 0x17
static constexpr uint8_t STATE1_POWER = 0x01;
static constexpr uint8_t STATE1_LIGHT = 0x70;

// Indexed by Proflame2ControlState
PROGMEM_STRING_TABLE(ControlStateStrings, "Unknown", "UART", "External", "Invalid");

static uint8_t bit_index(uint8_t bit) { return __builtin_ctz(bit); }

void Proflame2::setup() { this->poll_ = REQ_CONTROL; }

void Proflame2::update() {
  this->poll_ |= REQ_CONTROL;
  if (this->control_ == Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART)
    this->poll_ |= REQ_STATES;
}

void Proflame2::loop() {
  this->read_available([this](uint8_t byte) { this->feed_rx_byte_(byte); });

  const uint32_t now = App.get_loop_component_start_time();
  if (this->request_[PKT_TYPE] != 0) {
    if (now - this->sent_at_ > RECEIVE_TIMEOUT_MS) {
      this->request_timed_out_();
    } else {
      if (now - this->last_tx_ > COMMAND_DELAY_MS) {
        ESP_LOGV(TAG, "Resending to 0x%02X", this->request_[PKT_REG]);
        this->transmit_();
      }
      return;
    }
  }

  if (this->force_publish_ && !(this->dirty_ | this->verify_))
    this->publish_(true);
  if (now - this->last_tx_ > COMMAND_DELAY_MS)
    this->start_next_request_();
}

void Proflame2::dump_config() {
  ESP_LOGCONFIG(TAG, "Proflame 2:");
  LOG_UPDATE_INTERVAL(this);
#ifdef USE_BINARY_SENSOR
  LOG_BINARY_SENSOR("  ", "Control State", this->control_state_binary_sensor_);
#endif
#ifdef USE_PROFLAME2_DUMP
  if (this->dump_publisher_ != nullptr)
    this->dump_publisher_(TAG);
#endif
}

void Proflame2::dump_state() {
  const uint8_t s1 = this->confirmed_[0];
  const uint8_t s2 = this->confirmed_[1];
  ESP_LOGI(TAG,
           "Control: %s\n"
           "  State: 0x%02X 0x%02X (power=%s, light=%u, pilot=%s, flame=%u, aux=%s, fan=%u, split_flow=%s)",
           LOG_STR_ARG(ControlStateStrings::get_log_str(this->control_)), s1, s2, ONOFF(s1 & STATE1_POWER),
           (s1 >> 4) & 0x07, ONOFF(s1 & 0x80), s2 & 0x07, ONOFF(s2 & 0x08), (s2 >> 4) & 0x07, ONOFF(s2 & 0x80));
}

// What the entities show. With the power off, the IFC can keep the flame, fan and light values the remote set
// last, so they read as off.
Proflame2Registers Proflame2::shown_() const {
  if (this->confirmed_[0] & STATE1_POWER)
    return this->confirmed_;
  return {static_cast<uint8_t>(this->confirmed_[0] & ~(STATE1_POWER | STATE1_LIGHT)), 0};
}

// The shown state with the writes still to be sent
Proflame2Registers Proflame2::target_() const {
  Proflame2Registers target = this->shown_();
  for (uint8_t i = 0; i < 2; i++) {
    if (this->dirty_ & (REQ_STATE_1 << i))
      target[i] = this->wanted_[i];
  }
  return target;
}

bool Proflame2::is_write_pending(uint8_t reg) const { return (this->dirty_ | this->verify_) & (REQ_STATE_1 << reg); }

void Proflame2::write_field(uint8_t reg, uint8_t shift, uint8_t mask, uint8_t value) {
  // Start from what is shown, so that values the IFC kept while off are never turned back on
  Proflame2Registers next = this->target_();
  next[reg] = (next[reg] & ~(mask << shift)) | ((value & mask) << shift);
  if ((next[0] & STATE1_LIGHT) || next[1]) {
    next[0] |= STATE1_POWER;
  } else {
    next[0] &= ~STATE1_POWER;
  }
  if (next == this->target_())
    return;

  if (this->control_ != Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART) {
    ESP_LOGW(TAG, "Not in control of the fireplace, change ignored");
    this->force_publish_ = true;  // Puts entities that changed on their own back
    return;
  }

  for (uint8_t i = 0; i < 2; i++) {
    const uint8_t bit = REQ_STATE_1 << i;
    this->wanted_[i] = next[i];
    if (next[i] == this->confirmed_[i]) {
      this->dirty_ &= ~bit;
    } else {
      this->dirty_ |= bit;
    }
  }
}

void Proflame2::publish_(bool force) {
  this->force_publish_ = false;
  const Proflame2Registers shown = this->shown_();
  if (!force && shown == this->published_)
    return;
  this->published_ = shown;
#ifdef USE_PROFLAME2_STATE_PUBLISHER
  if (this->state_publisher_ != nullptr)
    this->state_publisher_(shown);
#endif
}

// Sending

void Proflame2::start_request_(uint8_t type, uint8_t bit, uint8_t value) {
  if (bit == REQ_CONTROL) {
    const auto &payload = type == TYPE_SET ? CTRL_UART : CTRL_EXTERNAL;
    std::memcpy(&this->request_[1], payload.data(), payload.size());
  } else {
    this->request_ = {};
    this->request_[PKT_VALUE] = value;
  }
  this->request_[PKT_TYPE] = type;
  this->request_[PKT_REG] = REG_CONTROL + bit_index(bit);
  this->request_[PKT_CHECKSUM] = xor_bytes(this->request_.data(), PKT_CHECKSUM);
  this->sent_at_ = App.get_loop_component_start_time();
  if (type == TYPE_SET) {
    ESP_LOGV(TAG, "SET 0x%02X: %02X %02X %02X", this->request_[PKT_REG], this->request_[1], this->request_[2],
             this->request_[3]);
  } else {
    ESP_LOGVV(TAG, "GET 0x%02X", this->request_[PKT_REG]);
  }
  this->transmit_();
}

void Proflame2::start_next_request_() {
  if (this->control_ != Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART) {
    // Asks for control on each update, then reads whether the IFC gave it
    if (this->verify_ & REQ_CONTROL) {
      this->start_request_(TYPE_GET, REQ_CONTROL, 0);
    } else if (this->poll_ & REQ_CONTROL) {
      this->start_request_(TYPE_SET, REQ_CONTROL, 0);
    }
    return;
  }

  if (this->dirty_) {
    uint8_t bit = this->dirty_;
    if (bit == REQ_STATES) {
      // Clear 0x18 before the power goes on and after it goes off, so the flame never burns with old values
      bit = (this->wanted_[0] & STATE1_POWER) ? REQ_STATE_2 : REQ_STATE_1;
    }
    this->start_request_(TYPE_SET, bit, this->wanted_[bit_index(bit) - 1]);
    return;
  }

  // Read-backs of writes first, then polls; each in register order
  const uint8_t reads = this->verify_ ? this->verify_ : this->poll_;
  if (reads)
    this->start_request_(TYPE_GET, reads & -reads, 0);
}

void Proflame2::transmit_() {
  this->last_tx_ = App.get_loop_component_start_time();
  this->write_array(this->request_);
  this->flush();
}

void Proflame2::request_timed_out_() {
  const uint8_t bit = 1 << (this->request_[PKT_REG] - REG_CONTROL);
  ESP_LOGW(TAG, "No answer from the IFC to %s 0x%02X",
           this->request_[PKT_TYPE] == TYPE_SET ? LOG_STR_LITERAL("SET") : LOG_STR_LITERAL("GET"),
           this->request_[PKT_REG]);
  this->status_set_warning();
  this->force_publish_ = true;  // Puts back entities that show a change the IFC may not have made
  this->poll_ &= ~bit;
  if (this->request_[PKT_TYPE] == TYPE_SET && bit != REQ_CONTROL) {
    // The write may or may not have arrived, so read it back
    this->dirty_ &= ~bit;
    this->verify_ |= bit;
  } else {
    this->verify_ &= ~bit;
  }
  this->request_[PKT_TYPE] = 0;
}

// Receiving

// Collects packets byte by byte. A window that is not a valid packet loses its first byte, so a stray or lost
// byte only costs the packets it overlaps instead of misaligning every packet after it.
void Proflame2::feed_rx_byte_(uint8_t byte) {
  this->rx_buf_[this->rx_len_++] = byte;
  if (this->rx_len_ < PROFLAME2_PACKET_SIZE)
    return;

  const uint8_t type = this->rx_buf_[PKT_TYPE];
  const bool known = type == TYPE_SET || type == TYPE_GET || type == TYPE_SET_RESPONSE || type == TYPE_GET_RESPONSE;
  if (known && xor_bytes(this->rx_buf_.data(), PKT_CHECKSUM) == this->rx_buf_[PKT_CHECKSUM]) {
    this->rx_len_ = 0;
    this->handle_response_(this->rx_buf_);
    return;
  }

  ESP_LOGV(TAG, "Invalid packet, dropping byte 0x%02X", this->rx_buf_[0]);
  std::memmove(this->rx_buf_.data(), this->rx_buf_.data() + 1, PROFLAME2_PACKET_SIZE - 1);
  this->rx_len_ = PROFLAME2_PACKET_SIZE - 1;
}

void Proflame2::handle_response_(const Proflame2Packet &packet) {
  ESP_LOGVV(TAG, "Received %02X %02X %02X %02X %02X", packet[0], packet[1], packet[2], packet[3], packet[4]);
  if (this->request_[PKT_TYPE] == 0 || packet[PKT_TYPE] != (this->request_[PKT_TYPE] ^ RESPONSE_XOR) ||
      packet[PKT_REG] != this->request_[PKT_REG]) {
    ESP_LOGV(TAG, "Ignoring a packet that does not answer the request");  // e.g. a late answer to a resend
    return;
  }
  this->request_[PKT_TYPE] = 0;
  this->status_clear_warning();

  const uint8_t bit = 1 << (packet[PKT_REG] - REG_CONTROL);
  if (packet[PKT_TYPE] == TYPE_SET_RESPONSE) {
    // A SET answer echoes the request even when the SET failed, so the value is read back
    this->verify_ |= bit;
    if (bit == REQ_CONTROL) {
      this->poll_ &= ~bit;
    } else if (this->wanted_[bit_index(bit) - 1] == packet[PKT_VALUE]) {
      this->dirty_ &= ~bit;  // Still dirty when changed again meanwhile
    }
    return;
  }

  const bool was_verify = this->verify_ & bit;
  this->verify_ &= ~bit;
  this->poll_ &= ~bit;
  if (bit == REQ_CONTROL) {
    this->handle_control_(packet);
    return;
  }
  const uint8_t i = bit_index(bit) - 1;
  this->confirmed_[i] = packet[PKT_VALUE];
  if (this->wanted_[i] == this->confirmed_[i])
    this->dirty_ &= ~bit;
  // A read-back always publishes, which puts back entities whose write the IFC did not take. Nothing is
  // published while writes are in progress, as they may be only partly done.
  if (was_verify)
    this->force_publish_ = true;
  if (!(this->dirty_ | this->verify_))
    this->publish_(this->force_publish_);
}

void Proflame2::handle_control_(const Proflame2Packet &packet) {
  Proflame2ControlState control;
  if (std::memcmp(&packet[1], CTRL_UART.data(), CTRL_UART.size()) == 0) {
    control = Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART;
  } else if (std::memcmp(&packet[1], CTRL_EXTERNAL.data(), CTRL_EXTERNAL.size()) == 0) {
    control = Proflame2ControlState::PROFLAME2_CONTROL_STATE_EXTERNAL;
  } else {
    ESP_LOGV(TAG, "Unknown control payload %02X %02X %02X", packet[1], packet[2], packet[3]);
    return;
  }
  if (control == this->control_)
    return;
  this->control_ = control;

  if (control == Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART) {
    ESP_LOGI(TAG, "In control of the fireplace");
    this->verify_ |= REQ_STATES;  // Read and publish the state now
  } else {
    ESP_LOGW(TAG, "Another remote has control of the fireplace");
    // The state registers read back stale values until control returns, so they are left alone
    this->dirty_ = 0;
    this->verify_ = 0;
    this->poll_ &= REQ_CONTROL;
    this->force_publish_ = true;
  }
#ifdef USE_BINARY_SENSOR
  PUBLISH_STATE(this->control_state_binary_sensor_, control == Proflame2ControlState::PROFLAME2_CONTROL_STATE_UART);
#endif
}

}  // namespace esphome::proflame2
