// SPDX-License-Identifier: GPL-3.0-or-later
// The real CC1101 driver against a simulated chip: how the spectrum scanner
// tunes and waits, and that after a scan the radio is back on its own settings,
// also when the module loses register writes.
#include "fake_cc1101.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

// Everything except the calibration results: FSCAL3[3:0], FSCAL2, FSCAL1.
static FakeChip::Regs settings(FakeChip::Regs r) {
  r[0x23] &= 0xF0;
  r[0x24] = r[0x25] = 0;
  return r;
}

struct Bench {
  FakeChip chip;
  InternalGPIOPin gdo0, gdo2;
  TestRadio radio;
  FakeChip::Regs before;
  Bench(ListenMode mode, uint8_t bw, bool state_wait, bool sync15) {
    radio.wire(&chip, &gdo0, &gdo2);
    radio.set_listen_mode(mode);
    radio.set_frequency_mhz(mode == LISTEN_MODE_S1 ? 868.300f : 868.950f);
    radio.set_rx_bandwidth(bw);
    radio.set_rx_state_wait(state_wait);
    radio.set_sync_15_16(sync15);
    radio.setup();
    CHECK(!radio.failed);
    settle();
    CHECK(chip.mode == FakeChip::RX);
    before = settings(chip.regs);
  }
  void settle() {
    fake_now_us += 2000;
    chip.advance();
  }
  void check_restored() {
    settle();
    CHECK(chip.mode == FakeChip::RX);
    CHECK(settings(chip.regs) == before);
  }
};

static void run(ListenMode mode, uint8_t bw, bool state_wait, bool sync15) {
  Bench b(mode, bw, state_wait, sync15);
  FakeChip &chip = b.chip;
  const int resets = chip.resets;

  CHECK(b.radio.spectrum_begin() == 58000);
  CHECK((chip.regs[0x10] & 0xF0) == 0xF0);  // CHANBW 3/3 = 58 kHz
  CHECK(chip.regs[0x00] == 0x2F);           // GDO2 (the sync interrupt) held low
  CHECK((chip.regs[0x1D] & 0x0C) == 0);     // AGC never frozen
  CHECK((chip.regs[0x19] & 0x03) == 0);     // no frequency compensation
  CHECK((chip.regs[0x23] & 0x30) == 0 && (chip.regs[0x23] & 0x0F) == 0x05);
  // 16 sync bits must last longer than a point: a sync freezes the RSSI.
  const double baud = (256.0 + chip.regs[0x11]) * (1 << (chip.regs[0x10] & 0x0F)) * 26e6 / (1 << 28);
  CHECK(16e6 / baud > 1300 + 100);

  chip.full_cals_to_rx = 0;
  chip.settle_us = 1270;  // DN505: 0.41 ms and four gain changes
  int64_t longest = 0;
  for (uint32_t khz : {863000U, 868300U, 868950U, 870000U}) {
    const int64_t start = fake_now_us;
    b.radio.spectrum_tune(khz * 1000);
    CHECK(std::abs((int64_t) chip.freq_hz() - (int64_t) khz * 1000) <= 400);  // one step = 397 Hz
    CHECK(chip.mode == FakeChip::RX);
    float dbm = 0;
    chip.rssi = 0xB8;  // -72/2 - 74
    CHECK(b.radio.spectrum_read(&dbm) && dbm == -110.0f);
    chip.rssi = 0x31;  // 49/2 - 74
    CHECK(b.radio.spectrum_read(&dbm) && dbm == -49.5f);
    longest = std::max(longest, fake_now_us - start);
  }
  CHECK(chip.full_cals_to_rx == 0);  // the short calibration at every point
  CHECK(longest < 1900);

  b.radio.spectrum_end();
  b.check_restored();
  CHECK(chip.resets == resets);
}

// Issue #22: a module that loses register writes.
static void lost_writes() {
  {
    // The frequency of one point does not land: no reading, never a wrong one.
    Bench b(LISTEN_MODE_T1, 2, false, false);
    b.radio.spectrum_begin();
    b.chip.lose = [](uint8_t a, uint8_t) { return a == 0x0F; };
    float dbm = 0;
    b.radio.spectrum_tune(868300000);
    CHECK(!b.radio.spectrum_read(&dbm));
    b.chip.lose = nullptr;
    b.radio.spectrum_tune(868300000);
    CHECK(b.radio.spectrum_read(&dbm));
    b.radio.spectrum_end();
    b.check_restored();
  }
  // A register that refuses to go back: once is repaired by the next attempt,
  // three times needs the reset. Every register the scan changes is tried (FREQ2
  // is the same in the whole 863-870 MHz range).
  for (uint8_t reg : {0x00, 0x0B, 0x0E, 0x0F, 0x10, 0x11, 0x19, 0x1B, 0x1D, 0x23})
    for (int times : {1, 3})
      for (ListenMode mode : {LISTEN_MODE_T1, LISTEN_MODE_S1}) {
        Bench b(mode, 2, false, false);
        const int resets = b.chip.resets;
        b.radio.spectrum_begin();
        b.radio.spectrum_tune(863000000);
        int left = times;
        bool lost = false;
        b.chip.lose = [&](uint8_t a, uint8_t v) {
          if (a != reg || left == 0 || b.chip.regs[a] == v) return false;
          left--;
          return lost = true;
        };
        b.radio.spectrum_end();
        b.chip.lose = nullptr;
        b.check_restored();
        if (lost && b.chip.resets != resets + (times == 3 ? 1 : 0)) {
          std::printf("FAIL register 0x%02X lost %d times, mode %d: %d resets\n", reg, times, (int) mode,
                      b.chip.resets - resets);
          failures++;
        }
        if (!lost && reg != 0x1B) {  // AGCCTRL2 is the same value in T1
          std::printf("FAIL register 0x%02X: the test lost nothing\n", reg);
          failures++;
        }
      }
}

// The module goes silent during a scan: no levels made up, and an end.
static void dead_chip() {
  Bench b(LISTEN_MODE_T1, 2, false, false);
  b.radio.spectrum_begin();
  b.chip.dead = true;
  float dbm = 0;
  b.radio.spectrum_tune(868300000);
  CHECK(!b.radio.spectrum_read(&dbm));
  b.radio.spectrum_end();
  b.chip.dead = false;
}

int main() {
  int n = 0;
  for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1})
    for (uint8_t bw : {0, 1, 2})
      for (bool state_wait : {false, true})
        for (bool sync15 : {false, true}) {
          run(m, bw, state_wait, sync15);
          n++;
        }
  lost_writes();
  dead_chip();
  if (failures) return 1;
  std::printf("test_cc1101_spectrum: all passed (%d configurations)\n", n);
  return 0;
}
