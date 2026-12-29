#include "klafs_climate.h"
#ifdef USE_CLIMATE

#include <algorithm>
#include <cmath>

#include "esphome/core/log.h"

namespace esphome {
namespace klafs_baos {

static const char *const TAG = "klafs_climate";
static const uint32_t PENDING_MODE_MS = 15000;

void KlafsClimate::setup() {
  std::vector<const char *> names;
  for (const auto &program : this->programs_)
    names.push_back(program.name);
  this->set_supported_custom_presets(names);

  auto refresh = [this](float) { this->set_timeout("refresh", 100, [this]() { this->refresh_(); }); };
  for (uint16_t id : {DP_RUNNING, DP_READY, DP_DRYING, DP_TARGET, DP_CURRENT})
    this->hub_->add_listener(id, refresh);
  for (const auto &program : this->programs_) {
    this->hub_->add_listener(program.base + 3, refresh);
    this->hub_->add_listener(program.base + 5, refresh);
  }
  this->hub_->add_link_listener([this](bool) { this->refresh_(); });
  this->refresh_();
}

void KlafsClimate::dump_config() {
  LOG_CLIMATE("", "KLAFS Climate", this);
  for (const auto &program : this->programs_)
    ESP_LOGCONFIG(TAG, "  Program '%s': datapoints %u-%u", program.name, program.base + 1, program.base + 5);
}

climate::ClimateTraits KlafsClimate::traits() {
  climate::ClimateTraits traits;
  traits.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE | climate::CLIMATE_SUPPORTS_ACTION);
  traits.add_supported_mode(climate::CLIMATE_MODE_OFF);
  traits.add_supported_mode(climate::CLIMATE_MODE_HEAT);
  traits.set_visual_min_temperature(this->min_temperature_);
  traits.set_visual_max_temperature(this->max_temperature_);
  traits.set_visual_target_temperature_step(1.0f);
  traits.set_visual_current_temperature_step(1.0f);
  return traits;
}

void KlafsClimate::control(const climate::ClimateCall &call) {
  const bool running = this->running_();
  const bool stop = call.get_mode().has_value() && *call.get_mode() == climate::CLIMATE_MODE_OFF;
  const bool start = call.get_mode().has_value() && *call.get_mode() == climate::CLIMATE_MODE_HEAT;

  // Stop first: it must not depend on anything else in the call.
  if (stop && this->hub_->write(this->programs_[this->program_].base + 4, 0))
    this->pending_mode_ = climate::CLIMATE_MODE_OFF;

  bool program_changed = false;
  const StringRef preset = call.get_custom_preset();
  for (size_t i = 0; !preset.empty() && i < this->programs_.size(); i++) {
    if (preset == this->programs_[i].name && i != this->program_) {
      this->program_ = i;
      program_changed = true;
    }
  }
  const uint16_t base = this->programs_[this->program_].base;

  // The manual requires selecting the program before parameters are changed while it is off.
  // While running, selecting another program would end the active one, so it is started directly.
  const bool switch_running = program_changed && running && !stop;
  if ((program_changed || call.get_target_temperature().has_value()) && (!running || stop))
    this->hub_->write(base + 2, 1);

  if (call.get_target_temperature().has_value()) {
    this->hub_->write(DP_TARGET_SET, std::round(std::clamp(*call.get_target_temperature(), this->min_temperature_,
                                                           this->max_temperature_)));
  }

  if ((start && !running) || switch_running) {
    if (this->hub_->write(base + 4, 1))
      this->pending_mode_ = climate::CLIMATE_MODE_HEAT;
  }

  if (this->pending_mode_.has_value()) {
    this->set_timeout("pending", PENDING_MODE_MS, [this]() {
      if (this->pending_mode_.has_value())
        ESP_LOGW(TAG, "Controller did not confirm the requested mode");
      this->pending_mode_.reset();
      this->refresh_();
    });
  }
  this->refresh_();
}

void KlafsClimate::refresh_() {
  const bool running = this->running_();
  const bool drying = this->hub_->is_on(DP_RUNNING) && this->hub_->is_on(DP_DRYING);

  // Program reported by the controller; "active" wins over "selected".
  for (uint16_t offset : {uint16_t(3), uint16_t(5)}) {
    for (size_t i = 0; i < this->programs_.size() && !this->pending_mode_.has_value(); i++) {
      if (this->hub_->is_on(this->programs_[i].base + offset))
        this->program_ = i;
    }
  }

  // Without a reported running state (link lost, controller restarted) the last known
  // mode is kept: showing "off" for a cabin that may still be heating would be wrong.
  const bool known = !std::isnan(this->hub_->value(DP_RUNNING));
  if (known)
    this->reported_mode_ = running ? climate::CLIMATE_MODE_HEAT : climate::CLIMATE_MODE_OFF;
  climate::ClimateMode mode = this->reported_mode_;
  if (this->pending_mode_.has_value()) {
    if (known && mode == *this->pending_mode_) {
      this->pending_mode_.reset();
      this->cancel_timeout("pending");
    } else {
      mode = *this->pending_mode_;
    }
  }
  this->mode = mode;

  this->current_temperature = this->hub_->value(DP_CURRENT);
  this->target_temperature = this->hub_->value(DP_TARGET);
  if (!known) {
    // keep the last action
  } else if (drying) {
    this->action = climate::CLIMATE_ACTION_DRYING;
  } else if (!running) {
    this->action = climate::CLIMATE_ACTION_OFF;
  } else {
    this->action = this->hub_->is_on(DP_READY) ? climate::CLIMATE_ACTION_IDLE : climate::CLIMATE_ACTION_HEATING;
  }
  this->set_custom_preset_(this->programs_[this->program_].name);
  this->publish_state();
}

}  // namespace klafs_baos
}  // namespace esphome
#endif
