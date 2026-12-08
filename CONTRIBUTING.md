# Contributing

[Polska wersja](CONTRIBUTING_PL.md)

Thanks for looking. Bug reports, tested board configs, measurements and code
are all welcome. Issues and discussions can be in English or Polish.

## How a change gets in

Development happens in a separate repository, and this one receives each
release from it. A pull request here is tested there first, in its own branch,
on real hardware. If it needs changes, they go onto your pull request branch
as well (by you, or by me if "Allow edits by maintainers" is ticked), so the
pull request always holds exactly the code that will be released. After the
release that carries it, your pull request is merged here as it is: it shows
as merged and your commits stay in this repository's history. It stays open
until that release, so a few days of waiting are normal. If a pull request has
to be rewritten substantially, it is closed with a comment instead; authorship
is then kept in the development tree and in the attribution file.

For a small fix, open a pull request directly. For anything that changes how
the radio receives, open an issue or a discussion first, so we can agree on how
to measure it (see below).

## Where to start reading

- [docs/RX_PIPELINE.md](docs/RX_PIPELINE.md) — how a frame travels from the
  radio interrupt to MQTT.
- [docs/CHIP_SELECTION.md](docs/CHIP_SELECTION.md) — what each radio chip does
  well and where it struggles.
- `components/wmbus_radio/transceiver_<chip>.cpp` — one driver per chip
  (SX1262, SX1276, CC1101, LR1121). `packet.cpp` and `decode3of6.cpp` hold the
  frame parsing that every chip shares.
- [docs/DIAGNOSTIC.md](docs/DIAGNOSTIC.md) — what the diagnostic counters mean.

## Checking a change

**Parser tests on your computer**, no ESP needed — the same as CI:

```bash
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Wno-unused-variable -Itests/host -Icomponents/wmbus_radio \
  tests/host/test_core.cpp components/wmbus_radio/decode3of6.cpp components/wmbus_radio/packet.cpp \
  -o build/test_core && ./build/test_core
python tests/ci/check_example_defaults.py
```

More on these in [tests/README.md](tests/README.md).

**Firmware build:** compile one of the `examples/` configs with ESPHome against
your checkout. CI builds every chip and board variant on each pull request.

## Changing how the radio receives

A change can make RSSI look better and still lose frames, or the other way
round. What counts is whether more frames are received and decoded, so please
measure it like this:

1. Keep a **second, unchanged receiver** running in the same place at the same
   time. Meters go quiet at night and some at weekends, so a "before" from
   yesterday is a different set of meters.
2. Compare **counts, not RSSI**: frames received, frames dropped and why, and
   which meters were heard. `diagnostic_mode: normal` publishes these every 60 s
   (see [docs/DIAGNOSTIC.md](docs/DIAGNOSTIC.md)).
3. If you use the companion Home Assistant add-on, its RX export lists every
   frame from every board with `frame_crc32`: the same transmission has the same
   CRC on every receiver, so you can see exactly which frames one board caught
   and the other missed.
4. **One change at a time**, and compare the same kind of day (working day with
   working day).
5. **Swap places in blocks (A-B-B-A).** Two boards or antennas side by side do
   not hear the same: a few centimetres change which meters come through (see
   [TROUBLESHOOTING scenario 19](docs/TROUBLESHOOTING.md#19-a-weak-meter-comes-and-goes-or-one-board-hears-it-and-another-does-not)).
   Run A in spot 1 and B in spot 2, then swap them, then swap back, so the spot
   does not pass for a difference between the boards.
6. **Decide the threshold before you measure**, for example "a difference of
   2 percentage points or less in the share of frames received means no
   difference". Report the spread between blocks or days next to the average,
   not the average alone.

[docs/BENCHMARKS.md](docs/BENCHMARKS.md) shows measurements done this way.

## New options

- The default must keep today's behaviour.
- A user-facing option is described in the configuration docs, in English and
  Polish. CI checks that the defaults written in the examples and reference
  tables match the schema.

## A config for your board

A tested config for a board that is not in `examples/` yet is one of the most
useful contributions: add it under `examples/<chip>/<board>/` and say which
hardware you tested it on.

## Licence

GPL-3.0. See [docs/ATTRIBUTION.md](docs/ATTRIBUTION.md) for where the code comes
from. If AI helped you write a change, that is fine — please say so in the pull
request and say what you tested on real hardware.
