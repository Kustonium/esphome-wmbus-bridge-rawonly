// SPDX-License-Identifier: GPL-3.0-or-later
// The real SX1262 driver against a simulated chip that is reset while running, as
// after a dip of its supply: the next re-arm must bring every setting back, and a
// healthy chip must not be set up again.
#include "fake_sx1262.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

// Commands that only setup() sends; none may appear while the chip is healthy.
static int setup_commands(const FakeChip &chip) {
  int n = 0;
  for (const auto &c : chip.log)
    for (uint8_t op : {0x86, 0x89, 0x8A, 0x8B, 0x8C, 0x97, 0x98, 0x9D})
      if (c[0] == op) n++;
  return n;
}

static void run(ListenMode mode, SX1262RxGain gain, bool long_gfsk) {
  FakeChip chip;
  chip.reset();
  BusyPin busy;
  busy.chip = &chip;
  InternalGPIOPin irq;
  TestRadio radio;
  radio.wire(&chip, &busy, &irq);
  radio.set_listen_mode(mode);
  radio.set_frequency_mhz(mode == LISTEN_MODE_S1 ? 868.300f : 868.950f);
  radio.set_rx_gain(gain);
  radio.set_long_gfsk_packets(long_gfsk);
  radio.set_has_tcxo(true);
  radio.set_clear_device_errors_on_boot(true);
  radio.setup();
  CHECK(chip.set.count(0x97) == 1 && chip.set.count(0x89) == 1);
  int calibrations = 0;
  for (const auto &c : chip.log) calibrations += c[0] == 0x89;
  CHECK(calibrations == 1);  // setup() itself is not taken for a lost chip
  const auto set_before = chip.set;
  const auto regs_before = chip.regs;
  auto restored = [&] {
    return chip.mode == FakeChip::RX && chip.set == set_before && chip.regs == regs_before;
  };
  CHECK(restored());

  chip.log.clear();
  for (int i = 0; i < 5; i++) radio.restart_rx();
  CHECK(setup_commands(chip) == 0);
  CHECK(restored());

  // Twice, also with another sync word: its reset value is not documented.
  for (uint8_t sync0 : {0x97, 0x12}) {
    chip.reset(sync0);
    radio.restart_rx();
    CHECK(restored());
    chip.log.clear();
    radio.restart_rx();
    CHECK(setup_commands(chip) == 0);
  }

  // Our own first sync byte by chance: the gain tells, when boosted.
  if (gain == SX1262RxGain::BOOSTED) {
    chip.reset(0x54);
    radio.restart_rx();
    CHECK(restored());
  }

  // During a scan. spectrum_end() rewrites only what the scan changed.
  CHECK(radio.spectrum_begin() != 0);
  radio.spectrum_tune(868300000);
  chip.reset();
  radio.spectrum_end();
  CHECK(restored());

  // A module that does not answer is not set up over and over; back once it does.
  chip.log.clear();
  chip.dead = true;
  radio.restart_rx();
  CHECK(setup_commands(chip) == 0);
  chip.dead = false;
  chip.reset();
  radio.restart_rx();
  CHECK(restored());
  CHECK(!chip.sent_while_busy);
}

int main() {
  int n = 0;
  for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1})
    for (SX1262RxGain g : {SX1262RxGain::BOOSTED, SX1262RxGain::POWER_SAVING})
      for (bool long_gfsk : {false, true}) {
        run(m, g, long_gfsk);
        n++;
      }
  if (failures) return 1;
  std::printf("test_sx1262_reset: all passed (%d configurations)\n", n);
  return 0;
}
