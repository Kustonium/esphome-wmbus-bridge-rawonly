# Diagnostyka

[English version](DIAGNOSTIC.md)

## Topiki MQTT

Przy:

```yaml
esphome:
  name: xiao-s3

wmbus_radio:
  diagnostic_mode: normal
```

komponent generuje:

```text
wmbus/xiao-s3/telegram
wmbus/xiao-s3/diag/summary
wmbus/xiao-s3/diag/summary_15min
wmbus/xiao-s3/diag/meter_snapshot
wmbus/xiao-s3/diag/boot
wmbus/xiao-s3/diag/config              # retain=true; efektywna konfiguracja z tego bootu
```

Użyj `topic_name`, jeśli chcesz nadpisać tylko nazwę urządzenia:

```yaml
topic_name: "xiao_s3"
```

Nie wpisuj `wmbus/` w `topic_name`.

Stare `telegram_topic` i `diagnostic_topic` nadal działają, ale są ręcznym override i generują dwujęzyczny warning.

## Tryby diagnostyczne

| Tryb | Publikacja MQTT |
|---|---|
| `off` | brak diagnostyki MQTT |
| `low` | globalne summary + hint |
| `normal` | globalne summary + summary 15-min + snapshot liczników dla `highlight_meters` + sugestie |
| `debug` | `normal` + eventy drop/RX-path, tylko dla `highlight_meters` |
| `dev` | pełna diagnostyka developerska: raw/debug payloady, eventy dla wszystkich liczników, summary 60-min, statystyki wszystkich liczników |

Deprecated aliasy:
- `medium` -> `normal`
- `full` -> `dev`
- `raw` -> `dev`

## Zalecana diagnostyka normalna

```yaml
diagnostic_mode: normal
highlight_meters:
  - "00088888"
  - "03500001"
```

To publikuje:

```text
wmbus/<topic_name>/diag/meter_snapshot
```

i śledzi okna statystyk dla ID z `highlight_meters`.

## Filtrowanie eventów

Nowa jasna nazwa:

```yaml
diagnostic_events_highlight_only: true
```

Ogranicza szczegółowe eventy diagnostyczne do liczników z `highlight_meters`.

Stara nazwa:

```yaml
diagnostic_publish_highlight_only: true
```

nadal działa, ale jest myląca i wygeneruje warning. Ta opcja **nie** włącza statystyk liczników.

## Statystyki liczników

Zalecane:

```yaml
diagnostic_mode: normal
highlight_meters:
  - "00088888"
```

Zaawansowane:

```yaml
diagnostic_meter_stats: highlighted
```

albo:

```yaml
diagnostic_meter_stats: all
```

`all` śledzi każde zdekodowane ID licznika i powinno być używane tylko w developmentcie albo kontrolowanych testach.

## `summary`

Główny topic:

```text
wmbus/<topic_name>/diag/summary
```

Ważne pola:
- `total` — kandydaci przetworzeni przez zwalidowaną ścieżkę ramek,
- `ok` — poprawne ramki,
- `dropped` — odrzucone ramki,
- `crc_failed` — błędy DLL CRC,
- `drop_pct` — globalny procent, przydatny, ale nie decydujący,
- `dropped_by_reason`,
- `dropped_by_stage`,
- `rx_path`,
- `hint_code`,
- `busy_ether_state`.

Dla SX1262, CC1101 i LR1121:

```json
"busy_ether_state": "n/a"
```

SX1276 może raportować `normal`, `aggressive`, `adaptive_active` albo `adaptive_passive`.

## `hint_code`: co płytka uważa za problem

Każde `summary` (oraz `summary_15min`, `summary_60min`) niesie jeden `hint_code`
z `hint_en`/`hint_pl`. Ten sam kod trafia do logu jako `DIAG hint:`. Liczony
jest tylko z okna danego podsumowania (60 s dla `summary`), więc jedno okno z
kilkoma złymi ramkami może pokazać kod, którego następne okno już nie ma.

Wiersze poniżej są sprawdzane **od góry i wygrywa pierwszy pasujący**. Dwa
sprawdzenia toru wejściowego idą na końcu i **zastępują** to, co wybrała lista.
Progi pochodzą z `components/wmbus_radio/diagnostics.cpp`.

Pojęcia: `total` = ramki, które doszły do parsowania, `ok` = zdekodowane,
`drop_pct` = `dropped / total`. „RSSI dropów” i „RSSI OK” to średnie RSSI
odrzuconych i zdekodowanych ramek w oknie; wiersze `C1_`, `S1_`, `T1_` biorą
średnie tylko z danego trybu.

