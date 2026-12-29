#pragma once

#include "esphome/core/defines.h"
#include "klafs_baos.h"

#include "esphome/components/binary_sensor/binary_sensor.h"
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif

namespace esphome {
namespace klafs_baos {

class DatapointEntity {
 public:
  void set_hub(KlafsBaos *hub) { this->hub_ = hub; }
  void set_datapoint(uint16_t id) { this->datapoint_ = id; }
  void set_state_datapoint(uint16_t id) { this->state_datapoint_ = id; }

 protected:
  KlafsBaos *hub_{nullptr};
  uint16_t datapoint_{0};
  uint16_t state_datapoint_{0};
};

class KlafsBinarySensor : public binary_sensor::BinarySensor, public Component, public DatapointEntity {
 public:
  void setup() override {
    this->hub_->add_listener(this->datapoint_, [this](float value) { this->publish_state(value != 0.0f); });
    this->hub_->add_link_listener([this](bool up) {
      if (!up)
        this->invalidate_state();
    });
  }
};

#ifdef USE_SENSOR
class KlafsSensor : public sensor::Sensor, public Component, public DatapointEntity {
 public:
  void setup() override {
    this->hub_->add_listener(this->datapoint_, [this](float value) { this->publish_state(value); });
    this->hub_->add_link_listener([this](bool up) {
      if (!up)
        this->publish_state(NAN);
    });
  }
};
#endif

#ifdef USE_SWITCH
/// The state always follows the controller's status datapoint, never the command.
class KlafsSwitch : public switch_::Switch, public Component, public DatapointEntity {
 public:
  void setup() override {
    this->hub_->add_listener(this->state_datapoint_, [this](float value) { this->publish_state(value != 0.0f); });
  }

 protected:
  void write_state(bool state) override {
    if (!this->hub_->write(this->datapoint_, state))
      this->publish_state(this->state);
  }
};
#endif

#ifdef USE_NUMBER
class KlafsNumber : public number::Number, public Component, public DatapointEntity {
 public:
  void setup() override {
    this->hub_->add_listener(this->state_datapoint_, [this](float value) { this->publish_state(value); });
  }

 protected:
  void control(float value) override {
    if (!this->hub_->write(this->datapoint_, value) && this->has_state())
      this->publish_state(this->state);
  }
};
#endif

}  // namespace klafs_baos
}  // namespace esphome
