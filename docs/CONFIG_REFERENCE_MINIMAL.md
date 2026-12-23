# wmbus_radio minimal configuration reference

[Polska wersja](CONFIG_REFERENCE_MINIMAL_PL.md)

## Core

| Option | Default | Status | Description |
|---|---:|---|---|
| `radio_type` | required | public | `SX1262`, `SX1276`, `CC1101`, `LR1121` |
| `topic_name` | `esphome.name` | public | topic base name: `wmbus/<topic_name>/...`; no `/`, spaces, `+` or `#` |
| `listen_mode` | `both` | public | `t1`, `c1`, `both` = T1/C1 only; `s1` = experimental S1 only |
| `frequency` | mode default | public | optional override; T1/C1/both default to `868.950 MHz`, S1 to `868.300 MHz` |
| `diagnostic_mode` | `off` | public | `off`, `low`, `normal`, `debug`, `dev` |
| `log_language` | `en` | public | language of the device log text: `en` or `pl`; only the chosen one is compiled in. MQTT payloads are not affected |
| `highlight_meters` | empty | public | meter IDs for highlighting and statistics in `normal/debug`; **does not filter MQTT** |
| `forward_meters` | empty | public | whitelist of IDs published on `wmbus/<topic_name>/telegram`; a list or `true` to use `highlight_meters`; empty forwards everything. Advanced: your own lambda can replace it while running with `id(<wmbus_radio id>).set_forward_meters("id1,id2")` (empty string = all), e.g. from `mqtt: on_message:`; the change is logged and `<diag>/config` shows it as CHANGED at runtime |
| `publish_rssi` | `false` | public | publish each meter's latest frame RSSI on `wmbus/<topic_name>/rssi/<meter_id>`; see below |
| `repeater` | `false` | public | radio front end only: no MQTT at all (no topics, no buffer, no outage statistics), frames leave only through `on_frame` (e.g. ESP-NOW to a bridge board, ready setup in [`examples/repeater-espnow`](../examples/repeater-espnow/README.md)); the YAML may then omit `mqtt:` |
| `spectrum_scanner` | `false` | public | LR1121, SX1262 and CC1101: the board sweeps the 868 MHz band on request from the add-on's Spectrum analyzer tab; see [Spectrum scanner](#spectrum-scanner) |
| `receiver_task_stack_size` | `3072` | advanced | separate RX task stack size; range `2048..16384` |
| `listen_mode_filter_after_parse` | `false` | experimental | more aggressive filtering after parsing; evaluate per meter, not just by the global drop percentage |
| `use_noise_floor_threshold` | `false` | experimental | derive the weak-start abort threshold from the MEASURED noise floor instead of the average of successful receptions; `noise_floor_dbm` is always measured, this option only uses it |
| `noise_floor_margin_db` | `6` | experimental | required start level above the noise floor in dB (0–30); only applies with `use_noise_floor_threshold: true` |
| `highlight_ansi` | `false` | public | ANSI colours for highlighted meters in the log |
| `highlight_tag` | `wmbus_user` | public | log tag for highlighted meters |
| `highlight_prefix` | `"★ "` | public | prefix of a highlighted meter's log line |
| `allow_untested_framework` | `false` | safety gate | required to build with the `arduino` framework; compilation otherwise stops |
| `mark_as_handled` | `false` | public | option inside `on_frame:`; counts the frame as handled in the log; does **not** stop the MQTT publish (use `repeater` or `forward_meters`) |

## Listen modes and frequency

| Mode | Meaning | Default frequency | Notes |
|---|---|---:|---|
| `t1` | T1 only | `868.950 MHz` | standard mode for many meters |
| `c1` | C1 only | `868.950 MHz` | separate C1 reception |
| `both` | T1/C1 only | `868.950 MHz` | does not include S1 |
| `s1` | S1 only | `868.300 MHz` | experimental diagnostic/compatibility mode |

`frequency:` is an optional override. If omitted, the component selects the default for the mode. An override for S1 testing:

```yaml
wmbus_radio:
  listen_mode: s1
  frequency: 868.36
```

A valid S1 telegram is published on `wmbus/<topic_name>/telegram` just like valid T1/C1 telegrams. This does not mean the ESP decodes meter values; the backend, such as `wmbusmeters`, still does that.

## Radio-specific options

| Option | Radio | Default | Status | Description |
|---|---|---:|---|---|
| `has_tcxo` | `SX1262` | `false` | public | enable on SX1262 boards with a TCXO; omitting it may leave the radio active but receiving no frames |
| `dio2_rf_switch` | `SX1262` | `true` | public | control the RF switch through DIO2 |
| `rx_gain` | `SX1262` | `boosted` | public | `boosted` or `power_saving` |
| `long_gfsk_packets` | `SX1262` | `false` | public | for long T1 frames; disabling it may truncate/drop them. When a meter in range needs it, the board says so: a warning in the log and the `ENABLE_LONG_GFSK_PACKETS` suggestion, after the same over-long T1 frame has arrived twice |
| `sx1262_rx_bandwidth` | `SX1262` | `234khz` | public | `234khz` (default since 2026-11-15, measured better than 312 kHz for T1 and C1), `312khz` (the inherited value, default before), `156khz`. Applies to `listen_mode: t1`, `both` **and `c1`**; ignored by `s1`, whose measured 234.3 kHz setting is fixed. `c1` was pinned to 234.3 kHz before 2026-09-25, a value only ever measured for S1 |
| `fem_ctrl_pin`, `fem_en_pin`, `fem_pa_pin` | `SX1262` | none | board-specific | external RF front-end pins, e.g. Heltec V4 |
| `rf_sw_pin` | `SX1262` | none | board-specific | module RF-switch gate; required on XIAO ESP32-S3 + Wio-SX1262 (`GPIO38`), otherwise sensitivity is about 30 dB lower |
| `cc1101_rx_bandwidth` | `CC1101` | `232khz` | public | T1/C1 receive filter: `232khz` (default since 2026-11-16, measured better than 325 kHz near the threshold, nothing lost on strong frames), `325khz` (TI AN067, also covers meters with an extreme frequency offset), `270khz`. YAML only. |
| `sx1276_busy_ether_mode` | `SX1276` | `normal` | public | `normal`, `aggressive`, `adaptive`; increase only for **measured** overload (`fifo_overrun`/`truncated` > 0); `adaptive` aborts weak starts and costs about 12 dB of sensitivity |
| `tcxo_pin` | `SX1276` | none | board-specific | optional TCXO-enable pin, driven HIGH before SX1276 initialization |
| `busy_pin` | `SX1262`, `LR1121` | required | public | BUSY line; without it the driver cannot distinguish “not ready yet” from a response. The build stops without it on `LR1121`; on `SX1262` it is not enforced, but without it the driver does not wait for the chip, so always connect it |
| `rf_switch` | `SX1262` | none | board-specific | force RF-switch state; use only when required by the board documentation |
| `clear_device_errors_on_boot` | `SX1262` | `false` | advanced | clear device errors at startup; **recommended on TCXO boards**, where `XOSC_START_ERR` otherwise stays set and conveys no useful information |
| `publish_dev_err_after_clear` | `SX1262` | `false` | advanced | publish errors read back after clearing; the only way to see them on a node receiving no frames |
| `cc1101_allow_experimental` | `CC1101` | `false` | safety gate | required to start CC1101 |
| `cc1101_carrier_sense` | `CC1101` | `true` | advanced | T1/C1 sync only counts with carrier sense; `false` was measured harmful (noise syncs) and is YAML only. Measurements: [CC1101 RX bench](dev/CC1101_RX_BENCH.md) |
| `cc1101_sync_15_16` | `CC1101` | `false` | advanced | T1/C1 sync word: `false` = 16 of 16 bits must match, `true` = 15 of 16; carrier sense stays on either way. S1 always uses 15/16 |
| `cc1101_rx_state_wait` | `CC1101` | `false` | advanced | on RX restart, wait for the chip to confirm IDLE and then RX instead of sending the strobes blind |
| `cc1101_idle_rx_refresh` | `CC1101` | `false` | advanced | re-arm RX about every 50 ms while idle; helps one or a few meters with long quiet gaps, costs 2–3 points on strong frames with hundreds of meters |
| `gdo0_pin`, `gdo2_pin` | `CC1101` | required | public | dual IRQ; single-IRQ CC1101 is unsupported |
| `spi_data_rate` | all | `2000000` (2 MHz) | advanced | SPI clock for **this device**, not the whole bus. Lower it before suspecting the chip: a module on jumper wires can lose bits at 2 MHz even with a healthy 3.3 V supply. Registers may read as defaults and the radio may appear misconfigured. Check `reg_write_retries` in `CC1101 debug status`: a value above zero shows failed write-back verification |
| `lr1121_allow_experimental` | `LR1121` | `false` | safety gate | required to start LR1121 |
| `sx1262_tcxo_startup_ms` | `SX1262` | `1` | public | 1-20 ms the chip waits for the TCXO each time it powers it through DIO3 (only with `has_tcxo: true`). Fixed at 1 ms before 2026-09-28; Heltec's own driver uses 5 on the V4 |
| `sx1262_stream_poll_ms` | `SX1262` | `15` | bench | only with `long_gfsk_packets: true`: how often (ms, `0`–`15`) the long-frame path reads the radio's RX pointer. `0` is the old tight loop, which lost weak frames because of SPI traffic during reception; `15` got them back (measured 2026-10-12…16) |
| `sx1262_stream_quiet_ms` | `SX1262` | `0` | bench | only with `long_gfsk_packets: true`: keep SPI off the radio for the first N ms (`0`–`12`) after the sync word; open bench question, `0` keeps today's behaviour |
| `sx1262_force_long_stream` | `SX1262` | `false` | bench | only with `long_gfsk_packets: true`: send every frame down the long-frame path, for benches without long frames |
| `sx1262_regulator` | `SX1262` | `ldo` | bench | chip power regulator: `ldo` (reset default, sends nothing) or `dcdc`. Measured 2026-10-19: no difference in reception |
| `tcxo_voltage` | `LR1121`, `SX1262` | `3.0v` | public | module TCXO voltage; SX1262 DIO3 is a regulated output, so the wrong voltage is a real TCXO risk |
| `tcxo_startup_ticks` | `LR1121` | `3000` | advanced | TCXO startup delay in 32.768 kHz ticks (~91.6 ms) |
| `rx_bandwidth` | `LR1121` | `234300` | advanced | RX bandwidth in Hz |
| `min_preamble_bits` | `SX1262`, `SX1276`, `LR1121` | `16` | advanced | preamble bits required before reception starts. **Maximum 16 for `listen_mode: t1` and `both`**: the T1 preamble is shorter than 24 bits, so `24`/`32` decode no frames (measured: 184 triggers, 0 frames) and fail validation. `8` works but costs about 16% of meters heard. SX1276 has no `32` setting. This is not the transmitted preamble length, a separate `SetPacketParams` field not exposed in YAML |
| `payload_length` | `LR1121` | `255` | advanced | fixed capture length; the host trims the telegram using the decoded L-field. This is the ceiling a frame is cut at unless `lr1121_auto_length` is on |
| `lr1121_auto_length` | `LR1121` | `false` | advanced | read each frame's own L-field while it is still arriving and stop the capture at its real length, instead of at `payload_length`. Lifts the 255-byte ceiling: measured at 326 raw bytes in T1, 434 in S1 and 219 in C1 from one frame. Requires `lr1121_sync_probe` and `lr1121_drain`, and is refused alongside `lr1121_expected_len_override`. Off by default because it writes an undocumented register verified against one radio firmware |
| `rx_boosted` | `LR1121` | `true` | advanced | +2 dB sensitivity at a cost of about 2 mA |
| `bitrate` | `LR1121` | `100000` | advanced | GFSK bitrate |
| `deviation` | `LR1121` | `50000` | advanced | GFSK deviation |