| `hint_code` | kiedy (z kodu) | co zwykle znaczy | co zrobić | gdzie |
|---|---|---|---|---|
| `NO_DATA` | `total` = 0 i `irq_fired` = 0 | odbiornik ani razu się nie wyzwolił | sprawdź antenę, częstotliwość, połączenia | każdy układ, każdy tryb |
| `RX_NO_MATCH` | `total` = 0, `irq_fired` > 0 | coś nadaje, nic nie przechodzi filtru | sprawdź `listen_mode`, `min_preamble_bits`, tryb licznika | każdy |
| `C1_WEAK_SIGNAL` | są ramki C1, żadna nie zdekodowana, wszystkie z błędem CRC DLL; RSSI dropów C1 ≤ −95 dBm | C1 za słabe | lepsza antena albo miejsce | `c1`, `both` |
| `C1_INTERFERENCE_OR_RX` | jak wyżej, ale RSSI dropów C1 > −95 dBm | C1 słychać dość dobrze, a i tak wszystko uszkodzone: zakłócenie albo ustawienia odbiornika | szukaj nowego źródła 868 MHz przy płytce, porównaj z drugim odbiornikiem ([scenariusz 20](TROUBLESHOOTING_PL.md#20-nagle-prawie-każda-ramka-c1-ma-błąd-crc-na-wszystkich-licznikach-naraz-zaawansowane)) | `c1`, `both` |
| `C1_OVERLOAD_OR_MULTIPATH` | ≥ 3 błędy CRC C1 i ≥ 5 % ramek C1; RSSI OK C1 ≥ −65, RSSI dropów C1 ≥ −80 | mocne C1, a mimo to uszkodzone: przester albo wielodrogowość | odsuń antenę o 0,5–2 m, obróć ją, stłum sygnał, zdejmij wzmacniacz | `c1`, `both` |
| `S1_WEAK_SIGNAL` | są ramki S1, żadna nie zdekodowana, wszystkie z błędem CRC; RSSI dropów S1 ≤ −95 dBm | S1 za słabe | lepsza antena albo miejsce | `s1` |
| `S1_INTERFERENCE_OR_RX` | jak wyżej, RSSI dropów S1 > −95 dBm | zakłócenie albo ustawienia odbiornika | jak przy `C1_INTERFERENCE_OR_RX` | `s1` |
| `S1_MANCHESTER_ERRORS` | ≥ 20 % ramek S1 odrzuconych na etapie Manchester | kolizje, zakłócenia albo brak synchronizacji z timingiem S-mode 32,768 kbps | zob. [scenariusz 10](TROUBLESHOOTING_PL.md#10-tryb-s1-nic-nie-odbiera) | `s1` |
| `S1_OVERLOAD_OR_MULTIPATH` | dowolny błąd CRC S1; RSSI OK S1 ≥ −65, RSSI dropów S1 ≥ −80 | mocne S1, a mimo to uszkodzone | przestaw albo obróć antenę, stłum sygnał | `s1` |
| `T1_OVERLOAD_OR_MULTIPATH` | dowolny błąd CRC T1; RSSI OK T1 ≥ −65, RSSI dropów T1 ≥ −80 | mocne T1, a mimo to uszkodzone | przestaw albo obróć antenę, stłum sygnał, zdejmij wzmacniacz | `t1`, `both` |
| `SX1276_BUSY_ETHER` | SX1276; `drop_pct` ≥ 40, RSSI dropów ≤ −90, RSSI OK ≥ −82, różnica ≥ 10 dB; oraz `false_start_like` ≥ 40 albo `raw_drain_attempted` ≥ 20 albo przepełnienie FIFO | gęsty eter: dużo dalekich lub nakładających się liczników, nie zła antena | zob. [scenariusz 8](TROUBLESHOOTING_PL.md#8-którego-sx1276_busy_ether_mode-używać-zaawansowane) | SX1276 |
| `BUSY_ETHER_WEAK_TRASH` | `drop_pct` ≥ 40, RSSI dropów ≤ −90, RSSI OK ≥ −82, różnica ≥ 10 dB | jak wyżej, inne układy: dropy to dalecy sąsiedzi | zwykle nic; sprawdź, czy Twoje liczniki się dekodują | każdy układ |
| `WEAK_SIGNAL` | `drop_pct` ≥ 60, RSSI dropów ≤ −92, a do tego nic nie zdekodowane albo RSSI OK ≤ −86 | wszystko słabe | lepsza antena albo miejsce | każdy |
| `T1_SYMBOL_ERRORS` | ≥ 200 symboli T1 i ≥ 5 % błędnych 3-of-6 | kolizje, zakłócenia, błędy bitów | sprawdź źródła zakłóceń, porównaj z drugim odbiornikiem | `t1`, `both` |
| `T1_BITFLIPS` | błędy CRC T1 ≥ 10 % ramek T1, błędnych symboli < 2 % | ramki się dekodują, ale pojedyncze bity są złe | szukaj przerywanego zakłócenia przy płytce | `t1`, `both` |
| `SX1276_RX_NOISY` | SX1276; `drop_pct` ≥ 20, a do tego `preamble_read_failed` ≥ 20 albo `payload_size_unknown` ≥ 10 | dużo fałszywych albo nieczytelnych startów | zob. [scenariusz 4](TROUBLESHOOTING_PL.md#4-dużo-false_start_like-probe_start_aborted-albo-preamble_read_failed-zaawansowane) | SX1276 |
| `GOOD` | coś zdekodowane, `drop_pct` ≤ 10 | łącze stabilne | nic | każdy |
| `ALL_DROPPED` | ramki doszły do parsowania, żadna nie zdekodowana, żaden wiersz wyżej nie pasował | zły `listen_mode` albo za słabo, albo kolizje | sprawdź `listen_mode` względem tego, co nadają liczniki | każdy |
| `OK` | nic z powyższych | brak znanego wzorca | czytaj liczniki ([scenariusz 1](TROUBLESHOOTING_PL.md#1-summary-wygląda-dobrze-ale-licznik-nadal-gubi-pakiety-zaawansowane)) | każdy |

Sprawdzane na końcu; gdy pasuje, zastępuje kod z listy wyżej:

| `hint_code` | kiedy (z kodu) | co zwykle znaczy | co zrobić | gdzie |
|---|---|---|---|---|
| `SIGNAL_TOO_STRONG` | najsilniejsza ramka w oknie przyszła powyżej −20 dBm (ma pierwszeństwo) | tor odbiorczy się przesterowuje; giną ramki tego i innych liczników | odsuń płytkę o kilka metrów, celuj w około −30 do −60 dBm; podpowiedź podaje licznik | każdy; płytki z LNA (Heltec V4) pokazują ok. 10 dB za dużo |
| `RX_READ_FAILURES` | nieudanych odczytów ≥ 5 i więcej niż zdekodowanych ramek; nieudane odczyty = `payload_read_failed` + `irq_start.no_data` (to drugie nie na SX1276) | ramki się zaczynają, ale nie są doczytane do końca: zakłócenia przy płytce albo nadajnik za blisko | szukaj zasilaczy, ładowarek, komputera, sterowników LED przy płytce; przy `long_gfsk_packets: true` porównaj z `false` | każdy |

Sam `drop_pct` potrafi zmylić (zob. `irq_fired` niżej), więc kod to wskazówka,
gdzie patrzeć w licznikach, a nie wyrok.

## `meter_snapshot`

Główny topic:

```text
wmbus/<topic_name>/diag/meter_snapshot
```

To najlepsza metryka do testów A/B.

Porównuj:
- `count_window`,
- `win_avg_interval_s`,
- `win_interval_n`.

Nie oceniaj zmian RF tylko po globalnym `drop_pct`. Bardziej agresywny tryb może podnieść `drop_pct`, a jednocześnie odzyskać więcej ramek dla ważnych liczników.

### Pola RSSI

`last_rssi` to poziom ostatniej ramki, dla której udało się zmierzyć sygnał. `win_avg_rssi` to średnia z okna.

Uśredniane są wyłącznie ramki z rzeczywistym pomiarem. Ramka, dla której radio nie oddało poziomu, jest raportowana jako **-127 dBm** („nie zmierzono") i **nie wchodzi do średnich** — inaczej zaniżałaby statystykę wartością, która nie jest siłą sygnału. Z tego samego powodu `last_rssi` zachowuje poprzedni zmierzony odczyt zamiast przeskakiwać na wartość znacznika.

Konsekwencje przy czytaniu snapshotu:

- `win_avg_rssi: 0` oznacza **brak zmierzonych próbek w oknie**, a nie 0 dBm. Okno może przy tym zawierać ramki — liczniki pakietów rosną niezależnie od pomiaru.
- `last_rssi: 0` na liczniku, który dopiero się pojawił, oznacza to samo: żadna jego ramka nie miała jeszcze pomiaru.
- Wartości `-126` i `-127` traktuj jako brak danych. Heurystyki RF w komponencie również je pomijają.

Rozkład tych wartości między licznikami jest osobnym narzędziem diagnostycznym — patrz TROUBLESHOOTING, sekcja o wąskim paśmie RSSI.

Te pola żyją wewnątrz payloadów diagnostycznych, więc wymagają trybu diagnostycznego. `publish_rssi` to osobna, niezależna opcja: publikuje poziom ostatniej ramki każdego licznika na `wmbus/<topic_name>/rssi/<meter_id>` **niezależnie od `diagnostic_mode`**, jako zwykłą liczbę całkowitą, a dla ramek bez pomiaru po prostu milczy, zamiast wysyłać znacznik. Pól diagnostycznych używaj do czytania obrazu RF płytki; `publish_rssi` — żeby dostać w Home Assistant osobną encję siły sygnału per licznik i per płytka. Pełny opis w CONFIG_REFERENCE_MINIMAL.

## `listen_mode_filter_after_parse`

Domyślnie:

```yaml
listen_mode_filter_after_parse: false
```

Tryb konserwatywny. Zalecany, gdy liczniki są blisko i stabilne.

Eksperymentalnie:

```yaml
listen_mode_filter_after_parse: true
```

Może pomóc przy dalszych licznikach, ścianach albo częściowo traconych ramkach. Zwykle zwiększa:
- `false_start_like`,
- `payload_size_unknown`,
- `t1_decode3of6`.

Oceniaj po `meter_snapshot`, nie po samym summary.

## Wyzwolenia odbiornika: `irq_fired`

`irq_fired` liczy samo przerwanie danych, przed jakimkolwiek parsowaniem. To
jedyny licznik, który rozdziela „nic nie usłyszałem" od „usłyszałem i zgubiłem
dalej", a bez niego `drop_pct` myli: ramka, której radio nigdy nie podjęło, nie
liczy się jako odrzucona, więc wskaźnik *poprawia się*, gdy odbiór się psuje.

Zmierzone na pięciu płytkach w jednym oknie: płytka z najgorszą konwersją
(`total / irq_fired` = 11%) słyszała najwięcej liczników, a płytka z najniższym
`drop_pct` (8%) dowoziła połowę tego co płytka z najwyższym (21%).
**Czytać `irq_fired` obok `dropped`, nigdy samego `drop_pct`.**

Rozdziela też podpowiedź „brak ramek" na dwa stany (wszystkie kody:
[`hint_code`](#hint_code-co-płytka-uważa-za-problem)):

| podpowiedź | znaczenie |
|---|---|
| `NO_DATA` | zero wyzwoleń - antena, częstotliwość albo połączenia |
| `RX_NO_MATCH` | wyzwolenia bez ramek - coś NADAJE; sprawdź `listen_mode`, `min_preamble_bits` i tryb licznika |
| `SIGNAL_TOO_STRONG` | ramka w oknie przyszła powyżej -20 dBm; tor odbiorczy się przesterowuje - odsuń płytkę o kilka metrów (podpowiedź podaje licznik) |
| `RX_READ_FAILURES` | co najmniej 5 nieudanych odczytów i więcej niż zdekodowanych ramek (na SX1262, LR1121 i CC1101 łącznie z przerwaniami, które nie oddały żadnych bajtów, `irq_start.no_data`) - ramki się zaczynają, ale nie kończą; zakłócenia przy płytce albo nadajnik za blisko. Nie dochodzą do sprawdzenia CRC, więc podpowiedzi oparte na CRC ich nie widzą |

### Na czym ruszyło każde wyzwolenie: `irq_start`

`rx_path.irq_start` (oraz, przy `diagnostic_mode: dev`, linia logu `irq_start:`) dzieli `irq_fired`
według pierwszych bajtów, które radio oddało po sync wordzie, przed
jakimkolwiek dekodowaniem. Sześć pól sumuje się do `irq_fired`:

| pole | pierwsze bajty | znaczenie |
|---|---|---|
| `t1` | cokolwiek poza `0x54` | czytane jako początek T1 (3-z-6) |
| `c1a` | `0x54 0xCD` | tryb C, format ramki A |
| `c1b` | `0x54 0x3D` | tryb C, format ramki B |
| `c_other` | `0x54`, potem coś innego | prefiks trybu C z nieznanym bajtem formatu |
| `s1` | - | `listen_mode: s1` (Manchester, bez wczesnej klasyfikacji) |
| `no_data` | - | przerwanie, ale za mało bajtów, żeby sklasyfikować |

Sam sync word nie odróżni T1 od C1: oba mają `0x543D`. Odbiornik w
`listen_mode: c1`, którego wszystkie wyzwolenia to `t1`, łapie ruch T1 (albo
szum), a nie C1, którego nie umie zdekodować. Taki, który ma wyzwolenia
`c1a`/`c1b` i zero ramek, słyszy C1 i gubi je dalej. W `listen_mode: t1` jest
odwrotnie: wyzwolenia `c1a`/`c1b` oznaczają licznik C1 w zasięgu.

### Zaległe wybudzenia: `stale_wakeups_cleared`

`rx_path.stale_wakeups_cleared` liczy powiadomienia o przerwaniu, które wciąż
czekały w chwili ponownego uzbrajania odbiornika - zostały po poprzednim
uzbrojeniu, a ich danych już nie ma. Są odrzucane przed uzbrojeniem. Przed
28.09.2026 nie były: następne czekanie wracało od razu, liczyło `irq_fired`
i czytało pustą FIFO, więc lądowały w `irq_start.no_data`. **Nie** wchodzą do
`irq_fired`. Licznik rośnie o jeden na każde uzbrojenie, które zastało coś
zaległego - jedno zapobieżone fałszywe wybudzenie - a nie o liczbę powiadomień:
te i tak zlewają się w jedno wybudzenie, a SX1276 zostawia ich setki na minutę
(po jednym na zbocze DIO w trakcie ramki). Pojedyncze są normalne; stały
strumień obok wielu `no_data` znaczy, że przerwania przychodzą już po
obsłużeniu ramki.

## Stare szczegółowe opcje

Te opcje nadal się kompilują dla kompatybilności, ale są deprecated/advanced:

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

Najpierw używaj presetów `diagnostic_mode`.

## Raporty sanity podczas startu

Logi startowe zawierają informacje sanity radia, zanim zacznie się normalne diagnozowanie.

Dla `SX1262` raport sanity pokazuje skuteczne wartości YAML dla:

- `has_tcxo`
- `dio2_rf_switch`
- `long_gfsk_packets`
- `rx_gain`

Ryzykowne ustawienia są wypisywane jako warningi. Nie blokują startu, bo część użytkowników może świadomie testować niepełne albo nietypowe konfiguracje.

Dla SX1262 dostępne są dwie dodatkowe opcje YAML sterujące obsługą błędów urządzenia przy starcie:

- `clear_device_errors_on_boot: true|false` — gdy `true`, komponent wysyła komendę Semtech `ClearDeviceErrors` przy starcie, dzięki czemu zatrzaśnięte błędy z poprzedniego cyklu zasilania nie pozostają aktywne.
- `publish_dev_err_after_clear: true|false` — gdy `true`, snapshot `dev_err` SX1262 (przed/po wyczyszczeniu) jest jednorazowo publikowany po starcie do celów diagnostycznych.

Dla `SX1276` raport sanity pokazuje, czy `tcxo_pin` jest skonfigurowany. Brak `tcxo_pin` jest OK dla zwykłych płytek SX1276. Warianty TCXO, takie jak LILYGO T3 V3.0 TCXO OLED LoRa32, wymagają jawnego pinu zależnego od płytki, np. `tcxo_pin: GPIO12`.

Te raporty opisują konfigurację YAML. Nie wykrywają automatycznie okablowania płytki.

## Dostępność MQTT

Publikacja MQTT jest celowo oddzielona od odbioru radiowego.

Jeżeli MQTT jest niedostępne, odebrane ramki nadal są logowane lokalnie, a publikacja MQTT jest pomijana z ograniczanym czasowo ostrzeżeniem. To pomaga oddzielić problemy RF od problemów transportu.

Jeżeli lokalnie widzisz linie `Have data` (z `log_language: pl`: `Odebrano dane`), ale backend nic nie odbiera, debuguj MQTT. Jeżeli nie widzisz lokalnych linii `Have data`, najpierw debuguj RF i konfigurację płytki.

## Raport konfiguracji przy starcie

Przy każdym starcie, i ponownie przy cyklicznej linii boot-log, komponent
wypisuje **efektywną konfigurację tej płytki** — jedna opcja na linię, oznaczona
tak, żeby dało się odróżnić wybór od dziedziczenia:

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

Znaczniki:

| znacznik | znaczenie |
|---|---|
| `(required)` | wymagane; `radio_type` |
| `(set)` | brak domyślnej w schemacie — pin, nazwa topiku |
| `(default)` | obecne i równe domyślnej ze schematu |
| `(CHANGED, default: X)` | ustawione przez Ciebie i różne od `X` |
| `not set (default: X)` | nieobecne; obowiązuje `X` |
| `(from diagnostic_mode: X)` | nie ustawione przez Ciebie; wartość pochodzi z presetu `diagnostic_mode` `X` (przełączniki w `[diagnostics]`, np. `diagnostic_verbose`) |

Lista powstaje przy kompilacji **ze schematu**, więc domyślna nie może rozjechać
się z tym, czego naprawdę używa sterownik. Wypisywane są wyłącznie opcje
dotyczące wybranego radia — `has_tcxo` nigdy nie pojawi się przy `CC1101`.

Po co to jest: wcześniej log pokazywał kilka ręcznie wybranych kontroli, więc
wszystko poza tą listą było niewidoczne, a źle skonfigurowana płytka i tak
wyglądała zdrowo. Z raportem pytanie od użytkownika da się rozstrzygnąć z samego
logu, a zdanie „przecież tego nie zmieniałem" staje się sprawdzalne.

## Kontrole sanity per radio

Poza raportem każde radio loguje te kontrole, których niepowodzenie jest
**ciche** — płytka startuje, log wygląda dobrze, a odbioru nie ma albo jest zły:

- **SX1262** — `has_tcxo` (płytka z TCXO bez tego może nie odbierać nic),
  `dio2_rf_switch`, `long_gfsk_packets` (długie ramki T1), `rx_gain` oraz
  **`rf_sw_pin`**: wymagany na XIAO ESP32-S3 + Wio-SX1262 (`GPIO38`), a bez niego
  płytka jest głucha o jakieś 30 dB, wyglądając przy tym całkiem zdrowo.
- **SX1276** — `tcxo_pin` (LilyGO T3 V3.0 TCXO używa `GPIO12`).
- **CC1101** — bramka eksperymentalna oraz `gdo0_pin`/`gdo2_pin`, żeby okablowanie
  dwóch przerwań było potwierdzone, a nie domniemane.
- **LR1121** — `tcxo_voltage`, `tcxo_startup_ticks`, `rx_bandwidth` wobec
  wymaganego `2*fdev + bitrate`, `payload_length`, `rx_boosted` oraz etapy
  kalibracji przy znanym stanie przejściowym `HF_XOSC_START`.

## Ukrywanie numerów liczników na zrzutach

Do posta na forum albo zgłoszenia log może pokazywać zastępcze numery zamiast
prawdziwych. Dopisz w YAML płytki przełącznik:

```yaml
switch:
  - platform: template
    name: "Anonimizacja"
    optimistic: true
    restore_mode: ALWAYS_OFF
    turn_on_action:
      - lambda: esphome::wmbus_radio::set_log_anonymize(true);
    turn_off_action:
      - lambda: esphome::wmbus_radio::set_log_anonymize(false);
```

Włączasz, robisz zrzut, wyłączasz.

- **Zmienia się tylko tekst logu:** `Odebrano dane … id:`, `★ [id:…]`,
  `LICZNIK … id=`, `TARGET`, `FREQERR`, listy liczników w statystykach bufora.
  Surowy hex uciętych i odrzuconych pakietów zastępuje `(ukryte: anonimizacja)`.
  MQTT, dodatek, `on_frame` i wszystko, co jest przekazywane dalej, dostają
  prawdziwe numery.
- **Numer zastępczy:** każda cyfra ID plus odpowiadająca jej cyfra dzisiejszej
  daty (UTC, `RRRRMMDD`), modulo 10; litery hex przesuwają się w obrębie `A`-`F`.
  17.11.2026 `03528107` zmienia się w `23789214`. W danym dniu ten sam licznik
  dostaje ten sam numer na każdej płytce, więc zrzuty z dwóch płytek da się
  zestawić.
- **Bez zegara** (brak `time:` i nikt go nie ustawił) numery pokazują się jako
  `????????`, nigdy jako prawdziwe.
- **To zasłona, nie szyfrowanie.** Metoda jest publiczna; kto zna dzień zrzutu,
  odwróci ją. Chroni tylko przed wystawieniem prawdziwych numerów na widok.
- Linie wypisane przed włączeniem przełącznika, np. raport konfiguracji przy
  starcie z `highlight_meters`, się nie zmieniają.
