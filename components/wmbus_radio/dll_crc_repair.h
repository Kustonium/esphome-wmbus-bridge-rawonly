// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Bit-error correction for wM-Bus frame format A, using the block CRCs.
//
// Why this is safe for format A and not for format B: the EN 13757 CRC-16
// polynomial 0x3D65 contains the factor (x+1), so every odd number of bit
// errors is detected, and its period is 151 bits, so no two bit errors are
// alike within 151 bits. A format A block is at most 16 data bytes + 2 CRC
// bytes = 144 bits, and inside that the code has a minimum distance of 6
// (checked exhaustively for 96- and 144-bit blocks in
// tests/host/sim_c1_repair.cpp). Consequently:
//   * correcting 1 bit per block can only go wrong with 5 or more bit errors
//     in that block, correcting up to 2 bits only with 4 or more;
//   * with 1-3 errors the error pattern is unique, so there is never a choice
//     to make between candidates.
// Format B blocks run to 128 bytes, past the period: two errors 151 bits apart
// already pass the CRC unnoticed today, and a single-bit correction would be
// ambiguous almost everywhere. It is not offered.
//
// Mode C carries no line code, so unlike T1 nothing points at the bad bit; the
// CRC syndrome (calculated XOR received CRC) is the only witness. A flipped bit
// in data position i changes the syndrome by a fixed value s_i, independent of
// the data, which is what the search below matches against.
#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <vector>

#include "dll_crc.h"

namespace esphome {
namespace wmbus_common {

struct DLLBitRepairStats {
  uint8_t blocks_repaired{0};
  uint8_t bits_corrected{0};
  bool l_field_changed{false};
};

namespace detail {

// Syndrome of a single flipped bit at `bit` (MSB first) in a block of
// `data_len` data bytes followed by its 2 CRC bytes.
inline uint16_t dll_bit_syndrome(size_t data_len, size_t bit) {
  if (bit >= data_len * 8) return (uint16_t) (0x8000u >> (bit - data_len * 8));  // in the CRC field
  uint8_t buf[16] = {0};
  const uint16_t zero = crc16_en13757(buf, data_len);
  buf[bit / 8] = (uint8_t) (0x80u >> (bit % 8));
  return (uint16_t) (crc16_en13757(buf, data_len) ^ zero);
}

// Repair one block in place: [start, start+data_len) + 2 CRC bytes.
// Returns the number of bits flipped (0 = was fine), or -1 if not repairable.
inline int dll_repair_block(std::vector<uint8_t> &f, size_t start, size_t data_len, uint8_t max_bits) {
  const uint16_t calc = crc16_en13757(f.data() + start, data_len);
  const uint16_t got = (uint16_t) (f[start + data_len] << 8 | f[start + data_len + 1]);
  const uint16_t syn = (uint16_t) (calc ^ got);
  if (syn == 0) return 0;
  const size_t nbits = (data_len + 2) * 8;  // <= 144
  uint16_t s[144];
  for (size_t i = 0; i < nbits; i++) s[i] = dll_bit_syndrome(data_len, i);
  auto flip = [&](size_t bit) { f[start + bit / 8] ^= (uint8_t) (0x80u >> (bit % 8)); };
  if (max_bits >= 1) {
    for (size_t i = 0; i < nbits; i++)
      if (s[i] == syn) { flip(i); return 1; }  // unique: no two s[i] are equal
  }
  if (max_bits >= 2) {
    for (size_t i = 0; i < nbits; i++)
      for (size_t j = i + 1; j < nbits; j++)
        if ((uint16_t) (s[i] ^ s[j]) == syn) { flip(i); flip(j); return 2; }  // unique: distance 6
  }
  return -1;
}

inline size_t format_a_total_len(uint8_t l) {
  const size_t blocks = (l < 26) ? 2 : (size_t) ((l - 26) / 16 + 3);
  return (size_t) l + 1 + 2 * blocks;
}

}  // namespace detail

// `frame` is a format A link layer with its CRCs (L first), possibly longer
// than the frame. Every block that fails its CRC gets up to `max_bits_per_block`
// bits corrected; the first block (fixed 10 + 2 bytes) is done first, so a
// damaged L-field is put right before the length is read from it. Returns
// false if any block stays bad; `frame` is then left in an unspecified state.
// On success it is trimmed to the frame length (CRCs kept).
inline bool repair_dll_bits_format_a(std::vector<uint8_t> &frame, uint8_t max_bits_per_block,
                                     DLLBitRepairStats *stats = nullptr) {
  DLLBitRepairStats local;
  DLLBitRepairStats &st = stats != nullptr ? *stats : local;
  st = {};
  if (frame.size() < 12) return false;
  const uint8_t l_before = frame[0];
  int r = detail::dll_repair_block(frame, 0, 10, max_bits_per_block);
  if (r < 0) return false;
  if (r > 0) { st.blocks_repaired++; st.bits_corrected = (uint8_t) (st.bits_corrected + r); }
  st.l_field_changed = frame[0] != l_before;
  const uint8_t l = frame[0];
  if (l < 11) return false;  // C + M(2) + A(6) + CI need L >= 10; 10 alone has no room
  const size_t total = detail::format_a_total_len(l);
  if (frame.size() < total) return false;
  frame.resize(total);
  size_t pos = 12;
  while (pos < total) {
    const size_t data_len = std::min<size_t>(16, total - pos - 2);
    if (total - pos < 3) return false;
    r = detail::dll_repair_block(frame, pos, data_len, max_bits_per_block);
    if (r < 0) return false;
    if (r > 0) { st.blocks_repaired++; st.bits_corrected = (uint8_t) (st.bits_corrected + r); }
    pos += data_len + 2;
  }
  return true;
}

}  // namespace wmbus_common
}  // namespace esphome
