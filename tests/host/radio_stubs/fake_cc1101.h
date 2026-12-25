// SPDX-License-Identifier: GPL-3.0-or-later
// Simulated CC1101 for host tests of the real driver. Include from one .cpp.
#pragma once
#include "transceiver_cc1101.h"
#include "runtime_settings.h"

#include <array>
#include <functional>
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
uint8_t load_u8(const char *) { return NONE; }
bool save_u8(const char *, uint8_t) { return true; }
}  // namespace runtime_settings
}  // namespace wmbus_radio
}  // namespace esphome

// CC1101 as far as the driver can see it: the registers, the state machine with
// the calibration times of SWRS061I Tables 34 and 35, and an RSSI register that
// holds its reset value until the AGC has settled (DN505).
struct FakeChip : public spi::SPIDelegate {
  using Regs = std::array<uint8_t, 0x2F>;
  enum Mode { IDLE, CALIBRATING, RX } mode{IDLE};
  Regs regs = power_on();
  int64_t state_until{0}, rx_since{0};
  Mode next{IDLE};
  int64_t settle_us{0};      // RX to the first valid RSSI
  uint8_t rssi{0};
  bool dead{false};          // MISO stuck low
  int resets{0}, full_cals_to_rx{0};
  // Return true to lose this write. Called for single and burst writes.
  std::function<bool(uint8_t, uint8_t)> lose;
  std::vector<uint8_t> cur;

  static Regs power_on() {
    Regs r{};
    r[0x00] = 0x29;  // IOCFG2
    r[0x08] = 0x45;  // PKTCTRL0
    r[0x0D] = 0x1E;  // FREQ2: 800 MHz
    r[0x0E] = 0xC4;
    r[0x0F] = 0xEC;
    r[0x21] = 0x56;  // FREND1
    r[0x23] = 0xA9;  // FSCAL3
    return r;
  }
  void advance() {
    if (mode == CALIBRATING && fake_now_us >= state_until) {
      mode = next;
      if (mode == RX) rx_since = state_until;
      regs[0x25] = (uint8_t) (regs[0x0F] & 0x3F);  // FSCAL1: depends on the frequency
      if (regs[0x23] & 0x30) regs[0x23] = (uint8_t) ((regs[0x23] & 0xF0) | 0x05);
    }
  }
  void calibrate(Mode after) {
    advance();
    const bool charge_pump = (regs[0x23] & 0x30) != 0;
    if (after == RX && charge_pump) full_cals_to_rx++;
    mode = CALIBRATING;
    next = after;
    state_until = fake_now_us + (charge_pump ? 712 : 145) + (after == RX ? 75 : 11);
  }
  uint8_t marcstate() { return mode == IDLE ? 0x01 : (mode == RX ? 0x0D : 0x08); }
  uint32_t freq_hz() const {
    const uint64_t f = (uint64_t) regs[0x0D] << 16 | regs[0x0E] << 8 | regs[0x0F];
    return (uint32_t) (f * 26000000ULL >> 16);
  }

  void begin_transaction() override { cur.clear(); }
  void end_transaction() override {}
  void transfer(uint8_t *ptr, size_t length) override {
    for (size_t i = 0; i < length; i++) ptr[i] = transfer(ptr[i]);
  }
  uint8_t transfer(uint8_t data) override {
    fake_now_us += 4;  // one byte at 2 MHz
    advance();
    cur.push_back(data);
    if (dead) return 0;
    const uint8_t head = cur[0];
    const uint8_t addr = head & 0x3F;
    const size_t i = cur.size() - 1;
    if (addr >= 0x30 && addr <= 0x3D && !(head & 0x40)) {
      if (i == 0) strobe(addr);
      return 0x0F;
    }
    if (i == 0) return 0x0F;  // status byte, CHIP_RDYn low
    if (addr >= 0x30 && addr <= 0x3D) return status(addr);
    if (addr >= 0x3E) return 0;
    const uint8_t a = (uint8_t) (addr + ((head & 0x40) ? i - 1 : 0));
    if (a >= regs.size()) return 0;
    if (head & 0x80) return regs[a];
    if (!(lose && lose(a, data))) regs[a] = data;
    return 0x0F;
  }
  void strobe(uint8_t cmd) {
    switch (cmd) {
      case 0x30:
        regs = power_on();
        mode = IDLE;
        resets++;
        break;
      case 0x33: calibrate(IDLE); break;
      case 0x34:
        if (mode == IDLE) calibrate(RX);
        break;
      case 0x36: mode = IDLE; break;
      default: break;
    }
  }
  uint8_t status(uint8_t addr) {
    switch (addr) {
      case 0x31: return 0x14;  // VERSION
      case 0x34: return mode == RX && fake_now_us - rx_since >= settle_us ? rssi : 0x80;
      case 0x35: return marcstate();
      default: return 0;
    }
  }
};

struct TestRadio : public CC1101 {
  void wire(FakeChip *chip, InternalGPIOPin *gdo0, InternalGPIOPin *gdo2) {
    this->delegate_ = chip;
    this->set_gdo0_pin(gdo0);
    this->set_gdo2_pin(gdo2);
  }
};
