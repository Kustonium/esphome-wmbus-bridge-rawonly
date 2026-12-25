# Tests

[Polska wersja](README_PL.md)

This directory contains development-time checks for the component. They are not
included in ESPHome firmware and are only run by CI or a local host compiler.

## Host Parser Tests

`tests/host/test_core.cpp` builds selected parser code outside ESPHome and checks:

- 3-of-6 T-mode decoding,
- DLL CRC stripping for Format A and Format B,
- positive T1, C1, and S1 parser paths,
- rejection paths for bad CRC, truncated T1, bad C1 preamble, and invalid S1 Manchester,
- the `forward_meters` whitelist decision (`meter_filter.h`) and matching of non-BCD (hex) meter IDs,
- golden-sample RAW telegrams across three length regimes, so the Format A
  block split (first 10 bytes, then 16-byte blocks, then the remainder) is
  exercised end to end. These are synthetic: they carry fictional meter serials
  and filler payloads, because a captured frame identifies a real meter and
  carries its consumption readings.

The GitHub workflow at `.github/workflows/ci.yml` compiles and runs these tests
on Ubuntu.

## SX1262 Spectrum Scanner

`tests/host/test_sx1262_spectrum.cpp` runs the real SX1262 driver against a
simulated chip (`tests/host/radio_stubs/` stands in for ESPHome and ESP-IDF). It
checks the commands and the wait of every scan point, and that after a scan every
setting of the chip is the one it had before, in all listen modes.

`tests/host/test_sx1262_rearm.cpp` uses the same simulated chip to measure how
long the receiver stays deaf after a frame, from RX_DONE to the next SetRx, and
checks that the frame is read unchanged.

## CC1101 Spectrum Scanner

`tests/host/test_cc1101_spectrum.cpp` does the same for the real CC1101 driver:
the short calibration and the wait of every scan point, and that after a scan
every register is back, in all listen modes. It also loses register writes during
the return, once and three times in a row, and checks that the radio still ends up
on its own settings.

## Chip Reset (all four radio chips)

`tests/host/test_cc1101_reset.cpp` sets the simulated CC1101 back to its reset
values while the driver is running, during reception and during a scan, and checks
that the next re-arm brings every register back, also when a write is lost. A
healthy chip must not be set up again. `tests/host/test_sx1262_reset.cpp` does the
same with the simulated SX1262, without lost writes.
`tests/host/test_sx1276_reset.cpp` does it with a simulated SX1276 and also resets
the chip again at every step of the new setup. `tests/host/test_lr1121_reset.cpp`
does the same with a simulated LR1121, also during a scan.

## T1 3-of-6 Repair Simulator

`tests/host/sim_t1_repair.cpp` checks `repair3of6_format_a()` (in
`decode3of6.cpp`) without a radio. It builds synthetic Format A frames with
valid CRCs, encodes them in 3-of-6, flips chips (an exact number, independent
errors at a given chip error rate, bursts, or pure noise) and runs them through
the firmware's own `decode3of6()` and the repair. For each error model it
reports how many frames plain decoding keeps, how many the repair adds, how many
repaired frames are wrong yet pass every CRC, and the CRC tries per frame.

```bash
bash tests/host/run_sim_t1_repair.sh                 # 200 000 frames per model
bash tests/host/run_sim_t1_repair.sh --trials 1000000
bash tests/host/run_sim_t1_repair.sh --quick         # what CI runs
bash tests/host/run_sim_t1_repair.sh --safety 3000000  # burst guard: gain vs wrong frames
bash tests/host/run_sim_t1_repair.sh --slip 200000     # one chip lost or gained
SIM_DUMP=1 bash tests/host/run_sim_t1_repair.sh        # list every wrong frame on stderr
```

Besides invalid symbols it covers an invalid L-field (`repair3of6_format_a_auto()`)
and a bit slip (`repair3of6_slip()`), where the receiver lost or gained one chip.

`tests/host/sim_c1_repair.cpp` (`bash tests/host/run_sim_c1_repair.sh`) does
the same for mode C, format A: it proves the block CRC's minimum distance (6)
and measures bit correction by CRC syndrome (`dll_crc_repair.h`). Mode C has no
line code to point at the bad bit, so a heavily damaged block can be "corrected"
into a wrong one; this is research, not meant to be switched on as it is.

`tests/host/sim_s1_repair.cpp` (`bash tests/host/run_sim_s1_repair.sh [--limit N] [--dense N]`)
measures the S1 Manchester erasure recovery that is already in the firmware,
through `Packet::convert_to_frame()` itself: random FIFO bit offset, both
polarities, chip errors, bursts and noise. `--limit` builds it with another
`WMBUS_S1_MAX_ERASURES_PER_BLOCK` (firmware: 7) to compare, `--dense` with another
count above which the bad pairs have to be spread out (firmware: 5).

It cannot say how errors are distributed in the real ether; that takes a
histogram from the boards. The repair is not wired into reception yet.

## CI-only Configs

`tests/ci/` holds configurations that exist purely to widen CI coverage. They
are not examples and must not be flashed.

- `forward_meters_ci.yaml` — puts `forward_meters` through real ESPHome
  validation. The example configs never set the option, so without this entry
  the firmware matrix only ever compiled the default (empty) path. It declares
  two radios via `MULTI_CONF` so a single compile covers both the inherited
  (`forward_meters: true`) and the explicit-list form, each mixing a decimal
  and a quoted hex meter ID.

## Adding Golden Samples

Golden samples are normalized RAW HEX telegrams as published by
`wmbus/<device>/telegram`, after DLL CRC bytes have already been stripped by the
component.

To add another sample:

1. Open `tests/host/test_core.cpp`.
2. Add one entry to `golden_frame_fixtures()`:

```cpp
{
    "short-name",
    "RAW_HEX_WITHOUT_SPACES",
    EXPECTED_METER_ID,
},
```

3. Commit and push to `dev`.
4. Check that GitHub Actions is green.

The test verifies that the sample's L-field matches its byte length, the meter
ID is extracted as expected, and the parser can round-trip the sample through
synthetic C1 and T1 radio encodings back to the exact same normalized RAW HEX.
