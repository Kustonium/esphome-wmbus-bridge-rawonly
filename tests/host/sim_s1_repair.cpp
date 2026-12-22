// SPDX-License-Identifier: GPL-3.0-or-later
// S1 Manchester erasure recovery, measured through the firmware's own
// Packet::convert_to_frame() (every FIFO bit offset and both polarities, as
// on a board). Counts frames recovered and frames accepted WRONG.
//
//   bash tests/host/run_sim_s1_repair.sh [--trials N] [--seed S] [--quick]
// The script builds one binary per erasure limit (WMBUS_S1_MAX_ERASURES_PER_BLOCK).
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "dll_crc.h"
#include "packet.h"

using esphome::wmbus_common::crc16_en13757;
using esphome::wmbus_radio::LinkMode;
using esphome::wmbus_radio::Packet;

#ifndef WMBUS_S1_MAX_ERASURES_PER_BLOCK
#define WMBUS_S1_MAX_ERASURES_PER_BLOCK 7
#endif
#ifndef WMBUS_S1_DENSE_ERASURES
#define WMBUS_S1_DENSE_ERASURES 5
#endif

namespace {
std::mt19937_64 rng;
size_t g_burst_start = 0, g_offset = 0;

size_t total_len(uint8_t l) {
  const size_t blocks = (l < 26) ? 2 : (size_t) ((l - 26) / 16 + 3);
  return (size_t) l + 1 + 2 * blocks;
}

// Format A frame with CRCs; `body` gets the link layer without CRCs, which is
// what Frame::as_raw() hands back.
std::vector<uint8_t> make_frame(uint8_t l, std::vector<uint8_t> &body) {
  const size_t total = total_len(l);
  std::vector<uint8_t> f(total);
  f[0] = l;
  for (size_t i = 1; i < total; i++) f[i] = (uint8_t) rng();
  body.clear();
  size_t pos = 0;
  while (pos < total) {
    const size_t data = pos == 0 ? 10 : std::min<size_t>(16, total - pos - 2);
    const uint16_t c = crc16_en13757(f.data() + pos, data);
    f[pos + data] = (uint8_t) (c >> 8);
    f[pos + data + 1] = (uint8_t) c;
    body.insert(body.end(), f.begin() + pos, f.begin() + pos + data);
    pos += data + 2;
  }
  return f;
}

uint8_t random_l() {
  static const uint8_t ls[] = {0x1E, 0x23, 0x2C, 0x2E, 0x31, 0x36, 0x3C, 0x44, 0x4E, 0x5E, 0x6E, 0x80};
  return ls[rng() % sizeof(ls)];
}

void put(std::vector<uint8_t> &v, size_t c, uint8_t b) {
  const uint8_t m = (uint8_t) (0x80u >> (c % 8));
  if (b) v[c / 8] |= m; else v[c / 8] &= (uint8_t) ~m;
}
uint8_t get(const std::vector<uint8_t> &v, size_t c) { return (v[c / 8] >> (7 - c % 8)) & 1; }

// Manchester (01 -> 0, 10 -> 1), after `offset` random chips, then a tail of
// random chips: the FIFO start is not byte aligned on CC1101, and a receiver
// reads past the end.
std::vector<uint8_t> encode(const std::vector<uint8_t> &f, size_t offset, size_t &frame_chips) {
  frame_chips = f.size() * 16;
  std::vector<uint8_t> raw((offset + frame_chips) / 8 + 1 + 16, 0);
  for (size_t c = 0; c < raw.size() * 8; c++) put(raw, c, (uint8_t) (rng() & 1));
  for (size_t i = 0; i < f.size() * 8; i++) {
    const uint8_t bit = (f[i / 8] >> (7 - i % 8)) & 1;
    put(raw, offset + 2 * i, bit);
    put(raw, offset + 2 * i + 1, (uint8_t) !bit);
  }
  return raw;
}

struct Model { enum Kind { EXACT, BER, BURST, NOISE } kind; double p; int k; std::string name; };

struct Tally { uint64_t n{0}, plain{0}, recovered{0}, wrong{0}, wrong_clean{0}; };

Tally run(const Model &m, uint64_t trials) {
  Tally t;
  for (uint64_t it = 0; it < trials; it++) {
    std::vector<uint8_t> body;
    const std::vector<uint8_t> f = make_frame(random_l(), body);
    const size_t offset = rng() % 8;
    size_t chips = 0;
    std::vector<uint8_t> raw = encode(f, offset, chips);
    switch (m.kind) {
      case Model::EXACT: {
        std::vector<size_t> picked;
        while ((int) picked.size() < m.k) {
          size_t c = rng() % chips; bool dup = false;
          for (size_t x : picked) dup |= x == c;
          if (!dup) picked.push_back(c);
        }
        for (size_t c : picked) put(raw, offset + c, get(raw, offset + c) ^ 1);
        break;
      }
      case Model::BER: {
        std::bernoulli_distribution d(m.p);
        for (size_t c = 0; c < chips; c++) if (d(rng)) put(raw, offset + c, get(raw, offset + c) ^ 1);
        break;
      }
      case Model::BURST: {
        const size_t st = rng() % (chips - m.k);
        g_burst_start = st;
        std::bernoulli_distribution d(m.p);
        for (int i = 0; i < m.k; i++) if (d(rng)) put(raw, offset + st + i, get(raw, offset + st + i) ^ 1);
        break;
      }
      case Model::NOISE:
        for (auto &b : raw) b = (uint8_t) rng();
        break;
    }
    // Did the frame region keep every Manchester pair valid?
    bool any_invalid = false;
    for (size_t i = 0; i < chips / 2 && !any_invalid; i++)
      any_invalid = get(raw, offset + 2 * i) == get(raw, offset + 2 * i + 1);

    Packet packet;
    auto *dst = packet.append_space(raw.size());
    std::copy(raw.begin(), raw.end(), dst);
    packet.set_rssi(-90);
    packet.set_forced_link_mode(LinkMode::S1);
    auto frame = packet.convert_to_frame();
    t.n++;
    if (!frame) continue;
    const bool same = frame->as_raw() == body;
    if (m.kind == Model::NOISE) { t.wrong++; continue; }  // nothing was sent
    if (!any_invalid) (same ? t.plain : t.wrong_clean)++;
    else (same ? t.recovered : t.wrong)++;
    if (!same && std::getenv("SIM_DUMP")) {
      const auto got = frame->as_raw();
      std::string diffs;
      for (size_t i = 0; i < got.size() && i < body.size(); i++)
        if (got[i] != body[i]) diffs += std::to_string(i) + ":" + std::to_string(got[i] ^ body[i]) + " ";
      std::fprintf(stderr, "WRONG [%s] L=%u got_len=%zu want_len=%zu burst_bit=%zu..%zu frame_bytes=%zu diff(body idx:xor)=%s\n",
                   m.name.c_str(), f[0], got.size(), body.size(), g_burst_start / 2, (g_burst_start + m.k) / 2,
                   f.size(), diffs.c_str());
    }
  }
  return t;
}

double pct(uint64_t a, uint64_t b) { return b ? 100.0 * (double) a / (double) b : 0.0; }
}  // namespace

