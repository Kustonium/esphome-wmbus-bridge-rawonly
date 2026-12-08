# Diagnostics

[Polska wersja](DIAGNOSTIC_PL.md)

## MQTT topics

With:

```yaml
esphome:
  name: xiao-s3

wmbus_radio:
  diagnostic_mode: normal
```

the component generates:

```text
wmbus/xiao-s3/telegram
wmbus/xiao-s3/diag/summary
wmbus/xiao-s3/diag/summary_15min
wmbus/xiao-s3/diag/meter_snapshot
wmbus/xiao-s3/diag/boot
wmbus/xiao-s3/diag/config              # retain=true; effective YAML this boot
```

Use `topic_name` to override only the device part:

```yaml
topic_name: "xiao_s3"
```

Do not include `wmbus/` in `topic_name`.

Legacy `telegram_topic` and `diagnostic_topic` still work, but they are manual overrides and produce a bilingual warning.

## Diagnostic modes

| Mode | MQTT output |
|---|---|
| `off` | no MQTT diagnostics |
| `low` | global summary + hint |
| `normal` | global summary + 15-min summary + meter snapshot for `highlight_meters` + suggestions |
| `debug` | `normal` + drop/RX-path events, limited to `highlight_meters` |
| `dev` | full developer diagnostics: raw/debug payloads, events for every meter, 60-min summary, statistics for all meters |

Deprecated aliases:
- `medium` -> `normal`
- `full` -> `dev`
- `raw` -> `dev`

## Recommended normal diagnostics

```yaml
diagnostic_mode: normal
highlight_meters:
  - "00088888"
  - "03500001"
```

This publishes:

```text
wmbus/<topic_name>/diag/meter_snapshot
```

and tracks per-meter windows for the IDs from `highlight_meters`.

## Event filtering

New clear name:

```yaml
diagnostic_events_highlight_only: true
```

This limits detailed diagnostic events to meters from `highlight_meters`.

Deprecated old name:

```yaml
diagnostic_publish_highlight_only: true
```

It still works, but it is confusing and will produce a warning. It does **not** enable per-meter statistics.

## Per-meter statistics

Recommended:

```yaml
diagnostic_mode: normal
highlight_meters:
  - "00088888"
```

Advanced:

```yaml
diagnostic_meter_stats: highlighted
```

or:

```yaml
diagnostic_meter_stats: all
```

`all` tracks every decoded meter ID and should be used only for development or controlled tests.

## `summary`

Main topic:

```text
wmbus/<topic_name>/diag/summary
```

Important fields:
- `total` — candidates processed by the validated frame path,
- `ok` — valid frames,
- `dropped` — rejected frames,
- `crc_failed` — DLL CRC failures,
- `drop_pct` — global percentage, useful but not decisive,
- `dropped_by_reason`,
- `dropped_by_stage`,
- `rx_path`,
- `hint_code`,
- `busy_ether_state`.

For SX1262, CC1101 and LR1121:

```json
"busy_ether_state": "n/a"
```

SX1276 may report `normal`, `aggressive`, `adaptive_active` or `adaptive_passive`.

## `hint_code`: what the board thinks is wrong

Every `summary` (and `summary_15min`, `summary_60min`) carries one `hint_code`
with `hint_en`/`hint_pl`. The same code goes to the log as `DIAG hint:`. It is
computed from that summary's window only (60 s for `summary`), so one window
with a few bad frames can show a code that the next window does not.

The rows below are checked **from the top, and the first match wins**. Two
front-end checks run last and **replace** whatever the list chose. Thresholds
are taken from `components/wmbus_radio/diagnostics.cpp`.

Terms: `total` = frames that reached parsing, `ok` = decoded, `drop_pct` =
`dropped / total`. "Drop RSSI" and "OK RSSI" are the average RSSI of dropped and
of decoded frames in the window; the `C1_`, `S1_`, `T1_` rows use the averages
of that mode only.

