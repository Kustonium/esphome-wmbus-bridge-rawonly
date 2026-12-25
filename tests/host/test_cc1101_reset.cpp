// SPDX-License-Identifier: GPL-3.0-or-later
// The real CC1101 driver against a simulated chip that loses its settings while
// running, as after a dip of its supply: the next re-arm must bring all of them
// back, and a healthy chip must not be set up again.
#include "fake_cc1101.h"

#include <cstdio>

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
  Bench(ListenMode mode, uint8_t bw, bool cs) {
    radio.wire(&chip, &gdo0, &gdo2);
    radio.set_listen_mode(mode);
    radio.set_frequency_mhz(mode == LISTEN_MODE_S1 ? 868.300f : 868.950f);
    radio.set_rx_bandwidth(bw);
    radio.set_carrier_sense(cs);
    radio.setup();
    CHECK(!radio.failed);
    settle();
    before = settings(chip.regs);
  }
  void settle() {
    fake_now_us += 2000;
    chip.advance();
  }
  void power_dip() {
    chip.regs = FakeChip::power_on();
    chip.mode = FakeChip::IDLE;
  }
  bool restored() {
    settle();
    return chip.mode == FakeChip::RX && settings(chip.regs) == before;
  }
};

int main() {
  int n = 0;
  for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1})
    for (uint8_t bw : {0, 1, 2})
      for (bool cs : {false, true}) {
        n++;
        Bench b(m, bw, cs);

        // Healthy chip: a re-arm writes the sync word and nothing else.
        int other_writes = 0;
        b.chip.lose = [&](uint8_t a, uint8_t) {
          if (a != 0x04 && a != 0x05) other_writes++;
          return false;
        };
        for (int i = 0; i < 5; i++) b.radio.restart_rx();
        b.chip.lose = nullptr;
        CHECK(other_writes == 0);
        CHECK(b.restored());

        // While listening, twice.
        for (int i = 0; i < 2; i++) {
          b.power_dip();
          b.radio.restart_rx();
          CHECK(b.restored());
        }

        // During a scan. spectrum_end() rewrites only what the scan changed.
        b.radio.spectrum_begin();
        b.radio.spectrum_tune(868300000);
        b.power_dip();
        b.radio.spectrum_end();
        CHECK(b.restored());

        // A register that does not take its value at first: the next re-arm
        // tries again, although the chip no longer looks freshly reset.
        b.power_dip();
        b.chip.lose = [](uint8_t a, uint8_t) { return a == 0x0D; };
        b.radio.restart_rx();
        b.chip.lose = nullptr;
        CHECK(!b.restored());
        b.radio.restart_rx();
        CHECK(b.restored());

        // Module without an answer: no endless loop, back once it answers.
        b.chip.dead = true;
        b.radio.restart_rx();
        b.chip.dead = false;
        b.power_dip();
        b.radio.restart_rx();
        CHECK(b.restored());
      }
  if (failures) return 1;
  std::printf("test_cc1101_reset: all passed (%d configurations)\n", n);
  return 0;
}
