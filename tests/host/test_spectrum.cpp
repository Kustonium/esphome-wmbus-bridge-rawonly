// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the spectrum scanner's hardware-free parts (spectrum.h):
// command validation against the add-on contract, level bytes, base64 and the
// per-second accumulator.
#include "spectrum.h"

#include <cstdio>
#include <string>

using namespace esphome::wmbus_radio::spectrum;

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
      failures++;                                                      \
    }                                                                  \
  } while (0)

static std::string start(const char *a, const char *b, const char *s, const char *d) {
  return std::string("{\"action\":\"start\",\"f_start_khz\":") + a + ",\"f_stop_khz\":" + b + ",\"step_khz\":" + s +
         ",\"duration_s\":" + d + "}";
}

static void test_commands() {
  Command c;
  CHECK(parse_command(start("868000", "869000", "10", "300"), c).empty());
  CHECK(c.start && c.points() == 101 && c.duration_s == 300);
  // The add-on's three presets.
  CHECK(parse_command(start("868700", "869200", "5", "60"), c).empty() && c.points() == 101);
  CHECK(parse_command(start("868050", "868550", "5", "900"), c).empty() && c.points() == 101);
  // Spaces and other key order.
  CHECK(parse_command("{ \"duration_s\": 10, \"step_khz\": 25, \"f_stop_khz\": 870000, \"f_start_khz\": 865000, "
                      "\"action\": \"start\" }",
                      c)
            .empty());
  CHECK(c.points() == 201);
  CHECK(parse_command("{\"action\":\"stop\"}", c).empty() && !c.start);

  CHECK(!parse_command("{}", c).empty());
  CHECK(!parse_command("{\"action\":\"jump\"}", c).empty());
  CHECK(!parse_command(start("862999", "869000", "10", "300"), c).empty());   // below range
  CHECK(!parse_command(start("868000", "870001", "10", "300"), c).empty());   // above range
  CHECK(!parse_command(start("869000", "868000", "10", "300"), c).empty());   // reversed
  CHECK(!parse_command(start("868000", "869000", "0", "300"), c).empty());    // zero step
  CHECK(!parse_command(start("868000", "869000", "3", "300"), c).empty());    // not whole steps
  CHECK(!parse_command(start("863000", "870000", "10", "300"), c).empty());   // 701 points
  CHECK(!parse_command(start("868000", "869000", "10", "9"), c).empty());     // too short
  CHECK(!parse_command(start("868000", "869000", "10", "901"), c).empty());   // too long
  CHECK(!parse_command(start("868000", "869000", "10.5", "300"), c).empty()); // not an integer
  CHECK(!parse_command(start("868000", "869000", "-10", "300"), c).empty());
  CHECK(!parse_command("{\"action\":\"start\",\"f_start_khz\":868000}", c).empty());
}

static void test_bytes_and_base64() {
  CHECK(level_byte(-160.0f) == 0);
  CHECK(level_byte(-200.0f) == 0);
  CHECK(level_byte(-110.4f) == 50);
  CHECK(level_byte(-110.6f) == 49);
  CHECK(level_byte(0.0f) == 160);
  CHECK(level_byte(120.0f) == 255);
  CHECK(base64({}).empty());
  CHECK(base64({'M'}) == "TQ==");
  CHECK(base64({'M', 'a'}) == "TWE=");
  CHECK(base64({'M', 'a', 'n'}) == "TWFu");
  CHECK(base64({0, 0xFF, 0x10, 0x80}) == "AP8QgA==");
}

static void test_accumulator() {
  Accumulator a;
  a.reset(3);
  // Point 0: two equal sweeps; point 1: one strong flash and one quiet sweep.
  a.add(0, -100.0f);
  a.add(1, -60.0f);
  a.add(2, -110.0f);
  a.sweeps++;
  a.add(0, -100.0f);
  a.add(1, -120.0f);
  a.add(2, -110.0f);
  a.sweeps++;
  const auto mx = a.max_bytes();
  CHECK(mx[0] == 60 && mx[1] == 100 && mx[2] == 50);
  const auto av = a.avg_bytes();
  CHECK(av[0] == 60);
  // Mean in mW of -60 and -120 dBm is about -63 dBm, not the -90 of a dB mean.
  CHECK(av[1] == 97);
  const std::string j = frame_json(1797200000, 750, 41, 868000, 10, a);
  CHECK(j.rfind("{\"t\":1797200000,\"ms\":750,\"seq\":41,\"f0_khz\":868000,\"step_khz\":10,", 0) == 0);
  CHECK(j.find("\"n\":3") != std::string::npos && j.find("\"sweeps\":2") != std::string::npos);
  CHECK(j.find("\"max\":\"" + base64(mx) + "\"") != std::string::npos);
}

static void test_state() {
  Command c;
  parse_command(start("868000", "869000", "10", "300"), c);
  const std::string s = state_json(true, true, c, 29300, 299, "");
  CHECK(s == "{\"available\":true,\"state\":\"scanning\",\"f_start_khz\":868000,\"f_stop_khz\":869000,"
             "\"step_khz\":10,\"bw_hz\":29300,\"left_s\":299,\"error\":null}");
  const std::string i = state_json(true, false, c, 29300, 0, "more than 201 points");
  CHECK(i.find("\"state\":\"idle\"") != std::string::npos && i.find("\"error\":\"more than 201 points\"") != std::string::npos);
  CHECK(state_json(false, false, {}, 0, 0, "").find("\"available\":false") != std::string::npos);
}

int main() {
  test_commands();
  test_bytes_and_base64();
  test_accumulator();
  test_state();
  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("test_spectrum: all passed\n");
  return 0;
}
