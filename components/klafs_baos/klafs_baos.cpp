#include "klafs_baos.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace klafs_baos {

static const char *const TAG = "klafs_baos";

void KlafsBaos::setup() {
  // The controller waits only briefly for acknowledgements.
  this->high_freq_.start();

  this->server_.on_transmit = [this](const std::vector<uint8_t> &data) { this->write_array(data); };
  this->server_.on_frame = [](const char *label, const std::vector<uint8_t> &data) {
    std::string hex;
    char buffer[4];
    for (uint8_t byte : data) {
      snprintf(buffer, sizeof(buffer), "%02X ", byte);
      hex += buffer;
    }
    if (label[0] == '?') {
      ESP_LOGW(TAG, "%s: %s", label, hex.c_str());
    } else {
      ESP_LOGV(TAG, "%s %s", label, hex.c_str());
    }
  };
  this->server_.on_value = [this](uint16_t id, float value) {
    ESP_LOGD(TAG, "Datapoint %u = %.2f", id, value);
    for (auto &listener : this->listeners_) {
      if (listener.id == id)
        listener.callback(value);
    }
  };
  this->server_.on_link = [this](bool up) {
    ESP_LOGI(TAG, "Controller link %s", up ? "established" : "lost");
    if (this->link_sensor_ != nullptr)
      this->link_sensor_->publish_state(up);
    for (auto &callback : this->link_listeners_)
      callback(up);
  };
  this->server_.on_baud_rate = [this](uint32_t baud) {
    ESP_LOGI(TAG, "Switching to %u baud", static_cast<unsigned>(baud));
    this->flush();
    this->parent_->set_baud_rate(baud);
#if defined(USE_ESP8266) || defined(USE_ESP32)
    this->parent_->load_settings(false);
#endif
  };

  if (this->link_sensor_ != nullptr)
    this->link_sensor_->publish_initial_state(false);
  this->server_.begin(millis());
}

void KlafsBaos::loop() {
  const uint32_t now = millis();
  uint8_t byte;
  while (this->available() > 0 && this->read_byte(&byte))
    this->server_.feed(byte, now);
  this->server_.tick(now);
}

bool KlafsBaos::write(uint16_t id, float value) {
  const WriteResult result = this->server_.write(id, value);
  if (result != WriteResult::OK) {
    ESP_LOGW(TAG, "Datapoint %u = %.1f not sent: %s", id, value, write_result_text(result));
    return false;
  }
  ESP_LOGD(TAG, "Sending datapoint %u = %.1f", id, value);
  return true;
}

void KlafsBaos::dump_config() {
  ESP_LOGCONFIG(TAG,
                "KLAFS BAOS interface:\n"
                "  Datapoints: %u\n"
                "  Controller link: %s",
                static_cast<unsigned>(DATAPOINT_COUNT), YESNO(this->server_.link_up()));
}

}  // namespace klafs_baos
}  // namespace esphome
