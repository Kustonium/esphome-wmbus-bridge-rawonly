# Start here: how to read this repository

[Polska wersja](START_HERE_PL.md)

The repository has many documents because each one answers a different question. Do not read
everything at once. This file takes you through them in order.

Just want to see your meters in Home Assistant? The [quick start](QUICKSTART.md) is enough. This
file is for those who also want to understand what is going on.

## 0. What this project is

A board running this firmware **does not read meters by itself**. It only listens to the radio and
passes what it hears to Home Assistant over MQTT. A separate add-on does the reading.

```text
meter -> board with a radio (SX1262/SX1276/CC1101/LR1121) -> MQTT -> add-on (wmbusmeters) -> Home Assistant
```

The board does **not**:

- recognise the meter type (the add-on calls this a "driver"),
- decrypt with the AES key,
- create entities with meter readings,
- do what `wmbusmeters` does; it does not replace it.

The board does:

- receive messages from meters in T1 and C1 modes, and experimentally S1,
- check that each message arrived complete and without errors,
- send each correct message to MQTT as a hexadecimal string (HEX),
- diagnose reception: how much it hears, what it loses and why.

If you are looking for one ESPHome file that creates Home Assistant entities straight away,
without an add-on, this project is not the shortest way.

## 1. Choose hardware

Read:

- [choosing a radio chip](CHIP_SELECTION.md)
- [examples](../examples/README.md)

Order for beginners:

1. **XIAO ESP32-S3 + Wio-SX1262**: small, no display, very good to start with. The file must contain
   `rf_sw_pin: GPIO38`. Without it the module hears about 1000 times weaker (30 dB). The ready
   example already has it; if you write the file yourself, do not leave this line out.
2. **Heltec WiFi LoRa 32 V4**: a good SX1262 board, but it needs its own file, because it has an
   extra amplifier and antenna switch that must be set.
3. **Heltec WiFi LoRa 32 V2 / LilyGO T3-S3 with SX1276**: they work.
4. **CC1101**: experimental, rather for people who like testing. Both GDO0 and GDO2 must be
   wired and support must be switched on in the file.
5. **Waveshare ESP32-S3-LR1121-HF**: experimental, the newest board. It receives T1, C1 and S1, but
   has not been running for long yet. The file must contain `lr1121_allow_experimental: true`,
   `tcxo_voltage: 3.0v` and `logger: hardware_uart: USB_SERIAL_JTAG`.

Important: do not move files between Heltec V2, V3 and V4. Each version is wired differently, and
the file for one will not work properly on another.

## 2. Take the ready file for your board

Go to [`examples/`](../examples/). Each board has two files:

- `*_clean.yaml`: the configuration alone, to paste,
- `*_commented.yaml`: the same, with every line explained.

Example folders:

```text
examples/SX1262/Heltec V4/
examples/SX1262/Heltec V4-R8/
examples/SX1262/Heltec V3/
examples/SX1262/XIAO ESP32 S3/
examples/SX1276/HeltecV2/
examples/SX1276/LilygoT3S3/
examples/SX1276/LilygoT3V3TCXO/
examples/CC1101/
examples/LR1121/Waveshare ESP32-S3-LR1121-HF/
examples/repeater-espnow/        receiver without a home network (ESP-NOW bridge)
```

For everyday use, keep:

```yaml
diagnostic_mode: normal
```

If you know your meter numbers, add them:

```yaml
highlight_meters:
  - "12345678"
```

The board then keeps separate statistics for these meters: how often it hears them and at what
signal.

## 3. Receive mode and frequency

Meters send in different modes. The most common are T1 and C1. Start with T1 or with both:

```yaml
wmbus_radio:
  listen_mode: t1
```

```yaml
wmbus_radio:
  listen_mode: both
```

`both` means T1 and C1 together. It does not include S1.

S1 is a separate, experimental mode:

```yaml
wmbus_radio:
  listen_mode: s1
```

The frequency is set automatically from the mode:

- `t1`, `c1`, `both`: `868.950 MHz`
- `s1`: `868.300 MHz`

Only set `frequency:` when you really need to change the default, for example when testing S1:

```yaml
wmbus_radio:
  listen_mode: s1
  frequency: 868.36
```