| `hint_code` | when (from code) | what it usually means | what to do | where |
|---|---|---|---|---|
| `NO_DATA` | `total` = 0 and `irq_fired` = 0 | the receiver never triggered | check antenna, frequency, wiring | any chip, any mode |
| `RX_NO_MATCH` | `total` = 0, `irq_fired` > 0 | something transmits, nothing passes the filter | check `listen_mode`, `min_preamble_bits`, the meter's mode | any |
| `C1_WEAK_SIGNAL` | C1 frames, none decoded, all failed DLL CRC; C1 drop RSSI ≤ −95 dBm | C1 too weak | better antenna or placement | `c1`, `both` |
| `C1_INTERFERENCE_OR_RX` | as above, but C1 drop RSSI > −95 dBm | C1 heard well enough and still all corrupt: interference or receiver settings | look for a new 868 MHz source near the board, compare with a second receiver ([scenario 20](TROUBLESHOOTING.md#20-suddenly-almost-every-c1-frame-fails-crc-on-every-meter-at-once-advanced)) | `c1`, `both` |
| `C1_OVERLOAD_OR_MULTIPATH` | ≥ 3 C1 CRC failures and ≥ 5 % of C1 frames; C1 OK RSSI ≥ −65, C1 drop RSSI ≥ −80 | strong C1 still corrupt: overload or multipath | move the antenna 0.5–2 m, turn it, attenuate, remove an amplifier | `c1`, `both` |
| `S1_WEAK_SIGNAL` | S1 frames, none decoded, all failed CRC; S1 drop RSSI ≤ −95 dBm | S1 too weak | better antenna or placement | `s1` |
| `S1_INTERFERENCE_OR_RX` | as above, S1 drop RSSI > −95 dBm | interference or receiver settings | as for `C1_INTERFERENCE_OR_RX` | `s1` |
| `S1_MANCHESTER_ERRORS` | ≥ 20 % of S1 frames dropped at the Manchester stage | collisions, interference, or not locked to the 32.768 kbps S-mode timing | see [scenario 10](TROUBLESHOOTING.md#10-s1-mode-receives-nothing) | `s1` |
| `S1_OVERLOAD_OR_MULTIPATH` | any S1 CRC failure; S1 OK RSSI ≥ −65, S1 drop RSSI ≥ −80 | strong S1 still corrupt | move or turn the antenna, attenuate | `s1` |
| `T1_OVERLOAD_OR_MULTIPATH` | any T1 CRC failure; T1 OK RSSI ≥ −65, T1 drop RSSI ≥ −80 | strong T1 still corrupt | move or turn the antenna, attenuate, remove an amplifier | `t1`, `both` |
| `SX1276_BUSY_ETHER` | SX1276; `drop_pct` ≥ 40, drop RSSI ≤ −90, OK RSSI ≥ −82, gap ≥ 10 dB; and `false_start_like` ≥ 40 or `raw_drain_attempted` ≥ 20 or a FIFO overrun | dense ether: many distant or overlapping meters, not a bad antenna | see [scenario 8](TROUBLESHOOTING.md#8-which-sx1276_busy_ether_mode-should-i-use-advanced) | SX1276 |
| `BUSY_ETHER_WEAK_TRASH` | `drop_pct` ≥ 40, drop RSSI ≤ −90, OK RSSI ≥ −82, gap ≥ 10 dB | as above, other chips: the drops are distant neighbours | usually nothing; check that your own meters are decoded | any chip |
| `WEAK_SIGNAL` | `drop_pct` ≥ 60, drop RSSI ≤ −92, and nothing decoded or OK RSSI ≤ −86 | everything is weak | better antenna or placement | any |
| `T1_SYMBOL_ERRORS` | ≥ 200 T1 symbols and ≥ 5 % invalid 3-of-6 | collisions, interference, bit errors | check RF noise sources, compare with a second receiver | `t1`, `both` |
| `T1_BITFLIPS` | T1 CRC failures ≥ 10 % of T1 frames, invalid symbols < 2 % | frames decode but single bits are wrong | look for intermittent interference near the board | `t1`, `both` |
| `SX1276_RX_NOISY` | SX1276; `drop_pct` ≥ 20, and `preamble_read_failed` ≥ 20 or `payload_size_unknown` ≥ 10 | many false or unreadable starts | see [scenario 4](TROUBLESHOOTING.md#4-many-false_start_like-probe_start_aborted-or-preamble_read_failed-advanced) | SX1276 |
| `GOOD` | something decoded, `drop_pct` ≤ 10 | stable link | nothing | any |
| `ALL_DROPPED` | frames reached parsing, none decoded, no row above matched | wrong `listen_mode`, or too weak, or colliding | check `listen_mode` against what the meters send | any |
| `OK` | none of the above | no known pattern | read the counters ([scenario 1](TROUBLESHOOTING.md#1-summary-looks-good-but-the-meter-is-still-missing-packets-advanced)) | any |

Checked last; when one matches, it replaces the code above:

| `hint_code` | when (from code) | what it usually means | what to do | where |
|---|---|---|---|---|
| `SIGNAL_TOO_STRONG` | the strongest frame in the window arrived above −20 dBm (has priority) | the front end saturates; frames of this and other meters get lost | move the board a few metres away, aim for about −30 to −60 dBm; the hint names the meter | any; boards with an LNA (Heltec V4) read about 10 dB high |
| `RX_READ_FAILURES` | failed reads ≥ 5 and more than decoded frames; failed reads = `payload_read_failed` + `irq_start.no_data` (the latter not counted on the SX1276) | frames start but are never read to the end: interference near the board or a transmitter too close | look for power supplies, chargers, PCs, LED drivers near the board; with `long_gfsk_packets: true` compare with `false` | any |

`drop_pct` alone can mislead (see `irq_fired` below), so a code is a pointer to
the counters, not a verdict.

## `meter_snapshot`

Main topic:

```text
wmbus/<topic_name>/diag/meter_snapshot
```

This is the best metric for A/B tests.

Compare:
- `count_window`,
- `win_avg_interval_s`,
- `win_interval_n`.

Do not judge RF changes only by global `drop_pct`. A more aggressive mode can increase `drop_pct` but still recover more frames for meters that matter.

### RSSI fields

`last_rssi` is the level of the most recent frame whose signal could actually be measured. `win_avg_rssi` is the average over the window.

Only frames carrying a real measurement are averaged. A frame for which the radio returned no level is reported as **-127 dBm** ("not measured") and is **kept out of the averages** - otherwise it would drag the statistic down with a value that is not a signal strength. For the same reason `last_rssi` keeps the previous measured reading instead of flipping to the sentinel.

What this means when reading a snapshot:

- `win_avg_rssi: 0` means **no measured samples in the window**, not 0 dBm. The window can still contain frames - packet counters advance independently of the measurement.
- `last_rssi: 0` on a meter that has just appeared means the same: none of its frames carried a measurement yet.
- Treat `-126` and `-127` as no data. The component's own RF heuristics skip them too.

The distribution of these values across meters is a diagnostic tool in its own right - see TROUBLESHOOTING, the section on a narrow RSSI band.

These fields live inside the diagnostic payloads and therefore require a diagnostic mode. `publish_rssi` is a separate, independent option: it publishes the level of each meter's last frame to `wmbus/<topic_name>/rssi/<meter_id>` regardless of `diagnostic_mode`, as a plain integer, and stays silent for frames with no measurement instead of sending a sentinel. Use the diagnostic fields to read the RF picture of the board; use `publish_rssi` to get one signal-strength entity per meter and per board in Home Assistant. See CONFIG_REFERENCE_MINIMAL for the full description.

## `listen_mode_filter_after_parse`

Default:

```yaml
listen_mode_filter_after_parse: false
```

Conservative mode. Recommended when meters are nearby and stable.

Experimental:

```yaml
listen_mode_filter_after_parse: true
```

May help for distant meters, walls or partially lost frames. Usually increases:
- `false_start_like`,
- `payload_size_unknown`,
- `t1_decode3of6`.

Judge it by `meter_snapshot`, not by summary alone.

## Receiver triggers: `irq_fired`

`irq_fired` counts the data interrupt itself, before any parsing. It is the
only counter that separates "never heard anything" from "heard it and lost it
downstream", and without it `drop_pct` is misleading: a frame the radio never
attempted is not counted as dropped, so the ratio *improves* as reception gets
worse.

Measured across five boards in one window: the board with the worst conversion
(`total / irq_fired` = 11%) heard the most meters, and the board with the
lowest `drop_pct` (8%) delivered half of what the board with the highest (21%)
did. **Read `irq_fired` next to `dropped`, never `drop_pct` alone.**

It also splits the "no frames" hint in two (all codes:
[`hint_code`](#hint_code-what-the-board-thinks-is-wrong)):

| hint | meaning |
|---|---|
| `NO_DATA` | no triggers at all - antenna, frequency or wiring |
| `RX_NO_MATCH` | triggers but no frames - something IS transmitting; check `listen_mode`, `min_preamble_bits` and the meter's mode |
| `SIGNAL_TOO_STRONG` | a frame in the window arrived above -20 dBm; the front end saturates - move the board a few metres away (the hint names the meter) |
| `RX_READ_FAILURES` | at least 5 reads failed and more than decoded (on the SX1262, LR1121 and CC1101 including interrupts that delivered no bytes, `irq_start.no_data`) - frames start but never finish; interference near the board or a transmitter too close. These never reach a CRC check, so the CRC-based hints cannot report them |

### What each trigger started on: `irq_start`

`rx_path.irq_start` (and, at `diagnostic_mode: dev`, the `irq_start:` log line) splits
`irq_fired` by the first bytes the radio delivered after the sync word, before
any decoding. The six add up to `irq_fired`:

| field | first bytes | meaning |
|---|---|---|
| `t1` | anything but `0x54` | read as a T1 (3-of-6) start |
| `c1a` | `0x54 0xCD` | C-mode, frame format A |
| `c1b` | `0x54 0x3D` | C-mode, frame format B |
| `c_other` | `0x54`, then anything else | C-mode prefix with an unknown format byte |
| `s1` | - | `listen_mode: s1` (Manchester, not classified early) |
| `no_data` | - | interrupt, but too few bytes arrived to classify |

The sync word alone cannot tell T1 from C1: both share `0x543D`. So a
`listen_mode: c1` receiver whose triggers are all `t1` is catching T1 traffic
(or noise), not C1 it fails to decode; one with `c1a`/`c1b` triggers and no
frames is hearing C1 and losing it downstream. In `listen_mode: t1` the reverse
holds: `c1a`/`c1b` triggers mean a C1 meter is in range.

### Stale wakeups: `stale_wakeups_cleared`

`rx_path.stale_wakeups_cleared` counts interrupt notifications that were still
pending when the receiver was about to be armed again - left over from the
previous arm, whose data is already gone. They are discarded before arming.
Before 2026-09-28 they were not: the next wait returned at once, counted an
`irq_fired` and read an empty FIFO, so they showed up as `irq_start.no_data`.
They are **not** part of `irq_fired`. The counter adds one per re-arm that
found anything pending - one false wakeup prevented - not the number of
notifications: those collapse into a single wakeup, and an SX1276 leaves
hundreds a minute (one per DIO edge during a frame). An occasional one is
normal; a steady stream next to many `no_data` means interrupts keep arriving
after the frame was already handled.

## Legacy detailed options

These still compile for compatibility, but are deprecated/advanced:

```yaml
diagnostic_publish_summary
diagnostic_publish_summary_15min
diagnostic_publish_summary_60min
diagnostic_publish_drop_events
diagnostic_publish_rx_path_events
diagnostic_publish_highlight_only
diagnostic_publish_summary_highlight_meters
diagnostic_publish_raw
diagnostic_verbose
```

Use `diagnostic_mode` presets first.

## Boot sanity reports

Startup logs include radio sanity information before normal troubleshooting starts.

For `SX1262`, the boot sanity report shows the effective YAML values for:

- `has_tcxo`
- `dio2_rf_switch`
- `long_gfsk_packets`
- `rx_gain`

Risky settings are printed as warnings. They do not block startup, because some users intentionally test incomplete or unusual configurations.

For SX1262, two extra YAML options control device-error handling at boot:

- `clear_device_errors_on_boot: true|false` — when `true`, the component issues a Semtech `ClearDeviceErrors` command on startup so latched errors from a previous power cycle do not persist.
- `publish_dev_err_after_clear: true|false` — when `true`, the SX1262 `dev_err` snapshot (before/after the clear) is published once after boot for diagnostics.

For `SX1276`, the boot sanity report shows whether `tcxo_pin` is configured. Missing `tcxo_pin` is OK for normal SX1276 boards. TCXO variants, such as LILYGO T3 V3.0 TCXO OLED LoRa32, require an explicit board-specific pin, for example `tcxo_pin: GPIO12`.

These reports describe the YAML configuration. They do not auto-detect board wiring.

## MQTT availability

MQTT publishing is intentionally separated from radio reception.

If MQTT is unavailable, received frames are still logged locally and MQTT publishing is skipped with a throttled warning. This helps separate RF problems from transport problems.

If you see `Have data` lines locally but nothing reaches the backend, debug MQTT. If you do not see local `Have data` lines, debug RF/board configuration first.

## Boot configuration report

Every boot, and again on the periodic boot-log line, the component prints the
**effective configuration of this board**, one option per line, marked so a
reader can tell a choice from an inheritance:

```text
[I][wmbus] Configuration / konfiguracja (SX1262):
[I][wmbus]   [core]
[I][wmbus]   radio_type: SX1262 (required)
[I][wmbus]   listen_mode: t1 (CHANGED, default: both)
[I][wmbus]   receiver_task_stack_size: 6144 (CHANGED, default: 3072)
[I][wmbus]   [pins]
[I][wmbus]   cs_pin: GPIO41 (set)
[I][wmbus]   rf_sw_pin: GPIO38 (set)
[I][wmbus]   [sx1262]
[I][wmbus]   has_tcxo: true (CHANGED, default: false)
[I][wmbus]   rx_gain: boosted (default)
```

Markers:

| marker | meaning |
|---|---|
| `(required)` | must be given; `radio_type` |
| `(set)` | no schema default exists — a pin, a topic name |
| `(default)` | present, and equal to the schema default |
| `(CHANGED, default: X)` | you set it, and it differs from `X` |
| `not set (default: X)` | absent; `X` applies |
| `(from diagnostic_mode: X)` | not set by you; the value comes from the `diagnostic_mode` preset `X` (the `[diagnostics]` switches such as `diagnostic_verbose`) |

The list is built at compile time from the schema, so a default can never drift
away from what the driver actually uses. Only options that apply to the selected
radio are listed — `has_tcxo` never appears for `CC1101`.

Why it exists: the log used to show a handful of hand-picked checks, so anything
outside that list was invisible and a misconfigured board still looked healthy.
With the report, a support question can be answered from the log alone, and
"I did not change that" becomes checkable.

## Per-radio sanity checks

Beyond the report, each radio logs the checks whose failure is *silent* — the
board initializes, the log looks fine, and reception is bad or absent:

- **SX1262** — `has_tcxo` (a TCXO board without it may receive nothing),
  `dio2_rf_switch`, `long_gfsk_packets` (long T1 frames), `rx_gain`, and
  **`rf_sw_pin`**: required on XIAO ESP32-S3 + Wio-SX1262 (`GPIO38`), and without
  it the board is roughly 30 dB deaf while looking perfectly healthy.
- **SX1276** — `tcxo_pin` (LilyGO T3 V3.0 TCXO uses `GPIO12`).
- **CC1101** — the experimental gate plus `gdo0_pin`/`gdo2_pin`, so dual-IRQ
  wiring is confirmed rather than inferred.
- **LR1121** — `tcxo_voltage`, `tcxo_startup_ticks`, `rx_bandwidth` against the
  required `2*fdev + bitrate`, `payload_length`, `rx_boosted`, and the
  calibration stages behind the known `HF_XOSC_START` transient.

## Hiding meter IDs on screenshots

For a forum post or an issue report, the log can show stand-ins instead of real
meter IDs. Add a switch to the board's YAML:

```yaml
switch:
  - platform: template
    name: "Anonymize"
    optimistic: true
    restore_mode: ALWAYS_OFF
    turn_on_action:
      - lambda: esphome::wmbus_radio::set_log_anonymize(true);
    turn_off_action:
      - lambda: esphome::wmbus_radio::set_log_anonymize(false);
```

Turn it on, take the screenshot, turn it off.

- **Only the log text changes:** `Have data … id:`, `★ [id:…]`, `METER … id=`,
  `TARGET`, `FREQERR`, the buffer's per-meter lists. The raw hex of truncated or
  dropped packets is replaced by `(hidden: anonymize on)`. MQTT, the add-on,
  `on_frame` and anything forwarded keep the real IDs.
- **The stand-in:** every digit of the ID plus the matching digit of today's date
  (UTC, `YYYYMMDD`), modulo 10; hex letters shift within `A`-`F`. On 2026-11-17
  `03528107` becomes `23789214`. On one day the same meter gets the same
  stand-in on every board, so screenshots from two boards still line up.
- **Without a clock** (no `time:` and nothing has set it) IDs show as `????????`,
  never the real value.
- **This is a cover, not encryption.** The method is public; anyone who knows
  the day can undo it. It keeps real IDs off a public page, nothing more.
- Lines printed before the switch was turned on, such as the boot
  configuration report with `highlight_meters`, are not changed.
