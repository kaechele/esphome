#pragma once

#include <array>
#include <cstdint>

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/components/uart/uart.h"

#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

namespace esphome::proflame2 {

/// Highest level of the night light, flame height and comfort fan (0 is off).
static constexpr uint8_t PROFLAME2_MAX_LEVEL = 6;
static constexpr size_t PROFLAME2_PACKET_SIZE = 6;

/// The state registers 0x17 and 0x18, in that order.
using Proflame2Registers = std::array<uint8_t, 2>;
using Proflame2Packet = std::array<uint8_t, PROFLAME2_PACKET_SIZE>;

enum class Proflame2ControlState : uint8_t {
  PROFLAME2_CONTROL_STATE_UNKNOWN = 0,
  PROFLAME2_CONTROL_STATE_UART,      // This device has control.
  PROFLAME2_CONTROL_STATE_EXTERNAL,  // Another remote has control.
};

/// Talks to the IFC (the fireplace controller) over UART.
///
/// The IFC only responds to requests and never initiates communication on its
/// own, so it's safe to assume only one request is in flight at a time.
/// Entities use write_field() to change a field, which marks the register for
/// writing.
/// Every write is read back so entities reflect what the IFC actually applied.
class Proflame2 final : public PollingComponent, public uart::UARTDevice {
 public:
#ifdef USE_PROFLAME2_STATE_PUBLISHER
  HUB_PUBLISHER(state, const Proflame2Registers &)
#endif
#ifdef USE_PROFLAME2_DUMP
  HUB_PUBLISHER(dump, const char *)
#endif
#ifdef USE_BINARY_SENSOR
  SUB_BINARY_SENSOR(control_state)
#endif

 public:
  void setup() override;
  void update() override;
  void loop() override;
  void dump_config() override;

  /// Logs the state last read from the IFC.
  void dump_state();

  /// Sets the field `(register >> shift) & mask` of state register `reg` (0 is 0x17, 1 is 0x18) to `value`.
  /// The power bit is implicit: it is set while the light or anything in 0x18 is on, and cleared otherwise.
  void write_field(uint8_t reg, uint8_t shift, uint8_t mask, uint8_t value);
  /// Whether a write to state register `reg` has not been read back yet.
  bool is_write_pending(uint8_t reg) const;

 protected:
  void feed_rx_byte_(uint8_t byte);
  void handle_response_(const Proflame2Packet &packet);
  void handle_control_(const Proflame2Packet &packet);
  void start_request_(uint8_t type, uint8_t bit, uint8_t value);
  void start_next_request_();
  void request_timed_out_();
  void transmit_();
  void publish_(bool force);
  Proflame2Registers shown_() const;
  Proflame2Registers target_() const;

  uint32_t sent_at_{0};  // When the request in flight was first sent
  uint32_t last_tx_{0};
  Proflame2Packet request_{};  // The request in flight; request_[0] == 0 when idle
  Proflame2Packet rx_buf_{};
  Proflame2Registers confirmed_{};  // As last read from the IFC
  Proflame2Registers wanted_{};     // Values to write, for the registers in dirty_
  Proflame2Registers published_{};
  // Bit per register, counted from the control register 0x16
  uint8_t dirty_{0};   // Needs a write
  uint8_t verify_{0};  // Was written, needs a read
  uint8_t poll_{0};    // Needs a read for the current update
  uint8_t rx_len_{0};
  Proflame2ControlState control_{Proflame2ControlState::PROFLAME2_CONTROL_STATE_UNKNOWN};
  bool force_publish_{false};
};

}  // namespace esphome::proflame2
