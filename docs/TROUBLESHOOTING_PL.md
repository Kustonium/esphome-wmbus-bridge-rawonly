# Rozwiązywanie problemów po objawach

[English version](TROUBLESHOOTING.md)

Zacznij od tabeli niżej i znajdź swój objaw. Sekcje oznaczone „zaawansowane” zakładają, że czytasz
diagnostykę płytki (opis w [`DIAGNOSTIC_PL.md`](DIAGNOSTIC_PL.md)); jeśli nie, możesz je pominąć.

## Zacznij od objawu

| Co widzisz | Gdzie szukać |
|---|---|
| Płytka nic nie odbiera: w logu brak linii `Have data` | [§12](#12-radio-jest-aktywne-ale-nie-ma-linii-have-data); płytka LR1121: [§16](#16-płytka-lr1121-wygląda-na-martwą-albo-s1-jest-gorsze-niż-powinno); tryb S1: [§10](#10-tryb-s1-nic-nie-odbiera) |
| Jeden licznik nie pojawia się wcale, a inne są | [Jeden licznik nie pojawia się wcale](#jeden-licznik-nie-pojawia-się-wcale-a-inne-są) |
| Licznik raz jest, raz go nie ma, albo jedna płytka go słyszy, a druga nie | [§19](#19-słaby-licznik-raz-jest-raz-go-nie-ma-albo-jedna-płytka-go-słyszy-a-druga-nie) |
| Licznik widać w dodatku, ale bez wartości | licznik szyfruje, potrzebny klucz AES: [szybki start, krok 4](QUICKSTART_PL.md#4-dodanie-liczników) |
| Płytka odbiera, a dodatek nic nie widzi | [§15](#15-mqtt-leży-ale-radio-powinno-dalej-działać) |
| Ramek jest mało, a wszystkie mają podobny poziom sygnału | [§13](#13-ramki-są-ale-mało--i-wszystkie-rssi-w-wąskim-paśmie) |
| Długi telegram (np. licznik prądu 3-fazowy) nie przechodzi | [§6](#6-dużo-truncated) |
| Płytka restartuje się co 15 minut | [§17](#17-płytka-restartuje-się-co-15-minut) |
| W logu `task stack overflow` | [§14](#14-task-stack-overflow-w-logach-xiao-i-podobne-płytki) |
| Dodatek pisze „brak znacznika czasu” | [§18](#18-dodatek-pisze-brak-znacznika-czasu-chociaż-płytka-ma-time-w-yaml) |
| Nagle wszystkie ramki C1 mają błąd CRC | [§20](#20-nagle-prawie-każda-ramka-c1-ma-błąd-crc-na-wszystkich-licznikach-naraz-zaawansowane) |

## Jaki układ ma moja płytka

Najprościej: w YAML płytki znajdź linię `radio_type:`. Albo z tabeli:

| Płytka | Układ |
|---|---|
| XIAO ESP32-S3 + Wio-SX1262, Heltec WiFi LoRa 32 V3 / V4 / V4-R8, LilyGO T-Beam z SX1262 | `SX1262` |
| Heltec V2, LilyGO T3 | `SX1276` |
| Waveshare ESP32-S3-LR1121 | `LR1121` |
| ESP32 z modułem CC1101 | `CC1101` |

## Jeden licznik nie pojawia się wcale, a inne są

Najpierw sprawdź, czy płytka go w ogóle słyszy: w dodatku **OPEN WEB UI** → **Odbierane / Szukaj**,
w **Filtruj po wartości** wpisz odczyt z wyświetlacza licznika.

Przyczyny, od najczęstszej:

1. **Licznik nadaje w trybie C1, a płytka słucha tylko T1.** Dotyczy części liczników, np. niektórych
   Techem. W YAML płytki zmień `listen_mode: t1` na `listen_mode: both` i zrób ponownie **Install**.
   Na `SX1262`, `LR1121` i `SX1276` `both` nie osłabia już odbioru T1 ([§7](#7-both-działa-ale-t1-zrobiło-się-dużo-gorsze-zaawansowane)).
2. **Za słaby sygnał**, zwykle piwnica albo kilka pięter i beton po drodze. Antena wyżej, z dala od
   kabli, i przesuwaj ją o kilka centymetrów ([§19](#19-słaby-licznik-raz-jest-raz-go-nie-ma-albo-jedna-płytka-go-słyszy-a-druga-nie)). Jeśli to nie wystarczy, druga płytka
   bliżej licznika: [most ESP-NOW](../examples/repeater-espnow/README_PL.md).
3. **Licznik akurat milczy.** Wiele liczników nie nadaje w nocy i w weekend, część nadaje rzadko.
   Daj płytce co najmniej dobę.
4. **Licznik jest na liście, ale bez wartości:** szyfruje, potrzebny klucz AES.

Po czym poznasz, że działa: licznik pojawia się w widoku **Odbierane** i wraca tam regularnie.

## Złota zasada (zaawansowane)

To, co wymienia lista niżej, to tematy MQTT `wmbus/<topic_name>/diag/...` i linie `DIAG` w logu płytki;
opisuje je [`DIAGNOSTIC_PL.md`](DIAGNOSTIC_PL.md).

Czytaj diagnostykę w tej kolejności:

1. `boot`
2. `summary`
3. `meter_window`
4. `dropped` / `truncated`
5. `rx_path`
6. `suggestion`
7. `busy_ether_changed`

Jeśli pominiesz `meter_window`, łatwo oszukasz samego siebie. Jeśli pominiesz `suggestion` i `busy_ether_changed`, łatwo też przegapisz to, co repo już samo mówi o przyczynie zmiany zachowania SX1276.

## 1. `summary` wygląda dobrze, ale licznik nadal gubi pakiety (zaawansowane)

Najbardziej prawdopodobne przyczyny:

- `SX1276` odcina złe starty jeszcze przed decode,
- gęste środowisko RF,
- overhead trybu `both`,
- licznik jest na tyle szybki, że straty widać dopiero w statystykach per licznik.

Co sprawdzić:

- `meter_window.win_avg_interval_s`
- `meter_window.count_window`
- `summary.total` względem oczekiwanego interwału licznika
- czy używasz `listen_mode: both`

Wniosek praktyczny:

Czyste `summary` **nie** dowodzi dobrego realnego odbioru. Najpierw ufaj `meter_window`.

## 2. `drop_pct` jest niski, ale realne wyniki są słabe (zaawansowane)

Najczęściej dotyczy `SX1276` z `adaptive`.

Co to zwykle oznacza:

- straty dzieją się przed decode,
- odrzucone starty nie trafiają do `summary.total`,
- radio wygląda czyściej na papierze niż w rzeczywistości.

Co zrobić:

- patrz na `meter_window`,
- porównaj z `listen_mode: t1` zamiast `both`,
- zostaw `sx1276_busy_ether_mode` na domyślnym `normal`; `adaptive` tylko przy zmierzonym przeciążeniu ([§8](#8-którego-sx1276_busy_ether_mode-używać-zaawansowane)).

## 3. `meter_window.win_avg_interval_s` jest dużo większe niż powinno (zaawansowane)

To jeden z najmocniejszych dowodów realnej utraty pakietów.

Przykład:

- licznik powinien nadawać co `30 s`,
- `win_avg_interval_s` wynosi około `90 s`.

To znaczy, że odbierasz tylko około jednej trzeciej oczekiwanych pakietów.

Najbardziej prawdopodobne przyczyny:

- częste kolizje,
- busy RF,
- overhead `both`,
- limit `SX1276` pod presją czasu.

## 4. Dużo `false_start_like`, `probe_start_aborted` albo `preamble_read_failed` (zaawansowane)

Najbardziej prawdopodobne przyczyny:

- zapchany eter,
- słaby nakładający się ruch,
- dalekie liczniki,
- blokowy noise,
- `SX1276` pracujący blisko swojego praktycznego limitu.

Co zrobić:

- na `SX1276` zacznij od `adaptive`,
- unikaj `both`, jeśli nie jest konieczne,
- skup się na `meter_window` dla liczników z `highlight_meters`,
- porównaj dzień i noc.

## 5. Wysokie `dll_crc_failed` przy przyzwoitym RSSI (zaawansowane)

To zwykle wskazuje na:

- przester,
- multipath,
- lokalne zakłócenia,
- a nie tylko „słaby sygnał”.

Co sprawdzić:

- `summary.avg_ok_rssi`
- `summary.avg_drop_rssi`
- `dropped.stage`
- położenie anteny i lokalne źródła zakłóceń RF

## 6. Dużo `truncated`

Wiadomość od licznika dochodzi niepełna: płytka gubi jej końcówkę. Najczęściej dotyczy liczników,
które wysyłają długie wiadomości, na przykład liczników prądu trójfazowego.

Jeśli masz płytkę z SX1262, a dotyczy to jednego długiego licznika, ustaw w pliku
`long_gfsk_packets: true` (więcej w [szybkim starcie](QUICKSTART_PL.md#nie-działa)).

Inne możliwe przyczyny:

- inny nadajnik zagłusza końcówkę wiadomości,
- płytka nie nadąża przy bardzo wielu licznikach naraz,
- sygnał słabnie pod koniec wiadomości.

Dla czytających diagnostykę: zdarzenia `truncated` mają pola `want` (ile bajtów miało przyjść),
`got` i `raw_got` (ile przyszło). Sprawdź, czy dotyczy to jednego dużego albo częstego licznika
i czy w dzień jest gorzej niż w nocy.

## 7. `both` działa, ale T1 zrobiło się dużo gorsze (zaawansowane)

Od poprawki słowa synchronizacji (30.09.2026) `both` nie ma mierzalnego kosztu dla T1 na `SX1262`,
`LR1121` i `SX1276` ([wybór układu radiowego](CHIP_SELECTION_PL.md)). Starsze wyniki, w których
`both` wyraźnie osłabiało T1, pochodziły z błędu sprzed tej poprawki.

Jeśli mimo to T1 jest gorsze w `both`:

- sprawdź, czy płytka ma aktualny firmware,
- porównaj z `listen_mode: t1` w tych samych godzinach i tym samym typie dnia,
- na `CC1101` koszt `both` nie był zmierzony ponownie po poprawce.

## 8. Którego `sx1276_busy_ether_mode` używać? (zaawansowane)

Zostań przy domyślnym:

```yaml
sx1276_busy_ether_mode: normal
```

`adaptive` i `aggressive` nie poprawiają odbiornika. One **przerywają słabe
starty**, żeby radio nadążyło, gdy naprawdę się przeciąża — a jeśli się nie
przeciąża, płacisz cenę za nic.

Cena jest duża. Zmierzone w gęstej zabudowie 2026-08-23, cztery płytki w jednym
punkcie: przy `adaptive` żadna ramka słabsza niż **−84 dBm** nie przeszła w ogóle,
a płytka słyszała **27** liczników; przy `normal` ramki docierały aż do **−97 dBm**
i słyszała **53**. Próg przerwania jest zaciśnięty klamrą przy −86 dBm, a
`adaptive` dopycha go do tej klamry — więc efektem jest twarda podłoga czułości,
a nie płynny kompromis.

Podnoś dopiero przy **zmierzonym** przeciążeniu, a nie wtedy, gdy w eterze wydaje
się tłoczno:

- `fifo_overrun` > 0 albo `truncated` > 0,
- **i** realne straty w `drop_pct`.

Sam wysoki `false_start_like` nie jest powodem: liczy wyzwolenia na szumie, a na
powyższej płytce przez cały dzień wynosił około 60/min przy `fifo_overrun` równym
zero.

Gdy już spróbujesz, oceniaj po **liczbach per licznik przed i po**, a nie po
`drop_pct`. `drop_pct` poprawia się sam z siebie, bo ramki, które policzyłby jako
odrzucone, nie są już w ogóle próbowane.

`aggressive` to ustawienie do świadomych testów, nie na co dzień.

## 9. Potrzebuję sensownego profilu diagnostycznego (zaawansowane)

Typowy bezpieczny profil:

```yaml
listen_mode: t1
diagnostic_mode: normal
highlight_meters:
  - "12345678"

# Opcjonalnie, tylko jeśli chcesz ograniczyć szczegółowe eventy do highlight_meters:
# diagnostic_events_highlight_only: true

# Tylko SX1276:
sx1276_busy_ether_mode: adaptive
```

## 10. Tryb S1 nic nie odbiera

Najpierw sprawdź, czy płytka słucha S1: w pliku musi być `listen_mode: s1`. S1 to osobny tryb
i `both` go nie obejmuje.

Częstotliwość ustawia się sama według trybu:

- `t1`, `c1`, `both`: `868.950 MHz`
- `s1`: `868.300 MHz`

Niektóre urządzenia S1 nadają na nieco innej częstotliwości. Wtedy wpisz ją ręcznie:

```yaml
listen_mode: s1
frequency: 868.36
```

Poprawnie odebrana wiadomość S1 trafia do MQTT tak samo jak T1 i C1. Jeśli nie przychodzi nic,
możliwe przyczyny to:

- urządzenie nie nadaje samo z siebie w zwykłym S1,
- urządzenie działa w zamkniętym systemie albo odpowiada tylko na zapytanie,
- nadaje na innej częstotliwości,
- nadaje bardzo rzadko,
- antena jest słaba albo stoi w złym miejscu.

Dopóki płytka nie wysyła do MQTT żadnych wiadomości S1, nie szukaj problemu w driverach ani
kluczach AES.

## 11. Najkrótsza ścieżka decyzji (zaawansowane)

- użyj `SX1262`, jeśli zależy Ci na niezawodności,
- używaj `SX1276` tylko wtedy, gdy środowisko jest łatwiejsze albo ruch wolniejszy,
- nie ufaj samemu `summary`,
- przy licznikach T1 i C1 wystarczy jedno urządzenie w `both` (na `SX1262`, `LR1121`, `SX1276`).

## 12. Radio jest aktywne, ale nie ma linii `Have data`

Jeśli w logu płytki nie ma linii:

```text
Have data (...)
```

(z `log_language: pl`: `Odebrano dane (...)`) płytka nic nie słyszy. Wtedy MQTT i dodatek nie mają znaczenia: problem jest w płytce, jej
pliku albo antenie.

Najpierw sprawdź, czy wkleiłeś plik przeznaczony dla swojej płytki. Plik od innej płytki może się
wgrać i uruchomić, a płytka mimo to będzie głucha.

Płytki z SX1262: zaraz po starcie płytka wypisuje w logu, co sprawdziła; przeczytaj to. Na
płytkach z oscylatorem TCXO, takich jak Heltec WiFi LoRa 32 V4, bez:

```yaml
has_tcxo: true
```

radio uruchamia się i wypisuje `Radio active`, ale może nic nie słyszeć.

Sprawdź też ustawienia sprzętowe płytki:

```yaml
dio2_rf_switch: true
long_gfsk_packets: true
rx_gain: boosted
```

Płytki z dodatkowym wzmacniaczem (Heltec V4) potrzebują pinów `fem_*`. Moduły z bramką toru
antenowego (XIAO ESP32-S3 + Wio-SX1262) potrzebują `rf_sw_pin` (patrz sekcja 13).
`dio2_rf_switch` tylko przełącza nadawanie i odbiór; tej bramki nie zastępuje.

Płytki z SX1276: zwykłe nie potrzebują `tcxo_pin`. Wersje z TCXO, na przykład LILYGO T3 V3.0
TCXO OLED LoRa32, potrzebują go:

```yaml
tcxo_pin: GPIO12
```

Płytka sama nie rozpozna, jak jest połączona. Jeśli piszesz plik sam, sprawdź schemat albo
dokumentację producenta.

Jeśli płytka odbierała i nagle ucichła, zrestartuj ją. Jeśli ramki wrócą, układ radiowy
prawdopodobnie stracił ustawienia, na przykład po krótkim spadku zasilania. Obecne wersje
naprawiają to same i wpisują do logu `the radio chip lost its settings` (z `log_language: pl`:
`uklad radiowy stracil ustawienia`). Jeśli ta linia się powtarza, sprawdź zasilanie 3,3 V i
przewody do modułu.

## 13. Ramki są, ale mało — i wszystkie RSSI w wąskim paśmie

Ten objaw jest podstępny, bo nic nie wygląda na zepsute. Wiadomości przychodzą poprawne, diagnostyka
mówi `GOOD`. Tylko liczników jest kilka zamiast kilkudziesięciu.

Rozstrzyga **siła sygnału (RSSI) usłyszanych liczników, a nie ich liczba**. RSSI podaje się
w dBm: im bliżej zera, tym silniej, −60 to bardzo mocny sygnał, −100 bardzo słaby.

Zbierz kilkanaście minut i porównaj najsilniejszy odczyt z najsłabszym:

```text
-93, -94, -95, -96, -97, -98 dBm      → pas 5 dB, wszystko tuż nad progiem
-58, -64, -71, -76, -80, -87 dBm      → rozrzut 29 dB, zdrowy tor
```

SX1262 słyszy sygnały do około −105 dBm. Jeśli wszystkie odczyty są blisko siebie i tuż nad tą
granicą, **nie** znaczy to, że w okolicy jest mało liczników: wtedy sygnały byłyby różne, mocne
i słabe. Znaczy to, że płytka słyszy dużo gorzej, niż powinna. Słychać tylko liczniki, które
ledwo przechodzą, a cała reszta znika bez śladu.

Kolejność sprawdzania:

1. **Bramka przełącznika RF.** Jeśli moduł jej wymaga, a nie jest sterowana, tracisz około 30 dB. Na XIAO ESP32-S3 + Wio-SX1262:

   ```yaml
   rf_sw_pin: GPIO38
   ```

   Log startowy mówi wprost, czy jest sterowana:

   ```text
   RF switch gate: driven high (rf_sw_pin)
   ```

   (z `log_language: pl`: `Bramka przelacznika RF: sterowana stanem wysokim (rf_sw_pin)`).
   `not configured` (`nieskonfigurowana`) na płytce, która tego wymaga, jest odpowiedzią.

2. **Nie steruj tego wyprowadzenia z YAML-a akcją `on_boot`.** Konstrukcja poniżej przechodzi walidację, kompiluje się, nie generuje ostrzeżenia i **nie działa** — priorytet 900 trafia w ten sam etap inicjalizacji co sam komponent `gpio output`, więc zapis wykonuje się, zanim wyprowadzenie stanie się wyjściem:

   ```yaml
   # NIE tak:
   esphome:
     on_boot:
       priority: 900
       then:
         - output.turn_on: lora_rf_sw
   ```

   Jeśli masz to w konfiguracji, usuń wraz z blokiem `output:` — pozostawienie obok `rf_sw_pin` powoduje odrzucenie konfiguracji z powodu podwójnej deklaracji pinu.

3. **Piny FEM**, jeśli płytka ma zewnętrzny front-end (Heltec V4: `fem_ctrl_pin`, `fem_en_pin`, `fem_pa_pin`).

4. **Antena**: złącze, przewód do anteny, czy antena jest na 868 MHz. Sprawdzaj ją po punktach
   wyżej, nie przed.

Po naprawie: liczników w widoku **Odbierane** w dodatku powinno być wyraźnie więcej, a ich
sygnały powinny się różnić. Dla czytających diagnostykę: `meter_window.win_avg_interval_s` znanego
licznika równy jego rzeczywistemu odstępowi nadawania znaczy, że płytka nie gubi wiadomości
(sekcja 3).

## 14. `task stack overflow` w logach (XIAO i podobne płytki)

Objaw: płytka się restartuje, a w logu przez USB widać komunikat w stylu `Task stack overflow`.
Zwykle zaczyna się po włączeniu bogatszej diagnostyki albo po aktualizacji.

Odbiór radia działa w osobnym zadaniu, które ma własną, małą pamięć roboczą (stos). Ustawienie
`loop_task_stack_size` z ESPHome jej nie zmienia. Na mniejszych płytkach, zwłaszcza XIAO ESP32-S3,
starsza wersja mogła się mieścić, a nowsza, z większą diagnostyką, już nie.

Opcja YAML:

```yaml
wmbus_radio:
  receiver_task_stack_size: 4096
```

Domyślnie `3072` bajty, dozwolone od `2048` do `16384`. Próbuj po kolei `4096`, `6144`, `8192`
i zatrzymaj się na pierwszej wartości, przy której restarty ustają.

## 15. MQTT leży, ale radio powinno dalej działać

Problem z MQTT to problem z przesyłaniem, nie z radiem.

Jeśli broker jest wyłączony, hasło jest złe, zdalny broker jest nieosiągalny albo nie udaje się
połączenie szyfrowane (TLS), ESPHome wypisuje błędy MQTT. Płytka i tak dalej słucha radia i zapisuje
usłyszane wiadomości w logu (linie `Have data`).

Domyślnie wiadomości z czasu przerwy **przepadają**. Po powrocie MQTT płytka zgłasza, ile ich było:

```text
MQTT back after 42 s - 18 frame(s) not published (mqtt_buffer_size: 0)
```

(z `log_language: pl`: `MQTT wrocil po 42 s - 18 ramek nieopublikowanych (mqtt_buffer_size: 0)`)

Żeby przechować je w pamięci i wysłać po powrocie MQTT, ustaw `mqtt_buffer_size`
([bufor MQTT](BUFFER_QOS_TIMESTAMP_PL.md#1-bufor-ram-mqtt_buffer_size)).

TLS, certyfikaty i adres zdalnego brokera ustawia się w zwykłej sekcji `mqtt:` ESPHome, nie
w `wmbus_radio`.

Są linie `Have data`, a dodatek nic nie dostaje: szukaj problemu w MQTT (dane w Secrets, czy
Mosquitto działa). Nie ma linii `Have data`: szukaj w płytce ([sekcja 12](#12-radio-jest-aktywne-ale-nie-ma-linii-have-data)).

## 16. Płytka LR1121 wygląda na martwą albo S1 jest gorsze, niż powinno

Trzy usterki na tej płytce dają ciszę bez żadnego błędu, więc sprawdź je, zanim
zaczniesz podejrzewać sterownik:

- **Antena w złym gnieździe.** Płytka Waveshare HF ma kilka małych gniazd antenowych (u.FL): dla
  WiFi, dla pasma 2,4 GHz radia LR1121 i dla pasma poniżej 1 GHz. Liczniki słychać tylko na tym
  ostatnim.
- **Pusty log przez USB.** Gniazdo USB-C jest podłączone wprost do ESP32-S3, bez dodatkowego
  układu. Żeby log działał, w pliku musi być `logger:` z `hardware_uart: USB_SERIAL_JTAG`.
- **`tcxo_voltage: 1.8v`.** Radio zgłasza wtedy błąd `HF_XOSC_START` i nic nie odbiera. Ustaw
  `3.0v`; tę wartość zmierzono na tej płytce.

Samo `HF_XOSC_START` w logu startowym **nie jest** usterką: zwykle pojawia się przy starcie.
Jeśli zaraz po nim jest linia `XOSC=0x0020 IMAGE=0x0000 ALL=0x0000`, radio jest sprawne, a płytka
sama to napisze.

Wiadomości przychodzą, ale ucięte: ustaw `payload_length: 255`. Liczniki NES wysyłają 245 bajtów,
a mniejsza wartość je obcina.

Przy S1: na czystym sygnale testowym `LR1121`, `SX1276` i `SX1262` słyszą prawie tak samo (różnica
około 1 dB), więc słaby odbiór S1 to głównie antena i jej miejsce. Na prawdziwych licznikach
`SX1276` łapie więcej, bo lepiej znosi nadajniki odbiegające od normy. `CC1101` słyszy słabiej,
o około 5 dB. Patrz [`CHIP_SELECTION_PL.md`](CHIP_SELECTION_PL.md#s1-to-osobne-pytanie).

## 17. Płytka restartuje się co 15 minut

Objaw: odbiór działa, po czym co kwadrans się urywa i rusza od nowa. Czas pracy płytki nigdy nie
przekracza 15 minut, a statystyki liczone od startu wyglądają dziwnie.

Przyczyna, jeśli w pliku jest samo `api:`, a płytka wysyła przez MQTT: ESPHome domyślnie
restartuje płytkę, jeśli przez 15 minut nie połączy się z nią Home Assistant przez API ESPHome
(`api.reboot_timeout: 15min`). Płytka wysyłająca przez MQTT zwykle nie ma takiego połączenia, więc
restartuje się w kółko.

Poprawka — każdy przykład w tym repo już ją zawiera:

```yaml
api:
  reboot_timeout: 0s
```

`api:` zostaje, więc API ESPHome i `time: platform: homeassistant` nadal działają; wyłączony jest
tylko ten automatyczny restart.

Dla czytających diagnostykę, jak to potwierdzić: przy włączonym temacie metadanych odczytaj
`boot_id` i `seq` z `wmbus/<topic_name>/rx`. Restartująca się płytka pokazuje nowy
`boot_id` mniej więcej co 900 s; zdrowa trzyma jeden `boot_id`, a `seq` rośnie
przez granice 15 i 30 minut. Zmierzone tutaj 2026-08-20/21: 51 różnych `boot_id`
na płytkę w ciągu nocy przed zmianą, jeden `boot_id` przez 14,1 h po niej.

`mqtt.reboot_timeout` to inny mechanizm, reagujący na utratę brokera. Nie zmieniaj
go przy okazji tej poprawki.

## 18. Dodatek pisze „brak znacznika czasu", chociaż płytka ma `time:` w YAML

Objaw: panel diagnostyczny dodatku pokazuje **`Zegar ESP: brak znacznika czasu`**
dla płytki, która ma w pliku blok `time:`. Panel mówi prawdę: liczy wiadomości z polem
`received_at` (godziną odbioru), a ta płytka wysyła je bez niego.

Przyczyna jest prawie zawsze ta sama: plik ma **tylko** `time: - platform: homeassistant`, a płytka
nie jest połączona z Home Assistant przez API ESPHome. Ta platforma bierze godzinę z Home Assistant
właśnie przez to połączenie. Jeśli płytka nie jest dodana w integracji ESPHome (albo połączenie
padło), zegar płytki stoi na 1970 roku. Płytka nie dopisuje godziny starszej niż 13.09.2020, bo
data „1970” jest gorsza niż żadna, więc pole znika w całości.

Rozwiązanie: dopisz SNTP, czyli czas z internetu, jako pierwsze źródło, a czas z Home Assistant
jako zapasowe. SNTP potrzebuje tylko WiFi, niezależnie od tego, czy Home Assistant widzi płytkę.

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

Po wgraniu nowej wersji dodatek przez jakiś czas pokaże **`Zegar ESP: częściowo stemplowane`**.
Radio startuje szybciej, niż przychodzi czas z internetu, więc kilka pierwszych wiadomości nie ma
godziny, a dodatek pamięta je do swojego restartu. Po restarcie dodatku powinno być
`zsynchronizowany`.

## 19. Słaby licznik raz jest, raz go nie ma, albo jedna płytka go słyszy, a druga nie

Zanim obwinisz płytkę albo kupisz inną, przesuń antenę. Sygnał licznika dochodzi kilkoma drogami
naraz (odbity od ścian, stropów, sąsiednich budynków, przez okna). W niektórych miejscach te drogi
się wzmacniają, w innych wygaszają, a takie miejsca wypadają co około 17 cm (połowa fali 868 MHz,
która ma 34,5 cm). Każdy licznik ma własny układ
takich miejsc, więc kilka centymetrów potrafi jeden licznik dodać, a inny zabrać.
Odczuwają to tylko słabe liczniki: licznik z zapasem przebija się nawet w miejscu
wygaszenia. Słaby to zwykle daleki, ale licznik kilka pięter niżej, za betonem,
bywa równie słaby.

Zmierzone 2026-10-20/21: antena jednej płytki przesunięta o 30-50 cm wzdłuż tej
samej ściany dała ok. 11% więcej ramek od większości liczników i zgubiła całą
grupę liczników, którą wcześniej słyszała codziennie.

Co robić:

- przesuwaj antenę o kilka centymetrów i przy każdym położeniu obserwuj swój licznik tak długo,
  żeby zdążył nadać kilka razy: najprościej w widoku **Odbierane** w dodatku, dokładnie
  w `meter_window`;
- trzymaj antenę z dala od kabli - zasilania, USB, Ethernetu - i raczej wyżej niż
  niżej;
- jeśli dwie grupy liczników potrzebują różnych miejsc, dwa odbiorniki w dwóch
  miejscach usłyszą razem więcej niż każdy osobno;
- porównując dwie płytki, podłączaj je po kolei do tej samej anteny w tym samym
  miejscu. Inaczej porównujesz miejsca.

## 20. Nagle prawie każda ramka C1 ma błąd CRC, na wszystkich licznikach naraz (zaawansowane)

Objaw: odbiór C1 był normalny, a od jednej minuty każda ramka C1 pada na CRC
DLL, dla wszystkich liczników jednocześnie. `summary` pokazuje `ok` = 0 i
`crc_failed` równe liczbie ramek C1, a podpowiedź to `C1_INTERFERENCE_OR_RX`:
ramki słychać przy przyzwoitym RSSI, a i tak wszystkie są uszkodzone.

Widziane w logach użytkownika (CC1101, tylko C1, kilka liczników): do pewnej
minuty ok. 8 zdekodowanych ramek na minutę, potem 0 z 7-11 na minutę, same
błędy CRC, bez restartu płytki. Bez diagnostyki wyglądało to na problem
liczników albo dodatku; podsumowanie od razu pokazało, że stało się to na
płytce, w torze radiowym.

Co wyklucza kod:

- nie jeden licznik: padają wszystkie naraz;
- nie słaby sygnał: to byłby `C1_WEAK_SIGNAL` (RSSI dropów ≤ −95 dBm);
- nie dodatek: ramki giną na płytce, przed MQTT.

Co zrobić:

- sprawdź, co zmieniło się przy płytce w tej minucie: nowe urządzenie,
  ładowarka, komputer, sterownik LED, inny nadajnik 868 MHz;
- jeśli masz drugi odbiornik, zobacz, czy on też stracił C1 w tej samej minucie:
  wtedy to eter, w przeciwnym razie ta płytka albo jej otoczenie;
- sprawdź `rx_path.irq_start`: jeśli `c1a`/`c1b` dalej rosną, C1 jest słyszane
  i gubione dalej, a nie nieobecne;
- jeśli odbiór wraca dopiero po restarcie płytki, [otwórz zgłoszenie](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/issues) z logiem z
  kilku minut przed i po.
