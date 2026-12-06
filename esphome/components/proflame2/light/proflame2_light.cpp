#include "proflame2_light.h"

#include "esphome/core/helpers.h"

namespace esphome::proflame2 {

// The level the light is set to; only brightness 0 is off
uint8_t Proflame2Light::target_level_() const {
  const auto &values = this->state_->remote_values;
  const float brightness = values.is_on() ? values.get_brightness() : 0.0f;
  if (brightness <= 0.0f)
    return 0;
  return remap<uint8_t, float>(brightness, 0.0f, 1.0f, 1, PROFLAME2_MAX_LEVEL);
}

void Proflame2Light::write_state(light::LightState *state) {
  this->parent_->write_field(this->reg_, this->shift_, 0x07, this->target_level_());
}

void Proflame2Light::set_level(uint8_t level) {
  level &= 0x07;
  // A write in progress would be shown as undone until its read-back
  if (this->parent_->is_write_pending(this->reg_) || level == this->target_level_())
    return;
  auto call = this->state_->make_call();
  call.set_state(level > 0);
  if (level > 0)
    call.set_brightness(static_cast<float>(level) / PROFLAME2_MAX_LEVEL);
  call.perform();
}

}  // namespace esphome::proflame2
