// SPDX-License-Identifier: GPL-3.0-or-later
#include "packet.h"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <cstdio>

#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
// ESPHome 2026.11 moved str_sprintf()/format_hex() to alloc_helpers.h, which
// helpers.h no longer pulls in. Older releases have no such header.
#if __has_include("esphome/core/alloc_helpers.h")
#include "esphome/core/alloc_helpers.h"
#endif

#include "decode3of6.h"
// Lightweight DLL CRC validation/removal helpers (EN13757 CRC16)
#include "dll_crc.h"

#define WMBUS_PREAMBLE_SIZE (3)
#define WMBUS_MODE_C_SUFIX_LEN (2)
#define WMBUS_MODE_C_PREAMBLE (0x54)
#define WMBUS_BLOCK_A_PREAMBLE (0xCD)
#define WMBUS_BLOCK_B_PREAMBLE (0x3D)

namespace esphome {
namespace wmbus_radio {

static const char *const TAG = "wmbus_radio.packet";

// Hex-encode up to max_bytes from input. Result contains only 0-9a-f.
static std::string hex_prefix_(const std::vector<uint8_t> &in, size_t max_bytes) {
  const size_t n = (max_bytes == 0) ? in.size() : std::min(in.size(), max_bytes);
  std::string out;
  out.reserve(n * 2);
  static const char *hex = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) {
    uint8_t b = in[i];
    out.push_back(hex[b >> 4]);
    out.push_back(hex[b & 0x0F]);
  }
  return out;
}

static std::string dll_crc_detail_(const wmbus_common::DLLCRCResult &crc) {
  char buf[160];
  snprintf(buf, sizeof(buf),
           "format=%s stage=%s calc=%04x expected=%04x data_pos=%u data_len=%u crc_pos=%u input_len=%u",
           crc.format,
           crc.stage,
           (unsigned) crc.calculated,
           (unsigned) crc.expected,
           (unsigned) crc.data_pos,
           (unsigned) crc.data_len,
           (unsigned) crc.crc_pos,
           (unsigned) crc.input_len);
  return std::string(buf);
}


static bool is_bcd_(uint8_t b) {
  return ((b & 0x0F) <= 9) && (((b >> 4) & 0x0F) <= 9);
}

// Offset of the A-field within `d`, or -1 when it cannot be located.
static int meter_id_base_(const std::vector<uint8_t> &d) {
  if (d.size() < 9) return -1;

  int base;
  // Raw C1 still carrying the two leading suffix bytes.
  if (d.size() >= 12 && (size_t) (d[2] + 1) == (d.size() - 2)) {
    base = 2;
  } else if (d.size() >= 10 && (size_t) (d[0] + 1) == d.size()) {
    // Final frame with explicit C-field after L-field.
    base = 1;
  } else {
    // Best effort for late-stage / already-trimmed packets.
    base = 0;
  }

  return ((size_t) (base + 6) >= d.size()) ? -1 : base;
}

static bool try_extract_meter_id_(const std::vector<uint8_t> &d, uint32_t &out_id) {
  out_id = 0;
  const int base = meter_id_base_(d);
  if (base < 0) return false;

  if (!is_bcd_(d[base + 3]) || !is_bcd_(d[base + 4]) || !is_bcd_(d[base + 5]) || !is_bcd_(d[base + 6])) {
    return false;
  }

  out_id = (uint32_t) ((((d[base + 6] >> 4) & 0x0F) * 10000000U) + ((d[base + 6] & 0x0F) * 1000000U) +
                       (((d[base + 5] >> 4) & 0x0F) * 100000U) + ((d[base + 5] & 0x0F) * 10000U) +
                       (((d[base + 4] >> 4) & 0x0F) * 1000U) + ((d[base + 4] & 0x0F) * 100U) +
                       (((d[base + 3] >> 4) & 0x0F) * 10U) + (d[base + 3] & 0x0F));
  return out_id != 0;
}

// The same four bytes without the BCD requirement, in the order the log prints
// them as id:XXXXXXXX. This is the only form available for meters whose A-field
// is not BCD, so anything that has to recognise those must use it.
static bool try_extract_meter_id_raw_(const std::vector<uint8_t> &d, uint32_t &out_id) {
  out_id = 0;
  const int base = meter_id_base_(d);
  if (base < 0) return false;

  out_id = ((uint32_t) d[base + 6] << 24) | ((uint32_t) d[base + 5] << 16) |
           ((uint32_t) d[base + 4] << 8) | (uint32_t) d[base + 3];
  return out_id != 0;
}

Packet::Packet() { this->data_.reserve(WMBUS_PREAMBLE_SIZE); }

bool Packet::try_get_meter_id(uint32_t &out_id) const { return try_extract_meter_id_(this->data_, out_id); }

bool Packet::try_get_meter_id_raw(uint32_t &out_id) const { return try_extract_meter_id_raw_(this->data_, out_id); }

std::string Packet::packet_hex() const { return hex_prefix_(this->data_, 0); }

void Packet::set_drop_(const char *stage, const char *reason, const std::string &detail) {
  this->drop_stage_ = stage != nullptr ? stage : "";
  this->drop_reason_ = reason != nullptr ? reason : "";
  this->drop_detail_ = detail;
}

// Determine the link mode based on the first byte of the data
LinkMode Packet::link_mode() {
  if (this->link_mode_ == LinkMode::UNKNOWN && !this->data_.empty()) {
    if (this->data_[0] == WMBUS_MODE_C_PREAMBLE) {
      this->link_mode_ = LinkMode::C1;
    } else {
      this->link_mode_ = LinkMode::T1;
    }
  }
  return this->link_mode_;
}

void Packet::set_rssi(int8_t rssi) { this->rssi_ = rssi; }
void Packet::set_forced_link_mode(LinkMode mode) { this->link_mode_ = mode; }

// Get value of L-field (best-effort; for RAW-only we avoid depending on this early)
uint8_t Packet::l_field() {
  switch (this->link_mode()) {
    case LinkMode::C1:
      if (this->data_.size() < 3) return 0;
      return this->data_[2];

    case LinkMode::T1: {
      // Decode a minimal prefix to obtain decoded[0] (L-field)
      const size_t n = std::min<size_t>(this->data_.size(), 18);  // safer than 3
      std::vector<uint8_t> tmp(this->data_.begin(), this->data_.begin() + n);
      auto decoded = decode3of6(tmp, nullptr);
      if (decoded && !decoded->empty()) return (*decoded)[0];
      break;
    }

    case LinkMode::S1:
      // S-mode is Manchester-coded. The receiver task uses raw-drain for S1,
      // so early expected_size is intentionally unknown here. Full decode is
      // attempted in convert_to_frame().
      return 0;

    default:
      break;
  }
  return 0;
}

// Keep expected_size() for callers that may want it, but RAW-only path below does not require it.
size_t Packet::expected_size() {
  if (this->data_.size() < WMBUS_PREAMBLE_SIZE) return 0;

  if (!this->expected_size_) {
    auto l_field = this->l_field();
    if (l_field == 0) return 0;

    // Number of blocks (format A/B framing rules)
    auto nrBlocks = l_field < 26 ? 2 : (l_field - 26) / 16 + 3;
    auto nrBytes = l_field + 1 + 2 * nrBlocks;

    if (this->link_mode() != LinkMode::C1) {
      this->expected_size_ = encoded_size(nrBytes);
    } else if (this->data_[1] == WMBUS_BLOCK_A_PREAMBLE) {
      this->expected_size_ = WMBUS_MODE_C_SUFIX_LEN + nrBytes;
    } else if (this->data_[1] == WMBUS_BLOCK_B_PREAMBLE) {
      this->expected_size_ = WMBUS_MODE_C_SUFIX_LEN + 1 + l_field;
    }
  }

  ESP_LOGV(TAG, "expected_size: %zu", this->expected_size_);
  return this->expected_size_;
}

uint8_t *Packet::append_space(size_t len) {
  const size_t old = this->data_.size();
  this->data_.resize(old + len);
  return this->data_.data() + old;
}

void Packet::resize(size_t len) {
  this->data_.resize(len);
  if (this->expected_size_ > len) this->expected_size_ = 0;
  if (this->link_mode_ != LinkMode::UNKNOWN && len == 0) this->link_mode_ = LinkMode::UNKNOWN;
}

// Helpers for DLL size calculation
static inline size_t blocks_for_l_(uint8_t l_field) {
  // EN13757-3: number of blocks depends on L-field
  return (l_field < 26) ? 2 : (size_t) ((l_field - 26) / 16 + 3);
}

static inline size_t total_len_format_a_with_crc_(uint8_t l_field) {
  // L counts bytes excluding itself and excluding CRC bytes.
  // Total bytes *including* CRC bytes = (L+1) + 2*nrBlocks
  return (size_t) l_field + 1 + 2 * blocks_for_l_(l_field);
}

static inline size_t total_len_format_b_with_crc_(uint8_t l_field) {
  // In format B, L includes CRC bytes (already part of L bytes).
  return (size_t) l_field + 1;
}


namespace {

// Internal parse result used by the fallback parser.
// It lets us try more than one interpretation of the same raw packet without
// losing the diagnostic context of the best candidate.
struct ParseAttemptResult {
  bool ok{false};
  bool truncated{false};
  LinkMode mode{LinkMode::UNKNOWN};
  std::string frame_format{};
  std::vector<uint8_t> data{};

