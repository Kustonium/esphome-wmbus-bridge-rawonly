# wmbus_radio — minimalna referencja konfiguracji

[English version](CONFIG_REFERENCE_MINIMAL.md)

## Podstawowe

| Opcja | Domyślnie | Status | Opis |
|---|---:|---|---|
| `radio_type` | wymagane | publiczna | `SX1262`, `SX1276`, `CC1101`, `LR1121` |
| `topic_name` | `esphome.name` | publiczna | nazwa bazowa topiców: `wmbus/<topic_name>/...`; bez `/`, spacji, `+`, `#` |
| `listen_mode` | `both` | publiczna | `t1`, `c1`, `both` = tylko T1/C1, `s1` = tylko eksperymentalny S1 |
| `frequency` | zależnie od trybu | publiczna | opcjonalne nadpisanie; T1/C1/both domyślnie `868.950 MHz`, S1 domyślnie `868.300 MHz` |
| `diagnostic_mode` | `off` | publiczna | `off`, `low`, `normal`, `debug`, `dev` |
| `log_language` | `en` | publiczna | język komunikatów w logu urządzenia: `en` albo `pl`; do firmware trafia tylko wybrany. Nie wpływa na dane MQTT |
| `highlight_meters` | puste | publiczna | ID liczników do wyróżnienia i statystyk w `normal/debug`; **nie filtruje MQTT** |
| `forward_meters` | puste | publiczna | whitelista ID publikowanych na `wmbus/<topic_name>/telegram`; lista ID albo `true` = użyj `highlight_meters`; puste = wysyłaj wszystko. Dla zaawansowanych: własna lambda może ją podmienić w trakcie pracy przez `id(<id wmbus_radio>).set_forward_meters("id1,id2")` (pusty tekst = wszystko), np. z `mqtt: on_message:`; zmiana trafia do logu, a `<diag>/config` pokazuje ją jako CHANGED at runtime |
| `publish_rssi` | `false` | publiczna | publikuj RSSI ostatniej ramki każdego licznika na `wmbus/<topic_name>/rssi/<meter_id>`; patrz sekcja niżej |
| `repeater` | `false` | publiczna | tylko odbiornik radiowy: bez MQTT w ogóle (bez tematów, bufora i statystyk awarii), ramki wychodzą tylko przez `on_frame` (np. ESP-NOW do płytki-mostu, gotowy układ w [`examples/repeater-espnow`](../examples/repeater-espnow/README_PL.md)); YAML może wtedy nie mieć `mqtt:` |
| `spectrum_scanner` | `false` | publiczna | LR1121, SX1262 i CC1101: na polecenie z zakładki Analizator widma w dodatku płytka przemiata pasmo 868 MHz; patrz [Skaner widma](#skaner-widma) |
| `receiver_task_stack_size` | `3072` | zaawansowana | stos osobnego taska RX, zakres `2048..16384` |
| `listen_mode_filter_after_parse` | `false` | eksperymentalna | agresywniejsze filtrowanie po parserze; testować po licznikach, nie po samym globalnym drop% |
| `use_noise_floor_threshold` | `false` | eksperymentalna | próg przerywania słabych startów liczony od ZMIERZONEJ podłogi szumu zamiast od średniej udanych odbiorów; pomiar (`noise_floor_dbm`) działa zawsze, ta opcja tylko go używa |
| `noise_floor_margin_db` | `6` | eksperymentalna | ile dB nad podłogą szumu musi być start, żeby próbować (0–30); działa tylko przy `use_noise_floor_threshold: true` |
| `highlight_ansi` | `false` | publiczna | kolorowanie ANSI wyróżnionych liczników w logu |
| `highlight_tag` | `wmbus_user` | publiczna | tag logu dla wyróżnionych liczników |
| `highlight_prefix` | `"★ "` | publiczna | prefiks linii logu wyróżnionego licznika |
| `allow_untested_framework` | `false` | wymaga jawnej zgody | wymagane do zbudowania na frameworku `arduino`; domyślnie kompilacja jest przerywana |
| `mark_as_handled` | `false` | publiczna | opcja wewnątrz `on_frame:`; liczy ramkę jako obsłużoną w logu; **nie** wyłącza publikacji MQTT (do tego `repeater` albo `forward_meters`) |

## Tryby nasłuchu i częstotliwość

| Tryb | Znaczenie | Domyślna częstotliwość | Uwagi |
|---|---|---:|---|
| `t1` | tylko T1 | `868.950 MHz` | standardowy tryb dla wielu liczników |
| `c1` | tylko C1 | `868.950 MHz` | osobny odbiór C1 |
| `both` | tylko T1/C1 | `868.950 MHz` | nie obejmuje S1 |
| `s1` | tylko S1 | `868.300 MHz` | eksperymentalny tryb diagnostyczny/kompatybilności |

`frequency:` opcjonalnie nadpisuje częstotliwość. Bez tej opcji komponent wybiera wartość domyślną dla trybu. Przykład nadpisania dla testów S1:

```yaml
wmbus_radio:
  listen_mode: s1
  frequency: 868.36
```

Poprawny telegram S1 jest publikowany na `wmbus/<topic_name>/telegram` tak samo jak poprawne telegramy T1/C1. To nie oznacza dekodowania wartości licznika na ESP; tym nadal zajmuje się backend, np. `wmbusmeters`.

## Opcje zależne od radia

| Opcja | Radio | Domyślnie | Status | Opis |
|---|---|---:|---|---|
| `has_tcxo` | `SX1262` | `false` | publiczna | włącz dla płytek SX1262 z TCXO; brak może dawać objaw „Radio active, ale brak ramek” |
| `dio2_rf_switch` | `SX1262` | `true` | publiczna | sterowanie przełącznikiem RF przez DIO2 |
| `rx_gain` | `SX1262` | `boosted` | publiczna | `boosted` albo `power_saving` |
| `long_gfsk_packets` | `SX1262` | `false` | publiczna | zalecane dla długich ramek T1; brak może powodować ucinanie/dropy. Gdy licznik w zasięgu tego wymaga, płytka to zgłasza: ostrzeżenie w logu i sugestia `ENABLE_LONG_GFSK_PACKETS`, po dwukrotnym odebraniu tej samej za długiej ramki T1 |
| `sx1262_rx_bandwidth` | `SX1262` | `234khz` | publiczna | `234khz` (domyślne od 15.11.2026, zmierzone jako lepsze od 312 kHz dla T1 i C1), `312khz` (wartość odziedziczona, wcześniej domyślna), `156khz`. Działa dla `listen_mode: t1`, `both` **i `c1`**; `s1` ignoruje — jego 234,3 kHz jest zmierzone i przypięte. Do 25.09.2026 `c1` też był przypięty do 234,3 kHz, wartości zmierzonej tylko dla S1 |
| `fem_ctrl_pin`, `fem_en_pin`, `fem_pa_pin` | `SX1262` | brak | zależna od płytki | piny zewnętrznego front-endu RF, np. Heltec V4 |
| `rf_sw_pin` | `SX1262` | brak | zależna od płytki | bramka wewnętrznego przełącznika RF modułu; wymagane na XIAO ESP32-S3 + Wio-SX1262 (`GPIO38`), inaczej czułość niższa o ~30 dB |
| `cc1101_rx_bandwidth` | `CC1101` | `232khz` | public | filtr odbiornika T1/C1: `232khz` (domyślne od 16.11.2026, zmierzone jako lepsze od 325 kHz przy progu, bez strat na mocnych ramkach), `325khz` (TI AN067, obejmuje też liczniki ze skrajnym przesunięciem częstotliwości), `270khz`. Tylko w YAML. |
| `sx1276_busy_ether_mode` | `SX1276` | `normal` | publiczna | `normal`, `aggressive`, `adaptive`; podnosić dopiero przy **zmierzonym** przeciążeniu (`fifo_overrun`/`truncated` > 0) — `adaptive` przerywa słabe starty i kosztuje ok. 12 dB czułości |
| `tcxo_pin` | `SX1276` | brak | zależna od płytki | opcjonalny pin TCXO enable; ustawiany HIGH przed inicjalizacją SX1276 |
| `busy_pin` | `SX1262`, `LR1121` | wymagane | publiczna | linia BUSY; bez niej sterownik nie odróżni „jeszcze nie gotowy" od „odpowiedział". Na `LR1121` kompilacja bez niej się zatrzymuje; na `SX1262` nie jest wymuszana, ale bez niej sterownik nie czeka na układ, więc zawsze ją podłącz |
| `rf_switch` | `SX1262` | brak | zależna od płytki | wymuszenie stanu przełącznika RF; ustawiaj tylko gdy dokumentacja płytki tego wymaga |
| `clear_device_errors_on_boot` | `SX1262` | `false` | zaawansowana | kasuj rejestr błędów układu przy starcie; **zalecane na płytkach z TCXO** — bez tego `XOSC_START_ERR` jest tam zapalone zawsze i nic nie znaczy |
| `publish_dev_err_after_clear` | `SX1262` | `false` | zaawansowana | opublikuj ponownie odczytany stan błędów po skasowaniu; jedyny sposób, by zobaczyć go na węźle, który nic nie odbiera |
| `cc1101_allow_experimental` | `CC1101` | `false` | wymaga jawnej zgody | wymagane do uruchomienia CC1101 |
| `cc1101_carrier_sense` | `CC1101` | `true` | zaawansowana | synchronizacja T1/C1 liczy się tylko przy wykrytej nośnej; `false` zmierzono jako szkodliwe (synchronizacje na szumie), tylko w YAML. Pomiary: [testy CC1101 RX](dev/CC1101_RX_BENCH_PL.md) |
| `cc1101_sync_15_16` | `CC1101` | `false` | zaawansowana | słowo synchronizacji T1/C1: `false` = musi zgadzać się 16 z 16 bitów, `true` = 15 z 16; wykrywanie nośnej działa w obu przypadkach. S1 zawsze używa 15/16 |
| `cc1101_rx_state_wait` | `CC1101` | `false` | zaawansowana | przy restarcie RX czeka, aż układ potwierdzi stan IDLE, a potem RX, zamiast wysyłać komendy na ślepo |
| `cc1101_idle_rx_refresh` | `CC1101` | `false` | zaawansowana | odświeża RX mniej więcej co 50 ms, gdy nic nie przychodzi; pomaga przy jednym lub kilku licznikach z długimi przerwami, przy setkach liczników kosztuje 2–3 punkty na mocnych ramkach |
| `gdo0_pin`, `gdo2_pin` | `CC1101` | wymagane | publiczna | dual IRQ; single-IRQ CC1101 nie jest wspierany |
| `spi_data_rate` | wszystkie | `2000000` (2 MHz) | zaawansowana | zegar SPI **tego urządzenia**, nie całej magistrali. Obniż, zanim zaczniesz podejrzewać układ: moduł na przewodach dupont potrafi gubić bity przy 2 MHz nawet na zdrowych 3,3 V, a objaw jest cichy — rejestry odczytują się jako wartości domyślne i radio zachowuje się jak źle skonfigurowane. Sprawdź `reg_write_retries` w linii `CC1101 debug status`: wartość > 0 potwierdza nieudaną weryfikację zapisu |
| `lr1121_allow_experimental` | `LR1121` | `false` | wymaga jawnej zgody | wymagane do uruchomienia LR1121 |
| `sx1262_tcxo_startup_ms` | `SX1262` | `1` | publiczna | 1-20 ms, przez które chip czeka na TCXO po każdym zasileniu go przez DIO3 (tylko z `has_tcxo: true`). Do 28.09.2026 stałe 1 ms; własny sterownik Helteca używa 5 na V4 |
| `sx1262_stream_poll_ms` | `SX1262` | `15` | stanowiskowa | tylko z `long_gfsk_packets: true`: jak często (ms, `0`–`15`) ścieżka długich ramek czyta wskaźnik RX radia. `0` to stara ciasna pętla, która gubiła słabe ramki przez ruch SPI w trakcie odbioru; `15` je odzyskało (zmierzone 12–16.10.2026) |
| `sx1262_stream_quiet_ms` | `SX1262` | `0` | stanowiskowa | tylko z `long_gfsk_packets: true`: przez pierwsze N ms (`0`–`12`) po słowie synchronizacji nie odzywa się do radia po SPI; otwarte pytanie stanowiskowe, `0` zachowuje obecne działanie |
| `sx1262_force_long_stream` | `SX1262` | `false` | stanowiskowa | tylko z `long_gfsk_packets: true`: każda ramka idzie ścieżką długich ramek, dla stanowisk bez długich ramek |
| `sx1262_regulator` | `SX1262` | `ldo` | stanowiskowa | regulator zasilania układu: `ldo` (domyślny po resecie, nic nie wysyła) albo `dcdc`. Zmierzone 19.10.2026: bez różnicy w odbiorze |
| `tcxo_voltage` | `LR1121`, `SX1262` | `3.0v` | publiczna | napięcie TCXO modułu; DIO3 w SX1262 to wyjście regulowane z chipu, więc złe napięcie to realne ryzyko dla TCXO, nie kosmetyka |
| `tcxo_startup_ticks` | `LR1121` | `3000` | zaawansowana | czas rozruchu TCXO w taktach 32,768 kHz (~91,6 ms) |
| `rx_bandwidth` | `LR1121` | `234300` | zaawansowana | szerokość pasma RX w Hz |
| `min_preamble_bits` | `SX1262`, `SX1276`, `LR1121` | `16` | zaawansowana | ile bitów preambuły radio musi zobaczyć, zanim zacznie odbiór. **Dla `listen_mode: t1` i `both` maksimum to 16** — preambuła T1 jest krótsza niż 24 bity, więc `24` i `32` dają zero odebranych ramek (zmierzone: 184 wyzwolenia, 0 ramek) i są odrzucane przy walidacji. `8` działa, ale kosztuje ok. 16% słyszanych liczników. Na `SX1276` nie ma wartości `32`. Nie mylić z długością preambuły nadawanej — to osobne pole `SetPacketParams`, nieustawiane z YAML-a |
| `payload_length` | `LR1121` | `255` | zaawansowana | stała długość przechwycenia; host przycina telegram według zdekodowanego pola L. To sufit, na którym ramka jest ucinana — chyba że włączone jest `lr1121_auto_length` |
| `lr1121_auto_length` | `LR1121` | `false` | zaawansowana | czyta pole L nadchodzącej ramki i kończy przechwycenie na jej prawdziwej długości zamiast na `payload_length`. Znosi sufit 255 B: zmierzone 326 B surowych w T1, 434 w S1 i 219 w C1 z jednej ramki. Wymaga `lr1121_sync_probe` i `lr1121_drain`, wyklucza się z `lr1121_expected_len_override`. Domyślnie wyłączone, bo zapisuje niezadokumentowany rejestr zweryfikowany wobec jednego firmware radia |
| `rx_boosted` | `LR1121` | `true` | zaawansowana | +2 dB czułości kosztem ok. 2 mA |
| `bitrate` | `LR1121` | `100000` | zaawansowana | bitrate GFSK |
| `deviation` | `LR1121` | `50000` | zaawansowana | dewiacja GFSK |

`tcxo_pin` dotyczy tylko SX1276. Dla SX1262 używaj `has_tcxo`.

`rf_sw_pin` to nie to samo co `dio2_rf_switch`. DIO2 wybiera kierunek TX/RX wewnątrz układu; `rf_sw_pin` otwiera bramkę przełącznika RF w module i decyduje, czy tor antenowy w ogóle przewodzi. Na płytkach, które tego wymagają, potrzebne są obie opcje.

`wmbus_radio` nie zgaduje okablowania płytki. Opcje takie jak TCXO, RF switch i FEM muszą wynikać ze schematu płytki albo dokumentacji producenta.

## Topiki MQTT

Preferuj `topic_name`.

| Topik | Skąd się bierze | Uwagi |
|---|---|---|
| `wmbus/<topic_name>/telegram` | każda poprawna ramka (lub tylko `forward_meters`) | główne wyjście dla bridge/wmbusmeters |
| `wmbus/<topic_name>/rx` | ta sama poprawna ramka co na `telegram` | strukturalne metadane odbioru; domyślnie QoS 1, bez retain |
| `wmbus/<topic_name>/diag` | drop/rx_path eventy + kopia boot event | główny temat diagnostyczny, bez retain |
| `wmbus/<topic_name>/diag/summary` | co `diagnostic_summary_interval` | globalne summary |
| `wmbus/<topic_name>/diag/summary_15min` | co 15 min | `normal`+ |
| `wmbus/<topic_name>/diag/summary_60min` | co 60 min | tylko `dev`, chyba że wymusisz stare flagi |
| `wmbus/<topic_name>/diag/meter_snapshot` | snapshot liczników | `normal`+ z `highlight_meters`; w `dev` wszystkie |
| `wmbus/<topic_name>/diag/boot` | raz po starcie | `retain=true`; boot idzie też jako kopia do root `diag` bez retain |
| `wmbus/<topic_name>/diag/config` | raz po starcie | `retain=true`; snapshot efektywnej konfiguracji (`{radio, lines[]}`), konsumowany przez kafelki płytek w dodatku. Publikowany przy każdym `diagnostic_mode`, także `off` |
| `wmbus/<topic_name>/diag/settings` | raz po starcie | `retain=true`; ustawienia, które dodatek może zmieniać bez kompilacji (`{v, radio, listen_mode{value, source, yaml, options, unsupported, weak}, <klucz>{value, source, yaml, options}...}`). Publikowany przy każdym `diagnostic_mode`, także `off` |
| `wmbus/<topic_name>/set/<klucz>` | subskrybowany | `listen_mode` (`t1`, `c1`, `both`, `s1`), `diagnostic_mode` (`off`, `low`, `normal`, `debug`), `publish_rssi` (`true`, `false`), na SX1262 `rx_gain` (`boosted`, `power_saving`) i `long_gfsk_packets` (`true`, `false`), na SX1276 `sx1276_busy_ether_mode` (`normal`, `aggressive`, `adaptive`); albo `yaml`. Zapis we flashu, potem restart płytki. Zapisana wartość wygrywa z YAML, dopóki nie przyjdzie `yaml` (albo sama wartość z YAML) |
| `wmbus/<topic_name>/diag/suggestion` | wykryta anomalia RF | sugestie diagnostyczne |
| `wmbus/<topic_name>/diag/busy_ether_changed` | zmiana stanu busy-ether | SX1276 + `adaptive` |
| `wmbus/<topic_name>/rssi/<meter_id>` | ramka z realnym pomiarem RSSI | tylko przy `publish_rssi: true`; `retain=true` |
| `wmbus/<topic_name>/spectrum/cmd` | subskrybowany | tylko przy `spectrum_scanner: true`; start albo stop przemiatania, patrz [Skaner widma](#skaner-widma) |
| `wmbus/<topic_name>/spectrum/state` | po starcie, przy każdej zmianie, co 10 s w trakcie skanu | `retain=true`; przy `spectrum_scanner: true`, a na LR1121, SX1262 i CC1101 bez tej opcji raz z `available: false` |
| `wmbus/<topic_name>/spectrum` | w trakcie skanu, po pierwszym całym przebiegu zakończonym co najmniej 250 ms po poprzedniej wiadomości | poziomy z przebiegów od poprzedniej wiadomości |

### Strukturalne metadane RX

Każdemu telegramowi dopuszczonemu przez `forward_meters` towarzyszy komunikat
JSON na `wmbus/<topic_name>/rx`. Nie zastępuje on HEX-a na `telegram` i nie
zawiera zdekodowanej wartości licznika. ESP nadal wyłącznie odbiera i
kwalifikuje ramkę RF; zapis do bazy pozostaje zadaniem backendu.

Payload schematu 1 zawiera:

- `boot_id` — identyfikator bieżącego uruchomienia ESP;
- `seq` — wspólny dla źródła, rosnący numer poprawnej ramki;
- `rx_task_wakeup_us` — czas `esp_timer` od uruchomienia, pobrany gdy task RX
  obudził się po IRQ; nie jest to znacznik początku transmisji ani dokładnego
  zdarzenia `RX_DONE`;
- `meter_id`, `mode` (`T1`, `C1` albo `S1`) i `rssi_dbm` (`null`, gdy sterownik
  nie dostarczył rzeczywistego pomiaru);
- `received_at` — czas ODBIORU ramki w ISO-8601 UTC z milisekundami; pole
  nieobecne, dopóki zegar płytki nie jest ustawiony (po restarcie, zanim
  odpowie SNTP)
- `frame_crc32` — IEEE CRC32 końcowych, znormalizowanych bajtów ramki, które są
  publikowane jako HEX;
- `frame_length` — liczba tych bajtów.

`/rx` jest domyślnie publikowany z QoS 1 (`rx_qos`) i `retain=false`. `seq` zwiększa się także dla
poprawnych ramek odebranych podczas braku połączenia MQTT, więc następny
opublikowany komunikat może ujawnić lukę. Luka wskazuje brak zdarzeń na
ścieżce ESP→broker→subskrybent, ale sama nie rozstrzyga, na którym odcinku
powstała. Zmiana `boot_id` rozpoczyna nową domenę numeracji.

Stare opcje ręcznego nadpisania:

| Opcja | Status | Uwagi |
|---|---|---|
| `telegram_topic` | przestarzała | ręczny override, preferuj `topic_name` |
| `diagnostic_topic` | przestarzała | ręczny override, preferuj `topic_name` |

## Whitelista przekazywania

`forward_meters` ogranicza to, co trafia na `wmbus/<topic_name>/telegram`. Typowe
zastosowanie: w eterze słychać dziesiątki liczników sąsiadów, a na brokera mają iść
tylko własne.

```yaml
wmbus_radio:
  forward_meters:
    - 44332211
    - 77665544
```

Jeżeli te same liczniki masz już w `highlight_meters`, nie przepisuj ich drugi raz —
`true` bierze listę stamtąd:

```yaml
wmbus_radio:
  highlight_meters:
    - 44332211
    - 77665544
  forward_meters: true
```

- Puste (domyślnie) albo `false` = zachowanie jak wcześniej, publikowane jest wszystko.
- `forward_meters: true` przy pustym `highlight_meters` **nie** wycisza strumienia:
  filtr się nie włącza, a w logu startowym pojawia się ostrzeżenie.
- Wpisuj ID dokładnie tak, jak pokazuje log — to ten sam zapis, którego używa
  `highlight_meters`:
  - `id:44332211` → `- 44332211` (licznik BCD, zapis dziesiętny),
  - `id:417F0666` → `- "0x417F0666"` (licznik nie-BCD, np. Diehl/IZAR).
- **Wpisy szesnastkowe ujmuj w cudzysłów.** Bez niego YAML sam zamieni `0x417F0666` na
  liczbę `1098843750` i wpis trafiłby na listę dziesiętną, gdzie nigdy z niczym nie
  zrówna. Taki przypadek jest wykrywany przy kompilacji i kończy się błędem
  z podpowiedzią, nie cichym pominięciem.
- Rozróżnienie jest jednoznaczne i nie wymaga wiedzy, który licznik jest który: A-field
  spoza BCD zawsze zawiera cyfrę A–F, a ID w BCD nigdy. Wpis czysto cyfrowy znaczy więc
  „dziesiętne", wpis z literami — „surowe".
- Formy `0x` można użyć również dla licznika BCD (`"0x00088888"` = `88888`), bo surowa
  postać istnieje dla każdego licznika.
- Po starcie log pokazuje sparsowane ID i to, czy przyszły z `highlight_meters`; stan
  filtra jest też w `dump_config()` jako `Forward whitelist:`.
- Filtr działa **po** dekodowaniu i sprawdzeniu DLL CRC, więc dopasowuje ID, które
  parser już zweryfikował.
- Diagnostyka liczy dalej **cały** eter: summary i statystyki RSSI powstają przed
  publikacją, więc widoczność sąsiedztwa zostaje. Obcinany jest sam strumień RAW.
- `target_meter_id` ma własny topic i **nie** podlega whiteliście.

## RSSI per licznik

`publish_rssi` (domyślnie `false`) publikuje siłę sygnału **ostatniej ramki danego
licznika**, osobno dla każdej płytki:

```yaml
wmbus_radio:
  publish_rssi: true
```

```text
wmbus/<topic_name>/rssi/<meter_id>    payload: -52
```

- Payload to sama liczba całkowita w dBm, bez JSON-a; `retain=true`.
- Publikowane są wyłącznie ramki z **rzeczywistym pomiarem**. Gdy sterownik nie
  zatrzasnął RSSI dla danej ramki, nie wysyłamy nic — żadnych sentineli w rodzaju
  `0`, `1` czy `-127`, bo odbiorca nie ma jak odróżnić ich od odczytu.
- Wartość pochodzi z pomiaru zrobionego przy odbiorze tej ramki (SX1276 przy
  pierwszym bajcie, SX1262/LR1121 na sync-word, CC1101 przy odczycie) — nie jest
  to średnia z okna ani pomiar szumu po odbiorze.
- Whitelista `forward_meters` obowiązuje tak samo jak dla telegramów: co nie idzie
  na `telegram`, nie ma też publikowanego RSSI.
- Po stronie dodatku **wMBus MQTT Bridge** każda płytka daje własną encję
  `signal_strength` dla tego samego licznika, więc dwa odbiorniki da się porównać.

**Czego RSSI nie mówi.** Opisuje wyłącznie ramki, które **dotarły i się
zdekodowały**. Licznik na granicy zasięgu, z którego przechodzi co dziesiąta
ramka, pokaże „lepsze" RSSI niż stabilny sąsiad, bo do statystyki trafiają tylko
jego najlepsze próby. Do pytania „czy ten licznik dochodzi" właściwym wskaźnikiem
jest statystyka odbioru 15/60 min, nie RSSI.

## Skaner widma

`spectrum_scanner` (domyślnie `false`, **LR1121, SX1262 i CC1101**) pozwala
zakładce **Analizator widma** w dodatku Home Assistant przemiatać tą płytką
pasmo 868 MHz. Widać wtedy, które częstotliwości są zajęte, więc da się znaleźć
licznik nadający poza swoim kanałem (poza tym, co słyszy zwykły odbiornik)
i dać mu własne `frequency:`.

```yaml
wmbus_radio:
  radio_type: SX1262  # albo LR1121, CC1101
  spectrum_scanner: true
```

- Dopóki dodatek nie wyśle startu, nic się nie zmienia: płytka odbiera ramki jak zwykle.
- **W trakcie skanu ta płytka nie odbiera ramek.** Kończy po zadanym czasie
  (10–900 s) albo na stop i sama wraca do odbioru, z tymi samymi ustawieniami
  co przy starcie. Restart w trakcie skanu też go kończy.
- Przemiatanie: filtr 29,3 kHz (CC1101: 58 kHz), dowolny zakres w 863–870 MHz, najwyżej 201
  punktów. Płytka publikuje tylko całe przebiegi: po pierwszym, który skończy się
  co najmniej 250 ms po poprzedniej wiadomości. Podaje dla każdego punktu
  najwyższy poziom i średnią (w mW) od tamtej pory. Zmierzone na LR1121 przy
  101 punktach: 205 ms na przebieg, czyli wiadomość z dwoma przebiegami co ok.
  410 ms. SX1262 potrzebuje prawie tyle samo, 203 ms. Czas podaje linia logu na
  końcu skanu.
- Wymaga `busy_pin`, poza CC1101, który nie ma takiego pinu. Nie razem z
  `repeater: true` (skaner potrzebuje MQTT), nie na SX1276.
- **CC1101**: jego najwęższy filtr ma 58 kHz, dwa razy więcej, więc nadajniki
  wyglądają na szersze, dwa położone blisko siebie zlewają się w jeden, a szum
  jest o ok. 3 dB wyżej. Według dokumentów TI jeden punkt zajmuje ok. 2 ms, tyle
  co na pozostałych dwóch; na płytce sprawdzony był cały skan, nie czas na punkt. Mocny nadajnik może też
  pokazać słabszą kopię samego siebie ok. 0,3 MHz obok (kanał lustrzany
  odbiornika, w karcie katalogowej ok. 31 dB niżej). W pierwszym skanie na płytce
  (22.12.2026) szum wynosił ok. −107 dBm, a takich kopii nie było.

Tematy (`<t>` = `topic_name`):

```text
wmbus/<t>/spectrum/cmd     {"action":"start","f_start_khz":868000,"f_stop_khz":869000,"step_khz":10,"duration_s":300}
                           {"action":"stop"}
wmbus/<t>/spectrum/state   retained: {"available":true,"state":"idle|scanning","f_start_khz":...,
                           "f_stop_khz":...,"step_khz":...,"bw_hz":29300,"left_s":...,"error":null}
wmbus/<t>/spectrum         {"t":<epoch s>,"ms":<0-999>,"seq":<frame no.>,"f0_khz":868000,"step_khz":10,"n":101,"sweeps":8,
                           "max":"<base64>","avg":"<base64>"}  jeden bajt na punkt = dBm + 160
```

Polecenie poza limitami jest odrzucane, a powód trafia do `error` w stanie.

## Opcje zaawansowane i deweloperskie

| Opcja | Domyślnie | Status | Opis |
|---|---:|---|---|
| `target_meter_id` | `""` | zaawansowana | osobne przekierowanie jednego licznika |
| `target_topic` | `""` | zaawansowana | topic dla `target_meter_id` |
| `target_log` | `true` | zaawansowana | logowanie trafień target meter |
| `publish_radio_raw` | `false` | deweloperska | surowy tap radiowy na stałym topicu `wmbus_bridge/raw`; nie mylić z normalnym telegramem |
| `diagnostic_publish_suggestion` | z presetu `diagnostic_mode` | zaawansowana | publikuj zdarzenia `suggestion` (podpowiedzi diagnostyczne), dławione do jednej na godzinę na kod; jawne `true`/`false` nadpisuje preset |

## Stare aliasy

`medium` → `normal`

`full` / `raw` → `dev`

Stare flagi `diagnostic_publish_*` zostają tylko dla kompatybilności i wyjątkowych testów.
