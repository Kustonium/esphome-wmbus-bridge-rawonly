# Testy

[English version](README.md)

Ten katalog zawiera kontrole wykonywane podczas rozwoju komponentu.
Nie wchodzą do firmware ESPHome; uruchamia je CI albo lokalny kompilator hosta.

## Testy parsera na hoście

`tests/host/test_core.cpp` kompiluje wybrane fragmenty parsera poza ESPHome i sprawdza:

- dekodowanie 3-z-6 w trybie T,
- usuwanie DLL CRC dla formatów A i B,
- poprawne ścieżki parsera T1, C1 i S1,
- odrzucanie błędnego CRC, uciętego T1, błędnej preambuły C1 i niepoprawnego Manchester S1,
- decyzję filtra `forward_meters` (`meter_filter.h`) i dopasowanie ID spoza BCD,
- wzorcowe telegramy RAW o trzech zakresach długości, sprawdzające podział
  formatu A na pierwsze 10 bajtów, kolejne bloki po 16 bajtów i resztę.
  Próbki są syntetyczne: zawierają fikcyjne numery liczników i wypełnienie,
  ponieważ rzeczywista ramka identyfikuje licznik i zawiera odczyty zużycia.

Workflow `.github/workflows/ci.yml` kompiluje i uruchamia te testy na Ubuntu.

## Skaner widma SX1262

`tests/host/test_sx1262_spectrum.cpp` uruchamia prawdziwy sterownik SX1262 na
symulowanym układzie (`tests/host/radio_stubs/` zastępuje ESPHome i ESP-IDF).
Sprawdza polecenia i czas oczekiwania w każdym punkcie skanu oraz to, że po skanie
każde ustawienie układu jest takie jak przed nim, we wszystkich trybach nasłuchu.

`tests/host/test_sx1262_rearm.cpp` na tym samym symulowanym układzie mierzy, jak
długo odbiornik jest głuchy po ramce, od RX_DONE do następnego SetRx, i sprawdza,
czy ramka jest odczytana bez zmian.

## Skaner widma CC1101

`tests/host/test_cc1101_spectrum.cpp` robi to samo dla prawdziwego sterownika
CC1101: krótka kalibracja i czas oczekiwania w każdym punkcie skanu oraz to, że po
skanie każdy rejestr wraca do swojej wartości, we wszystkich trybach nasłuchu.
Gubi też zapisy rejestrów przy powrocie, raz i trzy razy z rzędu, i sprawdza, czy
radio i tak kończy na swoich ustawieniach.

## Reset układu radiowego (wszystkie cztery układy)

`tests/host/test_cc1101_reset.cpp` w trakcie pracy sterownika przywraca
symulowanemu CC1101 wartości fabryczne, podczas odbioru i podczas skanu, i
sprawdza, czy następne włączenie odbiornika przywraca każdy rejestr, także gdy
zapis się zgubi. Sprawny układ nie może być ustawiany od nowa.
`tests/host/test_sx1262_reset.cpp` sprawdza to samo na symulowanym SX1262, bez
gubienia zapisów. `tests/host/test_sx1276_reset.cpp` robi to na symulowanym SX1276
i dodatkowo resetuje układ ponownie na każdym kroku ustawiania.
`tests/host/test_lr1121_reset.cpp` robi to samo na symulowanym LR1121, także w
trakcie skanu.

## Symulator naprawy 3 z 6 dla T1

`tests/host/sim_t1_repair.cpp` sprawdza `repair3of6_format_a()` (w
`decode3of6.cpp`) bez radia. Buduje syntetyczne ramki formatu A z poprawnymi CRC,
koduje je 3 z 6, odwraca chipy (określoną liczbę, niezależne błędy o zadanej
stopie, serie albo czysty szum) i przepuszcza je przez firmware'owe
`decode3of6()` i naprawę. Dla każdego modelu błędów podaje, ile ramek zostaje
przy zwykłym dekodowaniu, ile dokłada naprawa, ile naprawionych ramek jest
błędnych mimo przejścia wszystkich CRC i ile prób CRC kosztuje ramka.

