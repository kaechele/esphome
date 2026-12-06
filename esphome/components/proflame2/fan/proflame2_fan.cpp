#include "proflame2_fan.h"

#include <algorithm>

#include "esphome/core/log.h"

namespace esphome::proflame2 {

// Fan register 0x18 bits 4-6
static constexpr uint8_t FAN_REG = 1;
static constexpr uint8_t FAN_SHIFT = 4;

void Proflame2Fan::set_speed_level(uint8_t level) {
  level &= 0x07;
  const bool on = level > 0;
  if (this->has_state() && on == this->state && (!on || level == this->speed))
    return;
  this->set_has_state(true);
  this->state = on;
  if (on)
    this->speed = level;
  this->publish_state();
}

void Proflame2Fan::log_config(const char *tag) {
  if (log_entity_header(tag, "  ", LOG_STR_LITERAL("Comfort Fan"), this))
    this->dump_traits_(tag, "  ");
}

// The fan shows the new state once the IFC reports it
void Proflame2Fan::control(const fan::FanCall &call) {
  const bool on = call.get_state().value_or(this->state);
  const int speed = std::max(call.get_speed().value_or(this->speed), 1);
  this->parent_->write_field(FAN_REG, FAN_SHIFT, 0x07, on ? speed : 0);
}

}  // namespace esphome::proflame2
