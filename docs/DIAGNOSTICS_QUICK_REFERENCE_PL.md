# wmbus_radio — szybka ściąga diagnostyki

[English version](DIAGNOSTICS_QUICK_REFERENCE.md)

Diagnostyka jest celowo uproszczona do presetów `diagnostic_mode`. Normalny użytkownik nie powinien ręcznie ustawiać starych flag `diagnostic_publish_*`.

| Tryb | Dla kogo | Co publikuje |
|---|---|---|
| `off` | produkcja bez diagnostyki | brak diagnostyki MQTT |
| `low` | szybki podgląd globalny | tylko globalne `summary` |
| `normal` | zalecany tryb diagnostyczny | `summary`, sugestie, `summary_15min`, statystyki `highlight_meters` |
| `debug` | szukanie problemu z konkretnymi licznikami | jak `normal` + drop/rx_path, filtrowane do `highlight_meters` |
| `dev` | testbench/deweloperka | wszystko, łącznie z raw diag, `summary_60min` i statystykami wszystkich liczników |

Zalecany minimalny YAML:

```yaml
wmbus_radio:
  - radio_type: SX1262
    topic_name: xiao_s3
    diagnostic_mode: normal
    highlight_meters:
      - "03500001"
```

Uwagi:

- `summary_60min` jest tylko dla `dev`, chyba że wymusisz stare flagi ręcznie.
- `meter_snapshot` ma sens głównie z `highlight_meters`.
- `busy_ether_state` dotyczy SX1276. Dla SX1262/CC1101/LR1121 traktuj jako `n/a`.
- Stare opcje `diagnostic_publish_*` zostały jako kompatybilne/zaawansowane, ale nie są zalecane.

## `hint_code` w skrócie

Jeden kod na podsumowanie. Warunki, progi i co zrobić: [DIAGNOSTIC_PL.md](DIAGNOSTIC_PL.md#hint_code-co-płytka-uważa-za-problem).

| Kod | Znaczenie w jednym zdaniu |
|---|---|
| `GOOD` | ramki się dekodują, mało dropów |
| `OK` | brak znanego wzorca; czytaj liczniki |
| `NO_DATA` | odbiornik ani razu się nie wyzwolił: antena, częstotliwość, połączenia |
| `RX_NO_MATCH` | coś nadaje, nic nie przechodzi filtru: `listen_mode` |
| `ALL_DROPPED` | ramki docierają, żadna się nie dekoduje |
| `WEAK_SIGNAL` | wszystko słabe: antena albo miejsce |
| `BUSY_ETHER_WEAK_TRASH` | dropy to dalecy sąsiedzi; zwykle niegroźne |
| `SX1276_BUSY_ETHER` | to samo na SX1276, gęsty eter |
| `SX1276_RX_NOISY` | SX1276 z dużą liczbą fałszywych albo nieczytelnych startów |
| `T1_SYMBOL_ERRORS` | dużo błędnych symboli 3-of-6: kolizje albo zakłócenia |
| `T1_BITFLIPS` | T1 się dekoduje, ale CRC często pada: pojedyncze złe bity |
| `T1_OVERLOAD_OR_MULTIPATH` | mocne T1, a CRC pada: przester albo wielodrogowość |
| `C1_WEAK_SIGNAL` | każda ramka C1 z błędem CRC, sygnał bardzo słaby |
| `C1_INTERFERENCE_OR_RX` | każda ramka C1 z błędem CRC, choć sygnał jest dobry: zakłócenie |
| `C1_OVERLOAD_OR_MULTIPATH` | mocne C1 często z błędem CRC: przester albo wielodrogowość |
| `S1_WEAK_SIGNAL` | każda ramka S1 z błędem CRC, sygnał bardzo słaby |
| `S1_INTERFERENCE_OR_RX` | każda ramka S1 z błędem CRC, choć sygnał jest dobry |
| `S1_MANCHESTER_ERRORS` | dużo ramek S1 nie przechodzi dekodowania Manchester |
| `S1_OVERLOAD_OR_MULTIPATH` | mocne S1, a CRC pada |
| `SIGNAL_TOO_STRONG` | licznik powyżej −20 dBm przesterowuje odbiornik; zastępuje kody wyżej |
| `RX_READ_FAILURES` | ramki się zaczynają, ale nie są doczytane; zastępuje kody wyżej |
