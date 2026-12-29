#pragma once

#include "esphome/core/defines.h"
#ifdef USE_CLIMATE
#include "esphome/components/climate/climate.h"
#include "klafs_baos.h"

namespace esphome {
namespace klafs_baos {

/**
 * Thermostat for the cabin. OFF / HEAT start and stop the bathing program that is
 * chosen as preset. Each program owns a block of datapoints (sauna 100, Sanarium 110,
 * InfraPlus 120, steam bath 130): +2 select, +3 selected, +4 start/stop, +5 active.
 */
class KlafsClimate : public climate::Climate, public Component {
 public:
  void set_hub(KlafsBaos *hub) { this->hub_ = hub; }
  void add_program(const char *name, uint16_t base) { this->programs_.push_back({name, base}); }
  void set_temperature_range(float min, float max) {
    this->min_temperature_ = min;
    this->max_temperature_ = max;
  }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

 protected:
  struct Program {
    const char *name;
    uint16_t base;
  };

  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;
  void refresh_();
  bool running_() const { return this->hub_->is_on(DP_RUNNING) && !this->hub_->is_on(DP_DRYING); }

  KlafsBaos *hub_{nullptr};
  std::vector<Program> programs_;
  size_t program_{0};
  float min_temperature_{40};
  float max_temperature_{100};
  climate::ClimateMode reported_mode_{climate::CLIMATE_MODE_OFF};
  /// Requested mode, shown until the controller confirms it or the grace period ends.
  optional<climate::ClimateMode> pending_mode_{};
};

}  // namespace klafs_baos
}  // namespace esphome
#endif
