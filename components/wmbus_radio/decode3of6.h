// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace esphome {
namespace wmbus_radio {

// Diagnostics for 3-of-6 decoding (T-mode).
// symbols_total: how many 6-bit symbols were processed
// symbols_invalid: how many symbols were not in the valid 16-symbol table
struct Decode3of6Stats {
  uint16_t symbols_total{0};
  uint16_t symbols_invalid{0};
};

std::optional<std::vector<uint8_t>>
decode3of6(const std::vector<uint8_t> &coded_data, Decode3of6Stats *stats = nullptr);
size_t encoded_size(size_t decoded_size);

// ---------------------------------------------------------------------------
// Repair of T-mode frames with a few invalid 3-of-6 symbols (Format A only).
//
// Every valid 3-of-6 code word has exactly three ones. One flipped chip turns
// it into a word with two or four ones, which is never valid, so the decoder
// sees the symbol as invalid. The code words one chip away from such a word
// are the only candidates for what was sent: at most four valid ones.
//
// repair3of6_format_a() tries those candidates block by block and keeps a
// block only if EXACTLY ONE combination of candidates makes its CRC-16 match.
// Two matching combinations mean the CRC cannot tell which one was sent, so
// the frame is rejected rather than guessed. Every block of the frame must
// pass its CRC, repaired or not; the function never returns a frame that
// would fail the DLL CRC check.
//
// It is a last resort, meant for frames whose plain decode3of6() failed, and it
// needs the frame length (from the L-field), so an invalid symbol inside the
// L-field itself (symbols 0 and 1) is not repaired.
// ---------------------------------------------------------------------------
struct Repair3of6Options {
  uint8_t max_bad_symbols{3};     // invalid symbols per frame
  uint8_t max_bad_per_block{2};   // invalid symbols per CRC block
  uint16_t max_tries{256};        // candidate combinations per frame (CPU cap)
  // Two invalid symbols closer than this (in symbols, anywhere in the frame)
  // mark a burst. A burst also turns symbols into other VALID ones, which
  // leaves the true word out of the candidates, and then a wrong combination
  // can match a CRC by chance (about tries/65536 per block); such frames are
  // not repaired. 0 = off. Simulator, 3M frames per cell: 24-chip bursts gave
  // 6 wrong frames with the guard off, 4 at gap 2, 2 at gap 3, 0 at gap 4 (and
  // 1 in another 1M run: a 24-chip burst can span five symbols). Gap 4 costs
  // 2 pp at a chip error rate of 0.002 and 4-10 pp with 2-3 flipped chips.
  // Kept at 4 until a histogram from the boards says how bursty real errors are.
  uint8_t min_bad_gap{4};
};

enum class Repair3of6Outcome : uint8_t {
  NOT_NEEDED = 0,     // no invalid symbol: plain decode3of6() would succeed
  REPAIRED,           // every block passes its CRC with exactly one combination
  TOO_SHORT,          // coded buffer shorter than the frame length asks for
  L_FIELD_INVALID,    // invalid symbol inside the L-field
  TOO_MANY_BAD,       // over max_bad_symbols
  BLOCK_TOO_MANY_BAD, // over max_bad_per_block in one block
  NO_CANDIDATE,       // an invalid symbol has no valid word one chip away
  TRIES_EXCEEDED,     // the combinations would exceed max_tries
  CRC_NO_MATCH,       // a block fails its CRC with every combination
  CRC_AMBIGUOUS, BAD_CLUSTERED,      // a block passes its CRC with more than one combination
};

struct Repair3of6Stats {
  Repair3of6Outcome outcome{Repair3of6Outcome::NOT_NEEDED};
  uint8_t bad_symbols{0};
  uint16_t tries{0};
};

// `frame_len` is the decoded length INCLUDING the DLL CRC bytes, i.e.
// total_len_format_a_with_crc(L). Returns the decoded bytes (CRCs kept, as
// decode3of6() does) on REPAIRED or NOT_NEEDED, otherwise nothing.
std::optional<std::vector<uint8_t>>
repair3of6_format_a(const std::vector<uint8_t> &coded_data, size_t frame_len,
                    const Repair3of6Options &opts, Repair3of6Stats *stats = nullptr);

// Same, but the frame length is taken from the L-field in the coded data, and
// an invalid L-field symbol is repaired too: every candidate L (at most 16)
// gives a frame length, the frame is repaired for each, and the result is kept
// only if exactly one candidate L leads to a frame whose every block passes its
// CRC (the first block covers the L-field). `coded_data` may run past the end
// of the frame, as a receiver that does not know the length reads further.
// The L-field symbols count towards max_bad_symbols and the first block's
// max_bad_per_block. `l_field_repaired` is set when L itself was repaired.
// Bit slip: the receiver lost or gained one chip somewhere, so every symbol
// after that point is misaligned and mostly invalid - more than the symbol
// repair can take. The slip lies at or shortly before the first invalid
// symbol, so for each chip position in that window this tries putting a chip
// back (0 or 1) and dropping one, then runs repair3of6_format_a_auto() on the
// result. The frame is kept only if every variant that passes all CRCs gives
// the same frame. `slip_window_symbols` symbols before the first invalid one
// are searched (a misaligned symbol is still valid by chance one time in 4).
// `variants` counts the realigned streams tried; `slip_chip` gets the chip
// position of the slip that was undone (negative: a chip was dropped).
//
// Every variant is another chance for a wrong frame to match the CRCs, so the
// risk grows with variants x tries. Simulator, 200k frames per row: window 4
// recovered 98.7% of slipped frames but let 1-3 wrong frames through per
// setting; window 6 with `opts` = {1, 1, 4} (only the slipped symbol may be
// repaired) recovered 99.8%, 78% with a chip error rate of 0.0005 on top, and
// no wrong frame in 1.2M. Those are the recommended settings; at most 126
// variants of one repair3of6_format_a_auto() call each.
std::optional<std::vector<uint8_t>>
repair3of6_slip(const std::vector<uint8_t> &coded_data, const Repair3of6Options &opts,
                uint8_t slip_window_symbols = 6, uint16_t *variants = nullptr, int *slip_chip = nullptr);

std::optional<std::vector<uint8_t>>
repair3of6_format_a_auto(const std::vector<uint8_t> &coded_data, const Repair3of6Options &opts,
                         Repair3of6Stats *stats = nullptr, bool *l_field_repaired = nullptr);
} // namespace wmbus_radio
} // namespace esphome