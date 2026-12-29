#include "baos_server.h"

#include <algorithm>
#include <cmath>

namespace esphome {
namespace klafs_baos {

static const uint8_t ACK = 0xE5;
static const uint8_t END = 0x16;
static const uint8_t MAIN_SERVICE = 0xF0;
static const size_t MAX_MESSAGE = 250;        // reported as buffer size (server items 11, 14)
static const size_t MAX_QUEUE = 24;
static const uint32_t RX_GAP_MS = 60;         // incomplete frame is dropped after this gap
static const uint32_t ACK_TIMEOUT_MS = 150;
static const uint8_t MAX_ATTEMPTS = 4;        // first transmission + 3 repetitions
static const uint32_t PROBE_IDLE_MS = 30000;  // silence before the link is probed
static const uint32_t POLL_LOST_MS = 60000;   // silence before a polling controller counts as lost

static const uint8_t ERR_NONE = 0, ERR_NO_ELEMENT = 2, ERR_NOT_WRITEABLE = 4, ERR_NOT_SUPPORTED = 5, ERR_PARAMETER = 6,
                     ERR_BAD_LENGTH = 9;

static uint16_t u16(const std::vector<uint8_t> &d, size_t i) { return (uint16_t(d[i]) << 8) | d[i + 1]; }
static void push16(std::vector<uint8_t> &d, uint16_t v) {
  d.push_back(v >> 8);
  d.push_back(v & 0xFF);
}

const char *write_result_text(WriteResult result) {
  switch (result) {
    case WriteResult::OK:
      return "ok";
    case WriteResult::NO_LINK:
      return "no link to the controller";
    case WriteResult::NO_PERMISSION:
      return "controller has not granted start permission (datapoint 3)";
    case WriteResult::BLOCKED:
      return "datapoint is blocked for safety";
    case WriteResult::UNKNOWN_DATAPOINT:
      return "not a writable datapoint or invalid value";
    default:
      return "transmit queue full";
  }
}

BaosServer::BaosServer() {
  // Items 1-3, 5-8 are placeholders: replace them with a capture of an original
  // module (option server_items) if the controller checks them.
  this->items_ = {
      {1, {0x00, 0x00, 0x00, 0xC5, 0x08, 0x02}},  // hardware type
      {2, {0x10}},                                // hardware version
      {3, {0x10}},                                // firmware version
      {4, {0x00, 0xC5}},                          // KNX manufacturer code, device
      {5, {0x00, 0xC5}},                          // KNX manufacturer code, application
      {6, {0x08, 0x30}},                          // application id
      {7, {0x10}},                                // application version
      {8, {0x00, 0xC5, 0x08, 0x02, 0x00, 0x00}},  // serial number
      {9, {0, 0, 0, 0}},                          // time since reset, filled on request
      {10, {0x01}},                               // bus connected
      {11, {0x00, MAX_MESSAGE}},
      {12, {0x00, 0x00}},
      {13, {0x01}},  // 19200 baud
      {14, {0x00, MAX_MESSAGE}},
      {15, {0x00}},  // programming mode off
      {16, {0x20}},  // protocol version 2.0
      {17, {0x01}},  // indications on
  };
}

int BaosServer::index_of_(uint16_t id) {
  for (size_t i = 0; i < DATAPOINT_COUNT; i++) {
    if (DATAPOINTS[i].id == id)
      return i;
  }
  return -1;
}

BaosServer::Bytes BaosServer::encode(Dpt dpt, float value) {
  switch (dpt) {
    case Dpt::BOOL:
      return {uint8_t(value != 0.0f)};
    case Dpt::DIM4:
      return {uint8_t(std::clamp(value, 0.0f, 15.0f))};
    case Dpt::PERCENT:
      return {uint8_t(std::lround(std::clamp(value, 0.0f, 100.0f) * 2.55f))};
    case Dpt::U8:
      return {uint8_t(std::lround(std::clamp(value, 0.0f, 255.0f)))};
    case Dpt::U16: {
      const uint16_t raw = std::lround(std::clamp(value, 0.0f, 65535.0f));
      return {uint8_t(raw >> 8), uint8_t(raw)};
    }
    case Dpt::TEMP: {
      long mantissa = std::lround(std::clamp(value, -273.0f, 670760.0f) * 100.0f);
      uint8_t exponent = 0;
      while (mantissa > 2047 || mantissa < -2048) {
        mantissa = std::lround(mantissa / 2.0);
        exponent++;
      }
      const uint16_t raw = (mantissa < 0 ? 0x8000 : 0) | (exponent << 11) | (mantissa & 0x7FF);
      return {uint8_t(raw >> 8), uint8_t(raw)};
    }
    default:
      return {};
  }
}

float BaosServer::decode(Dpt dpt, const uint8_t *d) {
  switch (dpt) {
    case Dpt::BOOL:
      return d[0] & 1;
    case Dpt::PERCENT:
      return std::round(d[0] / 2.55f);
    case Dpt::U16:
      return (uint16_t(d[0]) << 8) | d[1];
    case Dpt::TEMP: {
      const uint16_t raw = (uint16_t(d[0]) << 8) | d[1];
      if (raw == 0x7FFF)
        return NAN;
      int mantissa = raw & 0x7FF;
      if (raw & 0x8000)
        mantissa -= 2048;
      return 0.01f * mantissa * (1 << ((raw >> 11) & 0x0F));
    }
    case Dpt::TIME:
    case Dpt::DATE:
      return NAN;
    default:
      return d[0];
  }
}

void BaosServer::begin(uint32_t now) {
  this->started_ = now;
  // The module announces a restart with a reset indication.
  if (this->on_transmit)
    this->on_transmit({0x10, 0xC0, 0xC0, END});
}

void BaosServer::feed(uint8_t byte, uint32_t now) {
  if (!this->rx_.empty() && now - this->last_rx_ > RX_GAP_MS)
    this->rx_.clear();
  this->last_rx_ = now;

  if (this->rx_.empty()) {
    if (byte == ACK) {
      if (this->in_flight_) {
        this->in_flight_ = false;
        this->tx_odd_ = !this->tx_odd_;
        this->tx_.pop_front();
        this->last_heard_ = now;
        this->set_link_(true);
      }
      return;
    }
    if (byte != 0x10 && byte != 0x68)
      return;
  }
  this->rx_.push_back(byte);

  bool bad = false;
  if (this->rx_[0] == 0x10) {
    if (this->rx_.size() < 4)
      return;
    if (this->rx_[1] == this->rx_[2] && this->rx_[3] == END) {
      if (this->on_frame)
        this->on_frame("<<", this->rx_);
      const uint8_t control = this->rx_[1];
      this->rx_.clear();
      this->bad_frames_ = 0;
      this->last_heard_ = now;
      if (this->on_transmit)
        this->on_transmit({ACK});
      if (control == 0x40) {  // reset request: the controller (re)starts the session
        this->last_control_ = -1;
        this->tx_odd_ = true;
        this->in_flight_ = false;
        this->tx_.clear();
        this->invalidate_();
        this->set_link_(true);
      }
      return;
    }
    bad = true;
  } else {
    const size_t n = this->rx_.size();
    if ((n == 3 && this->rx_[2] != this->rx_[1]) || (n == 4 && this->rx_[3] != 0x68) || (n == 2 && this->rx_[1] == 0)) {
      bad = true;
    } else {
      if (n < 4 || n < size_t(this->rx_[1]) + 6)
        return;
      const size_t length = this->rx_[1];
      uint8_t sum = 0;
      for (size_t i = 0; i < length; i++)
        sum += this->rx_[4 + i];
      if (sum == this->rx_[4 + length] && this->rx_[5 + length] == END) {
        if (this->on_frame)
          this->on_frame("<<", this->rx_);
        const uint8_t control = this->rx_[4];
        const Bytes payload(this->rx_.begin() + 5, this->rx_.begin() + 4 + length);
        this->rx_.clear();
        this->bad_frames_ = 0;
        this->handle_frame_(control, payload, now);
        return;
      }
      bad = true;
    }
  }
  if (bad) {
    if (this->on_frame)
      this->on_frame("<< invalid", this->rx_);
    this->rx_.clear();
    // The controller restarts at 19200 baud while we may still be at 115200.
    if (++this->bad_frames_ >= 5) {
      this->bad_frames_ = 0;
      if (this->baud_ != 19200)
        this->pending_baud_ = 19200;
    }
  }
}

void BaosServer::handle_frame_(uint8_t control, const Bytes &payload, uint32_t now) {
  if (this->on_transmit)
    this->on_transmit({ACK});
  this->last_heard_ = now;
  this->set_link_(true);
  // Same frame count bit and content: repetition because our ACK got lost.
  if (control == this->last_control_ && payload == this->last_payload_)
    return;
  this->last_control_ = control;
  this->last_payload_ = payload;
  const uint32_t uptime = now - this->started_;
  this->items_[9] = {uint8_t(uptime >> 24), uint8_t(uptime >> 16), uint8_t(uptime >> 8), uint8_t(uptime)};
  this->handle_message_(payload);
}

void BaosServer::handle_message_(const Bytes &msg) {
  if (msg.size() < 6 || msg[0] != MAIN_SERVICE) {
    if (this->on_frame)
      this->on_frame("?? not an ObjectServer request", msg);
    return;
  }
  const uint8_t service = msg[1];
  const uint16_t start = u16(msg, 2), count = u16(msg, 4);
  switch (service) {
    case 0x01:
      this->get_server_item_(start, count);
      break;
    case 0x02:
      this->set_server_item_(msg);
      break;
    case 0x03:
      this->get_description_(start, count);
      break;
    case 0x05:
      this->get_value_(start, count, msg.size() > 6 ? msg[6] : 0);
      break;
    case 0x06:
      this->set_value_(msg);
      break;
    case 0x07: {  // parameter bytes: none configured, all zero
      if (count == 0 || count > MAX_MESSAGE - 6) {
        this->reply_status_(service, start, ERR_PARAMETER);
        break;
      }
      Bytes out{MAIN_SERVICE, 0x87};
      push16(out, start);
      push16(out, count);
      out.resize(out.size() + count, 0);
      this->enqueue_(out);
      break;
    }
    default:
      if (this->on_frame)
        this->on_frame("?? unsupported service", msg);
      if (service < 0x80)
        this->reply_status_(service, start, ERR_NOT_SUPPORTED);
  }
}

void BaosServer::reply_status_(uint8_t subservice, uint16_t start, uint8_t error) {
  Bytes out{MAIN_SERVICE, uint8_t(subservice | 0x80)};
  push16(out, start);
  push16(out, 0);
  out.push_back(error);
  this->enqueue_(out);
}

void BaosServer::get_server_item_(uint16_t start, uint16_t count) {
  Bytes out{MAIN_SERVICE, 0x81};
  push16(out, start);
  push16(out, 0);
  uint16_t n = 0;
  for (const auto &item : this->items_) {
    if (item.first < start || item.first >= uint32_t(start) + count)
      continue;
    if (out.size() + 3 + item.second.size() > MAX_MESSAGE)
      break;
    push16(out, item.first);
    out.push_back(item.second.size());
    out.insert(out.end(), item.second.begin(), item.second.end());
    n++;
  }
  if (n == 0) {
    this->reply_status_(0x01, start, ERR_NO_ELEMENT);
    return;
  }
  out[5] = n;
  this->enqueue_(out);
}

void BaosServer::set_server_item_(const Bytes &msg) {
  const uint16_t start = u16(msg, 2), count = u16(msg, 4);
  size_t pos = 6;
  uint8_t error = ERR_NONE;
  uint32_t baud = 0;
  for (uint16_t i = 0; i < count && error == ERR_NONE; i++) {
    if (pos + 3 > msg.size() || pos + 3 + msg[pos + 2] > msg.size()) {
      error = ERR_BAD_LENGTH;
      break;
    }
    const uint16_t id = u16(msg, pos);
    const Bytes data(msg.begin() + pos + 3, msg.begin() + pos + 3 + msg[pos + 2]);
    pos += 3 + data.size();
    if (id != 13 && id != 14 && id != 15 && id != 17) {
      error = ERR_NOT_WRITEABLE;
    } else if (data.size() != this->items_[id].size()) {
      error = ERR_BAD_LENGTH;
    } else {
      if (id == 13) {
        if (data[0] != 1 && data[0] != 2) {
          error = ERR_PARAMETER;
          break;
        }
        baud = data[0] == 2 ? 115200 : 19200;
      }
      this->items_[id] = data;
    }
  }
  this->reply_status_(0x02, start, error);
  if (baud != 0 && baud != this->baud_)
    this->pending_baud_ = baud;  // applied once the response is acknowledged
}

void BaosServer::get_description_(uint16_t start, uint16_t count) {
  Bytes out{MAIN_SERVICE, 0x83};
  push16(out, start);
  push16(out, 0);
  uint16_t n = 0;
  for (const auto &dp : DATAPOINTS) {
    if (dp.id < start || dp.id >= uint32_t(start) + count)
      continue;
    if (out.size() + 5 > MAX_MESSAGE)
      break;
    uint8_t type = 7, number = 5;  // 1 byte, DPT 5
    switch (dp.dpt) {
      case Dpt::BOOL:
        type = 0, number = 1;
        break;
      case Dpt::DIM4:
        type = 3, number = 3;
        break;
      case Dpt::U16:
        type = 8, number = 7;
        break;
      case Dpt::TEMP:
        type = 8, number = 9;
        break;
      case Dpt::TIME:
        type = 9, number = 10;
        break;
      case Dpt::DATE:
        type = 9, number = 11;
        break;
      default:
        break;
    }
    push16(out, dp.id);
    out.push_back(type);
    // low priority + communication, plus write from bus / read + transmit to bus
    out.push_back(dp.to_controller ? 0x17 : 0x4F);
    out.push_back(number);
    n++;
  }
  if (n == 0) {
    this->reply_status_(0x03, start, ERR_NO_ELEMENT);
    return;
  }
  out[5] = n;
  this->enqueue_(out);
}

void BaosServer::get_value_(uint16_t start, uint16_t count, uint8_t filter) {
  Bytes out{MAIN_SERVICE, 0x85};
  push16(out, start);
  push16(out, 0);
  uint16_t n = 0;
  bool exists = false;
  for (size_t i = 0; i < DATAPOINT_COUNT; i++) {
    const auto &dp = DATAPOINTS[i];
    if (dp.id < start || dp.id >= uint32_t(start) + count)
      continue;
    exists = true;
    State &st = this->states_[i];
    if ((filter == 1 && !st.valid) || (filter == 2 && !st.updated))
      continue;
    const uint8_t size = dpt_size(dp.dpt);
    if (out.size() + 4 + size > MAX_MESSAGE)
      break;
    push16(out, dp.id);
    out.push_back((st.valid ? 0x10 : 0) | (st.updated ? 0x08 : 0));
    out.push_back(size);
    out.insert(out.end(), st.data.begin(), st.data.begin() + size);
    st.updated = false;
    n++;
  }
  if (!exists) {
    this->reply_status_(0x05, start, ERR_NO_ELEMENT);
    return;
  }
  out[5] = n;
  this->enqueue_(out);
}

void BaosServer::set_value_(const Bytes &msg) {
  const uint16_t start = u16(msg, 2), count = u16(msg, 4);
  size_t pos = 6;
  uint8_t error = ERR_NONE;
  std::vector<std::pair<uint16_t, float>> changes;
  for (uint16_t i = 0; i < count; i++) {
    if (pos + 4 > msg.size() || pos + 4 + msg[pos + 3] > msg.size()) {
      error = ERR_BAD_LENGTH;
      break;
    }
    const uint16_t id = u16(msg, pos);
    const uint8_t command = msg[pos + 2] & 0x0F, length = msg[pos + 3];
    const uint8_t *data = msg.data() + pos + 4;
    pos += 4 + length;
    const int index = index_of_(id);
    if (index < 0) {
      if (this->on_frame)
        this->on_frame("?? datapoint not in the table", msg);
      continue;
    }
    if (command != 1 && command != 3)
      continue;  // send / read / clear need no action without a KNX bus
    if (length != dpt_size(DATAPOINTS[index].dpt)) {
      error = ERR_BAD_LENGTH;
      break;
    }
    State &st = this->states_[index];
    std::copy(data, data + length, st.data.begin());
    st.valid = true;
    changes.emplace_back(id, decode(DATAPOINTS[index].dpt, data));
  }
  this->reply_status_(0x06, start, error);
  for (const auto &change : changes) {
    // Commands (W) echoed by the controller are not a status.
    if (this->on_value && !DATAPOINTS[index_of_(change.first)].to_controller)
      this->on_value(change.first, change.second);
  }
}

WriteResult BaosServer::write(uint16_t id, float value) {
  const int index = index_of_(id);
  if (index < 0 || !DATAPOINTS[index].to_controller || std::isnan(value))
    return WriteResult::UNKNOWN_DATAPOINT;
  if (id == DP_DOOR_CHECK_SET)
    return WriteResult::BLOCKED;
  if (!this->link_)
    return WriteResult::NO_LINK;
  if (is_start_datapoint(id) && value != 0.0f &&
      !(this->has_value(DP_START_PERMISSION) && this->value(DP_START_PERMISSION) == 1.0f))
    return WriteResult::NO_PERMISSION;
  const Bytes data = encode(DATAPOINTS[index].dpt, value);
  if (data.empty())
    return WriteResult::UNKNOWN_DATAPOINT;
  const bool indicate = this->items_[17][0] != 0;
  if (indicate && this->tx_.size() >= MAX_QUEUE)
    return WriteResult::QUEUE_FULL;
  State &st = this->states_[index];
  std::copy(data.begin(), data.end(), st.data.begin());
  st.valid = true;
  st.updated = true;  // for controllers that poll with filter "updated" instead of using indications
  if (indicate) {
    Bytes out{MAIN_SERVICE, 0xC1};
    push16(out, id);
    push16(out, 1);
    push16(out, id);
    out.push_back(0x18);  // valid, updated from bus
    out.push_back(data.size());
    out.insert(out.end(), data.begin(), data.end());
    this->enqueue_(out);
  }
  return WriteResult::OK;
}

bool BaosServer::has_value(uint16_t id) const {
  const int index = index_of_(id);
  return index >= 0 && this->states_[index].valid;
}

float BaosServer::value(uint16_t id) const {
  const int index = index_of_(id);
  if (index < 0 || !this->states_[index].valid)
    return NAN;
  return decode(DATAPOINTS[index].dpt, this->states_[index].data.data());
}

void BaosServer::enqueue_(Bytes payload) {
  if (this->tx_.size() < MAX_QUEUE + 8)
    this->tx_.push_back(std::move(payload));
}

void BaosServer::transmit_front_(uint32_t now) {
  const Bytes &payload = this->tx_.front();
  const uint8_t length = payload.size() + 1, control = this->tx_odd_ ? 0xF3 : 0xD3;
  Bytes frame{0x68, length, length, 0x68, control};
  uint8_t sum = control;
  for (uint8_t b : payload) {
    frame.push_back(b);
    sum += b;
  }
  frame.push_back(sum);
  frame.push_back(END);
  if (this->on_frame)
    this->on_frame(">>", frame);
  if (this->on_transmit)
    this->on_transmit(frame);
  // Allow for the time the frame itself takes on the wire (11 bits per byte).
  this->sent_at_ = now + frame.size() * 11000 / this->baud_;
  this->in_flight_ = true;
  this->attempts_++;
}

void BaosServer::tick(uint32_t now) {
  if (this->in_flight_) {
    if (int32_t(now - this->sent_at_) < int32_t(ACK_TIMEOUT_MS))
      return;
    if (this->attempts_ < MAX_ATTEMPTS) {
      this->transmit_front_(now);
      return;
    }
    // Give up. Dropping the whole queue makes sure no stale start command is delivered later.
    this->drop_link_(now);
  }
  if (this->tx_.empty())
    this->supervise_(now);
  if (this->tx_.empty()) {
    if (this->pending_baud_ != 0) {
      this->baud_ = this->pending_baud_;
      this->pending_baud_ = 0;
      this->items_[13] = {uint8_t(this->baud_ == 115200 ? 2 : 1)};
      if (this->on_baud_rate)
        this->on_baud_rate(this->baud_);
    }
    return;
  }
  this->attempts_ = 0;
  this->transmit_front_(now);
}

/// Notice a dead line even if nobody sends a command.
void BaosServer::supervise_(uint32_t now) {
  if (!this->link_seen_ || this->pending_baud_ != 0)
    return;
  const uint32_t silence = now - this->last_heard_;
  if (this->items_[17][0] != 0) {
    // ServerItem.Ind "bus connected": changes nothing in the controller, but has to be acknowledged.
    // Continues while the link is down, so that a quiet controller is found again.
    if (silence >= PROBE_IDLE_MS)
      this->enqueue_({MAIN_SERVICE, 0xC2, 0, 10, 0, 1, 0, 10, 1, this->items_[10][0]});
  } else if (this->link_ && silence >= POLL_LOST_MS) {
    // Indications are switched off: the controller has to poll, so silence alone is conclusive.
    this->drop_link_(now);
  }
}

void BaosServer::drop_link_(uint32_t now) {
  this->in_flight_ = false;
  this->tx_.clear();
  this->invalidate_();
  if (this->baud_ != 19200)
    this->pending_baud_ = 19200;
  this->last_heard_ = now;  // next probe after another idle period
  this->set_link_(false);
}

void BaosServer::set_link_(bool up) {
  this->link_seen_ |= up;
  if (up == this->link_)
    return;
  this->link_ = up;
  if (this->on_link)
    this->on_link(up);
}

void BaosServer::invalidate_() {
  for (auto &st : this->states_) {
    st.valid = false;
    st.updated = false;
  }
}

}  // namespace klafs_baos
}  // namespace esphome
