# Dokumentacja

[English version](README.md)

Główny [`README_PL.md`](../README_PL.md) jest stroną startową. Tu jest reszta.

## Chcę, żeby działało

Wystarczą te trzy dokumenty, czytane w tej kolejności:

1. [Szybki start](QUICKSTART_PL.md): od zera do liczników w Home Assistant, bez pisania YAML-a od podstaw.
2. [Rozwiązywanie problemów](TROUBLESHOOTING_PL.md): objaw, przyczyna, co zrobić.
3. [Wybór układu radiowego](CHIP_SELECTION_PL.md): jaką płytkę kupić albo dlaczego Twoja słyszy mniej niż inna.

## Chcę rozumieć i stroić

- [Od czego zacząć](START_HERE_PL.md): czym jest projekt i jak czytać resztę.
- [Referencja konfiguracji](CONFIG_REFERENCE_MINIMAL_PL.md): wszystkie opcje YAML i tematy MQTT.
- [Opcje radiowe](RADIO_OPTIONS_MINIMAL_PL.md): piny i ustawienia każdego układu.
- [Diagnostyka](DIAGNOSTIC_PL.md) i jej [szybka ściąga](DIAGNOSTICS_QUICK_REFERENCE_PL.md).
- [Tor RX](RX_PIPELINE_PL.md): co dzieje się z ramką od radia do MQTT.
- [Bufor MQTT, QoS i znacznik czasu](BUFFER_QOS_TIMESTAMP_PL.md).
- [Automatyzacja `on_frame`](ON_FRAME_PL.md): własny kod dla każdej odebranej ramki.
- [Pomiary](BENCHMARKS_PL.md): płytki porównane na prawdziwych licznikach.

## Historia zmian

- [Historia zmian](RELEASE_NOTES_PL.md)
- [GitHub Releases](https://github.com/Kustonium/esphome-wmbus-bridge-rawonly/releases)

## Atrybucja i uprawnienia

- [Atrybucja i licencja](ATTRIBUTION_PL.md)
- [Zgoda autora projektu źródłowego](PERMISSION_PL.md)

## Notatki z pomiarów

[`dev/`](dev/README_PL.md): opisy opcji i instrumentów używanych przy testach na stanowisku. Do zwykłego używania nie są potrzebne.

## Wersje językowe dokumentacji

Każdy dokument Markdown ma dwie osobne wersje: angielską `NAZWA.md`
i polską `NAZWA_PL.md`. Na początku obu umieszczaj link do drugiego języka.
Odnośniki w treści powinny prowadzić do dokumentów w tym samym języku.
Zmieniając opis, aktualizuj obie wersje; zachowuj nazwy opcji, tematów MQTT
i dosłowne komunikaty logów. Przykłady YAML pozostają wspólnymi konfiguracjami.
