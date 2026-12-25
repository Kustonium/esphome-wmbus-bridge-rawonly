// SPDX-License-Identifier: GPL-3.0-or-later
// The real LR1121 driver against a simulated chip that is reset while running, as
// after a dip of its supply: the next re-arm must bring every setting back, and a
// healthy chip must not be set up again.
#include "transceiver_lr1121.h"
#include "runtime_settings.h"

#include <cstdio>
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

using Bytes = std::vector<uint8_t>;

// The last arguments of every Set command, the mode and the status bytes, as in
// UM Rev 2.2 chapter 3.4: a command answers with stat1 and stat2, zeros read the
// answer to the last command or, when there is none, the status.
struct FakeChip : public spi::SPIDelegate {
  enum Mode { STANDBY_RC_MODE = 1, STANDBY_XOSC_MODE = 2, RX = 4 };
  int mode{STANDBY_RC_MODE};
  uint8_t reset_source{1};     // 1 also after NRESET, as read on a board
  bool source_clears{true};
  std::map<uint16_t, Bytes> set;
  Bytes cur, answer;
  uint8_t idle{0x01};          // MISO when dead
  bool dead{false};
  int setup_commands{0};       // commands that only the full setup sends
  int reset_after{-1};         // reset the chip after this many more commands

  void reset(uint8_t source = 1) {
    set.clear();
    answer.clear();
    mode = STANDBY_RC_MODE;
    reset_source = source;
  }
  uint8_t stat1() const { return (answer.empty() ? 2 : 3) << 1; }
  uint8_t stat2() const { return (uint8_t) (reset_source << 4 | mode << 1 | 1); }

  void begin_transaction() override { cur.clear(); }
  void transfer(uint8_t *ptr, size_t length) override {
    for (size_t i = 0; i < length; i++) ptr[i] = transfer(ptr[i]);
  }
  uint8_t transfer(uint8_t data) override {
    fake_now_us += 4;
    cur.push_back(data);
    if (dead) return idle;
    const size_t i = cur.size() - 1;
    if (i == 0) return stat1();
    if (cur[0] == 0 && !answer.empty()) return i <= answer.size() ? answer[i - 1] : 0;
    return i == 1 ? stat2() : 0;
  }
  void end_transaction() override {
    if (dead || cur.empty()) return;
    answer.clear();
    if (cur[0] == 0) return;
    const uint16_t op = (uint16_t) (cur[0] << 8 | cur[1]);
    const Bytes args(cur.begin() + 2, cur.end());
    switch (op) {
      case 0x0100:
        if (source_clears) reset_source = 0;
        break;
      case 0x0101: answer = {0x22, 0x03, 0x01, 0x01}; break;
      case 0x010D: answer = {0x00, 0x00}; break;
      case 0x0205: answer = {200}; break;
      case 0x010E: case 0x0114: break;
      case 0x011C: mode = args[0] == 0 ? STANDBY_RC_MODE : STANDBY_XOSC_MODE; break;
      case 0x0209:
        // Without a packet type and a clock there is no reception.
        if (set.count(0x020E) && set.count(0x0117)) mode = RX;
        break;
      default: set[op] = args;
    }
    if (op == 0x0100 || op == 0x010F || op == 0x0111 || op == 0x0117) setup_commands++;
    if (reset_after >= 0 && reset_after-- == 0) reset();
  }
};

struct TestRadio : public LR1121 {
  void wire(FakeChip *chip) { this->delegate_ = chip; }
};

static void start(TestRadio &radio, FakeChip &chip, ListenMode mode, bool boosted) {
  radio.wire(&chip);
  radio.set_listen_mode(mode);
  radio.set_frequency_mhz(mode == LISTEN_MODE_S1 ? 868.300f : 868.950f);
  radio.set_rx_boosted(boosted);
  radio.setup();
}

static void run(ListenMode mode, bool boosted) {
  FakeChip chip;
  TestRadio radio;
  start(radio, chip, mode, boosted);
  CHECK(chip.setup_commands == 4);  // setup() itself is not taken for a reset
  CHECK(chip.set.count(0x0117) && chip.set.count(0x010F) && chip.set.count(0x020F));
  const auto good = chip.set;
  auto restored = [&] { return chip.mode == FakeChip::RX && chip.set == good && chip.reset_source == 0; };
  CHECK(restored());
  const std::string rf = radio.get_rf_params_str();

  chip.setup_commands = 0;
  for (int i = 0; i < 5; i++) radio.restart_rx();
  CHECK(chip.setup_commands == 0);  // a healthy chip is left alone
  CHECK(restored());

  for (uint8_t source : {1, 2, 3, 4}) {
    chip.reset(source);
    radio.restart_rx();
    CHECK(restored());
    chip.setup_commands = 0;
    radio.restart_rx();
    CHECK(chip.setup_commands == 0);
  }
  CHECK(radio.get_rf_params_str() == rf);

  // Reset again at every command of the new setup: the next re-arm still notices.
  for (int n = 0; n < 40; n++) {
    chip.reset();
    chip.reset_after = n;
    radio.restart_rx();
    chip.reset_after = -1;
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
  for (uint8_t idle : {0x00, 0xFF}) {
    chip.idle = idle;
    chip.dead = true;
    const int64_t before = fake_now_us;
    radio.restart_rx();
    CHECK(fake_now_us - before < 5000);
    chip.dead = false;
    chip.reset();
    radio.restart_rx();
    CHECK(restored());
  }
}

int main() {
  int n = 0;
  for (ListenMode m : {LISTEN_MODE_BOTH, LISTEN_MODE_T1, LISTEN_MODE_C1, LISTEN_MODE_S1})
    for (bool boosted : {false, true}) {
      run(m, boosted);
      n++;
    }

  // A chip that never clears the source must not be set up at every re-arm.
  FakeChip chip;
  chip.source_clears = false;
  TestRadio radio;
  start(radio, chip, LISTEN_MODE_T1, true);
  chip.setup_commands = 0;
  radio.restart_rx();
  CHECK(chip.setup_commands == 0 && chip.mode == FakeChip::RX);

  if (failures) return 1;
  std::printf("test_lr1121_reset: all passed (%d configurations)\n", n);
  return 0;
}
