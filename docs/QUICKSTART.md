# Quick start: meters in Home Assistant in 15 minutes

[Polska wersja](QUICKSTART_PL.md)

Who this is for: you have Home Assistant OS (or Supervised), radio meters at home (water, heat,
heat cost allocators) and one radio board from the table below. You do not need to know about
radio or write a configuration from scratch: you copy a ready file and change a few values in it.

How it works:

```text
meter -> board (receives) -> MQTT -> add-on in HA (reads) -> entities in Home Assistant
```

The board only listens and passes on what it hears. The add-on in Home Assistant does the rest:
it recognises the meter type (the add-on calls this a "driver"), decrypts it with the AES key and
creates the entities. That is why adding a meter or changing a key is a click in the add-on. The
board does not need to be flashed again.

MQTT is how the board sends messages to Home Assistant. The program that receives them is called
a broker; in Home Assistant that is the Mosquitto add-on.

## What you need

- Home Assistant OS with the **ESPHome** add-on,
- one of the boards below,
- the readings from your meters' displays (meter numbers help too),
- AES keys, if your meters encrypt. A key is a string of characters from whoever installed or
  bills the meter.

| Board | Radio chip | Ready file (you paste it in step 3) |
|---|---|---|
| **XIAO ESP32-S3 + Wio-SX1262** (recommended to start) | SX1262 | [`examples/SX1262/XIAO ESP32 S3/xiao_esp32_s3_clean.yaml`](../examples/SX1262/XIAO%20ESP32%20S3/xiao_esp32_s3_clean.yaml) |
| Heltec WiFi LoRa 32 V4 | SX1262 | [`examples/SX1262/Heltec V4/SX1262_Heltec_V4_clean.yaml`](../examples/SX1262/Heltec%20V4/SX1262_Heltec_V4_clean.yaml) |
| Heltec WiFi LoRa 32 V4-R8 | SX1262 | [`examples/SX1262/Heltec V4-R8/SX1262_Heltec_V4R8_clean.yaml`](../examples/SX1262/Heltec%20V4-R8/SX1262_Heltec_V4R8_clean.yaml) |
| Heltec WiFi LoRa 32 V3 | SX1262 | [`examples/SX1262/Heltec V3/SX1262_Heltec_V3_clean.yaml`](../examples/SX1262/Heltec%20V3/SX1262_Heltec_V3_clean.yaml) |
| Heltec V2 / LilyGO T3 | SX1276 | [`examples/SX1276/`](../examples/SX1276/) (open your board's folder and take the `*_clean.yaml` file) |
| ESP32 + CC1101 module (experimental, see below) | CC1101 | [`examples/CC1101/CC1101_clean.yaml`](../examples/CC1101/CC1101_clean.yaml) |

Your board is not in the table? See [step 3](#3-the-board): the add-on builds the radio part for your
own board.

Everything that depends on the board is already set in these files. Do not mix files between
boards: a Heltec V4 is not a V3, and the file for one will not work properly on the other.

### CC1101: cheap, works, experimental

No CC1101? Skip this section and go to [step 1](#1-mqtt-broker).

A CC1101 module wired to an ESP32 board works with this project, and the rest of this guide is the
same for it. Know three things before you buy or wire one:

1. **Buy the 868 MHz version.** Many cheap modules are built for 433 MHz. Such a module can be set
   to 868 MHz, but its antenna does not fit and the board hears almost nothing. Look for "868 MHz"
   on the module itself, not only in the listing title.
2. **Wire it as in the table.** The example is for an ESP32-C3 board:

   | CC1101 | ESP32-C3 (example) |
   |---|---|
   | SCK | GPIO5 |
   | MOSI (SI) | GPIO6 |
   | MISO (SO) | GPIO7 |
   | CSN | GPIO4 |
   | GDO0 | GPIO3 |
   | GDO2 | GPIO2 |
   | VCC / GND | 3.3 V / GND |

   Both GDO0 and GDO2 must be connected. Another ESP32 board should work too, but then you change
   the pin numbers in the file, and only the ESP32-C3 is checked. The supply must be a full 3.3 V:
   at too low a voltage the module lost its settings. The board now repeats them by itself, but
   better not to let it happen.
3. **The file must contain `cc1101_allow_experimental: true`.** The ready file already has it. It
   confirms you know CC1101 support is experimental.

What to expect: a CC1101 is on this project's bench and works with meters in **T1** mode. With many
meters sending at once it copes worse than the other radios, and it hears S1 meters about 5 dB
weaker (comparison in [choosing a radio chip](CHIP_SELECTION.md)). If you are still buying
hardware, read that document first. If you already have a CC1101, use it. Results from your area
in Discussions on GitHub help too.

## 1. MQTT broker

Skip this step if Home Assistant already has MQTT. To check: **Settings → Devices & services**
lists an **MQTT** integration.

1. **Settings → Add-ons → Add-on store → Mosquitto broker** → Install → Start.
2. **Settings → Devices & services** → the **MQTT** integration is discovered → Configure.
3. Create a regular Home Assistant user (e.g. `mqtt`). You enter its login and password in step 3.

## 2. wMBus MQTT Bridge add-on

[![Add repository to my Home Assistant](https://my.home-assistant.io/badges/supervisor_add_addon_repository.svg)](https://my.home-assistant.io/redirect/supervisor_add_addon_repository/?repository_url=https%3A%2F%2Fgithub.com%2FKustonium%2Fhomeassistant-wmbus-mqtt-bridge)

1. Click the button above. If it does not work, add the repository
   `https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge` manually in the add-on store.
2. Install **wMBus MQTT Bridge** → Start. Leave the meter list empty.

The add-on connects to Mosquitto by itself.

## 3. The board

**Easier:** the add-on from step 2 (version 1.6.33 or newer) can build the file for you. Open its
**BOARD YAML** tab, pick your board, press **Generate** and copy the result. Your board is not on
the list (a home-made one)? Pick **Own board (DIY)**: you get only the radio part. Paste it at the
end of the YAML that ESPHome's **+ New device** creates for your ESP32, type in your pins and press
**Validate**.

1. In ESPHome: **+ New device** → paste the ready `*_clean.yaml` file for your board.
2. In **Secrets** (top right in ESPHome) add these lines. Keep any that are already there:

   ```yaml
   wifi_ssid: "your_network"
   wifi_password: "wifi_password"
   mqtt_broker: "192.168.1.10"   # Home Assistant IP address
   mqtt_user: "mqtt"             # the user from step 1
   mqtt_password: "mqtt_password"
   ```

3. **Install.** The first time over USB: plug the board into the computer where Home Assistant is
   open in Chrome or Edge. After that, no cable needed.
4. Open the board log: the **LOGS** button next to the board in ESPHome. It should show
   `Have data ... id:XXXXXXXX` lines. Each such line is one meter heard: yours or a neighbour's.
   How long to wait depends on where you live. In a block of flats they usually appear within a
   minute, because many meters are in range. In a detached house your own meter may be the only
   one in range, and some meters send rarely or go quiet at night, so the first line can take tens
   of minutes or even a few hours.

## 4. Add your meters

1. In the add-on: **OPEN WEB UI** → **Received / Search** view.
2. You will see the meters the board hears. Each has a suggested driver, and the unencrypted ones
   also show the current reading.
3. In a block of flats you will hear dozens of other meters. To find yours, type the reading from
   its display into **Filter by value**, for example `123.45`. Type the reading only, not the
   meter number. Only matching meters stay in the list.
4. **Add meter** → confirm the driver → if the meter encrypts, enter the AES key. You can tell
   because the meter is in the list but without a reading. The key comes from whoever installed or
   bills the meter: the housing cooperative, the building manager, the water or heat utility.
5. Repeat for each meter.

Entities appear in Home Assistant by themselves, with every value the meter provides.

## Not working?

| Symptom | Check |
|---|---|
| No `Have data` in the board log | that you pasted the file for your board, that the antenna is attached, that the board is not right next to the router |
| Board receives, add-on sees nothing | MQTT details in Secrets, that Mosquitto is running, that the board log shows an MQTT connection |
| A meter never shows up although others do (e.g. some Techem meters) | such a meter may send in C1 mode. In the board file change `listen_mode: t1` to `listen_mode: both` and **Install** again |
| The meter is in the list, but without a reading | the meter encrypts, you need the AES key |
| A three-phase electricity meter does not come through | it sends very long messages. On an SX1262 board set `long_gfsk_packets: true` in the file. Only then, because it makes the board hear a little worse |

More: [troubleshooting](TROUBLESHOOTING.md) (start with the symptom table at the top),
[start here](START_HERE.md), the [add-on](https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge)
documentation.

Home Assistant in Docker (no add-ons): the board works the same, but you run `wmbusmeters`, the
program that reads the meters, yourself. See the add-on README, Docker section.
