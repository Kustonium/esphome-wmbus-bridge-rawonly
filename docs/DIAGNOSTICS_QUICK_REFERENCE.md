# wmbus_radio diagnostics quick reference

[Polska wersja](DIAGNOSTICS_QUICK_REFERENCE_PL.md)

Diagnostics are intentionally reduced to `diagnostic_mode` presets. Normal users should not configure old `diagnostic_publish_*` flags manually.

| Mode | Intended use | Published data |
|---|---|---|
| `off` | production without diagnostics | no diagnostic MQTT |
| `low` | quick global overview | global `summary` only |
| `normal` | recommended diagnostic mode | `summary`, suggestions, `summary_15min`, `highlight_meters` stats |
| `debug` | troubleshooting selected meters | like `normal` + drop/rx_path, limited to `highlight_meters` |
| `dev` | testbench/development | everything, including raw diagnostics, `summary_60min`, all-meter stats |

Recommended minimal YAML:

```yaml
wmbus_radio:
  - radio_type: SX1262
    topic_name: xiao_s3
    diagnostic_mode: normal
    highlight_meters:
      - "03500001"
```

Notes:

- `summary_60min` belongs to `dev`, unless old flags are forced manually.
- `meter_snapshot` is mainly useful with `highlight_meters`.
- `busy_ether_state` is SX1276-only. For SX1262/CC1101/LR1121 treat it as `n/a`.
- Old `diagnostic_publish_*` options remain compatible/advanced, but are not recommended.

## `hint_code` at a glance

One code per summary. Conditions, thresholds and what to do: [DIAGNOSTIC.md](DIAGNOSTIC.md#hint_code-what-the-board-thinks-is-wrong).

| Code | One-line meaning |
|---|---|
| `GOOD` | frames decode, few drops |
| `OK` | no known pattern; read the counters |
| `NO_DATA` | the receiver never triggered: antenna, frequency, wiring |
| `RX_NO_MATCH` | something transmits, nothing passes the filter: `listen_mode` |
| `ALL_DROPPED` | frames arrive, none decode |
| `WEAK_SIGNAL` | everything is weak: antenna or placement |
| `BUSY_ETHER_WEAK_TRASH` | the drops are distant neighbours; usually harmless |
| `SX1276_BUSY_ETHER` | the same on SX1276, dense ether |
| `SX1276_RX_NOISY` | SX1276 with many false or unreadable starts |
| `T1_SYMBOL_ERRORS` | many invalid 3-of-6 symbols: collisions or interference |
| `T1_BITFLIPS` | T1 decodes, but CRC often fails: single wrong bits |
| `T1_OVERLOAD_OR_MULTIPATH` | strong T1 still fails CRC: overload or multipath |
| `C1_WEAK_SIGNAL` | every C1 frame fails CRC, signal very weak |
| `C1_INTERFERENCE_OR_RX` | every C1 frame fails CRC although the signal is fine: interference |
| `C1_OVERLOAD_OR_MULTIPATH` | strong C1 fails CRC often: overload or multipath |
| `S1_WEAK_SIGNAL` | every S1 frame fails CRC, signal very weak |
| `S1_INTERFERENCE_OR_RX` | every S1 frame fails CRC although the signal is fine |
| `S1_MANCHESTER_ERRORS` | many S1 frames fail Manchester decoding |
| `S1_OVERLOAD_OR_MULTIPATH` | strong S1 still fails CRC |
| `SIGNAL_TOO_STRONG` | a meter above −20 dBm saturates the receiver; overrides the codes above |
| `RX_READ_FAILURES` | frames start but are never read to the end; overrides the codes above |