`tcxo_pin` is SX1276-only. Use `has_tcxo` for SX1262.

`rf_sw_pin` and `dio2_rf_switch` serve different purposes. DIO2 selects the TX/RX direction inside the chip; `rf_sw_pin` opens the module's RF-switch gate, allowing the antenna path to conduct. Boards that require it need both options.

`wmbus_radio` does not guess board wiring. TCXO, RF-switch and FEM options must follow the board schematic or manufacturer documentation.

## MQTT topics

Prefer `topic_name`.

| Topic | Source | Notes |
|---|---|---|
| `wmbus/<topic_name>/telegram` | every valid frame (or only `forward_meters`) | main output for the bridge/wmbusmeters |
| `wmbus/<topic_name>/rx` | the same valid frame as `telegram` | structured reception metadata; default QoS 1, no retain |
| `wmbus/<topic_name>/diag` | drop/rx_path events and a copy of the boot event | diagnostic root, no retain |
| `wmbus/<topic_name>/diag/summary` | every `diagnostic_summary_interval` | global summary |
| `wmbus/<topic_name>/diag/summary_15min` | every 15 minutes | `normal` and above |
| `wmbus/<topic_name>/diag/summary_60min` | every 60 minutes | `dev` only, unless legacy flags override it |
| `wmbus/<topic_name>/diag/meter_snapshot` | meter snapshot | `normal` and above with `highlight_meters`; all meters in `dev` |
| `wmbus/<topic_name>/diag/boot` | once after startup | `retain=true`; also copied to root `diag` without retain |
| `wmbus/<topic_name>/diag/config` | once after startup | `retain=true`; effective configuration snapshot (`{radio, lines[]}`), used by the add-on's board tiles. Published with any `diagnostic_mode`, also `off` |
| `wmbus/<topic_name>/diag/settings` | once after startup | `retain=true`; settings the add-on may change without compiling (`{v, radio, listen_mode{value, source, yaml, options, unsupported, weak}, <key>{value, source, yaml, options}...}`). Published with any `diagnostic_mode`, also `off` |
| `wmbus/<topic_name>/set/<key>` | subscribed | `listen_mode` (`t1`, `c1`, `both`, `s1`), `diagnostic_mode` (`off`, `low`, `normal`, `debug`), `publish_rssi` (`true`, `false`), on SX1262 `rx_gain` (`boosted`, `power_saving`) and `long_gfsk_packets` (`true`, `false`), on SX1276 `sx1276_busy_ether_mode` (`normal`, `aggressive`, `adaptive`); or `yaml`. Stored in flash, then the board restarts. A stored value wins over YAML until `yaml` is sent (or the YAML value itself) |
| `wmbus/<topic_name>/diag/suggestion` | detected RF anomaly | diagnostic suggestions |
| `wmbus/<topic_name>/diag/busy_ether_changed` | busy-ether state transition | SX1276 with `adaptive` |
| `wmbus/<topic_name>/rssi/<meter_id>` | frame with a real RSSI measurement | only with `publish_rssi: true`; `retain=true` |
| `wmbus/<topic_name>/spectrum/cmd` | subscribed | only with `spectrum_scanner: true`; start or stop a sweep, see [Spectrum scanner](#spectrum-scanner) |
| `wmbus/<topic_name>/spectrum/state` | after startup, on every change, every 10 s while scanning | `retain=true`; with `spectrum_scanner: true`, and once with `available: false` on an LR1121, SX1262 or CC1101 built without it |
| `wmbus/<topic_name>/spectrum` | while scanning, after the first whole sweep that ends at least 250 ms after the previous message | levels of the sweeps since the previous message |

### Structured RX metadata

Every telegram admitted by `forward_meters` has a companion JSON message on
`wmbus/<topic_name>/rx`. It does not replace the HEX on `telegram` or contain
decoded meter values. The ESP still only receives and validates RF frames;
database storage belongs to the backend.

Schema 1 contains:

- `boot_id` — identifier of the current ESP boot;
- `seq` — an increasing valid-frame sequence number shared by the source;
- `rx_task_wakeup_us` — `esp_timer` uptime sampled when the RX task wakes after
  the IRQ; not the transmission start or the precise `RX_DONE` instant;
- `meter_id`, `mode` (`T1`, `C1` or `S1`) and `rssi_dbm` (`null` if the
  driver provided no real measurement);
- `received_at` — RECEPTION time in ISO-8601 UTC with milliseconds; absent
  until the board clock is set, such as after reboot before SNTP responds;
- `frame_crc32` — IEEE CRC32 of the final normalized frame bytes published as HEX;
- `frame_length` — the number of those bytes.

`/rx` defaults to QoS 1 (`rx_qos`) and uses `retain=false`. `seq` also increases
for valid frames received while MQTT is disconnected, so the next published
message may reveal a gap. A gap indicates missing events along the
ESP→broker→subscriber path, but alone does not identify which segment lost them.
A new `boot_id` starts a new sequence domain.

Legacy/manual overrides:

| Option | Status | Notes |
|---|---|---|
| `telegram_topic` | legacy | manual override; prefer `topic_name` |
| `diagnostic_topic` | legacy | manual override; prefer `topic_name` |

## Forwarding whitelist

`forward_meters` restricts what reaches `wmbus/<topic_name>/telegram`. A common
use is hearing dozens of neighbours' meters but forwarding only your own.

```yaml
wmbus_radio:
  forward_meters:
    - 44332211
    - 77665544
```

If those meters are already in `highlight_meters`, use `true` to reuse the list:

```yaml
wmbus_radio:
  highlight_meters:
    - 44332211
    - 77665544
  forward_meters: true
```

- Empty (default) or `false` preserves the previous behaviour: forward everything.
- `forward_meters: true` with empty `highlight_meters` **does not** silence the
  stream: the filter stays disabled and a startup warning is logged.
- Enter IDs exactly as the log shows them, using the same notation as `highlight_meters`:
  - `id:44332211` → `- 44332211` (BCD meter, decimal notation),
  - `id:417F0666` → `- "0x417F0666"` (non-BCD meter, e.g. Diehl/IZAR).
- **Quote hexadecimal entries.** Otherwise YAML converts `0x417F0666` to
  `1098843750`, which would enter the decimal list and never match. Validation
  detects this and reports an error with guidance instead of silently ignoring it.
- No knowledge of the meter type is needed: a non-BCD A-field always contains
  A–F, whereas a BCD ID never does. Digits alone mean decimal; letters mean raw.
- The `0x` form also works for BCD meters (`"0x00088888"` = `88888`), because
  every meter has a raw representation.
- At startup the log shows parsed IDs and whether they came from
  `highlight_meters`; `dump_config()` also shows `Forward whitelist:`.
- Filtering runs **after** decoding and DLL CRC verification, using parser-validated IDs.
- Diagnostics still count **all** RF traffic: summaries and RSSI statistics are
  updated before publishing. Only the forwarded RAW stream is restricted.
- `target_meter_id` has its own topic and is **not** subject to this whitelist.

## Per-meter RSSI

`publish_rssi` (default `false`) publishes the signal strength of **each meter's
latest frame**, separately for each board:

```yaml
wmbus_radio:
  publish_rssi: true
```

```text
wmbus/<topic_name>/rssi/<meter_id>    payload: -52
```

- The payload is an integer in dBm, without JSON; `retain=true`.
- Only frames with a **real measurement** are published. If the driver did not
  latch RSSI for that frame, nothing is sent: no `0`, `1` or `-127` sentinel
  that a consumer could mistake for a reading.
- The value is measured during reception (SX1276 at the first byte,
  SX1262/LR1121 at the sync word, CC1101 during readout), not a window average
  or noise measurement after reception.
- The `forward_meters` whitelist applies just as it does to telegrams:
  a frame excluded from `telegram` also has no RSSI publication.
- In the **wMBus MQTT Bridge** add-on, each board provides its own
  `signal_strength` entity for a meter, allowing receiver comparisons.

**What RSSI cannot tell you.** It describes only frames that **arrived and
decoded**. A marginal meter with one frame in ten getting through can appear
to have better RSSI than a stable neighbour: only its best attempts enter the
statistics. Use 15/60-minute reception statistics to judge whether a meter
is getting through, rather than RSSI alone.

## Spectrum scanner

`spectrum_scanner` (default `false`, **LR1121, SX1262 and CC1101**) lets the Home
Assistant add-on's **Spectrum analyzer** tab sweep the 868 MHz band through this
board. It shows which frequencies are busy, so a meter that sends off its
channel (outside what a normal receiver hears) can be found and given a
`frequency:` of its own.

```yaml
wmbus_radio:
  radio_type: SX1262  # or LR1121, CC1101
  spectrum_scanner: true
```

- Nothing changes until the add-on sends a start: the board receives frames as usual.
- **During a scan this board receives no frames.** It stops after the requested
  time (10–900 s) or a stop, and goes back to reception by itself, with the same
  settings as at startup. A restart during a scan also ends it.
- The sweep: filter 29.3 kHz (CC1101: 58 kHz), any range within 863–870 MHz, at most 201 points.
  The board publishes only whole sweeps: after the first one that ends at least
  250 ms after the previous message. It gives, for every point, the highest level
  and the mean (in mW) since then. Measured on the LR1121 with 101 points: 205 ms
  per sweep, so a message with two sweeps about every 410 ms. The SX1262 takes
  about the same, 203 ms. The log line at the end of a scan gives the time.
- Needs `busy_pin`, except on the CC1101, which has no such pin. Not with
  `repeater: true` (the scanner needs MQTT), not on SX1276.
- **CC1101**: its narrowest filter is 58 kHz, twice as wide, so transmitters look
  wider, two that are close together merge, and the noise is about 3 dB higher.
  By the TI documents one point takes about 2 ms, as on the other two; on a board
  only the whole scan was checked, not the time per point. A strong transmitter can also show a weaker copy of itself
  about 0.3 MHz away (the mirror channel of the receiver, about 31 dB down in the
  datasheet). In the first scan on a board (2026-12-22) the noise floor was about
  −107 dBm and no such copies showed up.

Topics (`<t>` = `topic_name`):

```text
wmbus/<t>/spectrum/cmd     {"action":"start","f_start_khz":868000,"f_stop_khz":869000,"step_khz":10,"duration_s":300}
                           {"action":"stop"}
wmbus/<t>/spectrum/state   retained: {"available":true,"state":"idle|scanning","f_start_khz":...,
                           "f_stop_khz":...,"step_khz":...,"bw_hz":29300,"left_s":...,"error":null}
wmbus/<t>/spectrum         {"t":<epoch s>,"ms":<0-999>,"seq":<frame no.>,"f0_khz":868000,"step_khz":10,"n":101,"sweeps":8,
                           "max":"<base64>","avg":"<base64>"}  one byte per point = dBm + 160
```

A command outside the limits is refused and the reason goes to `error` in the state.

## Advanced/development-only

| Option | Default | Status | Description |
|---|---:|---|---|
| `target_meter_id` | `""` | advanced | separate forwarding of one meter |
| `target_topic` | `""` | advanced | topic for `target_meter_id` |
| `target_log` | `true` | advanced | log target-meter matches |
| `publish_radio_raw` | `false` | dev-only | raw radio tap on the fixed `wmbus_bridge/raw` topic; different from a normal telegram |
| `diagnostic_publish_suggestion` | from `diagnostic_mode` preset | advanced | publish `suggestion` events, throttled to one per hour per code; explicit `true`/`false` overrides the preset |

## Deprecated diagnostic aliases

`medium` → `normal`

`full` / `raw` → `dev`

Legacy `diagnostic_publish_*` flags remain for compatibility and exceptional tests.
