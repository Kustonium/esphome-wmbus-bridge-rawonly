# Od czego zacząć: jak czytać to repozytorium

[English version](START_HERE.md)

W repozytorium jest dużo dokumentów, bo każdy odpowiada na inne pytanie. Nie czytaj wszystkiego
naraz. Ten plik prowadzi po kolei.

Chcesz po prostu zobaczyć liczniki w Home Assistant? Wystarczy [szybki start](QUICKSTART_PL.md).
Ten plik jest dla tych, którzy chcą też rozumieć, co się dzieje.

## 0. Czym jest ten projekt

Płytka z tym oprogramowaniem **nie odczytuje liczników sama**. Tylko słucha radia i przekazuje
to, co usłyszy, do Home Assistant przez MQTT. Odczytaniem zajmuje się osobny dodatek.

```text
licznik -> płytka z radiem (SX1262/SX1276/CC1101/LR1121) -> MQTT -> dodatek (wmbusmeters) -> Home Assistant
```

Płytka **nie** robi:

- rozpoznawania typu licznika (w dodatku nazywa się to „driver”),
- odszyfrowywania kluczem AES,
- encji z odczytami liczników,
- tego, co robi `wmbusmeters`; nie zastępuje go.

Płytka robi:

- odbiór wiadomości od liczników w trybach T1 i C1, a eksperymentalnie także S1,
- sprawdzenie, czy wiadomość dotarła cała i bez błędów,
- wysłanie poprawnej wiadomości do MQTT jako ciąg znaków szesnastkowych (HEX),
- diagnostykę odbioru: ile słyszy, co gubi i dlaczego.

Jeśli szukasz jednego pliku ESPHome, który od razu tworzy encje w Home Assistant bez dodatku, ten
projekt nie jest najkrótszą drogą.

## 1. Wybierz sprzęt

Przeczytaj:

- [wybór układu radiowego](CHIP_SELECTION_PL.md)
- [przykłady](../examples/README_PL.md)

Kolejność dla początkujących:

1. **XIAO ESP32-S3 + Wio-SX1262**: mała, bez wyświetlacza, bardzo dobra na start. W pliku musi być
   `rf_sw_pin: GPIO38`. Bez tego moduł słyszy około 1000 razy słabiej (30 dB). Gotowy przykład już
   to ma; jeśli piszesz plik sam, nie pomiń tej linii.
2. **Heltec WiFi LoRa 32 V4**: dobra płytka z SX1262, ale potrzebuje swojego pliku, bo ma dodatkowy
   wzmacniacz i przełącznik antenowy, które trzeba ustawić.
3. **Heltec WiFi LoRa 32 V2 / LilyGO T3-S3 z SX1276**: działają.
4. **CC1101**: eksperymentalnie, raczej dla tych, którzy lubią testować. Trzeba podłączyć oba
   wyprowadzenia GDO0 i GDO2 i włączyć obsługę w pliku.
5. **Waveshare ESP32-S3-LR1121-HF**: eksperymentalnie, najnowsza płytka. Odbiera T1, C1 i S1, ale
   nie działa jeszcze długo. W pliku muszą być `lr1121_allow_experimental: true`,
   `tcxo_voltage: 3.0v` i `logger: hardware_uart: USB_SERIAL_JTAG`.

Ważne: nie przenoś plików między Heltecami V2, V3 i V4. Każda wersja ma inne podłączenia, a plik
od jednej nie zadziała dobrze na innej.

## 2. Weź gotowy plik dla swojej płytki

Wejdź do [`examples/`](../examples/). Dla każdej płytki są dwa pliki:

- `*_clean.yaml`: sama konfiguracja, do wklejenia,
- `*_commented.yaml`: to samo, z objaśnieniem każdej linii.

Foldery z przykładami:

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
examples/repeater-espnow/        odbiornik bez sieci domowej (most ESP-NOW)
```

Na co dzień zostaw:

```yaml
diagnostic_mode: normal
```

Jeśli znasz numery swoich liczników, dopisz je:

```yaml
highlight_meters:
  - "12345678"
```

Wtedy płytka zbiera osobne statystyki dla tych liczników: jak często je słyszy i z jakim sygnałem.

## 3. Tryb odbioru i częstotliwość

Liczniki nadają w różnych trybach. Najczęściej spotkasz T1 i C1. Zacznij od T1 albo od obu naraz:

```yaml
wmbus_radio:
  listen_mode: t1
```

```yaml
wmbus_radio:
  listen_mode: both
```

`both` to T1 i C1 razem. Nie obejmuje S1.

S1 to osobny, eksperymentalny tryb:

```yaml
wmbus_radio:
  listen_mode: s1
```

Częstotliwość ustawia się sama według trybu:

- `t1`, `c1`, `both`: `868.950 MHz`
- `s1`: `868.300 MHz`

`frequency:` wpisuj tylko wtedy, gdy naprawdę musisz zmienić domyślną, na przykład przy testach S1:

```yaml
wmbus_radio:
  listen_mode: s1
  frequency: 868.36
```

Poprawnie odebrana wiadomość S1 trafia do MQTT tak samo jak T1 i C1. To, czy dodatek ją odczyta,
zależy od typu licznika, drivera i klucza.

## 4. Tematy MQTT: nie wpisuj ich ręcznie

Opis wszystkich opcji jest w [referencji konfiguracji](CONFIG_REFERENCE_MINIMAL_PL.md).

Wystarczy nadać płytce nazwę:

```yaml
wmbus_radio:
  topic_name: "xiao_s3"