A correctly received S1 message goes to MQTT just like T1 and C1. Whether the add-on can read it
depends on the meter type, the driver and the key.

## 4. MQTT topics: do not type them by hand

Every option is described in the [configuration reference](CONFIG_REFERENCE_MINIMAL.md).

It is enough to give the board a name:

```yaml
wmbus_radio:
  topic_name: "xiao_s3"
```

The MQTT topics are built from it:

```text
wmbus/xiao_s3/telegram
wmbus/xiao_s3/diag/summary
wmbus/xiao_s3/diag/summary_15min
wmbus/xiao_s3/diag/meter_snapshot
wmbus/xiao_s3/diag/boot
```

Without `topic_name` the board uses its ESPHome name (`esphome.name`).

The older options `telegram_topic` and `diagnostic_topic` still work, but better not to use them in
new configurations.

## 5. Flash the board and first check that it hears

Before you start adding meters in the add-on, make sure the board works.

Do messages arrive in MQTT on:

```text
wmbus/<board_name>/telegram
```

Does diagnostics arrive:

```text
wmbus/<board_name>/diag/boot
wmbus/<board_name>/diag/summary
wmbus/<board_name>/diag/summary_15min
wmbus/<board_name>/diag/meter_snapshot
```

As long as the board sends nothing, do not look for the problem in AES keys, drivers or entities.

## 6. Diagnostics

Description: [diagnostics](DIAGNOSTIC.md) and the [quick reference](DIAGNOSTICS_QUICK_REFERENCE.md).

For everyday use:

```yaml
diagnostic_mode: normal
```

This gives you:

- an overall reception summary,
- a summary of the last 15 minutes,
- statistics for the meters in `highlight_meters`,
- hints on what to improve in reception.

Turn on `debug` and `dev` only for short tests. Day to day they are not needed, and they send much
more data.

## 7. If something does not work

Start with the symptom table in [troubleshooting](TROUBLESHOOTING.md).

In short, in order:

1. Does anything arrive on `wmbus/<board_name>/telegram`?
2. What does `diag/boot`, the board's report after start, say?
3. What does `diag/summary` say?
4. Are your meters in `meter_snapshot`?
5. Are messages lost at random, with a checksum error (CRC), or only in one mode?
6. Only when the board works, look for the problem in the add-on.

## 8. The add-on

This repository is only the board firmware. The meters are read by the Home Assistant add-on:

- <https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge>

The add-on listens on the topic:

```text
wmbus/+/telegram
```

Meter numbers, drivers, AES keys and entities are set in the add-on, not on the board.

## 9. Where to look next

| Question | Document |
|---|---|
| Which board should I choose? Which one suits S1? | [choosing a radio chip](CHIP_SELECTION.md) |
| How does diagnostics work? | [diagnostics](DIAGNOSTIC.md) |
| What do losses, CRC errors and gaps between messages mean? | [troubleshooting](TROUBLESHOOTING.md) |
| What happens to a message between the radio and MQTT? | [RX pipeline](RX_PIPELINE.md) |
| What options are there in the file? | [configuration reference](CONFIG_REFERENCE_MINIMAL.md) |
| What are the radio options? | [radio options](RADIO_OPTIONS_MINIMAL.md) |
| What changed in the new version? | [GitHub Releases](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/releases) |
| How do the boards compare? | [benchmarks](BENCHMARKS.md) |
| What does the project help with, and what not? | [support](../SUPPORT.md) |

## 10. Where to ask

- **Issues** in this repository: reproducible board bugs.
- **Discussions** in this repository: questions, hardware tests, working files, reception results.
- Issues in the add-on repository: problems reading meters, drivers, AES keys, entities.

When asking for help, include:

- the board model and radio chip,
- the YAML file without passwords,
- the ESPHome version,
- the whole log from board start,
- 2–5 minutes of log while running,
- the MQTT topic names,
- `diag/boot`, `summary` and `meter_snapshot`, if you have them.

Without logs there is no way to help.

## 11. The shortest way

```text
1. Read this file.
2. Choose a board (CHIP_SELECTION.md).
3. Copy the ready file from examples/.
4. Keep diagnostic_mode: normal.
5. Check that messages arrive in MQTT.
6. Check the diagnostics.
7. Install and set up the add-on.
8. Only then look into drivers, AES keys and entities.
```