```bash
bash tests/host/run_sim_t1_repair.sh                 # 200 000 ramek na model
bash tests/host/run_sim_t1_repair.sh --trials 1000000
bash tests/host/run_sim_t1_repair.sh --quick         # to uruchamia CI
bash tests/host/run_sim_t1_repair.sh --safety 3000000  # osłona przed seriami: zysk a błędne ramki
bash tests/host/run_sim_t1_repair.sh --slip 200000     # zgubiony albo dodany jeden chip
SIM_DUMP=1 bash tests/host/run_sim_t1_repair.sh        # każda błędna ramka na stderr
```

Poza błędnymi symbolami obejmuje błędne pole L (`repair3of6_format_a_auto()`)
i poślizg bitu (`repair3of6_slip()`), gdy odbiornik zgubił albo dodał jeden chip.

`tests/host/sim_c1_repair.cpp` (`bash tests/host/run_sim_c1_repair.sh`) robi to
samo dla trybu C, format A: dowodzi minimalnej odległości CRC bloku (6) i mierzy
korektę bitów przez syndrom CRC (`dll_crc_repair.h`). Tryb C nie ma kodu
liniowego, który wskazałby zły bit, więc mocno uszkodzony blok może zostać
„poprawiony” w błędny; to badanie, nie do włączenia w obecnej postaci.

`tests/host/sim_s1_repair.cpp` (`bash tests/host/run_sim_s1_repair.sh [--limit N] [--dense N]`)
mierzy odzyskiwanie złych par Manchestera w S1, które już jest w firmware, przez
samo `Packet::convert_to_frame()`: losowe przesunięcie bitowe FIFO, obie
polaryzacje, błędy chipów, serie i szum. `--limit` buduje go z innym
`WMBUS_S1_MAX_ERASURES_PER_BLOCK` (firmware: 7) do porównania, a `--dense` z inną
liczbą złych par, od której muszą być rozrzucone (firmware: powyżej 5).

Nie powie, jak błędy rozkładają się w prawdziwym eterze; do tego potrzebny jest
histogram z płytek. Naprawa nie jest jeszcze podłączona do odbioru.

## Konfiguracje wyłącznie dla CI

`tests/ci/` zawiera konfiguracje poszerzające zakres kontroli CI.
Nie są przykładami użytkowymi i nie wolno wgrywać ich na płytki.

- `forward_meters_ci.yaml` — sprawdza `forward_meters` przez rzeczywistą walidację
  ESPHome. Przykłady nie ustawiają tej opcji, więc bez tego pliku macierz firmware
  sprawdzałaby tylko domyślną pustą ścieżkę. Deklaruje dwa radia przez `MULTI_CONF`,
  aby jedna kompilacja objęła dziedziczenie (`forward_meters: true`) i jawną listę.
  Obie formy łączą ID dziesiętne i szesnastkowe w cudzysłowie.

## Dodawanie próbek wzorcowych

Próbki to znormalizowane telegramy RAW HEX, takie jak publikowane na
`wmbus/<device>/telegram`, z usuniętymi przez komponent bajtami DLL CRC.

Aby dodać próbkę:

1. Otwórz `tests/host/test_core.cpp`.
2. Dodaj wpis do `golden_frame_fixtures()`:

```cpp
{
    "short-name",
    "RAW_HEX_WITHOUT_SPACES",
    EXPECTED_METER_ID,
},
```

3. Zapisz commit i wypchnij go do `dev`.
4. Sprawdź, czy GitHub Actions zakończyło się powodzeniem.

Test sprawdza zgodność pola L z długością, oczekiwane ID licznika oraz
odtworzenie dokładnie tego samego RAW HEX po syntetycznym kodowaniu radiowym
C1 i T1 i ponownym parsowaniu.
