#pragma once

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/uart/uart.h"

#include "baos_server.h"

namespace esphome {
namespace klafs_baos {

/// Hub: connects the protocol core to the UART and to the entities.
class KlafsBaos : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_link_sensor(binary_sensor::BinarySensor *sens) { this->link_sensor_ = sens; }
  void set_server_item(uint16_t id, const std::vector<uint8_t> &data) { this->server_.set_server_item(id, data); }

  void add_listener(uint16_t id, std::function<void(float)> &&callback) {
    this->listeners_.push_back({id, std::move(callback)});
  }
  /// Called for every link change; false = values are no longer trustworthy.
  void add_link_listener(std::function<void(bool)> &&callback) { this->link_listeners_.push_back(std::move(callback)); }

  bool write(uint16_t id, float value);
  bool is_on(uint16_t id) const { return this->server_.value(id) == 1.0f; }
  float value(uint16_t id) const { return this->server_.value(id); }

 protected:
  struct Listener {
    uint16_t id;
    std::function<void(float)> callback;
  };

  BaosServer server_;
  binary_sensor::BinarySensor *link_sensor_{nullptr};
  std::vector<Listener> listeners_;
  std::vector<std::function<void(bool)>> link_listeners_;
  HighFrequencyLoopRequester high_freq_;
};

}  // namespace klafs_baos
}  // namespace esphome
