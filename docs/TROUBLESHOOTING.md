# Troubleshooting by symptom

[Polska wersja](TROUBLESHOOTING_PL.md)

Start with the table below and find your symptom. Sections marked "advanced" assume you read the
board's diagnostics (described in [`DIAGNOSTIC.md`](DIAGNOSTIC.md)); if you don't, you can skip them.

## Start from the symptom

| What you see | Where to look |
|---|---|
| The board receives nothing: no `Have data` lines in the log | [§12](#12-radio-is-active-but-there-are-no-have-data-lines); LR1121 board: [§16](#16-lr1121-board-looks-dead-or-s1-is-worse-than-expected); S1 mode: [§10](#10-s1-mode-receives-nothing) |
| One meter never shows up, the others do | [One meter never shows up](#one-meter-never-shows-up-the-others-do) |
| A meter comes and goes, or one board hears it and another does not | [§19](#19-a-weak-meter-comes-and-goes-or-one-board-hears-it-and-another-does-not) |
| The meter is in the add-on, but without a value | the meter encrypts, you need the AES key: [quick start, step 4](QUICKSTART.md#4-add-your-meters) |
| The board receives, the add-on sees nothing | [§15](#15-mqtt-is-down-but-radio-should-still-work) |
| Few frames, and all of them at a similar signal level | [§13](#13-frames-arrive-but-few-of-them---and-every-rssi-sits-in-a-narrow-band) |
| A long telegram (e.g. a 3-phase electricity meter) does not come through | [§6](#6-truncated-is-high) |
| The board reboots every 15 minutes | [§17](#17-the-board-reboots-every-15-minutes) |
| `task stack overflow` in the log | [§14](#14-task-stack-overflow-in-logs-xiao-and-similar-boards) |
| The add-on says "no timestamp" | [§18](#18-add-on-says-no-timestamp-for-a-board-that-has-time-configured) |
| Suddenly every C1 frame fails CRC | [§20](#20-suddenly-almost-every-c1-frame-fails-crc-on-every-meter-at-once-advanced) |

## Which chip does my board have

Simplest: find the `radio_type:` line in the board YAML. Or use the table:

| Board | Chip |
|---|---|
| XIAO ESP32-S3 + Wio-SX1262, Heltec WiFi LoRa 32 V3 / V4 / V4-R8, LilyGO T-Beam with SX1262 | `SX1262` |
| Heltec V2, LilyGO T3 | `SX1276` |
| Waveshare ESP32-S3-LR1121 | `LR1121` |
| ESP32 with a CC1101 module | `CC1101` |

## One meter never shows up, the others do

First check whether the board hears it at all: in the add-on, **OPEN WEB UI** → **Received / Search**,
type the meter's display reading into **Filter by value**.

Causes, most common first:

1. **The meter sends in C1 mode and the board listens to T1 only.** True for some meters, e.g. some
   Techem. In the board YAML change `listen_mode: t1` to `listen_mode: both` and **Install** again.
   On `SX1262`, `LR1121` and `SX1276`, `both` no longer costs T1 reception ([§7](#7-both-works-but-t1-got-much-worse-advanced)).
2. **The signal is too weak**, usually a basement or several floors of concrete in the way. Put the
   antenna higher, away from cables, and move it a few centimetres at a time ([§19](#19-a-weak-meter-comes-and-goes-or-one-board-hears-it-and-another-does-not)). If that
   is not enough, a second board closer to the meter: [ESP-NOW bridge](../examples/repeater-espnow/README.md).
3. **The meter is just quiet.** Many meters do not send at night or at weekends, some send rarely.
   Give the board at least a day.
4. **The meter is listed, but without a value:** it encrypts, you need the AES key.

How you know it works: the meter shows up in the **Received** view and keeps coming back.

## Golden rule (advanced)

The items below are the MQTT topics `wmbus/<topic_name>/diag/...` and the `DIAG` lines in the board
log; [`DIAGNOSTIC.md`](DIAGNOSTIC.md) describes them.

Read diagnostics in this order:

1. `boot`
2. `summary`
3. `meter_window`
4. `dropped` / `truncated`
5. `rx_path`
6. `suggestion`
7. `busy_ether_changed`

If you skip `meter_window`, you can fool yourself. If you skip `suggestion` and `busy_ether_changed`, you can also miss what the repo is already telling you about why SX1276 changed behaviour.

## 1. `summary` looks good, but the meter is still missing packets (advanced)

Most likely causes:

- `SX1276` is dropping bad starts before decode,
- busy RF environment,
- `both` scheduling overhead,
- the meter is fast enough that misses are visible only in per-meter statistics.

What to check:

- `meter_window.win_avg_interval_s`
- `meter_window.count_window`
- `summary.total` vs your expected meter interval
- whether you are using `listen_mode: both`

Practical conclusion:

A clean `summary` does **not** prove good real reception. Trust `meter_window` first.

## 2. `drop_pct` is low, but real results are bad (advanced)

Most likely on `SX1276` with `adaptive`.

What it usually means:

- losses happen before decode,
- rejected starts never entered `summary.total`,
- the radio is cleaner on paper than in reality.

What to do:

- look at `meter_window`,
- compare with `listen_mode: t1` instead of `both`,
- keep `sx1276_busy_ether_mode` at the default `normal`; `adaptive` only for measured overload ([§8](#8-which-sx1276_busy_ether_mode-should-i-use-advanced)).

## 3. `meter_window.win_avg_interval_s` is much larger than expected (advanced)

This is one of the strongest signs of real packet loss.

Example:

- meter should transmit every `30 s`,
- `win_avg_interval_s` is around `90 s`.

That means you are receiving only about one third of expected packets.

Most likely causes:

- frequent collisions,
- busy RF,
- `both` overhead,
- `SX1276` limit under time pressure.

## 4. Many `false_start_like`, `probe_start_aborted`, or `preamble_read_failed` (advanced)

Most likely causes:

- busy ether,
- weak overlapping traffic,
- distant meters,
- apartment-block noise,
- `SX1276` working close to its practical limit.

What to do:

- on `SX1276`, start with `adaptive`,
- avoid `both` unless necessary,
- focus on `meter_window` for highlighted meters,
- compare day vs night.

## 5. High `dll_crc_failed` with decent RSSI (advanced)

This usually points to:

- overload,
- multipath,
- local interference,
- not simply “weak signal”.

What to check:

- `summary.avg_ok_rssi`
- `summary.avg_drop_rssi`
- `dropped.stage`
- antenna placement and local RF noise sources

## 6. `truncated` is high

A message from a meter arrives incomplete: the board loses its end. Most often this hits meters
that send long messages, for example three-phase electricity meters.

If you have an SX1262 board and it is one long meter, set `long_gfsk_packets: true` in the file
(more in the [quick start](QUICKSTART.md#not-working)).

Other possible causes:

- another transmitter drowns out the end of the message,
- the board cannot keep up with very many meters at once,
- the signal fades towards the end of the message.

For those who read diagnostics: `truncated` events have the fields `want` (how many bytes should
have arrived), `got` and `raw_got` (how many did). Check whether it is one large or frequent
meter, and whether it is worse in the daytime than at night.

## 7. `both` works, but T1 got much worse (advanced)

Since the sync-word fix (2026-09-30) `both` has no measurable T1 cost on `SX1262`, `LR1121` and
`SX1276` ([choosing a radio chip](CHIP_SELECTION.md)). Older results in which `both` clearly hurt
T1 came from a bug that this fix removed.

If T1 is still worse in `both`:

- check that the board runs current firmware,
- compare with `listen_mode: t1` over the same hours and the same kind of day,
- on `CC1101` the cost of `both` has not been re-measured since the fix.

## 8. Which `sx1276_busy_ether_mode` should I use? (advanced)

Stay on the default:

```yaml
sx1276_busy_ether_mode: normal
```

`adaptive` and `aggressive` do not improve the receiver. They **abort weak starts**
so the radio can keep up when it is genuinely overrunning - and if it is not
overrunning, you pay the price for nothing.

The price is large. Measured on a dense block, 2026-08-23, four boards in one
spot: under `adaptive` no frame weaker than **−84 dBm** got through at all and the
board heard **27** meters; under `normal`, frames arrived down to **−97 dBm** and
it heard **53**. The abort threshold is clamped near −86 dBm and `adaptive`
pushes it to that clamp, so the effect is a hard sensitivity floor, not a
gradual trade.

Raise it only when overload is **measured**, not when the ether feels busy:

- `fifo_overrun` > 0, or `truncated` > 0,
- **and** real losses in `drop_pct`.

A high `false_start_like` on its own is not a reason: it counts noise triggers,
and on the board above it sat near 60/min for a whole day while `fifo_overrun`
stayed at zero.

When you do try it, judge it by **per-meter counts before and after**, not by
`drop_pct`. `drop_pct` improves automatically, because frames it would have
counted as dropped are no longer attempted at all.

`aggressive` is a deliberate test setting, not a daily one.

## 9. I need a sane diagnostic profile (advanced)

Typical safe profile:

```yaml
listen_mode: t1
diagnostic_mode: normal
highlight_meters:
  - "12345678"

# Optional, only if you need detailed events limited to highlight_meters:
# diagnostic_events_highlight_only: true

# SX1276 only:
sx1276_busy_ether_mode: adaptive
```

## 10. S1 mode receives nothing

First check that the board listens to S1: the file must contain `listen_mode: s1`. S1 is a
separate mode and `both` does not include it.

The frequency is set automatically from the mode:

- `t1`, `c1`, `both`: `868.950 MHz`
- `s1`: `868.300 MHz`

Some S1 devices send on a slightly different frequency. Then enter it by hand:

```yaml
listen_mode: s1
frequency: 868.36
```

A correctly received S1 message goes to MQTT just like T1 and C1. If nothing arrives at all,
possible causes are:

- the device does not send on its own in plain S1,
- the device works in a closed system or only answers when asked,
- it sends on a different frequency,
- it sends very rarely,
- the antenna is weak or in a bad place.

As long as the board sends no S1 messages to MQTT, do not look for the problem in drivers or AES
keys.

## 11. The shortest decision path (advanced)

- use `SX1262` if reliability matters,
- use `SX1276` only when the environment is easier or the traffic is slower,
- do not trust `summary` alone,
- with T1 and C1 meters, one device in `both` is enough (on `SX1262`, `LR1121`, `SX1276`).

## 12. Radio is active, but there are no `Have data` lines

If the board log has no line:

```text
Have data (...)
```

(with `log_language: pl`: `Odebrano dane (...)`) the board hears nothing. Then MQTT and the add-on do not matter: the problem is in the board,
its file or the antenna.

First check that you pasted the file meant for your board. A file for another board can flash
and start, and the board will still be deaf.

SX1262 boards: right after start the board writes to the log what it checked; read it. On boards
with a TCXO oscillator, such as the Heltec WiFi LoRa 32 V4, without:

```yaml
has_tcxo: true
```

the radio starts and prints `Radio active`, but may hear nothing.

Also check the board's hardware settings:

```yaml
dio2_rf_switch: true
long_gfsk_packets: true
rx_gain: boosted
```

Boards with an extra amplifier (Heltec V4) need the `fem_*` pins. Modules with an antenna path
gate (XIAO ESP32-S3 + Wio-SX1262) need `rf_sw_pin` (see section 13). `dio2_rf_switch` only switches
between sending and receiving; it does not replace that gate.

SX1276 boards: ordinary ones do not need `tcxo_pin`. TCXO versions, for example LILYGO T3 V3.0
TCXO OLED LoRa32, do:

```yaml
tcxo_pin: GPIO12
```

The board cannot tell by itself how it is wired. If you write the file yourself, check the
schematic or the vendor documentation.

If the board was receiving and then went silent, restart it. If the frames come back, the radio
chip had probably lost its settings, for example after a short dip of its supply. Current
versions repair this by themselves and write `the radio chip lost its settings` to the log. If you see that
line again and again, check the 3.3 V supply and the wires to the module.

## 13. Frames arrive, but few of them - and every RSSI sits in a narrow band

This one is deceptive because nothing looks broken. Messages arrive correct, diagnostics says
`GOOD`. There are just a handful of meters instead of dozens.

What settles it is **the signal strength (RSSI) of the meters heard, not their number**. RSSI is
given in dBm: the closer to zero, the stronger; −60 is a very strong signal, −100 a very weak one.

Collect fifteen minutes and compare the strongest reading with the weakest:

```text
-93, -94, -95, -96, -97, -98 dBm      → 5 dB band, everything just above the floor
-58, -64, -71, -76, -80, -87 dBm      → 29 dB spread, healthy path
```

An SX1262 hears signals down to about −105 dBm. If all readings sit close together just above that
limit, it does **not** mean there are few meters nearby: then the signals would vary, strong and
weak. It means the board hears much worse than it should. Only the meters that barely get through
are heard, and all the rest vanish without trace.

Check in this order:

1. **The RF switch gate.** If the module needs one and nothing drives it, you lose about 30 dB. On XIAO ESP32S3 + Wio-SX1262:

   ```yaml
   rf_sw_pin: GPIO38
   ```

   The boot log states whether it is driven:

   ```text
   RF switch gate: driven high (rf_sw_pin)
   ```

   `not configured` on a board that needs it is your answer.

2. **Do not drive that pin from YAML with an `on_boot` action.** The construction below validates, compiles, raises no warning and **does not work** - priority 900 lands in the same setup stage as the `gpio output` component itself, so the write happens before the pin becomes an output:

   ```yaml
   # NOT like this:
   esphome:
     on_boot:
       priority: 900
       then:
         - output.turn_on: lora_rf_sw
   ```

   If your config has it, remove it together with the `output:` block - keeping it alongside `rf_sw_pin` makes ESPHome reject the config on a duplicate pin declaration.

3. **FEM pins**, if the board has an external front end (Heltec V4: `fem_ctrl_pin`, `fem_en_pin`, `fem_pa_pin`).

4. **The antenna**: the connector, the cable to the antenna, whether the antenna is for 868 MHz.
   Check it after the points above, not before.

After the fix: there should be clearly more meters in the add-on's **Received** view, and their
signals should vary. For those who read diagnostics: `meter_window.win_avg_interval_s` of a known
meter equal to its real sending interval means the board is not losing messages (section 3).

## 14. `task stack overflow` in logs (XIAO and similar boards)

Symptom: the board restarts, and the USB log shows a message like `Task stack overflow`. It
usually starts after turning on richer diagnostics or after an update.

Radio reception runs as a separate task with its own small working memory (the stack). ESPHome's
`loop_task_stack_size` setting does not change it. On smaller boards, especially the XIAO ESP32-S3,
an older version could fit and a newer one, with more diagnostics, no longer does.

YAML option:

```yaml
wmbus_radio:
  receiver_task_stack_size: 4096
```

Default `3072` bytes, allowed from `2048` to `16384`. Try `4096`, `6144`, `8192` in turn and stop at
the first value at which the restarts stop.

## 15. MQTT is down, but radio should still work

A problem with MQTT is a problem with sending, not with the radio.

If the broker is off, the password is wrong, the remote broker is unreachable or the encrypted
connection (TLS) fails, ESPHome logs MQTT errors. The board still keeps listening to the radio and
writes the messages it hears to the log (`Have data` lines).

By default the messages from the outage are **lost**. When MQTT comes back, the board reports how
many:

```text
MQTT back after 42 s - 18 frame(s) not published (mqtt_buffer_size: 0)
```

To keep them in memory and send them once MQTT is back, set `mqtt_buffer_size`
([MQTT buffer](BUFFER_QOS_TIMESTAMP.md#1-ram-buffer-mqtt_buffer_size)).

TLS, certificates and the remote broker address are set in ESPHome's ordinary `mqtt:` section, not
in `wmbus_radio`.

`Have data` lines are there, but the add-on gets nothing: look for the problem in MQTT (details in
Secrets, whether Mosquitto is running). No `Have data` lines: look at the board
([section 12](#12-radio-is-active-but-there-are-no-have-data-lines)).

## 16. LR1121 board looks dead, or S1 is worse than expected

Three failures on this board produce silence with no error at all, so check them
before suspecting the driver:

- **Antenna in the wrong socket.** The Waveshare HF board has several small antenna sockets (u.FL):
  for WiFi, for the LR1121's 2.4 GHz band and for the band below 1 GHz. Meters are heard only on
  the last one.
- **Empty USB log.** The USB-C socket goes straight to the ESP32-S3, with no extra chip. For the log
  to work, the file must have `logger:` with `hardware_uart: USB_SERIAL_JTAG`.
- **`tcxo_voltage: 1.8v`.** The radio then reports the `HF_XOSC_START` error and receives nothing.
  Set `3.0v`; that value was measured on this board.

`HF_XOSC_START` alone in the boot log is **not** a fault: it usually shows up at start. If right
after it there is a line `XOSC=0x0020 IMAGE=0x0000 ALL=0x0000`, the radio is fine, and the board
says so itself.

Messages arrive, but cut short: set `payload_length: 255`. NES meters send 245 bytes, and a smaller
value cuts them.

For S1: on a clean test signal `LR1121`, `SX1276` and `SX1262` hear almost the same (about 1 dB
apart), so weak S1 reception is mostly the antenna and its place. On real meters `SX1276` catches
more, because it copes better with transmitters that stray from the standard. `CC1101` hears
weaker, by about 5 dB. See [`CHIP_SELECTION.md`](CHIP_SELECTION.md#s1-is-a-separate-question).

## 17. The board reboots every 15 minutes

Symptom: reception works, then breaks off every quarter of an hour and starts again. The board's
uptime never passes 15 minutes, and statistics counted from start look odd.

Cause, if the file has a bare `api:` and the board sends over MQTT: by default ESPHome restarts the
board if Home Assistant does not connect to it over the ESPHome API for 15 minutes
(`api.reboot_timeout: 15min`). A board that sends over MQTT usually has no such connection, so it
restarts forever.

Fix — every example in this repo now ships it:

```yaml
api:
  reboot_timeout: 0s
```

`api:` stays, so the ESPHome API and `time: platform: homeassistant` keep working; only this
automatic restart is switched off.

For those who read diagnostics, how to confirm it: with the RX metadata topic enabled, read
`boot_id` and `seq` from `wmbus/<topic_name>/rx`. A board that is restarting
shows a new `boot_id` roughly every 900 s; a healthy one keeps one `boot_id`
while `seq` rises across the 15- and 30-minute marks. Measured here on
2026-08-20/21: 51 distinct `boot_id` per board in one night before the change,
one `boot_id` over 14.1 h after it.

`mqtt.reboot_timeout` is a different mechanism that reacts to losing the broker.
Do not change it as part of this fix.

## 18. Add-on says "no timestamp" for a board that has `time:` configured

Symptom: the add-on's diagnostics panel shows **`ESP clock: no timestamp`**
for a board that has a `time:` block in its file. The panel is telling the truth: it counts
messages with the `received_at` field (the time of reception), and this board sends them without
it.

The cause is almost always the same: the file has **only** `time: - platform: homeassistant`, and
the board is not connected to Home Assistant over the ESPHome API. That platform takes the time from
Home Assistant over exactly that connection. If the board is not added in the ESPHome integration
(or the connection dropped), the board's clock stays at 1970. The board does not add a time older
than 2020-09-13, because a date of 1970 is worse than none, so the field is left out entirely.

Fix: add SNTP, time from the internet, as the first source, and Home Assistant time as the backup.
SNTP needs only WiFi, whether or not Home Assistant sees the board.

```yaml
time:
  - platform: sntp
    id: sntp_time
    servers:
      - pl.pool.ntp.org
      - 0.pool.ntp.org
  - platform: homeassistant
    id: ha_time
```

After flashing the new version, the add-on shows **`ESP clock: partly stamped`** for a while. The
radio starts faster than the time arrives from the internet, so the first few messages have no
time, and the add-on remembers them until it restarts. After the add-on restarts you should see
`synced`.

## 19. A weak meter comes and goes, or one board hears it and another does not

Before blaming the board or buying another, move the antenna. A meter's signal reaches you over
several paths at once (bounced off walls, floors, neighbouring buildings, through windows). In some
spots these paths add up, in others they cancel out, and such spots come about every 17 cm (half
the 868 MHz wavelength, which is 34.5 cm). Each meter
has its own pattern of such spots, so a few centimetres can bring one meter in
and drop another. Only weak meters notice: a meter with margin to spare still
gets through in a cancellation spot. Weak usually means far away, but a meter a
few floors down behind concrete can be just as weak.

Measured on 2026-10-20/21: one board's antenna moved 30-50 cm along the same wall
heard about 11% more frames from most meters and lost a whole group of meters it
had heard every day before.

What to do:

- move the antenna a few centimetres at a time and at each spot watch your meter long enough for
  it to send a few times: simplest in the add-on's **Received** view, precisely in
  `meter_window`;
- keep the antenna away from cables - power, USB, Ethernet - and higher rather
  than lower;
- if two groups of meters need different spots, two receivers in two places hear
  more together than either alone;
- when comparing two boards, put them on the same antenna in the same spot, one
  after the other. Otherwise you are comparing the spots.

## 20. Suddenly almost every C1 frame fails CRC, on every meter at once (advanced)

Symptom: C1 reception was normal, and from one minute on every C1 frame fails
the DLL CRC, for all meters together. `summary` shows `ok` = 0 with
`crc_failed` equal to the C1 count, and the hint is `C1_INTERFERENCE_OR_RX`:
the frames are heard at a decent RSSI and are still all corrupt.

Seen in a user's logs (CC1101, C1 only, a few meters): about 8 frames a minute
decoded until one minute, then 0 of 7-11 a minute, all CRC failures, with no
restart of the board. Without the diagnostics this looked like a problem with
the meters or the add-on; the summary showed at once that it happened on the
board and in the radio path.

What the code rules out:

- not one meter: all meters fail together;
- not a weak signal: that would be `C1_WEAK_SIGNAL` (drop RSSI ≤ −95 dBm);
- not the add-on: frames are lost on the board, before MQTT.

What to do:

- check what changed near the board at that minute: a new device, a charger, a
  PC, an LED driver, another 868 MHz transmitter;
- if you have a second receiver, see whether it lost C1 at the same minute: then
  it is the ether, otherwise this board or its surroundings;
- check `rx_path.irq_start`: `c1a`/`c1b` still counting means C1 is heard and
  lost later, not missing;
- if reception comes back only after a restart of the board, [open an issue](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/issues) with
  the log from a few minutes before and after.
