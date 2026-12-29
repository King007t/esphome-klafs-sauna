#pragma once
// Device side of the Weinzierl BAOS binary protocol V2 in FT1.2 frames, i.e. the
// role of the KNX BAOS Module 830. No ESPHome dependency: tested in tests/.
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <vector>

#include "datapoints.h"

namespace esphome {
namespace klafs_baos {

enum class WriteResult : uint8_t { OK, NO_LINK, NO_PERMISSION, BLOCKED, UNKNOWN_DATAPOINT, QUEUE_FULL };
const char *write_result_text(WriteResult result);

class BaosServer {
 public:
  using Bytes = std::vector<uint8_t>;

  std::function<void(const Bytes &)> on_transmit;         // raw bytes to the UART
  std::function<void(uint16_t, float)> on_value;          // status received from the controller
  std::function<void(bool)> on_link;                      // link state changed
  std::function<void(uint32_t)> on_baud_rate;             // apply a new baud rate
  std::function<void(const char *, const Bytes &)> on_frame;  // diagnostics

  BaosServer();
  void set_server_item(uint16_t id, const Bytes &data) { this->items_[id] = data; }

  void begin(uint32_t now);
  void feed(uint8_t byte, uint32_t now);
  void tick(uint32_t now);

  /// Send a command to the controller. Never queued for later when the link is down.
  WriteResult write(uint16_t id, float value);
  bool has_value(uint16_t id) const;
  float value(uint16_t id) const;  // NAN if unknown
  bool link_up() const { return this->link_; }

  static Bytes encode(Dpt dpt, float value);
  static float decode(Dpt dpt, const uint8_t *data);

 protected:
  struct State {
    std::array<uint8_t, 3> data{};
    bool valid{false};
    bool updated{false};
  };

  static int index_of_(uint16_t id);
  void handle_frame_(uint8_t control, const Bytes &payload, uint32_t now);
  void handle_message_(const Bytes &msg);
  void get_server_item_(uint16_t start, uint16_t count);
  void set_server_item_(const Bytes &msg);
  void get_description_(uint16_t start, uint16_t count);
  void get_value_(uint16_t start, uint16_t count, uint8_t filter);
  void set_value_(const Bytes &msg);
  void reply_status_(uint8_t subservice, uint16_t start, uint8_t error);
  void enqueue_(Bytes payload);
  void transmit_front_(uint32_t now);
  void set_link_(bool up);
  void drop_link_(uint32_t now);
  void supervise_(uint32_t now);
  void invalidate_();

  std::array<State, DATAPOINT_COUNT> states_{};
  std::map<uint16_t, Bytes> items_;

  Bytes rx_;
  uint32_t last_rx_{0};
  uint32_t started_{0};
  int last_control_{-1};
  Bytes last_payload_;

  std::deque<Bytes> tx_;
  bool in_flight_{false};
  uint8_t attempts_{0};
  bool tx_odd_{true};
  uint32_t sent_at_{0};

  uint32_t baud_{19200};
  uint32_t pending_baud_{0};
  uint8_t bad_frames_{0};
  bool link_{false};
  bool link_seen_{false};    // the controller has answered at least once
  uint32_t last_heard_{0};   // last valid frame or ACK, or the last failed attempt
};

}  // namespace klafs_baos
}  // namespace esphome