```

Z niej powstają tematy MQTT:

```text
wmbus/xiao_s3/telegram
wmbus/xiao_s3/diag/summary
wmbus/xiao_s3/diag/summary_15min
wmbus/xiao_s3/diag/meter_snapshot
wmbus/xiao_s3/diag/boot
```

Bez `topic_name` płytka użyje swojej nazwy z ESPHome (`esphome.name`).

Starsze opcje `telegram_topic` i `diagnostic_topic` nadal działają, ale w nowych konfiguracjach
lepiej ich nie używać.

## 5. Wgraj płytkę i najpierw sprawdź, czy słyszy

Zanim zaczniesz dodawać liczniki w dodatku, upewnij się, że płytka działa.

Czy do MQTT przychodzą wiadomości na:

```text
wmbus/<nazwa_płytki>/telegram
```

Czy przychodzi diagnostyka:

```text
wmbus/<nazwa_płytki>/diag/boot
wmbus/<nazwa_płytki>/diag/summary
wmbus/<nazwa_płytki>/diag/summary_15min
wmbus/<nazwa_płytki>/diag/meter_snapshot
```

Dopóki płytka nic nie przysyła, nie szukaj problemu w kluczach AES, driverach ani encjach.

## 6. Diagnostyka

Opis: [diagnostyka](DIAGNOSTIC_PL.md) i [szybka ściąga](DIAGNOSTICS_QUICK_REFERENCE_PL.md).

Na co dzień:

```yaml
diagnostic_mode: normal
```

To daje:

- zbiorcze podsumowanie odbioru,
- podsumowanie z ostatnich 15 minut,
- statystyki dla liczników z `highlight_meters`,
- podpowiedzi, co poprawić w odbiorze.

`debug` i `dev` włączaj tylko na krótkie testy. Na co dzień nie są potrzebne, a wysyłają dużo
więcej danych.

## 7. Jeśli coś nie działa

Zacznij od tabeli objawów w [rozwiązywaniu problemów](TROUBLESHOOTING_PL.md).

W skrócie, po kolei:

1. Czy cokolwiek przychodzi na `wmbus/<nazwa_płytki>/telegram`?
2. Co mówi `diag/boot`, czyli raport płytki po starcie?
3. Co mówi `diag/summary`?
4. Czy Twoje liczniki są w `meter_snapshot`?
5. Czy wiadomości giną losowo, z błędem sumy kontrolnej (CRC), czy tylko w jednym trybie?
6. Dopiero gdy płytka działa, szukaj problemu w dodatku.

## 8. Dodatek

To repozytorium to tylko oprogramowanie płytki. Liczniki odczytuje dodatek do Home Assistant:

- <https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge>

Dodatek słucha tematu:

```text
wmbus/+/telegram
```

Numery liczników, drivery, klucze AES i encje ustawia się w dodatku, nie w płytce.

## 9. Gdzie szukać dalej

| Pytanie | Dokument |
|---|---|
| Jaką płytkę wybrać? Która nadaje się do S1? | [wybór układu radiowego](CHIP_SELECTION_PL.md) |
| Jak działa diagnostyka? | [diagnostyka](DIAGNOSTIC_PL.md) |
| Co znaczą straty, błędy CRC, odstępy między wiadomościami? | [rozwiązywanie problemów](TROUBLESHOOTING_PL.md) |
| Co dzieje się z wiadomością od radia do MQTT? | [tor RX](RX_PIPELINE_PL.md) |
| Jakie są opcje w pliku? | [referencja konfiguracji](CONFIG_REFERENCE_MINIMAL_PL.md) |
| Jakie są opcje radia? | [opcje radiowe](RADIO_OPTIONS_MINIMAL_PL.md) |
| Co się zmieniło w nowej wersji? | [GitHub Releases](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/releases) |
| Jak wypadają płytki w porównaniu? | [pomiary](BENCHMARKS_PL.md) |
| W czym projekt pomaga, a w czym nie? | [wsparcie](../SUPPORT_PL.md) |

## 10. Gdzie pytać

- **Issues** w tym repozytorium: powtarzalne błędy płytki.
- **Discussions** w tym repozytorium: pytania, testy sprzętu, działające pliki, wyniki odbioru.
- Issues w repozytorium dodatku: problemy z odczytem liczników, driverami, kluczami AES, encjami.

Pytając o pomoc, podaj:

- model płytki i układ radiowy,
- plik YAML bez haseł,
- wersję ESPHome,
- cały log od startu płytki,
- 2–5 minut logu z pracy,
- nazwy tematów MQTT,
- `diag/boot`, `summary` i `meter_snapshot`, jeśli je masz.

Bez logów nie da się pomóc.

## 11. Najkrótsza droga

```text
1. Przeczytaj ten plik.
2. Wybierz płytkę (CHIP_SELECTION_PL.md).
3. Skopiuj gotowy plik z examples/.
4. Zostaw diagnostic_mode: normal.
5. Sprawdź, czy wiadomości przychodzą do MQTT.
6. Sprawdź diagnostykę.
7. Zainstaluj i skonfiguruj dodatek.
8. Dopiero potem szukaj problemów z driverami, kluczami AES i encjami.
```
