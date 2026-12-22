// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Spectrum scanner: the parts without hardware, so tests/host can check them.
//
// Contract with the Home Assistant add-on (its Spectrum analyzer tab):
//   command  wmbus/<t>/spectrum/cmd    {"action":"start","f_start_khz":868000,
//                                       "f_stop_khz":869000,"step_khz":10,
//                                       "duration_s":300} | {"action":"stop"}
//   state    wmbus/<t>/spectrum/state  retained, see state_json()
//   data     wmbus/<t>/spectrum        while scanning, see FRAME_MS and frame_json()
// A level byte is round(dBm) + 160, clamped to 0..255 (0 = -160 dBm or less).
// "max" is the highest reading of each point in that frame, "avg" the mean
// of the readings in mW, back in dBm.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace esphome {
namespace wmbus_radio {
namespace spectrum {

static constexpr uint32_t RANGE_MIN_KHZ = 863000;
static constexpr uint32_t RANGE_MAX_KHZ = 870000;
static constexpr uint32_t MAX_POINTS = 201;
static constexpr uint32_t DURATION_MIN_S = 10;
static constexpr uint32_t DURATION_MAX_S = 900;
// Shortest time between two frames. A frame goes out only after a whole sweep,
// so the real period is longer: 101 points measured 205 ms per sweep and one
// frame of two sweeps every ~410 ms (LR1121, 2026-12-15).
static constexpr uint32_t FRAME_MS = 250;

struct Command {
  bool start{false};  // false = stop
  uint32_t f_start_khz{0};
  uint32_t f_stop_khz{0};
  uint32_t step_khz{0};
  uint32_t duration_s{0};
  uint32_t points() const { return step_khz == 0 ? 0 : (f_stop_khz - f_start_khz) / step_khz + 1; }
};

// Value of "key" in a flat JSON object: the raw token (string without quotes).
// Enough for the add-on's own command; nested objects are not expected.
inline bool json_field(const std::string &json, const char *key, std::string &out) {
  const std::string needle = std::string("\"") + key + "\"";
  size_t p = json.find(needle);
  if (p == std::string::npos) return false;
  p = json.find(':', p + needle.size());
  if (p == std::string::npos) return false;
  p++;
  while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\n' || json[p] == '\r')) p++;
  if (p >= json.size()) return false;
  if (json[p] == '"') {
    size_t e = json.find('"', p + 1);
    if (e == std::string::npos) return false;
    out = json.substr(p + 1, e - p - 1);
    return true;
  }
  size_t e = p;
  while (e < json.size() && json[e] != ',' && json[e] != '}' && json[e] != ' ' && json[e] != '\n' && json[e] != '\r')
    e++;
  out = json.substr(p, e - p);
  return !out.empty();
}

inline bool json_uint(const std::string &json, const char *key, uint32_t &out) {
  std::string tok;
  if (!json_field(json, key, tok)) return false;
  char *end = nullptr;
  const double v = strtod(tok.c_str(), &end);
  if (end == tok.c_str() || *end != '\0' || v < 0 || v > 4.0e9 || v != std::floor(v)) return false;
  out = (uint32_t) v;
  return true;
}

// "" = valid; otherwise the reason, sent back in the state's "error".
inline std::string parse_command(const std::string &json, Command &cmd) {
  std::string action;
  if (!json_field(json, "action", action)) return "missing action";
  if (action == "stop") {
    cmd = Command{};
    return "";
  }
  if (action != "start") return "unknown action";
  Command c;
  c.start = true;
  if (!json_uint(json, "f_start_khz", c.f_start_khz) || !json_uint(json, "f_stop_khz", c.f_stop_khz) ||
      !json_uint(json, "step_khz", c.step_khz) || !json_uint(json, "duration_s", c.duration_s))
    return "missing or invalid number";
  if (c.f_start_khz < RANGE_MIN_KHZ || c.f_stop_khz > RANGE_MAX_KHZ || c.f_start_khz >= c.f_stop_khz)
    return "range outside 863000-870000 kHz";
  if (c.step_khz == 0) return "step must be positive";
  if ((c.f_stop_khz - c.f_start_khz) % c.step_khz != 0) return "range is not a whole number of steps";
  if (c.points() > MAX_POINTS) return "more than 201 points";
  if (c.duration_s < DURATION_MIN_S || c.duration_s > DURATION_MAX_S) return "duration outside 10-900 s";
  cmd = c;
  return "";
}

// Mean in mW of two live readings of the chip, back in dBm. LR1121 and SX1262
// both report a level as -raw/2 dBm.
inline float mean_rssi_dbm(uint8_t raw_a, uint8_t raw_b) {
  const float mw = (std::pow(10.0f, -(float) raw_a / 20.0f) + std::pow(10.0f, -(float) raw_b / 20.0f)) / 2.0f;
  return 10.0f * std::log10(mw);
}

inline uint8_t level_byte(float dbm) {
  const long v = std::lround(dbm) + 160;
  if (v < 0) return 0;
  if (v > 255) return 255;
  return (uint8_t) v;
}

inline std::string base64(const std::vector<uint8_t> &in) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    const uint32_t v = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2];
    out += T[(v >> 18) & 63];
    out += T[(v >> 12) & 63];
    out += T[(v >> 6) & 63];
    out += T[v & 63];
  }
  if (i < in.size()) {
    uint32_t v = in[i] << 16;
    if (i + 1 < in.size()) v |= in[i + 1] << 8;
    out += T[(v >> 18) & 63];
    out += T[(v >> 12) & 63];
    out += (i + 1 < in.size()) ? T[(v >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

// One second of sweeps: per point the highest reading and the sum in mW.
struct Accumulator {
  std::vector<int16_t> max_dbm;
  std::vector<float> sum_mw;
  uint32_t sweeps{0};  // whole sweeps only: the second ends between sweeps

  void reset(size_t n) {
    max_dbm.assign(n, -160);
    sum_mw.assign(n, 0.0f);
    sweeps = 0;
  }
  void add(size_t i, float dbm) {
    if (i >= max_dbm.size()) return;
    if (dbm > max_dbm[i]) max_dbm[i] = (int16_t) std::lround(dbm);
    sum_mw[i] += std::pow(10.0f, dbm / 10.0f);
  }
  std::vector<uint8_t> max_bytes() const {
    std::vector<uint8_t> out(max_dbm.size());
    for (size_t i = 0; i < out.size(); i++) out[i] = level_byte(max_dbm[i]);
    return out;
  }
  std::vector<uint8_t> avg_bytes() const {
    std::vector<uint8_t> out(sum_mw.size());
    for (size_t i = 0; i < out.size(); i++) {
      if (sweeps == 0 || sum_mw[i] <= 0) {
        out[i] = 0;
        continue;
      }
      out[i] = level_byte(10.0f * std::log10(sum_mw[i] / (float) sweeps));
    }
    return out;
  }
};

// t = epoch seconds (0 before the clock is set), ms = milliseconds within
// that second, seq = frame number since the scan started (a gap = a lost frame).
inline std::string frame_json(uint32_t epoch, uint32_t ms, uint32_t seq, uint32_t f0_khz, uint32_t step_khz,
                              const Accumulator &a) {
  char head[160];
  snprintf(head, sizeof(head),
           "{\"t\":%u,\"ms\":%u,\"seq\":%u,\"f0_khz\":%u,\"step_khz\":%u,\"n\":%u,\"sweeps\":%u,\"max\":\"",
           (unsigned) epoch, (unsigned) ms, (unsigned) seq, (unsigned) f0_khz, (unsigned) step_khz,
           (unsigned) a.max_dbm.size(), (unsigned) a.sweeps);
  return std::string(head) + base64(a.max_bytes()) + "\",\"avg\":\"" + base64(a.avg_bytes()) + "\"}";
}

// error: "" = null in the JSON. The text is the scanner's own (parse_command),
// never user input, so it needs no escaping beyond quotes.
inline std::string state_json(bool available, bool scanning, const Command &c, uint32_t bw_hz, uint32_t left_s,
                              const std::string &error) {
  char buf[256];
  if (!scanning) {
    snprintf(buf, sizeof(buf), "{\"available\":%s,\"state\":\"idle\",\"bw_hz\":%u,\"left_s\":0,\"error\":",
             available ? "true" : "false", (unsigned) bw_hz);
  } else {
    snprintf(buf, sizeof(buf),
             "{\"available\":true,\"state\":\"scanning\",\"f_start_khz\":%u,\"f_stop_khz\":%u,\"step_khz\":%u,"
             "\"bw_hz\":%u,\"left_s\":%u,\"error\":",
             (unsigned) c.f_start_khz, (unsigned) c.f_stop_khz, (unsigned) c.step_khz, (unsigned) bw_hz,
             (unsigned) left_s);
  }
  std::string out(buf);
  if (error.empty()) {
    out += "null}";
  } else {
    std::string e;
    for (char ch : error) e += (ch == '"' || ch == '\\') ? '\'' : ch;
    out += "\"" + e + "\"}";
  }
  return out;
}

}  // namespace spectrum
}  // namespace wmbus_radio
}  // namespace esphome
