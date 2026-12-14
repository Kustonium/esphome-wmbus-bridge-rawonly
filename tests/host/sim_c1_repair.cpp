// SPDX-License-Identifier: GPL-3.0-or-later
// C1 (format A) bit-error correction by CRC syndrome: proof of the code's
// distance, then a Monte Carlo of gain and wrong frames.
//
//   bash tests/host/run_sim_c1_repair.sh [--trials N] [--seed S] [--quick]
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "dll_crc.h"
#include "dll_crc_repair.h"

using namespace esphome::wmbus_common;

namespace {
std::mt19937_64 rng;

// ---- 1. Minimum distance of a block, exhaustively ------------------------
// A codeword of weight w is a set of w bit positions whose syndromes XOR to 0.
int min_distance(size_t data_len) {
  const size_t n = (data_len + 2) * 8;
  std::vector<uint16_t> s(n);
  for (size_t i = 0; i < n; i++) s[i] = detail::dll_bit_syndrome(data_len, i);
  std::unordered_map<uint16_t, int> single;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == 0) return 1;
    if (single.count(s[i])) return 2;
    single[s[i]] = (int) i;
  }
  // weight 3: s_i ^ s_j == s_k
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n; j++) {
      auto it = single.find((uint16_t) (s[i] ^ s[j]));
      if (it != single.end() && it->second != (int) i && it->second != (int) j) return 3;
    }
  // weight 4: two disjoint pairs with equal XOR (pairs sharing an index would
  // mean weight 2, already excluded)
  std::unordered_map<uint16_t, std::pair<int, int>> pairs;
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n; j++) {
      const uint16_t x = (uint16_t) (s[i] ^ s[j]);
      if (pairs.count(x)) return 4;
      pairs[x] = {(int) i, (int) j};
    }
  // weight 5: a triple whose XOR equals a pair's, all five distinct
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n; j++)
      for (size_t k = j + 1; k < n; k++) {
        auto it = pairs.find((uint16_t) (s[i] ^ s[j] ^ s[k]));
        if (it == pairs.end()) continue;
        const int a = it->second.first, b = it->second.second;
        if (a != (int) i && a != (int) j && a != (int) k && b != (int) i && b != (int) j && b != (int) k) return 5;
      }
  return 6;  // at least
}

// ---- 2. Monte Carlo -------------------------------------------------------
std::vector<uint8_t> make_frame(uint8_t l) {
  const size_t total = detail::format_a_total_len(l);
  std::vector<uint8_t> f(total);
  f[0] = l;
  for (size_t i = 1; i < total; i++) f[i] = (uint8_t) rng();
  size_t pos = 0, data = 10;
  while (pos < total) {
    if (pos > 0) data = std::min<size_t>(16, total - pos - 2);
    const uint16_t c = crc16_en13757(f.data() + pos, data);
    f[pos + data] = (uint8_t) (c >> 8);
    f[pos + data + 1] = (uint8_t) c;
    pos += data + 2;
  }
  return f;
}

uint8_t random_l() {
  static const uint8_t ls[] = {0x1E, 0x23, 0x2C, 0x2E, 0x31, 0x36, 0x3C, 0x44, 0x4E, 0x5E, 0x6E, 0x80};
  return ls[rng() % sizeof(ls)];
}

struct Model { enum Kind { EXACT, BER, BURST, NOISE } kind; double p; int k; std::string name; };

void flip(std::vector<uint8_t> &v, size_t b) { v[b / 8] ^= (uint8_t) (0x80u >> (b % 8)); }

struct Tally { uint64_t n{0}, plain{0}, ok1{0}, ok2{0}, wrong0{0}, wrong1{0}, wrong2{0}; };

