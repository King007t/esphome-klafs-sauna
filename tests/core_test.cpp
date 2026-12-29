// Host test of the protocol core. Vectors marked [W] are from Weinzierl's protocol document.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "../components/klafs_baos/baos_server.h"
using namespace esphome::klafs_baos;
using B = std::vector<uint8_t>;
static int checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

struct Rig {
  BaosServer s; std::vector<B> out; uint32_t t = 1000; int values = 0; uint32_t baud = 19200;
  Rig() { s.on_transmit = [this](const B &b) { out.push_back(b); }; s.on_value = [this](uint16_t, float) { values++; };
          s.on_baud_rate = [this](uint32_t b) { baud = b; }; }
  void rx(const B &b) { for (auto x : b) s.feed(x, t); s.tick(t); }
  void ack() { rx({0xE5}); }
  bool odd = true;
  void msg(B p) { uint8_t c = odd ? 0x73 : 0x53, sum = c, l = p.size() + 1; odd = !odd; B f{0x68, l, l, 0x68, c};
    for (auto x : p) { f.push_back(x); sum += x; } f.push_back(sum); f.push_back(0x16); rx(f); }
  void set(uint16_t id, B v) { B p{0xF0, 6, uint8_t(id >> 8), uint8_t(id), 0, 1, uint8_t(id >> 8), uint8_t(id), 3, uint8_t(v.size())};
    p.insert(p.end(), v.begin(), v.end()); msg(p); ack(); }
  void reset() { rx({0x10, 0x40, 0x40, 0x16}); odd = true; }
};

