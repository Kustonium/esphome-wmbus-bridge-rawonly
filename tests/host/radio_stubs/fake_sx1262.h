// SPDX-License-Identifier: GPL-3.0-or-later
// Simulated SX1262 for host tests of the real driver. Include from one .cpp.
#pragma once
#include "transceiver_sx1262.h"
#include "runtime_settings.h"

#include <map>
#include <vector>

using namespace esphome;
using namespace esphome::wmbus_radio;

int64_t fake_now_us = 0;
int fake_sleeps = 0;

// Nothing stored from the add-on.
namespace esphome {
namespace wmbus_radio {
namespace runtime_settings {
uint8_t load_listen_mode() { return NONE; }
void Option::load() {}
std::string Option::json() const { return ""; }
int Option::set(const std::string &) const { return 0; }
void Option::patch(std::vector<std::string> &) const {}
}  // namespace runtime_settings
}  // namespace wmbus_radio
}  // namespace esphome

using Bytes = std::vector<uint8_t>;

// SX1262 as far as the driver can see it: the last arguments of every Set
// command, the registers, the mode. BUSY is high for a while after a command.
struct FakeChip : public spi::SPIDelegate {
  enum Mode { STANDBY, RX } mode{STANDBY};
  std::map<uint8_t, Bytes> set;
  std::map<uint16_t, uint8_t> regs;
  std::vector<Bytes> log;
  Bytes cur;
  int64_t busy_until{0}, rx_since{0};
  std::vector<uint8_t> rssi{200};
  size_t rssi_idx{0};
  int64_t first_rssi_after_rx{-1};
  bool sent_while_busy{false};
  // A received frame: ReadBuffer answers from it, RX_DONE is up until cleared.
  Bytes frame;
  bool rx_done{false};
  int transfers{0};  // calls, a block counts once
  bool dead{false};  // no answer: MISO stays high

  // Reset while running. RX gain as in the datasheet (Table 12-1), the sync word
  // as read on a board.
  void reset(uint8_t sync0 = 0x97) {
    set.clear();
    for (auto &r : regs) r.second = 0;
    regs[0x08AC] = 0x94;
    regs[0x06C0] = sync0;
    regs[0x06C1] = 0x23;
    mode = STANDBY;
  }

  void transfer(uint8_t *ptr, size_t length) override {
    transfers++;
    for (size_t i = 0; i < length; i++) ptr[i] = byte(ptr[i]);
  }

  void begin_transaction() override {
    cur.clear();
    if (fake_now_us < busy_until) sent_while_busy = true;
  }
  uint8_t transfer(uint8_t data) override {
    transfers++;
    return byte(data);
  }
  uint8_t byte(uint8_t data) {
    cur.push_back(data);
    fake_now_us += 4;  // one byte at 2 MHz
    const size_t i = cur.size() - 1;
    if (dead) return 0xFF;
    if (cur[0] == 0x15 && i == 2) {  // GetRssiInst
      if (first_rssi_after_rx < 0) first_rssi_after_rx = fake_now_us - rx_since;
      return rssi[rssi_idx++ % rssi.size()];
    }
    if (cur[0] == 0x12 && i == 3) return rx_done ? 0x02 : 0x00;
    if (cur[0] == 0x13 && i == 2) return (uint8_t) frame.size();
    if (cur[0] == 0x14 && i >= 2) return 160;  // -80 dBm
    if (cur[0] == 0x1E && i >= 3) return frame[(cur[1] + i - 3) % frame.size()];
    if (cur[0] == 0x1D && i >= 4) return regs[(uint16_t) ((cur[1] << 8 | cur[2]) + i - 4)];
    return 0;
  }
  void end_transaction() override {
    log.push_back(cur);
    if (dead) return;
    const Bytes args(cur.begin() + 1, cur.end());
    busy_until = fake_now_us + 1;
    switch (cur[0]) {
      case 0x80: mode = STANDBY; busy_until = fake_now_us + 31; break;
      case 0x82: mode = RX; busy_until = rx_since = fake_now_us + 105; break;
      case 0x0D:
        for (size_t i = 2; i < args.size(); i++) regs[(uint16_t) ((args[0] << 8 | args[1]) + i - 2)] = args[i];
        break;
      case 0x02: rx_done = false; break;
      case 0x07: case 0x12: case 0x13: case 0x14: case 0x15: case 0x17: case 0x1D: case 0x1E: case 0xC0:
        break;  // reads and clears: no setting
      default: set[cur[0]] = args;
    }
  }
};

struct BusyPin : public InternalGPIOPin {
  FakeChip *chip;
  bool digital_read() override { return fake_now_us < chip->busy_until; }
};

struct TestRadio : public SX1262 {
  void wire(FakeChip *chip, BusyPin *busy, InternalGPIOPin *irq) {
    this->delegate_ = chip;
    this->set_busy_pin(busy);
    this->set_irq_pin(irq);
  }
};
