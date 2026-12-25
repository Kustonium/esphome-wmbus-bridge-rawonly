// SPDX-License-Identifier: GPL-3.0-or-later
// The real SX1276 driver against a simulated chip that is reset while running, as
// after a dip of its supply: the next re-arm must bring every register back, and a
// healthy chip must not be set up again.
#include "transceiver_sx1276.h"
#include "runtime_settings.h"

#include <array>
#include <cstdio>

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

static int failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

// The registers only; address auto-increment as in FSK mode.
struct FakeChip : public spi::SPIDelegate {
  using Regs = std::array<uint8_t, 0x80>;
  Regs regs = power_on();
  bool dead{false};      // MISO stuck low
  int config_writes{0};  // writes outside what restart_rx() sends each time
  int reset_after{-1};   // reset the chip after this many more register writes
  uint8_t addr{0};
  bool write{false}, first{true};

  // Read on a LilyGO T3-S3 after a reset on 2026-12-25, except OSC, RSSI_CONFIG,
  // AFC_BW, PREAMBLE and PAYLOAD_LENGTH, which are from the datasheet.
  static Regs power_on() {
    Regs r{};
    r[0x01] = 0x09;
    r[0x02] = 0x1A;
    r[0x03] = 0x0B;
    r[0x05] = 0x52;
    r[0x06] = 0x6C;  // 434 MHz
    r[0x07] = 0x80;
    r[0x0C] = 0x20;
    r[0x0D] = 0x08;
    r[0x0E] = 0x02;
    r[0x12] = 0x15;
    r[0x13] = 0x0B;
    r[0x1F] = 0x40;
    r[0x24] = 0x05;
    r[0x26] = 0x03;
    r[0x27] = 0x93;
    for (int a = 0x28; a < 0x30; a++) r[a] = 0x55;
    r[0x30] = 0x90;
    r[0x32] = 0x40;
    r[0x35] = 0x0F;
    r[0x42] = 0x12;
    return r;
  }
  void begin_transaction() override { first = true; }
  void end_transaction() override {}
  void transfer(uint8_t *ptr, size_t length) override {
    for (size_t i = 0; i < length; i++) ptr[i] = transfer(ptr[i]);
  }
  uint8_t transfer(uint8_t data) override {
    if (first) {
      first = false;
      write = (data & 0x80) != 0;
      addr = data & 0x7F;
      return 0;
    }
    const uint8_t a = addr;
    if (addr != 0) addr = (addr + 1) & 0x7F;
    if (dead) return 0;
    if (!write) return regs[a];
    if (a != 0x3F) regs[a] = data;  // IRQ flags: writing clears, nothing to keep
    if (a != 0x01 && a != 0x3F && !(a >= 0x28 && a < 0x30)) config_writes++;
    if (reset_after >= 0 && reset_after-- == 0) regs = power_on();
    return 0;
  }
};

struct TestRadio : public SX1276 {
  void wire(FakeChip *chip) { this->delegate_ = chip; }
};

static void run(ListenMode mode, uint8_t preamble_bits) {
  FakeChip chip;
  TestRadio radio;
  radio.wire(&chip);
  radio.set_listen_mode(mode);
  radio.set_frequency_mhz(mode == LISTEN_MODE_S1 ? 868.300f : 868.950f);
  radio.set_min_preamble_bits(preamble_bits);
  radio.setup();
  radio.restart_rx();
  const auto good = chip.regs;
  CHECK(good[0x01] == 0x05);                         // RX, high-frequency registers
  CHECK(good[0x06] == 0xD9 && good[0x30] == 0x00);
  CHECK(good[0x27] == (mode == LISTEN_MODE_S1 ? 0x32 : 0x31));

  const int writes_at_boot = chip.config_writes;
  for (int i = 0; i < 5; i++) radio.restart_rx();
  CHECK(chip.config_writes == writes_at_boot);  // a healthy chip is left alone
  CHECK(chip.regs == good);

  for (int i = 0; i < 2; i++) {
    chip.regs = FakeChip::power_on();
    radio.restart_rx();
    CHECK(chip.regs == good);
  }

  // Reset again while it is being set up, at every possible register: the next
  // re-arm must still notice.
  for (int n = 0; n < 40; n++) {
    chip.regs = FakeChip::power_on();
    chip.reset_after = n;
    radio.restart_rx();
    chip.reset_after = -1;
    radio.restart_rx();
    CHECK(chip.regs == good);
  }

  // A module that does not answer is not set up over and over; back once it does.
  const int before_dead = chip.config_writes;
  chip.dead = true;
  radio.restart_rx();
  CHECK(chip.config_writes == before_dead);
  chip.dead = false;
  chip.regs = FakeChip::power_on();
  radio.restart_rx();
  CHECK(chip.regs == good);
}

int main() {
  int n = 0;
  for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1})
    for (uint8_t bits : {0, 8, 16, 24}) {
      run(m, bits);
      n++;
    }
  if (failures) return 1;
  std::printf("test_sx1276_reset: all passed (%d configurations)\n", n);
  return 0;
}