Tally run(const Model &m, uint64_t trials) {
  Tally t;
  for (uint64_t it = 0; it < trials; it++) {
    std::vector<uint8_t> f = make_frame(random_l());
    std::vector<uint8_t> rx = f;
    const size_t bits = f.size() * 8;
    switch (m.kind) {
      case Model::EXACT: {
        std::vector<size_t> picked;
        while ((int) picked.size() < m.k) {
          size_t b = rng() % bits; bool dup = false;
          for (size_t x : picked) dup |= x == b;
          if (!dup) picked.push_back(b);
        }
        for (size_t b : picked) flip(rx, b);
        break;
      }
      case Model::BER: {
        std::bernoulli_distribution d(m.p);
        for (size_t b = 0; b < bits; b++) if (d(rng)) flip(rx, b);
        break;
      }
      case Model::BURST: {
        const size_t st = rng() % (bits - m.k);
        std::bernoulli_distribution d(m.p);
        for (int i = 0; i < m.k; i++) if (d(rng)) flip(rx, st + i);
        break;
      }
      case Model::NOISE:
        for (auto &b : rx) b = (uint8_t) rng();
        break;
    }
    for (int i = 0; i < 32; i++) rx.push_back((uint8_t) rng());  // receiver reads on
    t.n++;
    {
      std::vector<uint8_t> p(rx.begin(), rx.begin() + std::min(rx.size(), detail::format_a_total_len(rx[0])));
      std::vector<uint8_t> q = p;
      if (rx[0] >= 11 && trim_dll_crc_format_a(q)) {
        (p == f) ? t.plain++ : t.wrong0++;
        continue;
      }
    }
    std::vector<uint8_t> r1 = rx;
    if (repair_dll_bits_format_a(r1, 1)) {
      (r1 == f) ? t.ok1++ : t.wrong1++;
    }
    std::vector<uint8_t> r2 = rx;
    if (repair_dll_bits_format_a(r2, 2)) {
      (r2 == f) ? t.ok2++ : t.wrong2++;
    }
  }
  return t;
}

double pct(uint64_t a, uint64_t b) { return b ? 100.0 * (double) a / (double) b : 0.0; }
}  // namespace

int main(int argc, char **argv) {
  uint64_t trials = 200000, seed = 20261213;
  bool quick = false;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--trials") && i + 1 < argc) trials = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--quick")) quick = true;
  }
  if (quick) trials = 20000;
  rng.seed(seed);
  int failures = 0;

  std::printf("C1 format A bit repair  seed=%" PRIu64 "  trials/model=%" PRIu64 "\n\n", seed, trials);
  std::printf("Minimum distance of the block code (exhaustive):\n");
  for (size_t d : {10, 16}) {
    const int md = min_distance(d);
    std::printf("  %2zu data + 2 CRC bytes (%3zu bits): %s%d\n", d, (d + 2) * 8, md >= 6 ? ">= " : "", md);
    if (md < 6) { std::fprintf(stderr, "FAIL: distance %d < 6 for %zu-byte block\n", md, d); failures++; }
  }

  std::vector<Model> models;
  for (int k = 1; k <= 6; k++) models.push_back({Model::EXACT, 0, k, std::to_string(k) + " bit(s) flipped"});
  for (double p : {1e-4, 3e-4, 1e-3, 3e-3, 1e-2})
    models.push_back({Model::BER, p, 0, "BER " + std::to_string(p).substr(0, 6)});
  for (int k : {8, 16, 32}) models.push_back({Model::BURST, 0.5, k, "burst " + std::to_string(k) + " bits"});
  models.push_back({Model::NOISE, 0, 0, "noise"});

  std::printf("\nplain = passes the CRCs today; +1 / +2 = with up to 1 / 2 bits corrected per block;\n"
              "WRONG = accepted but differs from what was sent (plain: CRC blind spot).\n\n");
  std::printf("| %-18s | %7s | %7s | %7s | %7s | %7s | %7s |\n", "error model", "plain", "+1 bit", "+2 bits",
              "WRONG 0", "WRONG 1", "WRONG 2");
  std::printf("|--------------------|---------|---------|---------|---------|---------|---------|\n");
  std::vector<Tally> all;
  for (const Model &m : models) {
    Tally t = run(m, trials);
    all.push_back(t);
    std::printf("| %-18s | %6.2f%% | %6.2f%% | %6.2f%% | %7" PRIu64 " | %7" PRIu64 " | %7" PRIu64 " |\n", m.name.c_str(),
                pct(t.plain, t.n), pct(t.plain + t.ok1, t.n), pct(t.plain + t.ok2, t.n), t.wrong0, t.wrong1, t.wrong2);
    std::fflush(stdout);
  }

  if (quick) {
    // 1 bit: always back with 1-bit correction; 2-3 bits: never wrong.
    if (all[0].plain + all[0].ok1 != all[0].n) { std::fprintf(stderr, "FAIL: 1 bit not always repaired\n"); failures++; }
    for (int k = 0; k < 3; k++)
      if (all[k].wrong1 + all[k].wrong2) { std::fprintf(stderr, "FAIL: wrong frame with %d bit(s)\n", k + 1); failures++; }
    // Noise with 1-bit correction: every block would have to land within one
    // bit of a codeword (144/65536 each) - never in practice. 2-bit
    // correction covers ~16% of all syndromes per block and does accept noise
    // now and then; that is one reason it is not recommended.
    if (all.back().ok1 + all.back().wrong1) { std::fprintf(stderr, "FAIL: noise accepted\n"); failures++; }
  }
  return failures ? 1 : 0;
}
