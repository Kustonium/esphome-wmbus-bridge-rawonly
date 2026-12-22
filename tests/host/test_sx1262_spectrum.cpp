// SPDX-License-Identifier: GPL-3.0-or-later
// The real SX1262 driver against a simulated chip (radio_stubs/ stands in for
// ESPHome and ESP-IDF): what the spectrum scanner sends, how long it waits, and
// that after a scan every setting of the chip is the one it had before it.
#include "fake_sx1262.h"

#include <cmath>
#include <cstdio>

static int failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

static uint32_t freq_of(const Bytes &a) {
  const uint64_t rf = (uint64_t) a[0] << 24 | a[1] << 16 | a[2] << 8 | a[3];
  return (uint32_t) std::llround((double) rf * 32e6 / (1 << 25));
}

static void run(ListenMode mode, float mhz, SX1262T1RxBandwidth bw, bool long_gfsk) {
  FakeChip chip;
  BusyPin busy;
  busy.chip = &chip;
  InternalGPIOPin irq;
  TestRadio radio;
  radio.wire(&chip, &busy, &irq);
  radio.set_listen_mode(mode);
  radio.set_frequency_mhz(mhz);
  radio.set_t1_rx_bandwidth(bw);
  radio.set_long_gfsk_packets(long_gfsk);
  radio.set_force_long_stream(long_gfsk);
  radio.set_has_tcxo(true);
  radio.setup();
  CHECK(chip.mode == FakeChip::RX);
  const auto set_before = chip.set;
  const auto regs_before = chip.regs;
  CHECK(set_before.at(0x8B)[4] != 0x0D);
  CHECK(set_before.at(0x08)[0] != 0 || set_before.at(0x08)[1] != 0);

  CHECK(radio.spectrum_begin() == 29300);
  CHECK(chip.set.at(0x8B)[4] == 0x0D);            // RX_BW_29300
  CHECK(chip.set.at(0x08) == Bytes(8, 0));        // no interrupts
  for (uint32_t khz : {863000U, 868300U, 868950U, 870000U}) {
    chip.log.clear();
    radio.spectrum_tune(khz * 1000);
    CHECK(chip.log.size() == 3 && chip.log[0][0] == 0x80 && chip.log[1][0] == 0x86 && chip.log[2][0] == 0x82);
    CHECK(std::abs((int64_t) freq_of(chip.set.at(0x86)) - (int64_t) khz * 1000) <= 1);
    CHECK(chip.mode == FakeChip::RX);
    chip.rssi = {220, 200};  // -110 and -100 dBm, mean in mW -102.6
    chip.rssi_idx = 0;
    chip.first_rssi_after_rx = -1;
    float dbm = 0;
    CHECK(radio.spectrum_read(&dbm));
    CHECK(std::fabs(dbm + 102.596f) < 0.01f);
    // Not before the RSSI delay of the datasheet at 29.3 kHz, and no 1 ms sleep.
    CHECK(chip.first_rssi_after_rx >= 388 && chip.first_rssi_after_rx < 700);
  }
  chip.rssi = {252};  // -126 dBm: below the limit of a frame's RSSI, real here
  float dbm = 0;
  CHECK(radio.spectrum_read(&dbm) && std::fabs(dbm + 126.0f) < 0.01f);
  chip.rssi = {0};    // never written
  CHECK(!radio.spectrum_read(&dbm));

  radio.spectrum_end();
  CHECK(chip.mode == FakeChip::RX);
  CHECK(chip.set == set_before);
  CHECK(chip.regs == regs_before);
  CHECK(!chip.sent_while_busy);
}

int main() {
  int n = 0;
  for (bool long_gfsk : {false, true})
    for (SX1262T1RxBandwidth bw : {T1_BW_312, T1_BW_234, T1_BW_156})
      for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1}) {
        run(m, m == LISTEN_MODE_S1 ? 868.300f : 868.950f, bw, long_gfsk);
        n++;
      }
  if (failures) return 1;
  std::printf("test_sx1262_spectrum: all passed (%d configurations)\n", n);
  return 0;
}
