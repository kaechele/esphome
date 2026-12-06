#pragma once

#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "esphome/components/proflame2/proflame2.h"

namespace esphome::proflame2 {

/// A light with levels 0 to PROFLAME2_MAX_LEVEL, in a 3-bit field of a state register.
class Proflame2Light final : public light::LightOutput, public Parented<Proflame2> {
 public:
  Proflame2Light(uint8_t reg, uint8_t shift) : reg_(reg), shift_(shift) {}

  light::LightTraits get_traits() override {
    auto traits = light::LightTraits();
    traits.set_supported_color_modes({light::ColorMode::BRIGHTNESS});
    return traits;
  }
  void setup_state(light::LightState *state) override { this->state_ = state; }
  void write_state(light::LightState *state) override;

  /// Shows the level the IFC reported, from the register shifted down to the field.
  void set_level(uint8_t level);

 protected:
  uint8_t target_level_() const;

  light::LightState *state_{nullptr};
  uint8_t reg_;
  uint8_t shift_;
};

}  // namespace esphome::proflame2