  size_t want_len{0};
  size_t got_len{0};
  size_t raw_got_len{0};
  size_t decoded_len{0};
  size_t final_len{0};
  uint16_t dll_crc_removed{0};
  uint8_t suffix_ignored{0};

  std::string drop_reason{};
  std::string drop_stage{};
  std::string drop_detail{};
  uint16_t t1_symbols_total{0};
  uint16_t t1_symbols_invalid{0};
};

static inline void set_attempt_drop_(ParseAttemptResult &out, const char *stage, const char *reason,
                                     const std::string &detail = {}) {
  out.ok = false;
  out.drop_stage = stage != nullptr ? stage : "";
  out.drop_reason = reason != nullptr ? reason : "";
  out.drop_detail = detail;
}

// Rough stage ordering used when both parsing attempts fail.
// Higher rank means the parser got further and usually has a more useful reason.
//
// The s1_* stages are listed for completeness and cannot be reached today:
// try_parse_s1_() runs only on the forced-S1 path, which returns before
// pick_better_failure_() is ever consulted. That path is exclusive for a
// physical reason, not just a code one - an S-mode frame cannot arrive on a
// radio tuned to 868.95 MHz at 100 kbps. The ranks are here so the ordering
// stays correct if an S1 result is ever compared against another attempt.
static int stage_rank_(const std::string &stage) {
  if (stage == "precheck" || stage == "c1_precheck" || stage == "s1_precheck") return 1;
  if (stage == "c1_preamble" || stage == "c1_suffix" || stage == "t1_decode3of6" ||
      stage == "s1_manchester")
    return 2;
  if (stage == "t1_l_field" || stage == "c1_l_field" || stage == "s1_l_field") return 3;
  if (stage == "t1_length_check" || stage == "c1_length_check" || stage == "s1_length_check") return 4;
  if (stage == "dll_crc_first" || stage == "dll_crc_mid" || stage == "dll_crc_final" ||
      stage == "dll_crc_b1" || stage == "dll_crc_b2") return 5;
  if (stage == "link_mode") return 0;
  return 0;
}

static const ParseAttemptResult &pick_better_failure_(const ParseAttemptResult &a, const ParseAttemptResult &b) {
  const int ra = stage_rank_(a.drop_stage);
  const int rb = stage_rank_(b.drop_stage);
  if (ra != rb) return (ra > rb) ? a : b;
  // Prefer the attempt that collected more decoded data.
  if (a.decoded_len != b.decoded_len) return (a.decoded_len > b.decoded_len) ? a : b;
  // Prefer truncated over generic decode failures: it usually means framing was at least partially correct.
  if (a.truncated != b.truncated) return a.truncated ? a : b;
  return a;
}

// T1 parser with a soft precheck.
// We intentionally avoid a hard early reject like "raw < 60 => drop" because
// some borderline packets can still reach a valid L-field after 3-of-6 decode.
static ParseAttemptResult try_parse_t1_(const std::vector<uint8_t> &raw) {
  ParseAttemptResult out;
  out.mode = LinkMode::T1;
  out.frame_format = "A";  // Current bridge handles T1 as format A.
  out.raw_got_len = raw.size();

  if (raw.size() < 12) {
    set_attempt_drop_(out, "precheck", "too_short",
                      "mode=T1 raw_len=" + std::to_string((unsigned) raw.size()) + " min=12");
    return out;
  }

  Decode3of6Stats st;
  auto decoded_data = decode3of6(raw, &st);
  out.t1_symbols_total = st.symbols_total;
  out.t1_symbols_invalid = st.symbols_invalid;
  if (!decoded_data || decoded_data->size() < 2) {
    char detail[160];
    snprintf(detail, sizeof(detail), "symbols_total=%u symbols_invalid=%u raw_len=%u",
             (unsigned) out.t1_symbols_total, (unsigned) out.t1_symbols_invalid, (unsigned) out.raw_got_len);
    set_attempt_drop_(out, "t1_decode3of6", "decode_failed", detail);
    return out;
  }

  out.data = std::move(decoded_data.value());
  out.decoded_len = out.data.size();

  const uint8_t l = out.data[0];
  const size_t want = (size_t) l + 1;
  const size_t need_total = total_len_format_a_with_crc_(l);
  out.want_len = need_total;
  out.got_len = out.data.size();

  if (want < 12 || want > 260) {
    char detail[128];
    snprintf(detail, sizeof(detail), "l_field=%u decoded_len=%u want=%u need_total=%u",
             (unsigned) l, (unsigned) out.decoded_len, (unsigned) want, (unsigned) need_total);
    set_attempt_drop_(out, "t1_l_field", "l_field_invalid", detail);
    return out;
  }

  if (out.data.size() < need_total) {
    out.truncated = true;
    char detail[128];
    snprintf(detail, sizeof(detail), "decoded_len=%u need_total=%u l_field=%u",
             (unsigned) out.data.size(), (unsigned) need_total, (unsigned) l);
    set_attempt_drop_(out, "t1_length_check", "truncated", detail);
    return out;
  }

  if (out.data.size() > need_total) out.data.resize(need_total);

  wmbus_common::DLLCRCResult crc_diag;
  if (!wmbus_common::trim_dll_crc_format_a(out.data, &crc_diag)) {
    set_attempt_drop_(out, crc_diag.stage, "dll_crc_failed", dll_crc_detail_(crc_diag));
    return out;
  }

  out.dll_crc_removed = crc_diag.removed_bytes;
  out.final_len = out.data.size();
  out.ok = true;
  return out;
}

// C1 parser. Format A/B is selected from the block preamble after the two
// leading C-mode bytes are removed.
static ParseAttemptResult try_parse_c1_(const std::vector<uint8_t> &raw) {
  ParseAttemptResult out;
  out.mode = LinkMode::C1;
  out.raw_got_len = raw.size();

  if (raw.size() < 3) {
    set_attempt_drop_(out, "c1_precheck", "too_short",
                      "mode=C1 raw_len=" + std::to_string((unsigned) raw.size()) + " min=3");
    return out;
  }

  // Run the preamble/suffix prechecks on `raw` and copy into out.data only
  // once they pass, skipping the two suffix bytes in the same copy. The old
  // copy-then-erase(begin) paid a full memmove of the frame on every good C1
  // packet. Failure paths below still copy the whole raw frame into out.data
  // so downstream diagnostics (try_get_meter_id on dropped packets, which
  // understands a raw C1 frame with its suffix) see exactly what they used to.
  if (raw[0] != WMBUS_MODE_C_PREAMBLE) {
    out.data = raw;
    char detail[64];
    snprintf(detail, sizeof(detail), "first_byte=%02X raw_len=%u",
             (unsigned) raw[0], (unsigned) raw.size());
    set_attempt_drop_(out, "c1_precheck", "unknown_preamble", detail);
    return out;
  }

  if (raw[1] == WMBUS_BLOCK_A_PREAMBLE) {
    out.frame_format = "A";
  } else if (raw[1] == WMBUS_BLOCK_B_PREAMBLE) {
    out.frame_format = "B";
  } else {
    out.data = raw;
    char detail[64];
    snprintf(detail, sizeof(detail), "preamble=%02X raw_len=%u", (unsigned) raw[1], (unsigned) raw.size());
    set_attempt_drop_(out, "c1_preamble", "unknown_preamble", detail);
    return out;
  }

  if (raw.size() < WMBUS_MODE_C_SUFIX_LEN) {
    out.data = raw;
    set_attempt_drop_(out, "c1_suffix", "too_short",
                      "raw_len=" + std::to_string((unsigned) raw.size()) + " min_suffix=2");
    return out;
  }

  out.data.assign(raw.begin() + WMBUS_MODE_C_SUFIX_LEN, raw.end());
  out.suffix_ignored = WMBUS_MODE_C_SUFIX_LEN;
  out.decoded_len = out.data.size();

  const uint8_t l = out.data[0];
  const size_t want = (size_t) l + 1;
  const size_t need_total = (out.frame_format == "A") ? total_len_format_a_with_crc_(l)
                                                        : total_len_format_b_with_crc_(l);
  out.want_len = need_total;
  out.got_len = out.data.size();

  if (want < 12 || want > 260) {
    char detail[144];
    snprintf(detail, sizeof(detail), "format=%s l_field=%u decoded_len=%u want=%u need_total=%u",
             out.frame_format.c_str(), (unsigned) l, (unsigned) out.decoded_len,
             (unsigned) want, (unsigned) need_total);
    set_attempt_drop_(out, "c1_l_field", "l_field_invalid", detail);
    return out;
  }

  if (out.data.size() < need_total) {
    out.truncated = true;
    char detail[144];
    snprintf(detail, sizeof(detail), "format=%s decoded_len=%u need_total=%u l_field=%u",
             out.frame_format.c_str(), (unsigned) out.data.size(), (unsigned) need_total, (unsigned) l);
    set_attempt_drop_(out, "c1_length_check", "truncated", detail);
    return out;
  }

  if (out.data.size() > need_total) out.data.resize(need_total);

  wmbus_common::DLLCRCResult crc_diag;
  if (out.frame_format == "A") {
    if (!wmbus_common::trim_dll_crc_format_a(out.data, &crc_diag)) {
      set_attempt_drop_(out, crc_diag.stage, "dll_crc_failed", dll_crc_detail_(crc_diag));
      return out;
    }
  } else {
    if (!wmbus_common::trim_dll_crc_format_b(out.data, &crc_diag)) {
      set_attempt_drop_(out, crc_diag.stage, "dll_crc_failed", dll_crc_detail_(crc_diag));
      return out;
    }
  }

  out.dll_crc_removed = crc_diag.removed_bytes;
  out.final_len = out.data.size();
  out.ok = true;
  return out;
}

static inline uint8_t bit_at_msb_(const std::vector<uint8_t> &raw, size_t bit_index) {
  const uint8_t b = raw[bit_index >> 3];
  return (uint8_t) ((b >> (7 - (bit_index & 7))) & 0x01);
}

// S-mode/S1 uses Manchester coding at 32.768 kcps. Try both common polarities:
// polarity=false: 01 -> 0, 10 -> 1
// polarity=true : 01 -> 1, 10 -> 0
static bool manchester_decode_s_mode_(const std::vector<uint8_t> &raw, size_t bit_offset, bool polarity,
                                      std::vector<uint8_t> &decoded,
                                      uint16_t &symbols_total, uint16_t &symbols_invalid,
                                      std::vector<uint16_t> &erasures) {
  decoded.clear();
  erasures.clear();
  symbols_total = 0;
  symbols_invalid = 0;
  const size_t raw_bits = raw.size() * 8U;
  if (bit_offset >= raw_bits) return false;
  const size_t pairs = (raw_bits - bit_offset) / 2U;
  if (pairs < 16) return false;

  decoded.reserve((pairs + 7U) / 8U);
  uint8_t out_byte = 0;
  uint8_t out_bits = 0;

  for (size_t i = 0; i < pairs; i++) {
    const uint8_t a = bit_at_msb_(raw, bit_offset + i * 2U);
    const uint8_t b = bit_at_msb_(raw, bit_offset + i * 2U + 1U);
    symbols_total++;

    uint8_t bit;
    if (a == 0 && b == 1) {
      bit = polarity ? 1 : 0;
    } else if (a == 1 && b == 0) {
      bit = polarity ? 0 : 1;
    } else {
      symbols_invalid++;
      if (i <= UINT16_MAX) erasures.push_back((uint16_t) i);
      bit = 0;
    }

    out_byte = (uint8_t) ((out_byte << 1) | bit);
    out_bits++;
    if (out_bits == 8) {
      decoded.push_back(out_byte);
      out_byte = 0;
      out_bits = 0;
    }
  }

  // Ignore incomplete trailing byte; radio tail may stop mid-byte in raw-drain diagnostics.
  return !decoded.empty();
}

// Maximum ambiguity accepted inside one independently protected Format-A
// block. It bounds the work (2^N CRC checks) and, more importantly, the risk:
// when a burst also swaps whole pairs into valid but wrong bits, the frame that
// was sent is not among the assignments, and each one tried is another
// 1-in-65536 chance that a wrong one fits the CRC.
//
// Up to S1_DENSE_ERASURES invalid pairs may sit anywhere. Above that, up to the
// maximum, they have to be spread out: no more than 2 in any 8 consecutive
// pairs. Weak signal damages single chips all over the block; a burst or a
// colliding transmitter leaves a cluster, and that is the case where the sent
// frame is missing from the candidates.
//
// tests/host/sim_s1_repair.cpp, wrong frames accepted (32- and 48-chip bursts,
// 2M frames each, together / chip error rate 0.015, 1M frames):
//   limit 5                 4 /  0      limit 7                114 /  6
//   limit 6                29 /  3      limit 8                445 / 11
//   limit 7, spread rule    4 /  5   <- used
// Pure noise gave none anywhere. Frames recovered at a chip error rate of 0.01:
// 74.8% at 5, 89.2% at 7 with the rule, 91.5% without it. On a day of real S1
// frames from one board (328 accepted, 1207 dropped) the rule adds 45 frames.
// Overridable at build time only so the simulator can compare; the firmware
// never sets them.
#ifndef WMBUS_S1_MAX_ERASURES_PER_BLOCK
#define WMBUS_S1_MAX_ERASURES_PER_BLOCK 7
#endif
#ifndef WMBUS_S1_DENSE_ERASURES
#define WMBUS_S1_DENSE_ERASURES 5
#endif
static constexpr size_t S1_MAX_ERASURES_PER_BLOCK = WMBUS_S1_MAX_ERASURES_PER_BLOCK;
static constexpr size_t S1_DENSE_ERASURES = WMBUS_S1_DENSE_ERASURES;

static inline void set_msb_bit_(std::vector<uint8_t> &data, size_t bit, bool value) {
  const uint8_t mask = (uint8_t) (0x80U >> (bit & 7U));
  if (value)
    data[bit >> 3U] |= mask;
  else
    data[bit >> 3U] &= (uint8_t) ~mask;
}

static bool format_a_block_crc_ok_(const std::vector<uint8_t> &data, size_t start,
                                   size_t data_len, size_t crc_pos) {
  if (crc_pos + 1U >= data.size()) return false;
  const uint16_t calculated = wmbus_common::crc16_en13757(data.data() + start, data_len);
  const uint16_t expected = (uint16_t) (((uint16_t) data[crc_pos] << 8U) | data[crc_pos + 1U]);
  return calculated == expected;
}

struct S1ErasureRecovery {
  bool ok{false};
  uint16_t resolved{0};
  uint16_t trials{0};
  uint8_t worst_block{0};
  // Drop stage for the block that could not be resolved, named like
  // trim_dll_crc_format_a() names its blocks, so diagnostics see the same.
  const char *failed_stage{"dll_crc_first"};
};

// Resolve invalid Manchester pairs against each Format-A CRC independently.
// The normal decoder substitutes zero at an invalid pair. Here that zero is
// treated only as the starting value: every assignment for the known bit
// positions in one block is tried, and the block is accepted only when exactly
// one assignment satisfies its CRC. CRC bytes are part of the protected search
// window as they can contain erasures too.
//
// A block that carries invalid pairs is ALWAYS resolved this way, even when its
// CRC already passes with the zeros in place, and a block with more invalid
// pairs than S1_MAX_ERASURES_PER_BLOCK is refused even then. Before 2026-12 a
// passing CRC skipped both checks, so a block wrecked by a burst (a dozen or
// more invalid pairs) was taken whenever the zeros happened to fit the CRC -
// the CRC-16 blind spot, once in 65536, with nothing else standing guard. In
// tests/host/sim_s1_repair.cpp that let 6 wrong frames through per 300k frames
// with 64-chip bursts, at every limit.

// One block: returns false if it cannot be resolved; `data` holds the
// resolved block on success.
static bool recover_s1_block_(std::vector<uint8_t> &data, size_t start, size_t data_len,
                              const std::vector<uint16_t> &erasures, S1ErasureRecovery &result) {
  const size_t crc_pos = start + data_len;
  if (data_len == 0 || crc_pos + 1U >= data.size()) return false;
  const size_t block_start_bit = start * 8U;
  const size_t block_end_bit = (crc_pos + 2U) * 8U;

  std::vector<uint16_t> block_erasures;
  for (uint16_t bit : erasures) {
    if ((size_t) bit >= block_start_bit && (size_t) bit < block_end_bit) block_erasures.push_back(bit);
  }
  result.worst_block = std::max<uint8_t>(result.worst_block, (uint8_t) std::min<size_t>(block_erasures.size(), 255));
  if (block_erasures.empty()) return format_a_block_crc_ok_(data, start, data_len, crc_pos);
  if (block_erasures.size() > S1_MAX_ERASURES_PER_BLOCK) return false;
  if (block_erasures.size() > S1_DENSE_ERASURES) {
    // Positions are ascending: a third one within 8 pairs of the first = cluster.
    for (size_t i = 2; i < block_erasures.size(); i++)
      if (block_erasures[i] - block_erasures[i - 2] < 8) return false;
  }

  const std::vector<uint8_t> original(data.begin() + start, data.begin() + crc_pos + 2U);
  std::vector<uint8_t> unique;
  unsigned solutions = 0;
  const unsigned combinations = 1U << block_erasures.size();
  for (unsigned assignment = 0; assignment < combinations; assignment++) {
    std::copy(original.begin(), original.end(), data.begin() + start);
    for (size_t i = 0; i < block_erasures.size(); i++)
      set_msb_bit_(data, block_erasures[i], ((assignment >> i) & 1U) != 0);
    result.trials++;
    if (!format_a_block_crc_ok_(data, start, data_len, crc_pos)) continue;
    unique.assign(data.begin() + start, data.begin() + crc_pos + 2U);
    if (++solutions > 1) break;
  }
  if (solutions != 1) {
    std::copy(original.begin(), original.end(), data.begin() + start);
    return false;
  }
  std::copy(unique.begin(), unique.end(), data.begin() + start);
  result.resolved = (uint16_t) (result.resolved + block_erasures.size());
  return true;
}

static S1ErasureRecovery recover_s1_erasures_format_a_(std::vector<uint8_t> &data,
                                                       const std::vector<uint16_t> &erasures) {
  S1ErasureRecovery result;
  if (data.size() < 12 || erasures.empty()) return result;

  size_t start = 0;
  while (start < data.size()) {
    const size_t data_len = (start == 0) ? 10U : std::min<size_t>(16U, data.size() - start - 2U);
    if (!recover_s1_block_(data, start, data_len, erasures, result)) {
      result.failed_stage = start == 0 ? "dll_crc_first"
                            : (start + data_len + 2U >= data.size()) ? "dll_crc_final"
                                                                     : "dll_crc_mid";
      return result;
    }
    start += data_len + 2U;
  }

  result.ok = result.resolved > 0;
  return result;
}

static ParseAttemptResult try_parse_s1_(const std::vector<uint8_t> &raw) {
  ParseAttemptResult best;
  best.mode = LinkMode::S1;
  best.frame_format = "A";
  best.raw_got_len = raw.size();

  if (raw.size() < 6) {
    set_attempt_drop_(best, "s1_precheck", "too_short",
                      "mode=S1 raw_len=" + std::to_string((unsigned) raw.size()) + " min=6");
    return best;
  }

  // SX1276, SX1262 and LR1121 match the 24-bit 0x547696 S-mode marker and
  // deliver the following L-field on a byte boundary. CC1101 has only a 16-bit
  // sync register, so it matches the TI-recommended 0x7696 suffix. Its FIFO
  // boundary is therefore allowed to differ from the other radios even though
  // the RF profile is otherwise identical. Try every possible bit position in
  // the first FIFO byte; CRC still makes acceptance exact, while limiting the
  // search to one byte prevents noise from being scanned as arbitrary frames.
  static constexpr size_t S1_START_OFFSETS = 8;
  ParseAttemptResult failed;
  bool have_failure = false;
  auto record_failure = [&](const ParseAttemptResult &candidate) {
    failed = have_failure ? pick_better_failure_(failed, candidate) : candidate;
    have_failure = true;
  };
  for (size_t bit_offset = 0; bit_offset < S1_START_OFFSETS; bit_offset++) {
    for (int pol = 0; pol < 2; pol++) {
    ParseAttemptResult out;
    out.mode = LinkMode::S1;
    out.frame_format = "A";
    out.raw_got_len = raw.size();

    std::vector<uint8_t> decoded;
    std::vector<uint16_t> erasures;
    uint16_t total = 0, invalid = 0;
    if (!manchester_decode_s_mode_(raw, bit_offset, pol != 0, decoded, total, invalid, erasures) || decoded.size() < 2) {
      char detail[160];
      snprintf(detail, sizeof(detail), "bit_offset=%u polarity=%d symbols_total=%u symbols_invalid=%u raw_len=%u",
               (unsigned) bit_offset, pol, (unsigned) total, (unsigned) invalid, (unsigned) raw.size());
      set_attempt_drop_(out, "s1_manchester", "decode_failed", detail);
      out.t1_symbols_total = total;
      out.t1_symbols_invalid = invalid;
      record_failure(out);
      continue;
    }

    out.data = std::move(decoded);
    out.decoded_len = out.data.size();
    out.t1_symbols_total = total;      // reused as generic symbol counters for S1 diagnostics
    out.t1_symbols_invalid = invalid;

    // An invalid pair in the L-field byte reads as 0 and would size the frame
    // wrongly; the recovery then put L right but kept the wrong length (a
    // 29-byte frame carrying L=60 passed in the simulator). The first block
    // has a fixed size, so resolve it first and read L from the result.
    if (!erasures.empty() && erasures.front() < 8U && out.data.size() >= 12U) {
      S1ErasureRecovery first_block;
      recover_s1_block_(out.data, 0, 10U, erasures, first_block);  // failure: L stays as decoded
    }

    const uint8_t l = out.data[0];
    const size_t want = (size_t) l + 1;
    const size_t need_total = total_len_format_a_with_crc_(l);
    out.want_len = need_total;
    out.got_len = out.data.size();

    if (want < 12 || want > 260) {
      char detail[160];
      snprintf(detail, sizeof(detail), "bit_offset=%u polarity=%d l_field=%u decoded_len=%u want=%u need_total=%u symbols_invalid=%u",
               (unsigned) bit_offset, pol, (unsigned) l, (unsigned) out.decoded_len, (unsigned) want,
               (unsigned) need_total, (unsigned) invalid);
      set_attempt_drop_(out, "s1_l_field", "l_field_invalid", detail);
      record_failure(out);
      continue;
    }

    if (out.data.size() < need_total) {
      out.truncated = true;
      char detail[160];
      snprintf(detail, sizeof(detail), "bit_offset=%u polarity=%d decoded_len=%u need_total=%u l_field=%u symbols_invalid=%u",
               (unsigned) bit_offset, pol, (unsigned) out.data.size(), (unsigned) need_total, (unsigned) l, (unsigned) invalid);
      set_attempt_drop_(out, "s1_length_check", "truncated", detail);
      record_failure(out);
      continue;
    }

    if (out.data.size() > need_total) out.data.resize(need_total);

    wmbus_common::DLLCRCResult crc_diag;
    // Invalid pairs inside the frame: never trust a CRC that passes with the
    // zeros in place, resolve them (limit + uniqueness) first.
    const bool erasures_in_frame = !erasures.empty() && (size_t) erasures.front() < need_total * 8U;
    if (erasures_in_frame || !wmbus_common::trim_dll_crc_format_a(out.data, &crc_diag)) {
      const auto recovery = recover_s1_erasures_format_a_(out.data, erasures);
      if (!recovery.ok || !wmbus_common::trim_dll_crc_format_a(out.data, &crc_diag)) {
        std::string detail = dll_crc_detail_(crc_diag) + " bit_offset=" + std::to_string(bit_offset) +
                             " polarity=" + std::to_string(pol) +
                             " symbols_invalid=" + std::to_string((unsigned) invalid) +
                             " erasure_worst=" + std::to_string((unsigned) recovery.worst_block) +
                             " erasure_trials=" + std::to_string((unsigned) recovery.trials);
        // The CRC check may not have run (invalid pairs go straight to the
        // recovery); then the stage is the block the recovery gave up on.
        const char *stage = (std::strcmp(crc_diag.stage, "none") != 0) ? crc_diag.stage : recovery.failed_stage;
        set_attempt_drop_(out, stage, "dll_crc_failed", detail);
        record_failure(out);
        continue;
      }
      ESP_LOGI(TAG, "S1 erasure recovery: resolved=%u worst_block=%u trials=%u bit_offset=%u polarity=%d",
               (unsigned) recovery.resolved, (unsigned) recovery.worst_block,
               (unsigned) recovery.trials, (unsigned) bit_offset, pol);
    }

    out.dll_crc_removed = crc_diag.removed_bytes;
    out.final_len = out.data.size();
    out.ok = true;
    return out;
    }
  }

  return failed;
}

}  // namespace

std::optional<Frame> Packet::convert_to_frame() {
  std::optional<Frame> frame = {};

  // Reset diagnostics collected for the current packet.
  this->truncated_ = false;
  this->want_len_ = 0;
  this->got_len_ = 0;
  this->raw_got_len_ = this->data_.size();
  this->decoded_len_ = 0;
  this->final_len_ = 0;
  this->dll_crc_removed_ = 0;
  this->suffix_ignored_ = 0;
  this->drop_reason_.clear();
  this->drop_stage_.clear();
  this->drop_detail_.clear();
  this->t1_symbols_total_ = 0;
  this->t1_symbols_invalid_ = 0;

  // Capture raw bytes early so dropped packets can be inspected later from
  // MQTT/logs. Skipped when the component knows nothing will read it
  // (diag_publish_raw off — the default), because this builds an
  // up-to-512-char heap string for every packet, good ones included.
  if (this->capture_raw_hex_)
    this->raw_hex_ = hex_prefix_(this->data_, 256);

  // Reference, not a copy: the parsers only read `raw` (const &), and
  // `this->data_` is not overwritten until the write-back below, so the former
  // full per-packet buffer copy (up to ~250 B) was unnecessary.
  const std::vector<uint8_t> &raw = this->data_;
  const bool forced_s1 = (this->link_mode_ == LinkMode::S1);
  const bool looks_c1 = !raw.empty() && raw[0] == WMBUS_MODE_C_PREAMBLE;

  if (forced_s1) {
    const ParseAttemptResult s1 = try_parse_s1_(raw);
    this->data_ = s1.data;
    this->link_mode_ = LinkMode::S1;
    this->frame_format_ = s1.frame_format;
    this->truncated_ = s1.truncated;
    this->want_len_ = s1.want_len;
    this->got_len_ = s1.got_len;
    this->decoded_len_ = s1.decoded_len;
    this->final_len_ = s1.final_len;
    this->dll_crc_removed_ = s1.dll_crc_removed;
    this->suffix_ignored_ = s1.suffix_ignored;
    this->drop_reason_ = s1.drop_reason;
    this->drop_stage_ = s1.drop_stage;
    this->drop_detail_ = s1.drop_detail;
    this->t1_symbols_total_ = s1.t1_symbols_total;
    this->t1_symbols_invalid_ = s1.t1_symbols_invalid;
    if (!s1.ok) return {};
    frame.emplace(this);
    return frame;
  }

  // Preferred path is based on the first byte, but we always keep a fallback.
  // This avoids a hard one-shot decision where a borderline packet gets pushed
  // through the wrong parser and we lose a valid candidate.
  const ParseAttemptResult first = looks_c1 ? try_parse_c1_(raw) : try_parse_t1_(raw);

  // Run the alternate parser only when the preferred one fails. When `first`
  // succeeds, `second` was never read — computing it eagerly burned a full
  // parse (for C1->T1 fallback, a whole 3-of-6 decode) on every good packet.
  ParseAttemptResult second;
  const ParseAttemptResult *chosen = nullptr;
  bool fallback_used = false;
  if (first.ok) {
    chosen = &first;
  } else {
    second = looks_c1 ? try_parse_t1_(raw) : try_parse_c1_(raw);
    if (second.ok) {
      chosen = &second;
      fallback_used = true;
    } else {
      chosen = &pick_better_failure_(first, second);
    }
  }

  // Copy chosen result back into the packet object used by the rest of the pipeline.
  // The frame buffer is moved (not copied): `chosen` points at the non-const
  // locals `first`/`second` (directly, or via pick_better_failure_), whose
  // `data` is not read again after this. const_cast is safe — the referents are
  // non-const. The small scalar/string fields below are still copied.
  this->data_ = std::move(const_cast<ParseAttemptResult &>(*chosen).data);
  this->link_mode_ = chosen->mode;
  this->frame_format_ = chosen->frame_format;
  this->truncated_ = chosen->truncated;
  this->want_len_ = chosen->want_len;
  this->got_len_ = chosen->got_len;
  this->decoded_len_ = chosen->decoded_len;
  this->final_len_ = chosen->final_len;
  this->dll_crc_removed_ = chosen->dll_crc_removed;
  this->suffix_ignored_ = chosen->suffix_ignored;
  this->drop_reason_ = chosen->drop_reason;
  this->drop_stage_ = chosen->drop_stage;
  this->drop_detail_ = chosen->drop_detail;
  this->t1_symbols_total_ = chosen->t1_symbols_total;
  this->t1_symbols_invalid_ = chosen->t1_symbols_invalid;

  if (!chosen->ok) {
    if (fallback_used) {
      this->drop_detail_ += (this->drop_detail_.empty() ? "" : " ");
      this->drop_detail_ += "fallback_used=1";
    }
    return {};
  }

  if (fallback_used) {
    // Keep a short breadcrumb in diagnostics: it helps explain why an apparently
    // odd packet still decoded successfully.
    this->drop_detail_ = "fallback_used=1";
  }

  frame.emplace(this);
  return frame;
}

Frame::Frame(Packet *packet)
    : data_(std::move(packet->data_)), link_mode_(packet->link_mode_),
      rssi_(packet->rssi_), format_(packet->frame_format_),
      rx_task_wakeup_us_(packet->rx_task_wakeup_us_) {}

std::vector<uint8_t> &Frame::data() { return this->data_; }
LinkMode Frame::link_mode() { return this->link_mode_; }
int8_t Frame::rssi() { return this->rssi_; }
std::string Frame::format() { return this->format_; }

std::vector<uint8_t> Frame::as_raw() { return this->data_; }
std::string Frame::as_hex() { return format_hex(this->data_); }

bool Frame::try_get_meter_id(uint32_t &out_id) const { return try_extract_meter_id_(this->data_, out_id); }

bool Frame::try_get_meter_id_raw(uint32_t &out_id) const { return try_extract_meter_id_raw_(this->data_, out_id); }

std::string Frame::as_rtlwmbus() {
  const size_t time_repr_size = sizeof("YYYY-MM-DD HH:MM:SS.00Z");
  char time_buffer[time_repr_size];
  auto t = std::time(NULL);
  auto *tm_info = std::gmtime(&t);
  // gmtime() returns nullptr for a time_t it cannot represent, and strftime()
  // returns 0 (leaving the buffer indeterminate) when the result does not fit.
  // Guard both so a broken/out-of-range clock can never null-deref or emit an
  // unterminated timestamp into the rtlwmbus line.
  if (tm_info == nullptr || std::strftime(time_buffer, time_repr_size, "%F %T.00Z", tm_info) == 0) {
    snprintf(time_buffer, time_repr_size, "1970-01-01 00:00:00.00Z");
  }

  auto output = std::string{};
  output.reserve(2 + 5 + 24 + 1 + 4 + 5 + 2 * this->data_.size() + 1);

  output += link_mode_name(this->link_mode_);
  output += ";1;1;";
  output += time_buffer;
  output += ';';
  output += std::to_string(this->rssi_);
  output += ";;;0x";
  output += this->as_hex();
  output += "\n";

  return output;
}

void Frame::mark_as_handled() { this->handlers_count_++; }
uint8_t Frame::handlers_count() { return this->handlers_count_; }

}  // namespace wmbus_radio
}  // namespace esphome
