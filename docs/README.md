# Documentation

[Polska wersja](README_PL.md)

The root [`README.md`](../README.md) is the landing page. Everything else is here.

## I want it to work

These three documents are enough, read in this order:

1. [Quick start](QUICKSTART.md): from zero to meters in Home Assistant, without writing YAML from scratch.
2. [Troubleshooting by symptom](TROUBLESHOOTING.md): symptom, cause, what to do.
3. [Choosing a radio chip](CHIP_SELECTION.md): which board to buy, or why yours hears less than another.

## I want to understand and tune it

- [Start here](START_HERE.md): what the project is and how to read the rest.
- [Configuration reference](CONFIG_REFERENCE_MINIMAL.md): every YAML option and MQTT topic.
- [Radio options](RADIO_OPTIONS_MINIMAL.md): pins and settings for each chip.
- [Diagnostics](DIAGNOSTIC.md) and its [quick reference](DIAGNOSTICS_QUICK_REFERENCE.md).
- [RX pipeline](RX_PIPELINE.md): what happens to a frame between the radio and MQTT.
- [MQTT buffer, QoS and timestamp](BUFFER_QOS_TIMESTAMP.md).
- [`on_frame` automation](ON_FRAME.md): your own code for every received frame.
- [Benchmarks](BENCHMARKS.md): boards compared on real meters.

## Release notes

- [Release notes](RELEASE_NOTES.md)
- [GitHub Releases](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/releases)

## Attribution and permission

- [Attribution and license](ATTRIBUTION.md)
- [Permission from the original author](PERMISSION.md)

## Measurement notes

[`dev/`](dev/README.md): options and instruments used for bench tests. Not needed for normal use.

## Documentation languages

Every Markdown document has separate English (`NAME.md`) and Polish
(`NAME_PL.md`) versions. Put a link to the other language at the start of each.
Links in the body should lead to documents in the same language. Update both
versions when changing content; preserve option names, MQTT topics and literal
log messages. YAML examples remain shared configurations.
