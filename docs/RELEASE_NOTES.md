# Release notes

[Polska wersja](RELEASE_NOTES_PL.md)

## LR1121: comes back by itself after a reset of the radio chip

- **If the LR1121 loses its settings while the board is running, for example after a short dip of its supply, the board now sets it up again by itself**, at the latest 5 seconds later. Until now the chip stayed in standby, because nothing switched on its clock (TCXO) again, and not one frame came in until the board was restarted. Wi-Fi, MQTT and the log looked normal.
- The log then says **`LR1121: the radio chip lost its settings (reset #1 since boot, source 1)`**. If this repeats, check the 3.3 V supply and the wiring of the module. See **[Radio is active, but there are no `Have data` lines](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md#12-radio-is-active-but-there-are-no-have-data-lines)**.
- The fault was reproduced on a board on 2026-12-25 (Waveshare ESP32-S3-LR1121-HF) by resetting the chip on purpose: no more frames, while two boards next to it kept receiving. How often it happens by itself is not known. **With the fix, the same board was receiving again in less than a second, and the next frame came in 1.1 seconds after the reset, without a restart.** [Host tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md) with a simulated chip check it in all listen modes and during a spectrum scan.
- Reception is otherwise unchanged: the status of the chip is read once more each time the receiver is armed. All four radio chips have this now.

---

## SX1276: comes back by itself after a reset of the radio chip

- **If the SX1276 loses its settings while the board is running, for example after a short dip of its supply, the board now sets it up again by itself**, at the latest 5 seconds later. Until now it stayed on its factory settings: it was receiving, but on 434 MHz, so not one frame came in until the board was restarted. Wi-Fi, MQTT and the log looked normal.
- The log then says **`SX1276: the radio chip lost its settings (reset #1 since boot)`**. If this repeats, check the 3.3 V supply and the wiring of the module. See **[Radio is active, but there are no `Have data` lines](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md#12-radio-is-active-but-there-are-no-have-data-lines)**.
- The fault was reproduced on a board on 2026-12-25 (LilyGO T3-S3) by resetting the chip on purpose: no more frames, while another board next to it received one every 1-2 seconds. How often it happens by itself is not known. **With the fix, the same board had its settings back within 0.1 s, and the next frame came in 7 seconds after the reset, without a restart.** [Host tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md) with a simulated chip check it in all listen modes, also when the chip is reset again while it is being set up.
- Reception is otherwise unchanged: one more register is read each time the receiver is armed.

---

## SX1262: comes back by itself after a reset of the radio chip

- **If the SX1262 loses its settings while the board is running, for example after a short dip of its supply, the board now sets it up again by itself**, at the latest 5 seconds later. Until now the chip stayed in standby, because nothing switched on its clock (TCXO) again, and not one frame came in until the board was restarted. Wi-Fi, MQTT and the log looked normal.
- The log then says **`SX1262: the radio chip lost its settings (reset #1 since boot)`**. If this repeats, check the 3.3 V supply and the wiring of the module. See **[Radio is active, but there are no `Have data` lines](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md#12-radio-is-active-but-there-are-no-have-data-lines)**.
- The fault was reproduced on a board on 2026-12-25 (XIAO ESP32-S3 + SX1262) by resetting the chip on purpose: not one frame for 6 minutes, while another board next to it kept receiving. How often it happens by itself is not known. **With the fix, the same board was receiving again within 0.1 s, and the next frame came in 2.4 seconds after the reset, without a restart.** [Host tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md) with a simulated chip check it in all listen modes and during a spectrum scan.
- Reception is otherwise unchanged: one or two more registers are read each time the receiver is armed.

---

## CC1101: comes back by itself after a reset of the radio chip

- **If the CC1101 loses its settings while the board is running, for example after a short dip of its supply, the board now sets it up again by itself**, at the latest 5 seconds later. Until now it stayed on its factory settings: it reported that it was receiving, but on 800 MHz, so not one frame came in until the board was restarted. Wi-Fi, MQTT and the log looked normal.
- The log then says **`CC1101: the radio chip lost its settings (reset #1 since boot)`**. If this repeats, check the 3.3 V supply and the wiring of the module. See **[Radio is active, but there are no `Have data` lines](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md#12-radio-is-active-but-there-are-no-have-data-lines)**.
- The fault was reproduced on a board on 2026-12-24 by resetting the chip on purpose. How often it happens by itself is not known. **With the fix, the same board had all its settings back within about 10 ms and received the next frame a second later, without a restart.** [Host tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md) with a simulated chip check it in all listen modes and during a spectrum scan.
- Reception is otherwise unchanged: two more registers are read each time the receiver is armed.

---

## Examples: restart button

- Every [board example](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples) now has a **Restart** button, so a board can be restarted from Home Assistant without unplugging it. To add it to your own file, paste this at the left edge; if the file already has `button:`, add only the last two lines under it:

```yaml
button:
  - platform: restart
    name: "Restart"
```

- **Two or more boards on one broker:** the examples now have `discovery_unique_id_generator: mac` under `mqtt:`. Without it, Home Assistant tells the entities it gets over MQTT apart by their name only, so the second board's **Restart**, **Uptime** or **WiFi RSSI** never shows up (seen on 2026-12-25 with two boards). In your own file, add that line under `mqtt:` on every board. Entities that a board already has may then appear once more under a new ID; delete the old, unavailable ones.
- The repeater nodes in `examples/repeater-espnow` are unchanged.

---

## CC1101: spectrum scanner

- **`spectrum_scanner: true`** (default `false`) now also works with `radio_type: CC1101`: the same sweep, topics and limits as on the LR1121 and SX1262, for the Home Assistant add-on's **Spectrum analyzer** tab. SX1276 still refuses the option. See **[Spectrum scanner](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CONFIG_REFERENCE_MINIMAL.md#spectrum-scanner)**.
- Its narrowest filter is **58 kHz** (29.3 kHz on the other two), so transmitters look wider and the noise is about 3 dB higher. Good enough to see that a meter sends off its channel.
- **During a scan that board receives no frames**; it ends after the requested time (10–900 s) or a stop and goes back to reception by itself. Every register the scan changes is read back afterwards; if one does not return to its value, the radio is reset and set up again, so a lost register write does not leave the board deaf.
- Frame reception is unchanged. With the option off, a CC1101 board publishes once `{"available":false}` on `wmbus/<topic_name>/spectrum/state`.
- Checked so far by [host tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md) with a simulated chip, in all listen modes and with lost register writes. **Run on a board on 2026-12-22** (ESP32-C3 + CC1101, 868.0–869.0 MHz, a 5-minute scan): an even noise floor of about −107 dBm, the T1/C1 meters clearly above it, no mirror copies seen; after the scan the board went back to reception without a restart. The time per point was not measured.

---

## SX1262: listens again sooner after a frame

- With `long_gfsk_packets: false` (the default) an SX1262 board was deaf for about 32 ms from the start of every frame: 20.4 ms of the fixed 255-byte capture, then about 11 ms until the receiver was armed again, mostly 1 ms sleeps while waiting for the chip. A meter that sent in that time was lost, however strong. Measured on 2026-12-19 in a block of flats: of 86 strong frames sent 12–32 ms after another one, a T-Beam received 5; of those sent later, 98%. Two meters with almost the same interval can stay that close for hours, so one of them disappears for hours.
- **The time after the capture is now about 1.4 ms instead of 11 ms** ([simulated chip](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md)). The fixed 20.4 ms stays. Nothing changes while a frame is being received.
- **Measured on a board on 2026-12-21** (XIAO ESP32-S3 + SX1262, with an SX1276 board as the reference, about 4 hours before and 4 hours after the update): of the frames sent 25–32 ms after another one it received none of 17 before and all 10 after (9 of the 10 from one pair of meters). The shortest gap after which it received a frame went from 32 ms to about 25 ms. Of the frames sent more than 40 ms after another one it received 93% both before and after, so ordinary reception did not get worse. A frame that starts less than about 25 ms after another one is still lost.
- S1 and `long_gfsk_packets: true` also arm the receiver faster; reading a frame there is unchanged.

---

## SX1262: spectrum scanner

- **`spectrum_scanner: true`** (default `false`) now also works with `radio_type: SX1262`: the same sweep, topics and limits as on the LR1121, for the Home Assistant add-on's **Spectrum analyzer** tab. It needs `busy_pin`. CC1101 and SX1276 still refuse the option. See **[Spectrum scanner](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CONFIG_REFERENCE_MINIMAL.md#spectrum-scanner)**.
- **During a scan that board receives no frames**; it ends after the requested time (10–900 s) or a stop and goes back to reception by itself.
- Frame reception is unchanged. With the option off, an SX1262 board publishes once `{"available":false}` on `wmbus/<topic_name>/spectrum/state`, as the LR1121 does.
- Host tests with a simulated chip check that after a scan every setting is the one it had before, in all listen modes. Measured on a board on 2026-12-21 (XIAO ESP32-S3 + SX1262, 101 points): **about 203 ms per sweep**, the same as on the LR1121 (205 ms); after the scan the board went back to reception without a restart.

---

## S1: more weak frames repaired

- **Up to 7 bad bits per block are repaired (was 5), when they are spread out.** Above 5, no more than 2 of them may lie within 8 consecutive bits. Weak signal damages single bits all over a block; a burst of interference or two meters sending at once leaves a cluster, and such a block is refused as before.
- On one day of S1 frames from one board (328 accepted) this adds 45 frames, about 14%.
- Wrong frames accepted in the [simulator](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md): 4 in 4M frames with 32- and 48-chip bursts, the same as with the limit of 5 (a plain limit of 7: 114). With a very weak signal (chip error rate 0.015) 5 in 1M instead of none.

Firmware change for S1 only; T1 and C1 are not affected.

---

## LR1121: spectrum scanner

- New option **`spectrum_scanner: true`** (default `false`). On request from the Home Assistant add-on's **Spectrum analyzer** tab the board sweeps the 868 MHz band (filter 29.3 kHz, up to 201 points within 863–870 MHz) and publishes the highest and the mean level of every point, after whole sweeps and at most every 250 ms. The add-on draws the spectrum and a waterfall and shows meters that send off their channel. Topics and limits: **[Spectrum scanner](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CONFIG_REFERENCE_MINIMAL.md#spectrum-scanner)**.
- **During a scan that board receives no frames.** It ends after the requested time (10–900 s) or a stop and goes back to reception by itself, with the settings it started with. Other boards keep receiving.
- Nothing changes with the option off; an LR1121 without it publishes once `{"available":false}` on `wmbus/<topic_name>/spectrum/state`, so the add-on does not keep an old retained state.
- First scans on the board (868.0–869.0 MHz, 101 points): 265 sweeps in 300 s, 11 ms per point, because every command slept 1 ms while waiting for the chip. The scan now looks at the BUSY line every 5 µs for the first 0.5 ms; frame reception is unchanged. Measured on the board on 2026-12-15 with the same range: **1461 sweeps in 300 s, 205 ms per sweep instead of 1130 ms** (2 ms per point), 5.5 times faster. The log line at the end of a scan gives the time of one sweep.

---

## S1: safer recovery of damaged Manchester bits

S1 frames with invalid Manchester pairs are repaired with the block CRCs. A new simulator that runs frames through the firmware's own decoder (see [tests](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/README.md)) found three ways a wrong frame could get through, all closed now:

- **A block wrecked by a burst was accepted when its CRC happened to pass** with the bad bits read as 0; the limit on bad bits per block was only checked when the CRC failed. Now every block with bad bits goes through the search, and a block over the limit is refused even if its CRC passes.
- **A bad bit in the L-field** sized the frame wrongly; the repair then put L right but kept the wrong length. The first block (fixed size) is now repaired first and the length read from it. This also brings back frames that were lost this way: with one damaged chip, 100% of frames now decode (99.3% before).
- **Bad bits per block: at most 5 (was 8).** With long bursts the frame that was sent may not be among the candidates, and each extra candidate is another chance to match the CRC by accident. With 32-chip bursts, 2M simulated frames: 101 wrong frames at 8, none at 5. At very high error rates slightly fewer frames are repaired (chip error rate 0.005: 97.3% instead of 98.4%).

Firmware change for S1 only; T1 and C1 are not affected.

---

## CC1101 examples: no fixed frequency

- **[The CC1101 examples](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/CC1101)** set `frequency: 868.950`. A frequency written in YAML wins over the mode default, also when the add-on switches the board's mode, so a CC1101 board built from the example and set to `listen_mode: s1` stayed on 868.950 MHz and never heard S1. The line is gone: the mode picks the frequency again (868.950 MHz for T1/C1/both, 868.300 MHz for S1).
- Same fix in **[the LR1121 Waveshare example](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/LR1121/Waveshare%20ESP32-S3-LR1121-HF)** (commented version), **[the ESP-NOW repeater node](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/repeater-espnow)** and the CC1101 minimal configuration in **[radio options](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/RADIO_OPTIONS_MINIMAL.md#cc1101)**.
- If your board config came from one of these and you want S1, delete `frequency: 868.950` from it.

No change to the firmware.

---

## Docs: the add-on builds a board's YAML

- **[Quick start](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/QUICKSTART.md#3-the-board)** and the README now say that the Home Assistant add-on (1.6.33 or newer) builds the board YAML in its **BOARD YAML** tab, and, for a board that is not among the examples, the radio part to paste under the YAML of ESPHome's **+ New device**.

No change to the firmware.

---

## LilyGO T3 V3.0 TCXO example: radio CS pin

- **[The T3 V3.0 TCXO example](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/SX1276/LilygoT3V3TCXO)** set `cs_pin: GPIO7`, a pin of the board's internal flash; ESPHome refused the configuration. It is now `GPIO18`, as on the T3 V3.0 schematic and in LilyGO's own code (LilyGO's wiki table still says 7). The other pins were checked against the schematic and are unchanged.
- CI now compiles this example, so a broken board config can no longer go unnoticed.

---

## Manifest for YAML generators

- **New file [`examples/manifest.json`](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/examples/manifest.json):** every `wmbus_radio` option with its default, allowed values and range, plus the `*_clean.yaml` board presets. It is generated from the component's schema by [`tests/ci/export_manifest.py`](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/tests/ci/export_manifest.py), and CI fails when it is out of date.
- It is the groundwork for building a board's YAML in the Home Assistant add-on: the add-on reads the manifest at a release tag and pins the generated YAML to the same tag, so it cannot offer options the component does not have.

No change to the firmware.

---

## Docs checked against the current code

- **`both` costs nothing on T1 any more**, but [troubleshooting](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md) still recommended two separate receivers and said `both` hurts T1. That came from a bug fixed on 2026-09-30; the text now says so, and the old `both` part of [benchmarks](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/BENCHMARKS.md) is marked out of date.
- **MQTT outage:** troubleshooting quoted a log line that does not exist. By default (`mqtt_buffer_size: 0`) messages from the outage are lost and the board reports how many when MQTT is back; the text now says this and points to the buffer.
- **Log lines** were shown as "English / Polish" in one line; the board writes one language, chosen by `log_language`.
- **[Configuration reference](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CONFIG_REFERENCE_MINIMAL.md):** four SX1262 bench options were not described anywhere (`sx1262_stream_poll_ms`, `sx1262_stream_quiet_ms`, `sx1262_force_long_stream`, `sx1262_regulator`); `busy_pin` is enforced on LR1121 only.
- **[Diagnostics](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/DIAGNOSTIC.md):** what each `diagnostic_mode` sends now matches the code (suggestions from `normal`, `debug` events limited to `highlight_meters`).
- Links from diagnostics to troubleshooting sections were broken after the "advanced" labels; fixed.
- **LR1121:** without `lr1121_allow_experimental` the build error said the driver had never run on hardware. It now says it runs on one board model in one home.

---

## Docs: the beginner path in plain words

- **[Quick start](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/QUICKSTART.md), [start here](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/START_HERE.md) and the beginner sections of [troubleshooting](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md)** rewritten sentence by sentence: jargon replaced or explained on first use (driver, MQTT, broker, RSSI), shorter sentences, what to do before why. Diagnostics details stay, labelled for those who read them. Same facts, same headings; the advanced troubleshooting sections are unchanged.
- **CC1101 in the quick start:** it said the chip had never been tested on the project's bench and that S1 was not measured. Both were out of date; it now matches [choosing a radio chip](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CHIP_SELECTION.md) (works in T1, about 5 dB weaker in S1).

No code change.

---

## Docs: quick start and troubleshooting checked with a beginner's eyes

- **[Troubleshooting](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md)** starts with a "Start from the symptom" table in plain words, a board-to-chip table, and a new section for the most common question: one meter never shows up while the others do. Sections that need the diagnostics are marked "advanced".
- **Fixed a contradiction:** section 2 still said to keep `sx1276_busy_ether_mode: adaptive`; the default and the advice in section 8 is `normal`.
- **[Quick start](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/QUICKSTART.md):** every board links straight to its `*_clean.yaml` and shows its chip; where to open the board log and how long to wait; "Filter by value" takes the reading, not the meter number; how to tell a meter encrypts and who has the AES key; after changing `listen_mode`, install again.

No code change.

---

## Docs: shorter, with a path for people who just want it working

- **[Documentation index](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/README.md)** now has two paths: "I want it to work" (quick start, troubleshooting, choosing a chip) and "I want to understand and tune it" (everything else). The quick start was not in the index before.
- **Removed:** `README_FULL` (older README text; everything in it is in the configuration reference, diagnostics and the root README) and `README_DIAGNOSTICS_SNIPPET` (a fragment repeating the diagnostics page). Also removed: a link to a `MIGRATION` page that never existed.
- **Moved to [`docs/dev/`](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/dev/README.md):** the CC1101 RX bench and LR1121 runtime diagnostics notes. They describe bench tests, not normal use.
- **[Configuration reference](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/CONFIG_REFERENCE_MINIMAL.md):** the four CC1101 options that were only described in the bench notes (`cc1101_carrier_sense`, `cc1101_sync_15_16`, `cc1101_rx_state_wait`, `cc1101_idle_rx_refresh`) are now in the table.
- Four documents had their file name as the title; they now have a real one.

No code change.

---

## Docs: every diagnostic hint code explained

- **[DIAGNOSTIC.md](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/DIAGNOSTIC.md#hint_code-what-the-board-thinks-is-wrong): a table of all 21 `hint_code` values** the board can put in `summary` and in the `DIAG hint:` log line, in the order the firmware checks them: the condition and thresholds taken from the code, what it usually means, what to do, and on which chip and mode it can appear. Until now only `NO_DATA`, `RX_NO_MATCH`, `SIGNAL_TOO_STRONG` and `RX_READ_FAILURES` were described.
- **[DIAGNOSTICS_QUICK_REFERENCE.md](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/DIAGNOSTICS_QUICK_REFERENCE.md):** the same codes, one line each.
- **[TROUBLESHOOTING.md](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/docs/TROUBLESHOOTING.md#20-suddenly-almost-every-c1-frame-fails-crc-on-every-meter-at-once-advanced), new scenario 20:** suddenly every C1 frame fails CRC on all meters at once (`C1_INTERFERENCE_OR_RX`).
- **[CONTRIBUTING.md](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/blob/main/CONTRIBUTING.md#changing-how-the-radio-receives):** two more rules for measuring a receive change: swap boards or antennas in A-B-B-A blocks, and fix the threshold for "no difference" before measuring.

No code change.

---

## Diagnostics: suggestions name the right chip

- **CC1101 and LR1121:** every `suggestion` event (`wmbus/<topic_name>/diag/suggestion`) carried `"chip":"SX1262"` on these boards, because the label was "SX1276" or else "SX1262". It now comes from the driver: `CC1101`, `LR1121`, `SX1262` or `SX1276`.
- **`SX1262_SYMBOL_ERRORS` text no longer names the SX1262.** The advice to use `cpu_frequency: 160MHz` also reaches CC1101 and LR1121 boards, and 160 MHz is the setting in every example. The code name stays the same.

---

## ESP-NOW bridge example: Wi-Fi no longer stalls under traffic

- **Bridge in [https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/repeater-espnow](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/repeater-espnow): new `espnow_tx_lock.cpp` and a build flag in `bridge_esp32c3.yaml`.** Under repeater traffic the bridge's Wi-Fi data path could stop (no ping, no MQTT) while ESP-NOW reception went on; it came back only after a restart about 5 minutes later, and the node's buffer held the frames meanwhile (bench: C3 about 11 times a day, S3 3 times in 2 hours). The cause matches an open ESP-IDF issue ([esp-idf#19405](https://github.com/espressif/esp-idf/issues/19405)): an ESP-NOW send can race the Wi-Fi driver's TX queue. The workaround from that issue holds the Wi-Fi driver's lock around each ESP-NOW send. Bench: S3 49 h and C3 25 h under the same traffic, no stall. The flag uses the new `esphome: build_flags:` (`platformio_options: build_flags` goes away in ESPHome 2026.12.0). **Flash only the bridge**: copy `espnow_tx_lock.cpp` next to its YAML and add the `build_flags:` and `includes:` lines; the node is unchanged.

---

## ESP-NOW bridge example: the optional diagnostics ring is published from interval:

- **`stall_ring.h` in [examples/repeater-espnow](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/repeater-espnow):** the optional block in `bridge_esp32c3.yaml` published the ring from `mqtt: on_connect`, and on the test bridge that publish never reached the broker. It now runs from the 1 s `interval:` once, 10 s after each MQTT connect; three marked places instead of four. Only bridges that enabled the ring need the new block and a flash.

---

## SX1262, SX1276, CC1101: no SPI access from the main loop after boot

- **Restart ~10 s after boot, mostly under heavy traffic (SX1262, SX1276, CC1101).** The boot register report was read over SPI from the main loop about 10 s after start, while the receive task could be reading a frame from the same device. Two tasks on one SPI device ended in `assert failed: spi_device_release_bus` and a restart. The registers are now read at the end of the driver's `setup()`, before the receive task starts, and only printed later. The log lines are the same. LR1121 already worked this way. Reported and analysed by **[@andy80000](https://github.com/andy80000)** ([issue #48](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/issues/48)).
- **ESP-NOW repeater bridge, two optional additions in [examples/repeater-espnow](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/tree/main/examples/repeater-espnow):**
  - `stall_ring.h`, a measuring ring of link counters in RTC memory (the last 10 min in 30 s steps), published after a restart;
  - `WMBUS_BRIDGE_ANSWER_ONLY_ACCEPTED` for more than one bridge in range of the same node.

  Both are off unless you add them to the bridge YAML, so an existing bridge needs no flash.

---

## CC1101: the FIFO byte count is read until two reads agree

- **CC1101:** the number of bytes waiting in the receive FIFO (`RXBYTES`) changes while a frame arrives, and the datasheet (section 10.3, errata) warns that a single SPI read of such a register can come back corrupt (about 80 ppm per read). A corrupt count larger than what the FIFO holds would read past its end and put garbage into the frame. The count is now read until two consecutive reads agree (at most six reads), and the overflow bit and the count come from that one read. Rare, so no visible change is expected; it removes one way a frame could be lost.
- **ESP-NOW repeater bridge (C3 example): `idf_send_async: true` under `mqtt:`.** On ESP-IDF, `publish()` blocks the loop by default, and the bridge sends two QoS 1 messages per frame, so a slow network could trip the task watchdog (bench: about 6 reboots a day; with the option, none in the following day). If your bridge YAML was made from the old example, add this line and **flash only the bridge**.

## Documentation: support terms, security, licensing

- **New [SECURITY.md](../SECURITY.md):** how to report a vulnerability privately, what the board publishes over MQTT (meter IDs always readable, readings readable for unencrypted meters; no AES keys on the board), and the recommended setup: broker on the local network with a login, TLS through ESPHome's `mqtt:`, the ESPHome 2026.11 `skip_cert_cn_check` trap, OTA and web passwords, `forward_meters`. The OTA password stays optional: the commented examples carry a ready `# password: !secret ota_password` line, the clean ones need no extra secret.
- **[SUPPORT.md](../SUPPORT.md):** support is best effort from one person in spare time, the project is not a business and issues no invoices, and the code comes without warranty (GPL-3.0-or-later).
- Every component, example and test source file now carries the `GPL-3.0-or-later` SPDX line (three component files and five test files had none). `NOTICE` and [ATTRIBUTION](ATTRIBUTION.md) list the current receive paths (SX1262, SX1276, LR1121, CC1101; T1/C1 and S1; the ESP-NOW repeater) and gain a contributors section. No code change.

---

## SX1262 in `c1`/`both` stops every capture at the frame's length; the repeater bridge publishes with QoS 1

- **SX1262 with `long_gfsk_packets: true` in `c1` or `both`:** the long-frame stream path cut a capture at the frame's length only in `t1` and `s1`. In `c1`/`both` every capture ran to the 512-byte limit, which kept the long-frame mode on for good and held the receiver for the whole limit on every frame. Now the capture ends with the frame (C1 or T1 told apart by the first byte, as the LR1121 already did); a capture whose length cannot be read still runs to the limit as before. SPI reads drop by about 60 %, reception stays the same on the reporter's site. Found, fixed and tested by **[@hackbaellchen](https://github.com/hackbaellchen)** ([issue #45](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/issues/45)), including a host test of the lengths. With `long_gfsk_packets: false` (the default) nothing changes.
- **ESP-NOW repeater bridge publishes frames with QoS 1.** With QoS 0 a frame counted as published once the MQTT client took it, so when the bridge's Wi-Fi/MQTT link dropped silently, frames from the next ~20 s were lost although the node had already removed them from its buffer (bench: 63 of 22 171 frames in 9 short drops; ESP-NOW itself lost none). Now the MQTT client keeps each frame until the broker acknowledges it. **Flash only the bridge**; the node is unchanged. A rare duplicate shows in the add-on as out of order, not missing.

---

## `forward_meters` can be replaced at runtime from your own lambda

- **New `set_forward_meters("id1,id2,...")`** - the idea and the implementation are the work of **Alexander Streit** ([@probutus](https://github.com/probutus), [PR #40](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/pull/40)); this release adds only the `<diag>/config` report of the change. For several boards fed from one meter list kept in wmbusmeters: wire it yourself, e.g. `mqtt: on_message:` with `id(radio).set_forward_meters(x);`. An empty string forwards every frame. The component has no topic or option for this on purpose; nothing changes unless you write the lambda.
- The change is logged, and `<diag>/config` is published again with `forward_meters: … (CHANGED at runtime; YAML: …)`, so a board filtered this way is never filtered silently. The same list arriving again (a retained message after a reconnect) does nothing.

---

## ESP-NOW repeater (in progress): the add-on sees the node like a board

- **If you use the example from 1.36:** add `repeater_web_username` and `repeater_web_password` to `secrets.yaml`, build the bridge with ESPHome 2026.11 or newer, and flash both boards, the bridge first. After this update the node page asks for its login; without that password the node can only be updated over USB.
- **Health pulse through the bridge.** The node's uptime, frame count, RSSI, chip and listen mode reach the add-on as `wmbus/<node>/health` with `"via":"espnow"`: the node shows as alive, and its tile reads "behind ESP-NOW bridge <bridge> · link -70 dBm" instead of "older firmware".
- **Configuration and settings through the bridge.** The node's configuration report and radio settings appear in the add-on; listen mode, RX gain and long packets can be changed there (the node stores the setting and restarts, as a board with MQTT does). `diagnostic_mode` and `publish_rssi` are not offered with `repeater: true`, since such a board has no MQTT. In the component: `remote_config_json()`, `remote_settings_json()`, `apply_remote_setting()`.
- **Full wM-Bus frames.** The bridge uses ESP-NOW v2 (`espnow: max_payload_size: 300`), so frames up to 256 B fit; before, frames over 239 B were dropped. The node status shows the limit ("frames up to 289 B"); with an older bridge the node counts a longer frame as lost instead of blocking its buffer.
- **Login on the node page.** Digest authentication guards the page and the firmware upload; the example README has a Security section.

---

## Docs: receivers re-ranked after the shared-antenna and clean-S1 measurements

- **S1:** on a clean signal (attenuator bench, 2026-11-17) `LR1121`, `SX1276` and `SX1262` are within about 1 dB; `CC1101` about 5 dB weaker; one XIAO sample 8 dB weaker. The 2026-08 rule "`SX1276` for S1, `SX1262` for T1" (based on RSSI across boards) is withdrawn; on real meters the `SX1276` lead comes from its preamble error tolerance and from antenna/position. Table and method in CHIP_SELECTION and BENCHMARKS.
- **`LR1121`:** "came last" is withdrawn - that comparison had a worse antenna position. On one antenna through a splitter it heard the most meters. The T1 attenuator result (SX1262 about 4–5 dB further) and the missing off-rate tolerance stay.
- Antenna (10 cm instead of 6 cm: Heltec +5 dB, XIAO +3 dB) and the 234 kHz SX1262 default added to CHIP_SELECTION.

---

## ESPHome 2026.11 compatibility

- **Build fix:** ESPHome 2026.11 moved `str_sprintf()` / `format_hex()` to `alloc_helpers.h`, which `helpers.h` no longer includes, so the component failed with `'str_sprintf' was not declared` / `'format_hex' was not declared`. Fixed; older ESPHome releases still build.
- **MQTT: remove `skip_cert_cn_check: true` from your YAML.** Since ESPHome 2026.11 this option turns TLS on, so a board on a plain broker (port 1883) never connects (`mbedtls_ssl_handshake returned -0x7280`). Before 2026.11 it had no effect without a certificate. All examples are updated.

---

## Example: ESP-NOW repeater for a receiver without the home network (in progress)

- **Status: in progress.** Tested on one bench pair (Heltec V4 receiver + ESP32-C3 bridge). The other node files are build-checked in CI only; range tests are still to come.
- **New [examples/repeater-espnow](../examples/repeater-espnow/README.md).** A receiver next to the meters, out of Wi-Fi reach, forwards every frame over ESP-NOW to a bridge board on the home network, which publishes it to MQTT as that receiver. Node files for every example board, one bridge file for any ESP32. Pairing finds the channel by itself; the node keeps frames in a buffer (1500 in PSRAM) until the bridge confirms they reached MQTT; numbering and `received_at` follow the `wmbus_radio` contract, so the add-on sees an ordinary board. Uses `repeater: true`.

---

## Hiding meter IDs on screenshots

- **New: `esphome::wmbus_radio::set_log_anonymize(true/false)`**, meant for a template switch on the board's page. While on, every meter ID in the log is replaced by a stand-in (each digit plus the matching digit of today's UTC date, modulo 10), the raw hex of truncated/dropped packets is hidden, and MQTT, the add-on and `on_frame` keep the real IDs. Without a clock IDs show as `????????`. A cover for forum posts, not encryption. See [DIAGNOSTIC](DIAGNOSTIC.md#hiding-meter-ids-on-screenshots).

---

## `repeater: true`, quiet log with the MQTT buffer off, `mark_as_handled` corrected

- **New `repeater` option (default `false`).** With `repeater: true` the board is a radio front end only: no MQTT at all - no telegram, `/rx`, diagnostic or settings topics, no buffer, no outage statistics. Frames leave only through `on_frame`, for example over ESP-NOW to a bridge board that has network and publishes them. The YAML of such a board may omit `mqtt:`. Every other board still needs `mqtt:`, and the validation says so.
- **`mqtt_buffer_size: 0` no longer fills the log with buffer statistics.** Without a buffer, the 30 s "outbox stats" lines and the per-meter drop list used to report every frame missed during a broker outage as "evicted" from a 0/0 buffer, and they grew without end on a board with MQTT disabled. Now one line is logged when the broker comes back: `MQTT back after N s - M frame(s) not published (mqtt_buffer_size: 0)`. With a buffer set, nothing changes.
- **Documentation fix: `mark_as_handled` does not stop the MQTT publish.** The publish runs before the `on_frame` triggers; `mark_as_handled` only counts the frame as handled in the log. The docs said otherwise. To stop the publish use `repeater: true` or `forward_meters`.

---

## More settings switchable from the add-on, also with diagnostics off

- **The board's settings and configuration report no longer need `diagnostic_mode`.** `diag/settings` and `diag/config` are published, and `set/...` is listened to, with any `diagnostic_mode`, also `off` (the default). Before, a board with diagnostics off could not be switched from the add-on at all, not even its listen mode.
- **New switchable settings** besides `listen_mode`: `diagnostic_mode` (`off`, `low`, `normal`, `debug`; `dev` stays a YAML choice), `publish_rssi`, and on SX1262 `rx_gain` and `long_gfsk_packets`, on SX1276 `sx1276_busy_ether_mode`. Each works like the listen mode: stored in flash, applied after a restart, `yaml` (the add-on's "back to YAML") drops it. Diagnostic fields set explicitly in YAML keep their value under a switched `diagnostic_mode`.

---

## CC1101: 232 kHz receive filter by default, bench switches off the add-on tile

- **`cc1101_rx_bandwidth` now defaults to `232khz` instead of `325khz`.** Measured on the bench in November 2026 with an LR1121 on a splitter as the reference: more frames near the threshold, no new meters lost, nothing lost on strong frames. `325khz` (TI AN067) stays selectable for meters with an extreme frequency offset.
- **The add-on's CC1101 tile no longer switches the RX filter or carrier sense.** Both were test switches; both tests are settled (232 kHz, carrier sense on). They are YAML-only options now. A value the add-on stored on the board during the tests is dropped at the next boot and the log says so.
- **Boards with `cc1101_rx_bandwidth:` in their YAML keep that value.** Boards without it switch to 232 kHz at the next build.

---

## SX1262: 234 kHz receive filter by default

- **`sx1262_rx_bandwidth` now defaults to `234khz` instead of `312khz`.** The 312 kHz value was inherited and had never been measured for T1. Measured on 2026-11-12/13 at the same hours on two working days, with an LR1121 on a splitter as the reference: a T-Beam on the other splitter output caught 52.5% of the LR1121's frames at -110..-105 dBm with 234 kHz against 30.6% with 312 kHz, and heard 0.84 of its meters against 0.76. A Heltec gained at -105..-100 dBm (33% against 26%), a XIAO a little. Strong frames lost nothing, and C1 in `listen_mode: both` improved as well (the T-Beam caught 77% of the LR1121's C1 frames against 60%).
- **Boards with `sx1262_rx_bandwidth:` in their YAML keep that value.** Boards without it switch to 234 kHz at the next build. To keep the old behaviour, set `sx1262_rx_bandwidth: 312khz`. S1 is unchanged (its 234.3 kHz was always fixed).

---

## CC1101: opt-in RX restart experiments

- New `cc1101_rx_state_wait` and `cc1101_idle_rx_refresh` switches, both false by default. Test MARCSTATE-confirmed restart separately from guarded 50 ms idle refresh; neither changes `cc1101_sync_15_16`.
- Effective settings and cumulative refresh/timeout counters appear in configuration/status reports. Host tests cover state transitions, timeouts and packet-arrival guards; RF results remain to be measured.
- See [CC1101 RX bench](dev/CC1101_RX_BENCH.md) for A-B-A phases and limitations.

## Listen mode switchable from the Home Assistant add-on, without compiling

- **The board now publishes the settings the add-on may change** (retained `wmbus/<board>/diag/settings`) and listens for `wmbus/<board>/set/listen_mode` (`t1`, `c1`, `both`, `s1` or `yaml`). The add-on's Boards tab (1.6.18 and later) shows a tile per board with these buttons. A click stores the mode in the board's flash and restarts it (about 10 s); the board comes back in the new mode. S1 is refused on CC1101.
- **A mode stored this way wins over `listen_mode:` in YAML, also after reflashing.** The boot log and the configuration report say so (`listen_mode: c1 (CHANGED, stored by the add-on; YAML: both)`). To go back to YAML, press "back to YAML" on the tile or send `yaml` to `set/listen_mode`; sending the mode the YAML already has does the same.
- **S1 and T1/C1 use different frequencies:** switching moves the default (868.30 / 868.95 MHz) with the mode. A `frequency:` set in YAML is never moved.
- **Nothing changes for a board whose mode was never switched:** it runs exactly as its YAML says. If the flash write fails, the board does not restart and reports `setting_failed` instead.
- Rebuild the board with the current component to get it; no YAML change is needed.

---

## CC1101: no false alarms at boot; C1 overload hint needs real losses

- **The CC1101 boot check no longer warns `RADIO_NOT_IN_RX` while the chip is calibrating on its way into RX** (`MARCSTATE` STARTCAL..ENDCAL, read right after the RX strobe). It used to tell a healthy radio that "RX should be restarted".
- **The delayed boot report says `RX_LISTENING` instead of `RADIO_OK_NO_RF_SYNC`** when no frame is in flight at that instant. The old text said no sync or data was detected and pointed at the module and antenna, seconds after the first frames had been decoded. `RADIO_OK_NO_RF_SYNC` stays for the receive-wait timeout, where it means what it says.
- **The CC1101 health, status, debug and config lines now take the verdict's level**: info on a healthy radio, warning or error only when the verdict is one.
- **`C1_OVERLOAD_OR_MULTIPATH` needs at least 3 C1 CRC failures and at least 5% of C1 frames in the window** (60 s, 15 min and 60 min summaries). One failed frame next to a strong meter was enough before: a user's CC1101 with five Kamstrup meters at 1% CRC loss over 15 hours got the hint 58 times.

---

## Boot report shows the diagnostic switches; antenna placement documented

- **The `[diagnostics]` part of the boot configuration report now lists every switch that `diagnostic_mode` sets** - `diagnostic_verbose`, `diagnostic_publish_raw`, `diagnostic_publish_summary`, the event and summary switches and `diagnostic_meter_stats` - with their effective value and the marker `(from diagnostic_mode: X)`. They have no schema default, so the report used to leave them out entirely: a board on `diagnostic_mode: dev` showed no `diagnostic_verbose` at all, which once read as "verbose is off" and led to a needless reflash. Nothing changes in reception or in what is published.
- **New: TROUBLESHOOTING section 19** on a weak meter that comes and goes. At 868 MHz reflections cancel every ~17 cm and each meter has its own pattern of such spots; moving one board's antenna 30-50 cm gave it about 11% more frames from most meters and cost it a whole group of meters it had heard every day. Move the antenna in centimetre steps before replacing the board. CHIP_SELECTION and BENCHMARKS now say how much placement weighs in the cross-board numbers.

---

## SX1262: `long_gfsk_packets: true` loses fewer weak frames

- **The long-frame stream no longer reads the radio over SPI non-stop while a frame is arriving.** It checks the receive pointer every 15 ms instead. The constant SPI traffic during reception was what cost this path its weak-signal tail, the "about 7 dB" in the docs.
- **Measured on one T-Beam, same site, same days (2026-10-12..14):** with the old tight loop the board heard about 25% fewer meters and about 3.5 times fewer of the weakest frames than with `long_gfsk_packets: false`. Reading every 15 ms brought the meter count back to that of `false` and about two thirds of the lost weak frames. The very weakest meters still arrive less often than with `false`, so the option remains a trade - enable it only for frames above about 150 decoded bytes.
- **Long frames are not affected:** on an attenuator bench (2026-10-16) 326- and 435-byte frames, which wrap the radio's 256-byte buffer once and twice, were received as fully as with the tight loop from -50 down to about -83 dBm.
- `long_gfsk_packets: false` - the default - is not affected at all.

---

## Fix: `c1` and `both` listen on one sync word, 0x543D

- **Every driver (SX1262, SX1276, LR1121, CC1101) armed on 0x54CD every fourth time in `listen_mode: c1` and `both`** - the default mode. Per EN 13757-4 the C-mode header is 0x543D followed by 0x54CD (format A) or 0x543D (format B), and the T-mode header ends in 0x543D too, so 0x543D alone catches T1 and both C1 formats; the bytes after it tell them apart. An arm on 0x54CD heard no T1 and no C1 format B at all, and a format-A frame caught on its second word was then parsed as T1 and lost.
- On the SX1262 and LR1121, which trigger only on real preamble, such an arm usually waited out its whole 5 s window, so the deaf share was well above a quarter. This is the most likely reason `both` cost those chips 40-50% of their T1 meters, and part of why they heard so little C1. `t1` and `s1` were never affected.
- **Re-measured on four boards (2026-09-30 / 10-02):** an `SX1262` XIAO in `both` went from 496 to 805 T1 frames an hour on the same day; a T-Beam in `both` heard 161 T1 meters against 152 in `t1`, with the same weak-signal tail, and 10 C1 meters where it heard 2 before; the `LR1121` in `both` lost no T1 meters and receives the strongest C1 meter in full. A LilyGO `SX1276` in `both` heard 143 T1 meters against 131-132 in `t1` on the same hours, and 14 C1 meters. On `SX1262`, `LR1121` and `SX1276`, **`both` no longer costs T1** - turn it on if you have C1 meters. `CC1101` carries the same change but was not re-measured; `t1` users are not affected at all.
- `CHIP_SELECTION.md` updated with the new figures; the old ones are kept, marked as measured with the bug.

---

## Less diagnostics outside `diagnostic_mode: dev`

- **Bench instruments no longer run in `low` and `normal`.** Those are the modes users are told to run; they keep the summary, the hints and the meter snapshot. Moved to `dev`:
  - LR1121: the `radio_runtime`, `lr_pipeline`, `lr_fifo/*` and `lr_drop/*` topics, the raw-hex capture behind `lr_drop`, and the FIFO sampling itself - a 255-byte SPI read in the receive task every 5 s (kept when `lr1121_verify_buffer` is on);
  - all radios: the log lines saying which register a frame's RSSI came from, and the register dump after the first short payload read (a WARN that looked like a fault);
  - the `(t1=… c1a=… …)` split after `irq=` in the summary log lines, now a separate `irq_start:` line in `dev`. The numbers stay in the JSON (`rx_path.irq_start`) in every mode.
- Nothing changes in reception, in the summary JSON or in the hints. Home Assistant sensors built on the summary keep working.

---

## Fix: `stale_wakeups_cleared` counts prevented wakeups, not notifications

- **The counter added in the previous release summed pending notifications.** Those collapse into a single wakeup, and an SX1276 leaves hundreds a minute - one per DIO edge during a frame - so a LilyGO on T1 reported 250-325 a minute while only a handful of false wakeups were actually prevented. It now adds one per re-arm that found anything pending, which makes it comparable between radios. Reception is unchanged.

---

## SX1262: receiver fixes after the Heltec V4-R8 case

- **Stale interrupt notifications are discarded before the receiver is armed.** One left over from the previous arm used to wake the next wait at once, count as a trigger and read an empty FIFO - part of the `irq_start.no_data` storms seen on the V4-R8. They are now counted separately as `rx_path.stale_wakeups_cleared` and are not part of `irq_fired`. Applies to every radio.
- **The packet-end register is reset before every T1/C1 arm**, as S1 already did. After an interrupted long capture it was seen left at 10 bytes next to reads that broke off after exactly 10 bytes.
- **The adaptive long-stream hold lasts 150 s instead of 45 s.** An electricity meter sending its 353-byte frame every 60 s outlived the old hold, so its frames could land in the 255-byte FIFO path and be cut off. Applies only with `long_gfsk_packets: true` - with `false` the hold never engages.
- **Device-error masks corrected.** `PLL_CALIB` was checked at the `IMG_CALIB` bit: an image-calibration failure was reported as a PLL one, and a real PLL failure raised nothing. All calibration, reference and PLL-lock errors are now reported by name.
- **New option `sx1262_tcxo_startup_ms` (default 1, range 1-20).** The TCXO start-up time was fixed at 1 ms; Heltec's own driver uses 5 on the V4. Only matters with `has_tcxo: true`.
- A failed-read dump that finds the chip in standby now says when the stream capture put it there itself, instead of reporting a receiver fault. Comments on the Heltec FEM pins corrected (the third pin is CPS on the V4.2 and CTX on the V4-R8).

---

## Fix: `RX_READ_FAILURES` also counts interrupts that deliver no bytes

- **The hint added in 1.26 only counted reads that broke off inside the payload.** Reads that failed before the first bytes (`irq_start.no_data`) were left out, so a 15-minute window on the same Heltec V4-R8 - 614 of 640 interrupts delivering nothing, one frame decoded - was still reported as `OK`.
- **They now count on the SX1262, LR1121 and CC1101.** Not on the SX1276: its preamble detector starts on noise by design, empty starts are normal there, and `SX1276_RX_NOISY` already reports the excess.

---

## Diagnostics: say when the front end saturates or reads keep failing

- **Two new summary hints, ahead of all the others.** Both cover failures that end in a failed read before any CRC check, which the existing `*_OVERLOAD_OR_MULTIPATH` hints could not see - so the summary used to report `GOOD` or `RX_NO_MATCH` while the board was losing almost everything.
- **`SIGNAL_TOO_STRONG`** - a frame in the window arrived above -20 dBm. The hint names the meter and its RSSI and says to move the board a few metres away (about -30 to -60 dBm is ideal). Seen on the first Heltec V4-R8 in the field: an electricity meter at -10 dBm decoded once, then every following frame broke off after 10 bytes.
- **`RX_READ_FAILURES`** - at least 5 failed reads in the window, and more than decoded frames. Frames start but never finish: interference near the board (power supplies, chargers, PCs, LED drivers) or a transmitter too close. With `long_gfsk_packets: true`, compare with `false`.
- Each summary window (60 s, 15 min, 60 min) tracks its strongest frame for this, with the meter id when the frame decoded. Documented in `DIAGNOSTIC.md`.

---

## Device log in one language: English by default, Polish with `log_language: pl`

- **The device log no longer prints every message twice.** Lines used to read `DIAG summary / podsumowanie diag: ...`, with the Polish half between the English label and the data. A user building on an ESP32-C3 with a CC1101 pointed out that this makes the log harder to read for anyone who does not speak Polish.
- **New option `log_language`, `en` (default) or `pl`.** Only the chosen language is compiled in, so the firmware is about 6 KB smaller than with both. Configuration warnings shown in the log follow the same setting.
- **Nothing changes on MQTT.** Payloads, field names and the `hint_en` / `hint_pl` pair in the diagnostic JSON stay as they were, so the Home Assistant add-on is unaffected.
- If you want the Polish text back, add `log_language: pl`. With more than one `wmbus_radio` in one firmware, the value must be the same on all of them.

---

## Diagnostics: what each receiver trigger started on, and a warning when a meter needs `long_gfsk_packets`

- **`irq_fired` is now split by what the radio started on**, judged from the first bytes after the sync word: `t1`, `c1a`, `c1b`, `c_other`, `s1`, `no_data`. They add up to `irq_fired` and appear in brackets after `irq=` in the log and as `rx_path.irq_start` in all three summaries. T1 and C1 share the sync word `0x543D`, so until now a C1 receiver that fired but decoded nothing could not tell C1 it was losing from T1 traffic and noise. See `DIAGNOSTIC.md`.
- **SX1262 now tells you when a meter needs `long_gfsk_packets: true`.** With it off, the receive path holds 255 raw bytes; a meter sending more used to show up only as `payload read short` / `Failed to read data` on every transmission. When the same over-long T1 frame arrives twice, the board logs a warning once per boot and raises the `ENABLE_LONG_GFSK_PACKETS` suggestion. The first Heltec V4-R8 in the field spent a day like that (`total_len=353` every minute) before anyone did the arithmetic.
- **SX1262 in `listen_mode: c1` now follows `sx1262_rx_bandwidth` (default 312 kHz)** instead of a pinned 234.3 kHz, a value that was only ever measured for S1. Only S1 keeps its fixed 234.3 kHz. This removes a setting that was certainly wrong; it is not a cure for weak C1 on the SX1262 - see the next point.
- **Measured, not changed: C1 on SX1262 and LR1121 hears only "clean" transmitters.** Against seven Techem C1 meters that an SX1276 decoded, both chips heard one; bandwidth up to 467 kHz, `min_preamble_bits` 16/8/0 and transmitter frequency offset (within ±4 kHz) made no difference. Setting `sx1276_preamble_tolerance: 0` made the SX1276 hear exactly that same single meter. The SX1276's advantage on C1 is its preamble error tolerance, which the SX1262 and LR1121 do not have. For C1, an SX1276 board remains the safe choice.
- **Heltec V4-R8 example:** the status LED on GPIO46 is active-high (R8 schematic and Heltec's own factory test); the commented example drove it inverted.

---

## Feature: `lr1121_auto_length` - the frame's own L-field sets the capture length

- **New option, off by default, LR1121 only.** `payload_length` is a ceiling: the packet engine captures exactly that many bytes on every frame and the host trims. Anything longer is cut, which put a hard 255-byte limit on what the chip could receive. `lr1121_auto_length` reads each frame's L-field out of the first bytes as they arrive, computes how many raw bytes that frame really occupies, and writes it into the packet engine while the frame is still on air - so the capture ends where the frame does.
- **Measured across all three modes from one L=0xBE telegram:** 326 raw bytes in T1 (3-of-6), 434 in S1 (Manchester) and 219 in C1 (no line coding). Three different lengths, each computed by that mode's own arithmetic. None of those numbers is in the source.
- **The ceiling it lifts is the protocol's, not an arbitrary one.** The longest frame wM-Bus can put on air is L = 255: 435 raw bytes in T1, 292 in C1, 580 in S1. All three were received and decoded byte- or bit-exact on hardware before this option existed, using a manual length; this is what makes that reachable without one.
- **It requires `lr1121_sync_probe` and `lr1121_drain`, and the configuration is refused without them** rather than quietly doing nothing - the length is read from bytes the drain copied, inside the window the probe opens. It is also refused alongside `lr1121_expected_len_override`, which does the same job by the opposite means.
- **Off by default because it writes an undocumented register**, verified against one radio firmware image. On any other image the driver refuses the write and falls back to `payload_length`, loudly. Below 255 bytes nothing needs that register, which is exactly where the switch sits.
- A failed derivation is never worse than not trying: with no length by 48 drained bytes it writes `payload_length`, which is what the board captures today.

---

## Feature: MQTT store-and-forward outbox with QoS and buffer controls

- **New option `mqtt_buffer_size` (default `0`, off).** When the broker goes away, decoded messages are held in RAM and published on reconnect instead of being dropped. Companion controls for QoS and per-meter priority ship with it, plus a runtime capacity number and a QoS select.
- **Use `auto` rather than a fixed number, and not only for sizing.** With `auto` the ceiling tracks free heap, so reaching it coincides with real memory pressure and the priority eviction logic is what defends the node. With a fixed capacity larger than the heap can back, the buffer never considers itself full, eviction never runs, and the only defence left is the RAM valve - which knows nothing about `buffer_priority`. `auto` therefore turns blind loss into chosen loss.
- **Verified on hardware by someone other than the author**, across both memory paths - PSRAM and internal heap - over more than three hours of induced broker outages: no watchdog, no reboot, no RX FIFO overflow, exact accounting in every run, and nothing that entered the buffer was lost.
- **Known behaviour, not a defect:** on a board without PSRAM the largest free heap block does not fully recover after a drain, although total free heap does. Observed floors stayed at roughly twice the fragmentation threshold across two outage cycles, so the valve refused on total free heap every time and never on fragmentation. Worth watching on boards with a smaller starting heap.
- Off by default, so this changes nothing until you ask for it.

---

## Feature: `min_preamble_bits` - one preamble gate for SX1262, SX1276 and LR1121

- **New option, and one rename.** `min_preamble_bits` exposes the gate on SX1262 and SX1276, where it was not configurable before. On LR1121 it replaces `preamble_detector`, which did the same thing under a chip-specific name - if you set that key, rename it. LR1121 is behind `lr1121_allow_experimental`, so few configurations are affected. Rejected on CC1101 with a reason: that chip has the same gate as PQT, but counted in quality steps rather than preamble bits.
- **This is not the transmit preamble length.** That is a separate `SetPacketParams` field and is not configurable from YAML. The old name invited the confusion.
- **For `listen_mode: t1` and `both`, 16 is the maximum and the validator now refuses more.** Measured on hardware: an SX1262 at 24 bits took 184 receiver triggers in two minutes and decoded zero frames. The detector waits for 24 bits of continuous preamble, the T1 preamble is shorter, so detection never completes and every frame flies past. 16 works, so the usable preamble is 16-23 bits, consistent with the 19 usually quoted for T-mode. A board configured that way is silently deaf while looking healthy, which is why it is refused at validation rather than discovered on a roof.
- `8` still works and is what upstream uses, but it costs about **16% of the meters heard** - reproduced on two antenna-matched board pairs and again day-over-day on two boards. **All of that is one location**: five boards in one block of flats. The direction has held under every method tried there; the size of the effect is a property of that RF environment and should not be read as a constant.
- C1 and S1 are left alone. Their preambles were not measured here, and guessing in the direction that silently disables a receiver is the wrong way to be wrong.

---

## Feature: receiver-trigger counter, and "no frames" split into two diagnoses

- **New counter `irq_fired`** in the diagnostic summary and in the log line. It counts the data interrupt itself, before any parsing, which makes it the only counter that separates "never heard anything" from "heard it and lost it downstream".
- **Read it next to `dropped`, never `drop_pct` alone.** `drop_pct` improves as reception gets worse: a frame the radio never attempted is not counted as dropped. Measured across five boards in one window, the board with the lowest `drop_pct` (8%) delivered half of what the board with the highest (21%) did, and the board with the worst conversion (`total / irq_fired` = 11%) heard the most meters of all.
- **`NO_DATA` now splits in two.** No triggers at all still means antenna, frequency or wiring. Triggers without frames is a different fault and now says so: something IS transmitting, but nothing passes the filter - check `listen_mode`, `min_preamble_bits` and the meter's own mode. That split diagnosed a deaf board in one minute during testing.

---

## Fix: the long-frame capture ran past the end of the frame, every time

- **`long_gfsk_packets` streaming now ends where the frame ends.** The T-mode capture had no way to learn a frame's length, so it ran to its 512-byte cap collecting post-frame noise - not occasionally, but on every capture, because both of the loop's early exits are unreachable in continuous RX: `RX_DONE` cannot fire while the code pushes the payload-end register ahead of the write pointer, and the silence check never trips because the demodulator keeps producing bytes out of noise. Verified on hardware: `captured=134 exit=t1_length`, where it used to be `captured=512 exit=buffer_cap`.
- The length comes from the frame's own L field, decoded from the first two raw bytes. When it cannot be decoded the capture now stops immediately instead of gathering a shorter window - without an L field nothing downstream can find the block boundaries, so every further byte is time spent deaf over a frame that will be discarded anyway. `diagnostic_mode: verbose` keeps the old window for people who are deliberately watching.
- **Still true, and now stated in the docs: `long_gfsk_packets` costs about 7 dB in weak signal.** Measured off/on/off on one board over three windows, with three untouched controls holding their RSSI percentile to the decibel. The capture ending in the right place did not remove that penalty, so the option remains a trade, not a free win. Check your longest decoded frame before enabling it prophylactically - below roughly 150 decoded bytes it buys nothing.

---

## Fix: `false_start_like` counted every false start twice on SX126x

- `payload_size_unknown` and `raw_drain_skipped_weak` fire on the same event on that path - the drain is skipped precisely because no length could be derived and the signal was weak - and the aggregate added both. Ten consecutive summaries from four boards had the two equal to the unit and the total exactly double.
- **Not cosmetic:** the diagnostic hint downstream triggers at 40 or more, so it was really firing at 20.
- Fixed by taking the larger of the pair rather than dropping one of them. On the SX1276 path they are not the same event - `raw_drain_skipped_weak` stays at zero while `probe_start_aborted` carries the count - and that case was already correct.

---

## Feature: CC1101 hints at a marginal SPI connection when a write needs a retry

- When `apply_radio_profile_()` needs a retry to land a register, or a register never holds its value at all, the existing `CC1101 profile write-back` line now gets a follow-up `CC1101 hint` explaining what that number likely means.
- Two tiers: a register that never held its value even after retries points at a persistent fault - reseat every connection, check for a short between adjacent pins, try a shorter cable. A register that needed a retry but landed points at something intermittent - a loose header pin, a marginal short, a cable too long for the clock speed.
- **Why "likely" and not "confirmed":** `chip_not_ready_count_` already rules out `CHIP_RDYn` as the cause of a retry - if a write is answered with the chip ready and the value still does not read back, the bus corrupted a byte in transit. Issue #22 traced one real case of this to an intermittent short between two jumper wires: `reg_retry_count_` went from double digits to zero the moment the short was fixed, with nothing else about the setup changed. One correlated report is a lead, not a proof, which is why the hint says "likely" rather than naming a cause.
- This is CC1101-only. The write-verify-retry mechanism it reads from only exists on that driver.

---

## Fix: FREQ and SYNC writes were not verified, and FREQ was the one that mattered

- The read-back verification added for the boot profile (`write_reg_verified_`) covered every register written from `apply_radio_profile_()` directly, but missed two callees that write registers of their own: `set_frequency_()` (`FREQ2/1/0`) and `set_sync_word_()` (`SYNC1/0`, both the normal and the S1 path).
- **Issue #22 caught it immediately.** With `spi_data_rate: 1MHz` in place, `FREQ1` landed but `FREQ2` and `FREQ0` stayed at their reset defaults - the radio was listening on 790.961 MHz instead of 868.950 MHz, with everything else in the profile now correct. The FREQ validation added earlier this same day is what made this visible instead of silent.
- All five registers now go through the same write-verify-retry path as the rest of the profile.

---

## Feature: `spi_data_rate`, and proof that the SPI bus was the problem

- **New option `spi_data_rate`** (all radios, default unchanged at 2 MHz). Sets the SPI clock for the radio device only, not for the whole bus. Range 100 kHz to 8 MHz.
- **Why it exists.** On the board in issue #22, `reg_write_retries=4` with `reg_write_failed=0`: every configuration register eventually took its value, but four of them needed a second attempt. That is a bus corrupting bytes, measured rather than guessed — and it happened on a healthy 3.3 V supply, with the module on jumper leads.
- **The failure is silent, which is the point.** A dropped bit in a register write leaves that register at its reset default. Nothing reports an error; the radio simply behaves as if it had been configured for a different data rate and deviation, and every frame fails its CRC three layers further down. Before the read-back verification landed, this was indistinguishable from a dead antenna.
- **Lower it before suspecting the part.** Raising it above 2 MHz is permitted but has no known benefit here — the RX FIFO drain is paced by the radio, not by the bus.
- **What it does not fix.** Register writes are repeated on mismatch, so they recover. The RX FIFO read cannot be repeated: a second read consumes bytes the first one already took. If the bus corrupts a byte there, the frame is lost and no amount of retrying will bring it back. That is the case for setting a clock the wiring can actually carry.

---

## Fix: CC1101 lost register writes when the chip was not ready

- **`CHIP_RDYn` is now honoured.** The CC1101 answers every header byte with a status byte whose bit 7 is `CHIP_RDYn`; TI SWRS061I 10.1 requires it to be low before the first `SCLK` edge. The driver received that byte on every transaction and discarded it. Writes and strobes now inspect it and repeat the transaction when the chip reported itself not ready - up to 5 attempts, 200 us apart.
- **Reads are counted, never repeated.** A second read of the RX FIFO would consume bytes the first one already took. Single-register reads set the counter too, because a read taken before `CHIP_RDYn` goes low returns `0xFF` rather than the register.
- **The reset sequence follows the datasheet.** `reset_cc1101_()` now waits for `CHIP_RDYn` before issuing `SRES` and again afterwards, and the post-reset settle went from 5 ms to 10 ms, matching both known working CC1101 drivers. Previously the strobe went out immediately after `CSn` fell, which is only legal if the caller instead honours `tsp,pd` from Table 22 - and that 150 us figure was measured on a CC1101EM reference board with a specific crystal, not on an arbitrary module.
- **The `0x54CD` sync cycle stays, for now.** It was removed and then restored the same day. The case for removing it is real - mode T and mode C share the sync word `0x543D`, and the `0x54CD` that follows in a mode C telegram arrives as *data*, which is why `packet.cpp` strips it as `WMBUS_MODE_C_SUFIX_LEN`. But the only capture behind that reasoning came from a board whose RF profile does not apply correctly, so it says nothing about what a healthy receiver sees, and the sibling drivers cycle for a documented reason. Settling this needs a measurement from a working CC1101.
- **`FREQ2/1/0` is validated.** The carrier registers were written and never read back, so a frequency word that failed to land left the radio tuned elsewhere while the self-check reported everything fine. This is the only part of the profile that depends on user YAML, and a silently wrong carrier is indistinguishable from a dead antenna in every other log line.
- **Every register of the boot profile is now written, read back, and rewritten on mismatch** (3 attempts). The self-check already reported that the profile was wrong, but only at the end and only as a list of final values - it could not say which write failed, whether repeating it helped, or how often. That distinction is the whole diagnosis: a value that a repeat fixes means the transport is corrupting bytes, while a register that keeps reverting to its reset default means no amount of retrying will help and the fault is in the part or its supply. Mismatches are logged, never fatal: a few registers may legitimately read back differently (reserved or read-only bits), and refusing to boot over that would be worse than the problem being measured.
- **New fields `chip_not_ready`, `reg_write_failed` and `reg_write_retries` in the `CC1101 debug status` line**, counting transactions the chip answered with `CHIP_RDYn` still high. A non-zero value points at supply voltage, wiring length or SPI clock - not at the decoder.
- **Why this surfaced.** A user running a CC1101 module at 2.932 V found that roughly two thirds of the configuration registers never took, and that inserting a delay after every register write made the problem disappear. On a well-supplied module the chip happens to be ready in time and nobody notices the missing check; a slower crystal start-up exposes it. Reported by @lente-cz, whose logs are the only hardware evidence this driver has.

---

## Feature: measured noise floor, and an opt-in threshold based on it

- The diagnostic summary gains `noise_floor_dbm` and `noise_floor_n`: the ambient RSSI of the channel, sampled while the receiver sits armed and idle, plus how many samples stand behind it. **Always on** - no option needed.
- Sampled only where a full 5 s hop elapsed with no interrupt, so nothing was being received. Reported as the MINIMUM of a 16-sample ring, not a mean: a sample taken while a neighbouring meter transmits reads high, and averaging would let that drag the floor up.
- New options `use_noise_floor_threshold` (default `false`) and `noise_floor_margin_db` (default 6). When enabled, the weak-start abort threshold becomes `floor + margin` instead of `recent_ok_rssi_avg - 12`.
- **Why this matters.** The existing threshold is derived from an average over SUCCESSFUL receptions, so aborting weak frames raises the average, which raises the threshold, which aborts more - a feedback loop with no external reference. The noise floor has no such loop: it is what the channel does when we are not receiving.
- **And it is portable.** A board with a FEM reads roughly 10 dB hotter than the same chip without one - measured on the bench 2026-08-25, two SX1262 boards, medians -59 vs -68 dBm and minima -79 vs -89. An absolute clamp like `[-96, -86] dBm` therefore means something physically different on each board, while "N dB above the floor" means the same everywhere.
- **The threshold is off by default on purpose.** No measurement of a real noise floor existed when this was written, so any margin would have been a guess. The measurement ships enabled precisely so the margin can be chosen from numbers instead.

---

## Feature: `/diag/config` retained configuration snapshot

- One JSON payload published retained on `wmbus/<topic_name>/diag/config` after the first MQTT connect, refreshed once per boot.
- Shape: `{"radio":"SX1276","lines":["  listen_mode: t1 (CHANGED, default: c1)", ...]}` - the exact same lines the boot log prints, marker included, so a reader can compare panel and log without translation.
- Marker vocabulary: `(default)`, `(CHANGED, default: X)`, `(set)` for fields without a default, `(required)`, and `(mode default: X)` for `frequency` when unset. The add-on's diagnostics panel parses the trailing marker for the badge color and prints the rest verbatim.
- Retained so a reader opening the panel long after boot still sees the configuration the board came up with. Not chunked - the whole snapshot fits in one MQTT publish for the current schema.
- Why: the boot log already carried every effective setting with default/changed markers, but only over the serial or `esphome logs` transport. Publishing the same text makes it visible from the add-on without asking for the YAML.

---

## Change: `sx1276_busy_ether_mode` now defaults to `normal`

- **The default changes from `adaptive` to `normal`.** `adaptive` and `aggressive` do not tune the receiver: they abort weak starts so the radio can keep up when it is overrunning. If it is not overrunning, that sensitivity is spent for nothing.
- Measured on a dense apartment block, 2026-08-23, with all four boards **in one physical spot**: under `adaptive` **no frame weaker than −84 dBm got through at all** and the board heard **27** meters; under `normal` frames arrived down to **−97 dBm** and it heard **53**. Normalised against the three control boards in the same window, their meter counts did not move (44→45, 33→33, 27→24) while the SX1276 went 27→53.
- The mechanism matches the code: the abort threshold in `should_abort_t1_probe_start_()` is clamped to `[-96, -86]` and `adaptive` adds +4 dB, which pins it to the clamp. The result is a hard sensitivity floor, not a gradual trade.
- Throughout that day `fifo_overrun`, `truncated`, `payload_read_failed` and `irq_timeout` were **zero** - the receiver was never overrunning, so the protection was buying nothing.
- **New diagnostic suggestion `CONSIDER_BUSY_ETHER_ADAPTIVE`**: the component now proposes `adaptive` only when overload is *measured* (`fifo_overrun > 0` or `truncated > 0`) together with real losses (`drop_pct >= 10`). A high `false_start_like` alone is explicitly not a reason - it counts noise triggers, and it sat near 60/min all day with zero overruns.
- `CHIP_SELECTION{,_PL}.md` and `TROUBLESHOOTING{,_PL}.md` §8 rewritten around that rule, including a warning that `drop_pct` improves by itself under `adaptive` because the frames it would have counted are no longer attempted. Judge the mode by per-meter counts instead.
- SX1276 examples no longer set `adaptive` actively; the commented ones annotate `# default: normal`.
- **Caveat, stated in the docs as well:** one board, one building, one evening. The mechanism is understood; the size of the effect elsewhere is not.

---

## Feature: `/rx` metadata carries the reception time

- The `wmbus/<topic_name>/rx` payload gains `received_at`, an ISO-8601 UTC stamp with milliseconds.
- It marks when the frame was **received**, not when it was published. The frame is captured in the receiver task and reaches MQTT later, so the value is computed backwards from the monotonic `rx_task_wakeup_us`. Publish time would relabel the frame - the exact failure a timestamp exists to prevent, and the one that matters most to anyone buffering frames while the broker is unreachable.
- **Absent, not null, when the clock is unset.** After a restart the radio receives normally for as long as SNTP takes to answer; a frame from that window must not carry 1970 or an uptime pretending to be a date. A reader that never sees the key cannot mistake a placeholder for a measurement.
- No schema bump: the field is additive and optional, so a consumer written against schema 1 is unaffected.
- Asked for on the forum, alongside a durable store-and-forward buffer. The timestamp is the half that is cheap and unambiguous; buffering is not, because a flash write lands on the timing-sensitive receive path.

---

## Feature: the boot log now states the whole configuration, and says what you changed

- Every radio now logs a **configuration report** at boot: each effective option on its own line, grouped into `[core] [pins] [<radio>] [output] [diagnostics]`, and marked `(default)`, `(CHANGED, default: X)`, `(set)` or `(required)`. Previously the log carried a handful of hand-picked checks, so any option outside that list was invisible and a misconfigured board still looked healthy.
- The report is generated at **compile time from the schema**, not restated in the driver, so a default in the log can never drift away from the default the component uses. Only options that apply to the selected radio are printed.
- **`rf_sw_pin` is now reported for SX1262.** Its absence is the same class of silent failure as `has_tcxo: false`: the radio initializes, the log looks healthy, and a XIAO ESP32-S3 + Wio-SX1262 runs roughly 30 dB deaf because the module never opens its antenna path. It is stated in both directions, so "not configured" is a positive statement rather than a missing line.
- **CC1101 had no sanity block at all** and now has one: the experimental gate plus `gdo0_pin`/`gdo2_pin`, so dual-IRQ wiring is confirmed instead of inferred.
- Coverage before this change was uneven — SX1276 logged one check, SX1262 four, LR1121 six, CC1101 none.
- Documented in `DIAGNOSTIC{,_PL}.md` with the marker table and the per-radio list.

---

## Docs: SX1262 examples with a TCXO now clear the device-error register

- All eight `SX1262` examples (Heltec V3, V4, V4-R8, XIAO) set `clear_device_errors_on_boot: true` and `publish_dev_err_after_clear: true` instead of listing them as optional extras. Every one of those boards declares `has_tcxo: true`, and on a TCXO board `XOSC_START_ERR` is set on every power-up as a matter of course: the chip tries its own crystal before DIO3 has been told to power the TCXO, and DIO3 is configured after reset.
- Left off, the flag is therefore always set and carries no information. Cleared once the reference is up - which is what the datasheet expects - it becomes a diagnostic: a flag that stays cleared was a power-on artefact, a flag that comes back after a clean clear is a reference that genuinely is not starting.
- `publish_dev_err_after_clear` sends the re-read state to MQTT. That is the only way to see it on a node receiving nothing, which is precisely the case where the error register is the last thing left to read - the situation the 2026-08-01 fix was about.
- Defaults in the schema are unchanged (`false` for both). This is a change to what the examples recommend, not to component behaviour.

---

## Fix: examples no longer reboot a standalone MQTT receiver every 15 minutes

- Every example YAML that pairs `mqtt:` with `api:` now sets `api.reboot_timeout: 0s`, with a comment explaining why. ESPHome's default is `15min`, and that timer restarts the board whenever no Native API *client* is connected - which is the normal state of a receiver that only publishes to MQTT.
- Measured, not deduced: the `/rx` metadata for the night of 2026-08-20/21 showed **51 distinct `boot_id` per board, median 900 s apart**, while Home Assistant had no ESPHome device added. After the change the same boards ran **14.1 h on one `boot_id`** with `seq` rising continuously.
- `api:` is kept, so Native API and `time: platform: homeassistant` still work; only the watchdog is off. `mqtt.reboot_timeout` is a separate mechanism for broker loss and is deliberately left alone.
- `TROUBLESHOOTING{,_PL}.md` gained a section for the symptom, including how to confirm it from `boot_id` and `seq` instead of guessing from telegram counts.

---

## Docs: the fourth radio, and the S1 answer, are now in the documentation

- `CHIP_SELECTION.md` covers all four supported radios (`CC1101`, `SX1276`, `SX1262`, `LR1121`) instead of two, and gained an **S1 section**: `SX1262` decodes S1 to about -82 dBm and fails at -85, while `SX1276` decoded the same real transmission in the same second at -99/-100 dBm. The practical rule — `SX1276` for S1, `SX1262` for T1 — was measured on 2026-08-01 and 2026-08-14 but had never reached the document people read before buying a board.
- `LR1121` is now present where a reader looks for it: `README.md`, `START_HERE`, `RADIO_OPTIONS_MINIMAL.md`, `README_FULL`, `TROUBLESHOOTING` (a new section for the three failures that look like dead hardware), and the `busy_ether_state: n/a` lists in the diagnostics docs. `radio_type` in `CONFIG_REFERENCE_MINIMAL.md` lists it as a valid value.
- The LR1121 example README states the measured weakest decode as **-114 dBm**, read from the `/api/esp-rx` export over a 14.1 h run on 2026-08-21, replacing the earlier -100 dBm. The same run produced 1401 frames at -105 dBm or below. Its "S1 untested" caveat is gone, because S1 was verified on 2026-08-19.
- `BENCHMARKS.md` states explicitly that `CC1101` and `LR1121` are **not** benchmarked: that comparison depends on both radios standing in the same place, and no such run exists for them.
- `RX_PIPELINE.md` documents the companion `/rx` topic, which only the English version had.
- `diagnostic_publish_suggestion` was the one schema option with no entry in the reference; it has one now.
- Both `CHIP_SELECTION` files now say what the numbers cannot support: RSSI is not comparable between boards (an external LNA/FEM reads 13-15 dB higher), and frame counts only compare boards standing in the same position.

---

## Feature: opt-in per-meter RSSI, and examples that state their defaults

- New option `publish_rssi` (**default `false`**). With it on, the board publishes the level of each forwarded meter's last frame as a retained integer to `wmbus/<topic_name>/rssi/<meter_id>`. Nothing changes for anyone who leaves it off — the topic simply never appears.
- Only frames with a real measurement are published. A frame the radio gave no level for is skipped rather than sent as a sentinel, so a consumer never has to guess whether `0`, `1` or `-127` means "no signal" or "no reading".
- The value is the one the driver already latched for that frame (SX1276 at the first byte, SX1262/LR1121 at sync word, CC1101 on read). Nothing new is measured, and the level is not re-read after RX_DONE, which would report an empty channel.
- `forward_meters` applies as it does to telegrams: a meter that is filtered out publishes no RSSI either.
- Independent of `diagnostic_mode`. The `last_rssi` / `win_avg_rssi` fields inside the diagnostic payloads are unchanged and remain the tool for reading the board's RF picture.
- Paired with the wMBus MQTT Bridge add-on, each receiving board produces its own signal-strength entity for the same meter, which is what makes two boards comparable.
- All `*_commented.yaml` examples now annotate every optional setting with `# default: <value>`, and `tests/ci/check_example_defaults.py` (wired into CI) holds those annotations and the `Domyślnie` column of `CONFIG_REFERENCE_MINIMAL.md` to the schema. A default changed in `__init__.py` now fails the build instead of quietly outdating ten files.
- `CONFIG_REFERENCE_MINIMAL.md` gained the sixteen options that had a schema default but no entry, plus a section on what per-meter RSSI does and does not tell you.

---

## Fix: recover marginal S1 frames from Manchester erasures

- S1 now retains invalid Manchester-pair positions. When ordinary Format-A CRC validation fails, it tries both bit values independently per CRC block and accepts only a unique CRC-valid assignment.
- The search is capped at eight erasures per block (256 assignments). Larger, unsolved, or ambiguous blocks remain `dll_crc_failed`; T1 and C1 are unchanged.
- Measured on the two real 85-byte captures from 2026-08-14: maps `[3,1,0,3,0,0]` and `[2,1,0,2,2,3]` were restored byte-for-byte to the transmitted frame in 16 and 12 CRC trials.
- Host regressions include multi-block recovery, rejection above the cap, and both real RAW captures.

---

## Diagnostics: how the invalid pairs of an S1 frame spread over its CRC blocks

### Added
- Under `diagnostic_verbose`, every S1 frame candidate the header search reports now also gets an erasure map: `S1 erasure map 1: 6 erasures in 776/776 frame pairs, per CRC block [1,1,1,1,1,1], worst block 1 (2^1 tries)`.

### Why
- An invalid Manchester pair (`00`/`11`) is a known error *position*, not an unknown bit. The decoder substitutes a zero and moves on, throwing that information away. Resolving one such position against the CRC means trying both values, and format A checks each block on its own — so the cost for a frame is 2^(worst block), never 2^(total). Six erasures spread one per block are six two-try problems; the same six inside one block are 64 tries. Which shape real receptions have is unknown, and the total that was already being logged cannot tell them apart. This measures it before anything is decided about the decoder.
- Counted over the frame window only. `symbols_invalid` on the decode path is counted over the whole capture, so at the 512-byte cap it mostly describes the noise trailing the frame: 246 bytes of noise contribute roughly 492 invalid pairs by themselves.

### Notes
- Printed for every reported candidate, not for the top one alone. Candidates are ranked by invalid pairs per checked pair, so a coincidence over a short implied frame can outrank a real header; the erasure map is what separates them.
- Verbose-only, and only on the SX1262 raw-capture path, which is a search over up to 512 chip offsets already. Nothing on a normal receive path changed.
- The block walk was cross-checked against `s1_raw_len_from_l_` for every L-field value, and the bucketing exercised on synthetic Manchester captures with erasures at known byte positions: block boundaries, six clustered in one block, a frame starting away from chip 0, and a capture ending mid-frame.

### Not verified
- Nothing about decoding changed, and nothing here says erasure resolution would recover a frame. That is the open question this log line exists to answer. The expectation that it could be worth a few dB is arithmetic over substitution counts, not a measurement, and it collapses entirely if frames turn out to arrive either clean or with dozens of erasures and nothing in between.
- Not yet run against a live capture.

---

## Fix: a one-tick notify wait could expire before it had waited

### Fixed
- While reading a frame, the receive path waited `pdMS_TO_TICKS(1)` for the next byte before concluding the radio had nothing more to give. A FreeRTOS block time is counted in ticks and expires at the *next* tick interrupt, not one full period later, so a one-tick wait issued shortly before that interrupt returns almost immediately. At `CONFIG_FREERTOS_HZ = 1000`, which is what ESPHome configures, "1 ms" was in practice a random draw from 0–1 ms, and the decision to stop reading could come from tick phase rather than from an empty FIFO. All six waits now use two ticks (`WMBUS_NOTIFY_WAIT_MS`), which guarantees one whole period.

### Notes
- This wait is the second line of the read path, not the first. Each driver's `read()` first polls the FIFO against a hardware-timer deadline (1000 µs on SX1276, 1800 µs on CC1101) that no tick rate or scheduler can shorten, so the floor was already a hardware-timed millisecond and a truncated notify wait cost the tail of it rather than the whole thing.
- Cost: up to about 1 ms more on the paths that give up, up to about 3 ms for the S1 raw read, which allows three idle rounds. Nothing on a successful receive path gets slower.
- Changing only the default argument would have been cosmetic — every caller passed `1` explicitly.
- The same quantization surfaced elsewhere as an actual receive regression on ESPHome 2026.7.1 and later, in a component whose byte loop depends on this wait as its *first* line. That diagnosis (`IoTLabs-pl/esphome-components`, commit `72e76be`) is what prompted this audit, and the credit belongs there.

### Not verified
- Reasoned from FreeRTOS block-time semantics and the tick rate ESPHome sets, not from a before/after count of `payload_read_failed` on hardware. No misbehaviour was observed here that needed fixing; this removes a known way for a read to be abandoned early rather than a symptom that was reported.

---

## Fix: CC1101 modules reporting VERSION 0x04 were refused at startup

### Fixed
- The CC1101 startup self-check compared the `VERSION` status register against a single value, `0x14`. A chip reporting `0x04` failed the check, which called `mark_failed()` — the radio never started, and `dump_debug_status()` labelled it `UNEXPECTED_CHIP_ID`, a verdict that pointed at the wrong thing. `0x04` and `0x14` are two silicon revisions of the same part; both are now recognised.
- Reported by a user on Discussions running a CC1101 whose `VERSION` reads `0x04`.

### Changed
- The revision byte no longer gates the receiver at all. `PARTNUM`/`VERSION` are read and logged; a value outside the known set produces a warning and startup continues. `config_ok` in the diagnostic dump no longer includes chip identity, and the `UNEXPECTED_CHIP_ID` verdict is gone — with it out of the way the classifier reports the state that actually matters (GDO mapping, packet mode, RF profile, RX state) instead of stopping at the first byte it did not recognise.
- A silent SPI bus still fails setup: `VERSION` reading `0x00` or `0xFF` is not a revision, it is a bus with nothing on it.

### Why the check was safe to drop
Chip identity was never what the self-check proved. Nineteen registers are read back and compared against the wM-Bus profile the component just wrote — GDO mapping, FIFO threshold, packet mode, sync word, modem, AGC, front end. Anything that echoes those values from those addresses is a CC1101; anything that does not is rejected on the register check, whatever it claims in `VERSION`.

### Not verified
The fix is reasoned from the register semantics and reviewed, not measured: the author has no `VERSION=0x04` part to test on. On `0x14` hardware the behaviour is unchanged apart from the log wording.

---

## Change: halve the S1 capture budget once the header is known undecodable

### Changed
- An S1 stream capture now stops at 256 raw bytes instead of 512 from the moment `s1_expected_raw_len_()` has looked at the header and produced nothing. The full 512-byte budget is kept whenever a length is derivable.
- The moment is knowable: `s1_expected_raw_len_()` only ever reads raw bytes 0..3, and those do not change during a capture. Once it has seen them and failed, it will fail for the rest of that capture, so the frame is already lost and the only remaining question is how long to stay deaf gathering evidence about it.
- 512 bytes is 127 ms, measured against an air rate of 244 us per raw byte. Half of that is still ample to see what the stream looked like, and hands the receiver back 63 ms sooner - which matters on a band where a second transmission can follow closely.

### Notes
- The cap is deliberately not lowered unconditionally. A legitimate long S-mode frame needs the full budget: an L-field of 150 works out to roughly 340 raw bytes, which a fixed 256-byte cap would truncate. Only captures that have already failed are shortened.
- Measured alongside: at -82/-85 dBm the errors in a marginal capture begin in the C-field or later and the length is still derived; at -90/-95 dBm they are already in the L-field. Nothing can rescue the second case, and nothing should try - a substituted bit in L yields a wrong length rather than a recoverable one.

---

## Fix: one bad chip in the C-field threw away the whole S1 capture

### Fixed
- `s1_expected_raw_len_()` required all sixteen Manchester pairs of the L- and C-fields to decode. The C-field now tolerates up to two invalid pairs and is matched against 0x44 / 0x46 on the bits that did decode; the L-field still demands perfection, because its value cuts the capture and a substituted bit there produces a wrong length rather than a recoverable one.
- The C-field exists only to stop the complemented polarity selecting a plausible but wrong L-field. It contributes nothing to the length, so demanding it decode perfectly bought nothing and cost a great deal.

### Measured
At the sensitivity threshold on 2026-08-01, two captures of the same 85-byte transmission 30 seconds apart:

| RssiSync | first bytes | outcome |
|---|---|---|
| -88 dBm | `66 65 65 65 …` | `exit=s1_length`, 194 B captured, decoded, one bad pair in 776 |
| -89.5 dBm | `66 65 65 6D …` | `exit=buffer_cap`, 512 B captured, lost |

- One chip error, in raw byte 3, turned `0x65` into `0x6D`. That byte is the second half of the C-field. No length could be derived, so the capture ran to the cap and collected roughly 85 ms of post-frame noise on top of a 47 ms frame.
- The measurement consequence was worse than the lost frame. A successful capture reports invalid pairs out of 776, a failed one out of 2048 with three quarters of it noise, so the same signal degrading by a fraction of a dB appears to fall off a cliff. That artefact made the S1 failures look categorically different from marginal reception when they were the same thing.

### Notes
- This does not make a transmitter below the noise floor decodable. It recovers frames at the very edge where the unlucky chip landed in the header instead of the payload, and it makes `symbols_invalid` and the capture-quality figures measure signal quality rather than whether the header happened to survive.

---

## Result: S1 bandwidth sweep finished, 234.3 kHz is the optimum

### Changed
- The S1 receive bandwidth returns to 234.3 kHz and stays there. The two test commits that moved it to 312 kHz and then 156.2 kHz have served their purpose.

### Measured
Longest run of valid Manchester pairs in an SX1262 capture, each taken on a transmission an SX1276 decoded in the same second, out of the 680 pairs an 85-byte telegram needs. Random data gives about 11.

| RX bandwidth | longest valid run |
|---|---|
| 312.0 kHz | 30 pairs |
| **234.3 kHz** | **191 pairs** |
| 156.2 kHz | 47 pairs |

- A genuine peak, not a trend: both directions cost a factor of four to six. Widening admits noise, narrowing starts cutting a signal whose occupied spectrum is wider than either Carson's rule (133 kHz) or Semtech's sizing rule (143 kHz) predicts for a Manchester-coded BT=0.5 chip stream.
- The 2026-07-30 finding that 156.2 kHz "stopped reception entirely" is now qualified: it does capture, it captures worse. That earlier measurement was taken before the AN1200.53 capture fix, when no bandwidth decoded anything.

### Notes
- At the optimum the capture still holds 191 of the 680 pairs a frame needs. Bandwidth is worth a factor of four here and no more; it is not what stops the SX1262 decoding S-mode. The sweep is closed and does not need re-running.

---

## Test: S1 bandwidth sweep, third point at 156.2 kHz

### Changed
- The S1 receive bandwidth moves from 312 kHz to 156.2 kHz. Third measurement point of a sweep, still a test. C1 keeps 234.3 kHz and is not part of this.

### Measured
Longest run of valid Manchester pairs in an SX1262 capture, taken on the same transmission an SX1276 decoded in the same second, out of the 680 pairs an 85-byte telegram needs (random data gives about 11):

| RX bandwidth | longest valid run |
|---|---|
| 312.0 kHz | 30 pairs |
| 234.3 kHz | 191 pairs |
| 156.2 kHz | this build |

- Widening to 312 kHz made recovery six times worse, which disposes of the argument that a filter narrower than the signal was smearing chip edges. What remains is ordinary noise bandwidth, and the trend between the two measured points runs towards narrower.
- 156.2 kHz was tried once before, on 2026-07-30, and reported as stopping S1 reception entirely. That was measured before the AN1200.53 capture fix, when no bandwidth decoded anything - the same objection that justified re-testing 312 kHz.

---

## Test: S1 on SX1262 goes back to the 312 kHz receive bandwidth

### Changed
- The S1 receive bandwidth returns from 234.3 kHz to 312 kHz. This is a test, marked as one, to be reverted if it changes nothing. C1 keeps 234.3 kHz - it has no comparable history and decodes normally.
- Why re-run a setting that was already replaced: the AN1200.53 capture fix landed 38 minutes after the move to 234.3 kHz. Every wide-bandwidth test therefore ran on a broken capture path, and every fixed-capture test ran narrow. 312 kHz has never been tried with the receive path in its current state.
- Why the original argument for narrowing looks wrong: it was about noise, and 234.3 kHz does admit about 1.25 dB less than 312 kHz. But that is a sensitivity argument and says nothing about distortion. The measurements run the other way - 156.2 kHz stopped S1 reception outright, and 234.3 kHz syncs on real S-mode frames and has never once decoded one. Carson's rule gives 133 kHz for this signal and Semtech's sizing rule 143 kHz; a setting above both killed reception completely, so both under-describe the occupied spectrum of a Manchester-coded BT=0.5 chip stream. A filter narrower than the signal does not only reject noise, it smears the chip edges.

### Notes
- An earlier note in this file claimed S1 kept the wide 312 kHz bandwidth. That stopped being true on 2026-07-30 and the note was left stale for two days; it is corrected here.

---

## Diagnostics: find where the S1 frame actually starts in a capture

### Added
- Under `diagnostic_verbose`, every S1 stream capture on the SX1262 is searched for the chip offset at which a valid L+C header actually sits - all offsets up to 512 chips, both Manchester polarities - and the result is logged with the frame length and the number of invalid pairs inside the frame itself.
- `s1_expected_raw_len_()` assumes the frame begins at chip 0, because the radio strips the sync word in hardware and the payload should follow immediately. Every S1 capture on this driver ends at `exit=buffer_cap`, which is exactly what happens when no length can be derived from those first bytes.
- What prompted it: three captures of the same repeater transmission, decoded identically by an SX1276 in the same second on 2026-08-01, produced three completely different first bytes here - `99363510…`, `998A9A9A…`, `DDFBDA9A…`. Identical air content, different buffer content.

### Notes
- The output separates three cases that were previously indistinguishable. A stable `chip=0` clears the capture path and points at demodulation. An offset that moves between captures locates a start-alignment bug. No valid header anywhere means the frame is not in the capture at all.
- The invalid-pair count is deliberately taken over the frame body only. Counted across the whole 416-byte buffer it is dominated by the post-frame noise the capture keeps collecting, which is what made earlier readings of that number misleading.
- Nothing is changed in how captures are taken. This only looks at what was captured.

---

## Fix: the frequency-error readout described noise, not the decoded frame

### Fixed
- `RegAfc` and `RegFei` are now sampled once per frame by `latch_frame_metrics_()`, at the moment its first bytes reach the FIFO, together with RSSI. `dump_debug_status()` reports the latched values and how many seconds old they are, and no longer re-reads the registers.
- The previous version read them live inside the dump. That dump runs on a receive-wait timeout - by definition when nothing has arrived for a minute - so it returned whatever noise last tripped the preamble detector. Measured on 2026-08-01 on a node decoding one transmitter every 123 seconds: +23.5 kHz two seconds before a frame, then -17.6 kHz corrected with a +68.5 kHz residual on a preamble that never matched sync, then -16.1 kHz three seconds before the next frame. None of those came from the transmitter being decoded.
- RSSI is copied into a separate sticky field for the diagnostic. `restart_rx()` resets the value handed to the packet to the not-measured sentinel on every re-arm, which is correct there but would have made the dump report -127 for a frame whose level was measured.

### Notes
- The general shape of this is the same mistake twice: a register that is only valid at one instant, read at another instant, producing a number that looks authoritative and describes nothing. The RSSI sampling fix in July had exactly this cause.

---

## Diagnostics: SX1276 reports the frequency error of the last reception

### Added
- `dump_debug_status()` now prints `RegAfc` and `RegFei` with both the raw register value and the converted offset in Hz. `RegFei` is what the receiver measured, `RegAfc` is what the AFC actually corrected by; both are latched from the last received frame, so on a link mode where frames are minutes apart the reading still describes the last real transmitter rather than noise.
- The reason it is worth having: the SX126x has no AFC in GFSK at all, so whatever offset this register reports is error an SX1262 has to swallow whole. Measured on T1 on a LilyGO T3-S3 on 2026-08-01, the AFC was correcting −37.8 kHz on live meters.

### Notes
- This turns a frequency sweep into a single read. Instead of retuning a receiver in steps and watching whether reception improves, the offset of the transmitter that was actually decoded can be read off directly and applied once.

---

## Fix: SX1276 ran with the high-frequency LNA boost off

### Fixed
- `RegLna` (0x0C) is now written as `0x23`: maximum gain plus `LnaBoostHf`. The driver never wrote the register at all, so it ran on the reset default `0x20` - same gain, boost off. Confirmed on hardware 2026-08-01, a register-bank dump of a LilyGO T3-S3 read `0x0C = 0x20`.
- `0x23` is Semtech's own value. It is what LoRaMac-node puts in `RADIO_INIT_REGISTERS_VALUE` for every FSK board, and the omission was found by diffing this driver's setup sequence against that table rather than by observing a symptom.
- The gain half of the register matters less than it looks: `AgcAutoOn` is set immediately afterwards, so the AGC drives `LnaGain` itself. `LnaBoostHf` is the part that persists - it raises LNA current by 50% for a better noise figure. It applies above 525 MHz and is ignored below, so the write is unconditional.

### Notes
- This is a sensitivity change on every listen mode, not just S1. It has not been measured here; the argument for it is that the manufacturer's reference driver sets it and this one did not. Frame counts before and after on an unchanged node are the way to find out whether it is worth anything.

---

## Note: on the SX127x in FSK, RegOpMode does not tell you whether RX is running

After writing RX (`0b101`) to `RegOpMode`, the SX1276 reads the register back as `0b100` - FSRX, frequency synthesis with the receiver off - and reports `ModeReady` and `RxReady` clear in `RegIrqFlags1`, on a receiver that is working normally. Measured on a LilyGO T3-S3 on 2026-08-01: a node in that exact state decoded three T1 frames at -75, -91 and -95 dBm within the same second, and printed the register readback in between.

This is known behaviour, not a board fault. RadioLib's `SX127x::setMode()` masks the low mode bit out of its write verification for FSK RX specifically, with the comment "disable checking of RX bit in FSK RX mode, as it sometimes seem to fail (#276)".

### Notes
- Nothing in the driver tests the mode readback any more. `dump_debug_status()` still prints `RegOpMode`, because the value is worth seeing, but it no longer derives a `receiver_running` claim from it and no longer warns that nothing can be received. An earlier version of that warning fired for hours on a receiver that was decoding frames while it fired.
- A `ModeReady` wait was added to the S1 arming path on the strength of that reading and has been removed again. It was polling for a bit that does not come back even when the transition succeeds, and it cost 2 ms of busy-waiting twice per re-arm.
- The general lesson is the one this project already applies to RSSI: a register that reports something impossible is worse than a register nobody reads, because the impossible value still gets reasoned about.

---

## Fix: `clear_device_errors_on_boot` did nothing on a node that received nothing

### Fixed
- The SX1262 device-error clear has moved from `capture_rx_stream_()` to `setup()`. It was gated on the first captured frame, so on a node receiving normally it ran within seconds and nobody ever saw the flag, while on a node receiving nothing it never ran at all - leaving `clear_device_errors_on_boot: true` inert in the one case where the error register is the only thing left to read. Observed on hardware 2026-08-01: two SX1262 nodes reporting `XOSC_START_ERR` for minutes on end while sitting in RX with a correct configuration.
- `XOSC_START_ERR` is set during the power-on sequence as a matter of course on a TCXO board, because the chip tries to start its crystal oscillator before DIO3 has been told to power the TCXO - DIO3 is configured after reset. Clearing it once the reference is set up is what the datasheet expects. Paired with the re-read at the end of `setup()`, the flag now means something: one that clears was a power-on artefact, one that comes back after a clean clear is a reference that genuinely is not starting.
- Removing the block from the receive path also takes a 7 ms blocking delay off the first capture.

### Notes
- This entry originally also announced an SX1276 warning derived from reading `RegOpMode` back after arming RX. That reading turned out not to mean what it looked like and the warning has been removed - see the note about `RegOpMode` in FSK RX above.

---

## Diagnostics: repeatable radio state instead of one snapshot per boot

### Added
- `dump_debug_status()` is now implemented for SX1276 and SX1262. It was declared on the base transceiver and implemented only by the CC1101, so the two SX drivers inherited an empty method: their registers were readable exactly once, at boot, and never again. The component already calls this on every receive-wait timeout when diagnostics are verbose, so a silent node now reports its own state roughly once a minute.
- SX1276 reports `RegOpMode` decoded to a mode name, `RegIrqFlags1/2`, RSSI, `RegRxConfig`, `RegRxBw`, `RegPreambleDetect`, the sync configuration and the live sync word, plus the DIO1 level. `preamble_detected` and `sync_matched` are restated in words, because the two bits that say whether anything is arriving are one bit each in the middle of a hex byte. A chip sitting in `FSRX` instead of `RX` - synthesiser locked, receiver off - now says so with a warning instead of looking configured.
- SX1262 reports the `GetStatus` chip mode, latched IRQ status, device errors, `RegRxGain`, the live sync word, the stream pointers and the DIO1/BUSY levels, with the same restatement and the same warning when the chip is not in RX.
- The verbose flag is pushed into the driver before the receiver task is created, so no frame is handled while the component and the driver disagree about how much to report.

### Changed
- The SX1262 RSSI provenance snapshot (`IRQ=... captured=... first[8]=...`) repeats on every capture when diagnostics are verbose, instead of once per receive path per boot. One sample is the right volume when frames are decoding; it is useless when nothing is, because a single `first[8]` cannot separate a real frame captured out of alignment from the detector firing on noise. That needs a series. Outside verbose mode the one-shot behaviour is unchanged.
- A snapshot is dropped rather than overwritten if the previous one has not been drained yet. Writing into the slot while the main task copies out of it would produce a log line built from two different captures, which is worse than a missing line precisely because it still looks like data.

### Notes
- Both changes come from a day spent comparing three receivers with no repeatable register reads. Boot-time-only diagnostics answer "did the chip answer over SPI"; every question that matters when reception stops is about the current state.

---

## Fix: SX1262 was never recalibrated after the TCXO was enabled

### Fixed
- `SetDIO3AsTcxoCtrl` hands the reference over to the TCXO, but DIO3 is what powers that TCXO - so every calibration the chip performed at power-on ran against the internal RC oscillator, a reference that stops existing one command later. The SX1261/2 datasheet requires the calibration to be relaunched afterwards. `Calibrate(0x7F)` is now issued right after the TCXO is enabled, recalibrating RC64k, RC13M, PLL, the three ADC blocks and the image. This runs only when `has_tcxo: true`, so boards without a TCXO are untouched.
- Missing this step does not fail loudly. The radio starts, arms RX and receives a transmitter on the same desk perfectly well; what it loses is the last few dB, which is the band real meters arrive in. Nothing in the log distinguished that from a bad antenna.
- `GetDeviceErrors` is now read once at the end of `setup()` and logged, with `XOSC_START_ERR` and `PLL_CALIB_ERR` raised to `ESP_LOGE`. A device-error snapshot already existed, but it lives in `capture_rx_stream_()` and fires on the first captured frame - never, in the one case worth diagnosing, where nothing is being received.

### Notes
- Found while comparing an SX1276 against an SX1262 on S-mode. It is not the explanation for that comparison and should not be credited with fixing it; it is a datasheet requirement that was missing on its own terms.

---

## Fix: a frame could be logged as "RSSI: 0dBm"

### Fixed
- `sx126x_rssi_dbm_()` treated raw 0 as "register never written" and converted everything else. Raw 1 is -0.5 dBm, and integer division turns that into a clean `0 dBm` - a level no wM-Bus frame can arrive at, since the front end saturates around -5 dBm and a transmitter on the same desk at minimum power still lands tens of dB below. Observed on hardware: a correctly decoded frame reported as `RSSI: 0dBm`. The conversion now rejects the whole impossible top of the scale (raw below 20, i.e. above -10 dBm) and returns the not-measured sentinel instead.
- The plausibility rule lives in the conversion, not at each call site. The three places that read a level - in-flight sampling, packet status on the FIFO path, packet status on the stream path - ask for a converted value and take the first one that is not the sentinel. They previously tested the raw byte for `!= 0`, which let an implausible sync reading shadow a usable average.
- `Packet::rssi_` defaulted to 0. That is not a sentinel but a reading, and the same impossible one: a packet whose level was never set reported a perfect signal instead of admitting it had none. It now defaults to -127, which the statistics already know to exclude.

### Notes
- A fabricated number is worse than a missing one. This was found while comparing two receivers, where `RSSI: 0dBm` sat in the middle of a measurement session and had to be argued about before it could be dismissed.

---

## Note: S1 on SX1262 keeps the wide 312 kHz receive bandwidth

A narrower window was tried and reverted. Carson's rule puts the S-mode requirement at 132.8 kHz - 2 * (fdev + chiprate/2) for a 32.768 kchip/s Manchester stream - so S1 was moved from the inherited 312 kHz down to 156.2 kHz, expecting about 3 dB less noise. On hardware the opposite happened: a Heltec V4 stopped receiving S1 frames altogether while an SX1276 beside it kept decoding the same transmitter.

Carson under-describes a Manchester-coded signal. The chip stream carries real energy past the nominal deviation, and the datasheet bandwidth is a -3 dB figure rather than a flat passband, so the usable window is narrower than the number suggests. The code keeps 312 kHz for S1 with a comment saying not to narrow it again without measuring the received spectrum first.

---

## Fix: the summary payload buffer belongs in .bss, not on the loop stack

### Fixed
- Growing the summary payload buffer to 3072 B put 3 kB on the loop task stack inside a call chain that then nests `maybe_publish_suggestion_()` (another 640 B buffer) and the logger, which writes through newlib and the VFS. On a LilyGO SX1276 node this crashed with `Fault - LoadProhibited` in `esp_vfs_write`, reached from an `ESP_LOGI` that only formats string literals - the signature of a stack overflow, not of a bad pointer. It fired immediately after the first 60 s summary, on the node whose suggestion path actually runs.
- The three summaries now share one static buffer. They are called only from `Radio::loop()`, one after another and never concurrently, so they cannot clobber each other. This costs 3 kB of `.bss` and takes 3 kB off the loop stack - less stack than the code used before the buffer was ever enlarged.

---

## Feature: S1 gets the same diagnostics as T1 and C1

### Added
- Summaries publish an `s1` block next to `t1` and `c1` - `total`, `ok`, `dropped`, `per_pct`, `crc_failed`, `crc_pct`, `avg_ok_rssi`, `avg_drop_rssi` - plus `manchester_drop` and `manchester_pct`. The per-mode counters are indexed by link mode and S1 frames were always written to them; nothing read them back, so S1 traffic was invisible in every summary except the global totals.
- Hints `S1_WEAK_SIGNAL`, `S1_INTERFERENCE_OR_RX` and `S1_OVERLOAD_OR_MULTIPATH`, mirroring the C1 branches, and `S1_MANCHESTER_ERRORS` when at least 20% of S1 frames die at the Manchester stage. S-mode is Manchester coded, so that stage is the analogue of T1's invalid 3-of-6 symbols.
- `dropped_by_stage` gains `s1_precheck`, `s1_manchester`, `s1_l_field` and `s1_length_check`. The parser has emitted these stage names all along, but `bucket_for_stage_()` did not recognise them, so every S1 failure was filed under `other`.
- `stage_rank_()` in the parser now lists the `s1_*` stages alongside their T1/C1 equivalents. This changes nothing today - `try_parse_s1_()` runs only on the forced-S1 path, which returns before the ranking is consulted, and an S-mode frame cannot reach a radio tuned for T1/C1 anyway. It is there so the ordering is right if an S1 result ever gets compared with another parse attempt.

### Fixed
- The summary payload buffer was 2048 B while the JSON needs roughly 2.2 kB once a long hint text is included, and more as counters grow. `snprintf` truncated it silently and published invalid JSON. The buffer is now 3072 B and a truncation logs a warning instead of shipping a broken payload. This could already happen before the `s1` block was added, with any of the longer C1/T1 hints.

---

## Fix: a window where every frame failed CRC was reported as "looks good"

### Fixed
- `DIAG hint` starts as `OK / "looks good"` and each branch only overrides it. No branch covered a window where frames arrived but none decoded: the mode-specific branches key on the `c1_*` and `t1_*` counters, which stay at zero under `listen_mode: s1`, and the generic weak-signal branches need `avg_drop_rssi <= -90`. A real S1 window - `total=1 ok=0 dropped=1 crc_failed=1` at -87 dBm - therefore reported `OK | looks good`, and at INFO level, while an empty window is logged as a warning. A window that failed completely read better than a quiet one.
- New hint `ALL_DROPPED` covers `ok == 0`. It sits after the specific branches, so `C1_WEAK_SIGNAL`, `T1_BITFLIPS` and the rest keep priority and only the wrong default is replaced. Like every non-`OK` hint it is logged as a warning. It applies to all three summary windows (60 s, 15 min, 60 min).
- The `ADD_HIGHLIGHT_METERS` suggestion fired on frames *arriving* (`total > 0`), so the same window advised "Meters are being received. Check which IDs appear in wmbusmeters" although nothing decoded and no id was ever published - sending the user to look for something that does not exist. It now requires at least one decoded frame in the window.

### Notes
- The hint tree still has no counters of its own for S1; only `c1_*` and `t1_*` exist, so S1 windows fall back to generic diagnoses. That is a separate change.

---

## Fix: XIAO with Wio-SX1262 received through a disabled antenna switch

### Fixed
- The Seeed Wio-SX1262 does not connect its antenna unconditionally. Module pin 1 (`RF_SW`, "External IO control internal gate RF switch") must be held high by the host; on the XIAO ESP32S3 kit it is GPIO38. Nothing drove it, so the pin idled as a high-impedance input and the receiver ran on leakage alone.
- This is separate from `dio2_rf_switch`, and both are needed. Per the module datasheet the SX1262's own DIO2 chooses the TX/RX *direction* (high = TX, low = RX); `RF_SW` decides whether the switch conducts at all.
- The XIAO examples did carry a workaround - an `on_boot` action toggling a `gpio` output on GPIO38 - and it never worked. Priority 900 lands in the same ESPHome setup bucket as the `gpio output` component itself, so ordering falls out of registration order and the write happened before the pin was an output. No warning, no error, no log line. It has been removed from both examples.
- Measured on hardware, same board and antenna before and after: meter `00088888` went from -96 dBm to -68 dBm, and the receiver went from 4-6 frames per minute across 3 meters to 14 across 32.

### Added
- `rf_sw_pin` for `SX1262`. The pin is driven high inside the radio's own setup, before the chip reset, where ordering is guaranteed. Boards whose module gates the antenna path this way need it; Heltec V3/V4/V4-R8 do not - they use the `fem_*` pins and are unaffected.
- The XIAO example joined the CI build matrix. That board had never been compiled in CI, and it is the only config exercising the new option.

### Notes
- **Action required on XIAO ESP32S3 + Wio-SX1262.** Add `rf_sw_pin: GPIO38` and delete any earlier `output:` / `on_boot:` block driving GPIO38 - leaving both makes ESPHome reject the config on a duplicate pin declaration. Without the option the receiver keeps running roughly 30 dB deaf.
- The symptom is not silence. Frames still decode, `DIAG hint` still reports `GOOD`; there are simply several times fewer of them and every RSSI sits in a narrow band just above the sensitivity floor.

---

## Fix: SX1262 reported the noise floor as every frame's RSSI

### Fixed
- Every received frame reported the same near-floor RSSI regardless of meter or distance, because the level was read after the transmission had already ended. Both receive paths fell back to an instantaneous `GetRssiInst` that ran after `RX_DONE` and after the whole buffer had been drained, so it measured the empty channel. The constant value was not a placeholder - it was a real measurement of the noise floor.
- In the streamed path (AN1200.53) that fallback was taken every time: the procedure deliberately never lets the packet engine finish a packet, so `GetPacketStatus` never latches values for the frame being captured.
- The driver also preferred the wrong register. `RssiAvg` averages over the whole receive window, which is a fixed 255 bytes, so for a 134-byte wM-Bus frame more than half of it is post-transmission noise. Measured on one frame: `RssiSync` -97 dBm against `RssiAvg` -117 dBm.
- RSSI is now sampled while the frame is still on air - a peak-hold taken as bytes arrive in the streamed path, `RssiSync` in the FIFO path. The post-frame instantaneous read is gone.
- Scaling was written as `-((int) raw) >> 1` instead of `-raw / 2`; unary minus binds tighter than the shift, so it arithmetic-shifted a negative value and floored instead of truncating.
- A frame whose level cannot be sampled now reports -127 dBm ("not measured") instead of a fabricated value, and such samples are excluded from the per-meter and diagnostic averages rather than dragging them down.

### Notes
- **Historical RSSI data is not comparable with new data** on any SX1262 board. Per-meter averages, `win_avg_rssi` and every RSSI-derived diagnostic need to be re-collected after the update.
- The first frame on each receive path logs the raw radio values at INFO, so the active source can be confirmed on hardware without raising the log level.

---

## Fix: meters with a non-BCD ID can be matched by forward_meters and highlight_meters

### Fixed
- Meter matching decoded the A-field as BCD and gave up otherwise, so meters that do not use a BCD ID (Diehl/IZAR among others) had no usable ID at all. They could never be listed in `highlight_meters`, and with `forward_meters` active their telegrams were dropped silently - the one case where the whitelist discarded frames the user could not get back by any configuration.
- Both options now also match the raw A-field value, written the way the log prints it: `id:417F0666` is configured as `"0x417F0666"` (quoted, or YAML turns it into a number). Decimal entries keep their existing meaning, so no configuration changes behaviour.
- The two forms are told apart without ambiguity: a non-BCD A-field always contains a nibble above 9 and therefore always prints a hex letter, while a BCD ID never does. The `0x` form works for BCD meters too (`"0x00088888"` is meter `88888`).
- Per-meter statistics were keyed on the BCD ID, so every non-BCD meter collapsed into a single shared entry at key 0. They are now keyed on the raw A-field value, which is unique for every meter.
- `target_meter_id` still accepts only BCD IDs. A hex value there used to be accepted and then never match; it now logs a warning at boot pointing to `forward_meters`.

---

## Fix: NO_METERS_DETECTED no longer fires on a quiet summary window

### Fixed
- `NO_METERS_DETECTED` claimed a wiring or radio-configuration fault whenever a single summary window contained no frames. That counter (`diag_total_`) is reset after every window, so a receiver that had been working all day still reported `total == 0` for any quiet minute - and meters are routinely quiet at night. The suggestion is now limited to receivers that have not seen a single frame since boot, and additionally suppressed for the first 5 minutes of uptime, where silence carries no information because meters transmit tens of seconds to several minutes apart.
- A receiver that used to work and then went silent is a different diagnosis and stays with the health pulse (`sec_since_last_rx`); it was never what this suggestion measured.
- The `NO_DATA` summary hint said "no packets received yet", which reads as "nothing ever arrived" even though it describes a single window. It now says "no packets in this window". The machine-readable `hint_code` is unchanged.

---

## Feature: forward_meters - forwarding whitelist for the RAW telegram topic

### Added
- `forward_meters` limits which meters are published to `wmbus/<topic_name>/telegram`. Useful where most of the received traffic belongs to neighbouring meters and only a few are your own.
- Accepts an explicit list of meter IDs, or `true` to reuse the IDs already listed in `highlight_meters` so the same list is not written twice.
- An empty list (the default) or `false` forwards every decoded frame, so existing configurations are unaffected.
- The parsed IDs are logged from `setup()` and again in the delayed boot status block, next to the YAML sanity output. The repetition is deliberate: `setup()` runs before the network logger attaches, so over `esphome logs` only the second one is visible. `dump_config()` reports the same state, but is filtered out at `logger: level: info` - it needs `level: config` or higher.

### Notes
- The filter runs after decoding and the DLL CRC check, so it matches a meter ID the parser has already validated. Filtering on the raw header would be cheaper but unreliable: an ID read from a frame that failed CRC can be corrupted.
- Matching uses the BCD-decoded 8-digit meter ID. A meter whose log line shows a hex ID (`id:417F0666`) has a non-BCD A-field and cannot be whitelisted - it is dropped while the filter is active.
- `forward_meters: true` with an empty `highlight_meters` does not silence the stream: filtering stays off and a configuration warning is printed at boot.
- Diagnostics are unaffected. Counters and RSSI statistics are updated before publishing, so summaries still cover the whole ether including neighbours; only the RAW stream is reduced.
- `target_meter_id` keeps its own topic and is deliberately not subject to the whitelist.

---

## Fix: guard gmtime()/strftime() in rtlwmbus timestamp

### Fixed
- `Frame::as_rtlwmbus()` now guards `std::gmtime()` returning `nullptr` and `std::strftime()` returning `0`, falling back to a fixed `1970-01-01 00:00:00.00Z` timestamp. Prevents a potential null-dereference / unterminated-buffer read when the system clock holds a `time_t` value that cannot be represented (e.g. an unset or out-of-range clock). Hardening only — no wire or format change during normal operation.

---

## Current documentation note

### Added
- Experimental S1 receive mode.
- `listen_mode: s1` uses a dedicated S1 receive path and does not fall back to T1/C1 parsing.
- `listen_mode: both` remains T1/C1 only.
- `listen_mode: s1` defaults to `868.300 MHz`; T1/C1/both remain at `868.950 MHz`.
- Explicit `frequency:` in YAML still overrides the mode default.

### Notes
- S1 support is intended for diagnostics and compatibility testing.
- If a valid S1 telegram is received, it is published to MQTT like other validated wM-Bus telegrams.
- Meter-value decoding remains external and depends on the backend driver and encryption key.
- Proprietary or polling-based systems may not produce standard passive S1 telegrams.

---

## Adaptive SX1276 and MQTT diagnostics

**Summary**
Improve adaptive SX1276 behavior, add MQTT diagnostic suggestions, and expand runtime diagnostics.

**Description**
This release improves the real-world behavior of the RAW-only wM-Bus bridge, especially on SX1276 in noisy RF environments.

Main changes:

* improved `sx1276_busy_ether_mode: adaptive` logic so activation reacts to actual reception loss, not just RF noise
* added MQTT `suggestion` events with actionable diagnostic hints and YAML snippets
* added `busy_ether_changed` MQTT events for adaptive state transitions
* expanded diagnostic summaries with new runtime fields, including `busy_ether_state`
* added/expanded `summary_15min`, `summary_60min`, and per-meter snapshot reporting
* fixed multiple logic and documentation inconsistencies discovered during real hardware testing
* fixed: `busy_ether_state` in `/summary` JSON now emits `"n/a"` on SX1262 instead of the misleading `"adaptive_passive"` (the algorithm never ran on SX1262, only the stored mode value was serialised)
* fixed: `hint_code` no longer stays `"OK"` for windows with 11-99% drop rate and no specific diagnosis — new code `MODERATE_DROPS` is emitted instead so elevated drops are always visible as WARN in serial log
* changed: `highlight_meters` per-packet serial log now shows `packet #N received` instead of the previous `stats / statystyki: count=N interval=... avg_rssi=...`; per-meter stats remain available via MQTT `meter_window` events

This version does not change the project architecture: the ESP device still focuses on RF reception and RAW MQTT publishing, while meter decoding remains external.
