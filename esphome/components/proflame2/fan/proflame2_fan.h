#pragma once

#include "esphome/components/fan/fan.h"
#include "esphome/components/proflame2/proflame2.h"

namespace esphome::proflame2 {

class Proflame2Fan final : public fan::Fan, public Parented<Proflame2> {
 public:
  fan::FanTraits get_traits() override { return fan::FanTraits(false, true, false, PROFLAME2_MAX_LEVEL); }

  /// Shows the speed the IFC reported, from register 0x18 shifted down to the field. Off (0) keeps the last
  /// speed for turning on again.
  void set_speed_level(uint8_t level);
  void log_config(const char *tag);

 protected:
  void control(const fan::FanCall &call) override;
};

}  // namespace esphome::proflame2