int main(int argc, char **argv) {
  uint64_t trials = 100000, seed = 20261213;
  bool quick = false;
  const char *only = nullptr;  // run only models whose name contains this
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--trials") && i + 1 < argc) trials = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--quick")) quick = true;
    else if (!std::strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
  }
  if (quick) trials = 5000;
  rng.seed(seed);

  std::vector<Model> models;
  for (int k : {1, 2, 3, 4, 6}) models.push_back({Model::EXACT, 0, k, std::to_string(k) + " chip(s) flipped"});
  for (double p : {0.0005, 0.001, 0.002, 0.005, 0.01, 0.015, 0.02})
    models.push_back({Model::BER, p, 0, "BER " + std::to_string(p).substr(0, 6)});
  for (int k : {8, 16, 32, 48, 64}) models.push_back({Model::BURST, 0.5, k, "burst " + std::to_string(k) + " chips"});
  models.push_back({Model::NOISE, 0, 0, "noise (false trigger)"});

  std::printf("S1 erasure recovery via Packet::convert_to_frame()  max_erasures_per_block=%d  dense=%d  seed=%" PRIu64
              "  trials/model=%" PRIu64 "\n\n", WMBUS_S1_MAX_ERASURES_PER_BLOCK, WMBUS_S1_DENSE_ERASURES, seed, trials);
  std::printf("plain = no invalid pair, CRCs fine; recovered = invalid pairs resolved by the CRCs;\n"
              "WRONG = accepted with recovery but differs from what was sent; wrong* = same without\n"
              "any invalid pair (CRC blind spot); noise: any frame accepted counts as WRONG.\n\n");
  std::printf("| %-22s | %7s | %9s | %7s | %7s |\n", "error model", "plain", "+recovery", "WRONG", "wrong*");
  std::printf("|------------------------|---------|-----------|---------|---------|\n");
  int failures = 0;
  std::vector<Tally> all;
  for (const Model &m : models) {
    if (only && m.name.find(only) == std::string::npos) continue;
    Tally t = run(m, trials);
    all.push_back(t);
    std::printf("| %-22s | %6.2f%% | %8.2f%% | %7" PRIu64 " | %7" PRIu64 " |\n", m.name.c_str(), pct(t.plain, t.n),
                pct(t.plain + t.recovered, t.n), t.wrong, t.wrong_clean);
    std::fflush(stdout);
  }
  if (quick && !only) {
    // An invalid pair in the L-field byte decodes as 0 and the length is then
    // wrong (about 8 bits in 560: ~0.7% of frames); everything else must come back.
    if (pct(all[0].plain + all[0].recovered, all[0].n) < 98.5) { std::fprintf(stderr, "FAIL: 1 chip recovered too rarely\n"); failures++; }
    if (all[0].wrong + all[1].wrong) { std::fprintf(stderr, "FAIL: wrong frame with 1-2 chips\n"); failures++; }
    if (all.back().wrong) { std::fprintf(stderr, "FAIL: noise accepted\n"); failures++; }
  }
  return failures ? 1 : 0;
}
