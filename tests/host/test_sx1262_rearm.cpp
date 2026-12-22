// SPDX-License-Identifier: GPL-3.0-or-later
// How long the real SX1262 driver keeps the receiver deaf after a frame, against
// a simulated chip: from RX_DONE through reading the frame to the next SetRx. A
// meter that sends in that time is lost however strong it is.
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

struct HighPin : public InternalGPIOPin {
  bool digital_read() override { return true; }
};

int main() {
  for (ListenMode mode : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1}) {
    FakeChip chip;
    BusyPin busy;
    busy.chip = &chip;
    HighPin irq;
    TestRadio radio;
    radio.wire(&chip, &busy, &irq);
    radio.set_listen_mode(mode);
    radio.setup();

    for (int i = 0; i < 255; i++) chip.frame.push_back((uint8_t) (i * 7 + 3));
    chip.rx_done = true;
    chip.transfers = 0;
    fake_sleeps = 0;
    const int64_t done = fake_now_us;
    Bytes got;
    while (got.size() < 255) {
      auto b = radio.read();
      if (!b.has_value()) break;
      got.push_back(*b);
    }
    CHECK(got == chip.frame);
    CHECK(radio.get_rssi() == -80);
    radio.restart_rx();
    const int64_t deaf_us = chip.rx_since - done;
    std::printf("mode %d: deaf %d us after RX_DONE, %d sleeps, %d SPI transfers\n", (int) mode, (int) deaf_us,
                fake_sleeps, chip.transfers);
    CHECK(chip.mode == FakeChip::RX);
    CHECK(!chip.sent_while_busy);
    CHECK(fake_sleeps == 0);
    CHECK(chip.transfers < 100);
    CHECK(deaf_us < 3000);
  }
  if (failures) return 1;
  std::printf("test_sx1262_rearm: all passed\n");
  return 0;
}