int main() {
  Rig r;
  r.s.begin(r.t); CHECK((r.out.back() == B{0x10, 0xC0, 0xC0, 0x16}));
  CHECK(r.s.write(21, 1) == WriteResult::NO_LINK);
  r.s.set_server_item(3, {0x10});
  r.s.set_server_item(8, {0x00, 0xC5, 0x08, 0x02, 0x00, 0x00});
  r.out.clear(); r.reset(); CHECK((r.out == std::vector<B>{{0xE5}}));  // [W]
  r.out.clear(); r.rx({0x68, 7, 7, 0x68, 0x73, 0xF0, 1, 0, 3, 0, 1, 0x68, 0x16});  // [W]
  CHECK(r.out.size() == 2 && r.out[0] == B{0xE5});
  CHECK((r.out[1] == B{0x68, 0x0B, 0x0B, 0x68, 0xF3, 0xF0, 0x81, 0, 3, 0, 1, 0, 3, 1, 0x10, 0x7C, 0x16}));  // [W]
  r.ack(); r.out.clear();
  r.rx({0x68, 7, 7, 0x68, 0x53, 0xF0, 1, 0, 8, 0, 1, 0x4D, 0x16});  // [W], length byte corrected 6 -> 7
  CHECK((r.out[1] == B{0x68, 0x10, 0x10, 0x68, 0xD3, 0xF0, 0x81, 0, 8, 0, 1, 0, 8, 6, 0, 0xC5, 8, 2, 0, 0, 0x2A, 0x16}));  // [W], length byte corrected 0F -> 10
  r.ack(); r.odd = true;

  // Start interlock
  CHECK(r.s.write(104, 1) == WriteResult::NO_PERMISSION);
  r.set(3, {0}); CHECK(r.s.write(104, 1) == WriteResult::NO_PERMISSION);
  CHECK(r.s.write(1, 1) == WriteResult::NO_PERMISSION);
  CHECK(r.s.write(104, 0) == WriteResult::OK); r.s.tick(r.t); r.ack();
  r.set(3, {1}); r.out.clear(); CHECK(r.s.write(104, 1) == WriteResult::OK); r.s.tick(r.t);
  CHECK((B(r.out[0].begin() + 5, r.out[0].end() - 2) == B{0xF0, 0xC1, 0, 104, 0, 1, 0, 104, 0x18, 1, 1})); r.ack();
  CHECK(r.s.write(32, 0) == WriteResult::BLOCKED);
  CHECK(r.s.write(2, 1) == WriteResult::UNKNOWN_DATAPOINT);
  CHECK(r.s.write(14, NAN) == WriteResult::UNKNOWN_DATAPOINT);

  // Repeated frame is acknowledged but processed once
  int before = r.values; B f{0x68, 12, 12, 0x68, r.odd ? uint8_t(0x73) : uint8_t(0x53), 0xF0, 6, 0, 2, 0, 1, 0, 2, 3, 1, 1};
  uint8_t sum = 0; for (size_t i = 4; i < f.size(); i++) sum += f[i]; f.push_back(sum); f.push_back(0x16);
  r.rx(f); r.rx(f); r.odd = !r.odd; r.ack(); CHECK(r.values == before + 1);
  // Bad checksum: no ACK
  B bad = f; bad[14] ^= 1; r.out.clear(); r.rx(bad); CHECK(r.out.empty());
  // Truncated frame recovers after the gap
  r.rx({0x68, 12, 12}); r.t += 100; r.set(4, {1}); CHECK(r.s.value(4) == 1);

  // Conversions
  for (int c = 0; c <= 110; c++) { B e = BaosServer::encode(Dpt::TEMP, c); CHECK(std::fabs(BaosServer::decode(Dpt::TEMP, e.data()) - c) < 0.05f); }
  B inv{0x7F, 0xFF}; CHECK(std::isnan(BaosServer::decode(Dpt::TEMP, inv.data())));
  CHECK(BaosServer::encode(Dpt::PERCENT, 50)[0] == 128 && BaosServer::encode(Dpt::PERCENT, 100)[0] == 255);
  for (int p = 0; p <= 100; p += 10) { B e = BaosServer::encode(Dpt::PERCENT, p); CHECK(BaosServer::decode(Dpt::PERCENT, e.data()) == p); }

  // Polling with filter "updated", indications off
  r.msg({0xF0, 2, 0, 17, 0, 1, 0, 17, 1, 0}); r.ack();
  r.out.clear(); CHECK(r.s.write(21, 1) == WriteResult::OK); r.s.tick(r.t); CHECK(r.out.empty());
  r.msg({0xF0, 5, 0, 21, 0, 1, 2}); CHECK((B(r.out[1].begin() + 5, r.out[1].end() - 2) == B{0xF0, 0x85, 0, 21, 0, 1, 0, 21, 0x18, 1, 1})); r.ack();
  r.out.clear(); r.msg({0xF0, 5, 0, 21, 0, 1, 2}); CHECK(r.out[1][10] == 0); r.ack();
  r.msg({0xF0, 2, 0, 17, 0, 1, 0, 17, 1, 1}); r.ack();

  // Full-range requests stay within the FT1.2 length byte
  r.out.clear(); r.msg({0xF0, 3, 0, 1, 3, 0xE8}); CHECK(r.out[1].size() <= 257 && r.out[1][10] > 40); r.ack();
  r.out.clear(); r.msg({0xF0, 0x0B, 0, 1, 0, 1}); CHECK(r.out[1][11] == 5); r.ack();

  // Baud rate change happens only after the response is acknowledged, falls back on loss
  r.msg({0xF0, 2, 0, 13, 0, 1, 0, 13, 1, 2}); CHECK(r.baud == 19200); r.ack(); CHECK(r.baud == 115200);

  // Lost link: 4 attempts, queue dropped, start permission forgotten
  r.set(3, {1}); r.out.clear(); CHECK(r.s.write(104, 1) == WriteResult::OK); CHECK(r.s.write(21, 1) == WriteResult::OK);
  for (int i = 0; i < 300; i++) { r.t += 10; r.s.tick(r.t); }
  CHECK(r.out.size() == 4 && !r.s.link_up() && r.baud == 19200);
  CHECK(r.s.write(104, 1) == WriteResult::NO_LINK);
  r.out.clear(); r.reset(); CHECK(r.out.size() == 1 && r.s.link_up());
  CHECK(r.s.write(104, 1) == WriteResult::NO_PERMISSION);

  // Idle link: probed with ServerItem.Ind "bus connected", stays up when acknowledged
  auto run = [&r](int ms) { for (int i = 0; i < ms; i += 10) { r.t += 10; r.s.tick(r.t); } };
  { Rig q; q.s.begin(q.t); q.out.clear(); for (int i = 0; i < 20000; i++) { q.t += 10; q.s.tick(q.t); } CHECK(q.out.empty()); }  // silent before first contact
  int ups = 0, downs = 0; r.s.on_link = [&](bool up) { (up ? ups : downs)++; };
  r.reset(); r.set(3, {1}); r.out.clear(); run(29000); CHECK(r.out.empty()); run(1100);
  CHECK(r.out.size() == 1 && (B(r.out[0].begin() + 5, r.out[0].end() - 2) == B{0xF0, 0xC2, 0, 10, 0, 1, 0, 10, 1, 1}));
  r.ack(); CHECK(r.s.link_up() && r.s.value(3) == 1);
  // Any traffic postpones the probe
  r.out.clear(); run(20000); r.set(3, {1}); r.out.clear(); run(20000); CHECK(r.out.empty());
  // Cable pulled: lost without any command, values unknown, start refused
  run(12000); CHECK(r.out.size() == 4 && !r.s.link_up() && downs == 1 && !r.s.has_value(3));
  CHECK(r.s.write(104, 1) == WriteResult::NO_LINK);
  // Plugged in again: the next acknowledged probe restores the link, not the start permission
  r.out.clear(); run(28000); CHECK(r.out.empty()); run(1200); CHECK(r.out.size() >= 1); r.ack();
  CHECK(r.s.link_up() && ups == 1); CHECK(r.s.write(104, 1) == WriteResult::NO_PERMISSION);
  // Indications off: no probe, silence of a polling controller is enough
  r.msg({0xF0, 2, 0, 17, 0, 1, 0, 17, 1, 0}); r.ack(); r.out.clear();
  run(59000); CHECK(r.s.link_up()); run(1100); CHECK(!r.s.link_up() && r.out.empty() && downs == 2);
  r.msg({0xF0, 2, 0, 17, 0, 1, 0, 17, 1, 1}); r.ack(); CHECK(r.s.link_up());

  // Random input must not crash
  srand(1); for (int i = 0; i < 2000000; i++) { if (i % 50 == 0) r.t += 70; uint8_t x = rand(); if (i % 7 == 0) x = 0x68; r.s.feed(x, r.t); if (i % 100 == 0) r.s.tick(r.t); }
  for (int i = 0; i < 200000; i++) { r.reset(); B p{0xF0, uint8_t(rand() % 13)}; int n = rand() % 24; while (n--) p.push_back(rand() % 5 ? rand() % 20 : rand()); r.msg(p); }
  for (auto &d : DATAPOINTS) printf("DP %d %d\n", d.id, d.to_controller);
  printf("OK %d checks\n", checks);
}
