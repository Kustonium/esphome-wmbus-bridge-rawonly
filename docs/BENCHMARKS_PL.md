# Pomiary: płytki porównane na prawdziwych licznikach

[English version](BENCHMARKS.md)

Wnioski z pomiarów benchmarkowych dla `wmbus_radio`.

## Zakres

Ten dokument streszcza realne porównania `SX1276` i `SX1262` w środowisku bloku mieszkalnego użytkownika na ESPHome `2026.3.2`.

To nie są syntetyczne benchmarki laboratoryjne. To są praktyczne wyniki z pola.

**`CC1101` i `LR1121` nie są tu zmierzone.** Poniższe porównanie opiera się na tym,
że oba radia stały w tym samym miejscu; dla tamtych dwóch takiego biegu nie było.
Liczby zebrane, gdy płytki stoją w różnych pokojach, mierzą pokój — dlatego
świadomie nie są tu podawane jako porównanie układów. To, co o tych radiach
wiadomo, jest w [`CHIP_SELECTION_PL.md`](CHIP_SELECTION_PL.md), razem z granicami
tej wiedzy.

## Środowisko testowe

- oba radia w tym samym miejscu fizycznym,
- blok mieszkalny,
- osobne testy `T1-only` oraz osobne testy `both` (`T1+C1`),
- środowisko z wieloma licznikami BMT oraz szybkimi licznikami referencyjnymi,
- obserwacje nocne i dzienne.

Główny profil ruchu użyty w analizie:

- ~29 urządzeń BMT, `77 B`, około `121 s`,
- `NES 12345678`, `143 B`, około `30 s`,
- `TCH 23456789`, `56 B`, około `34 s`,
- 2 dodatkowe wodomierze BMT, `77 B`, około `121 s`.

## Krytyczna zasada czytania danych

Nie porównuj `summary` i `meter_window` tak, jakby mierzyły to samo.

- `summary` mierzy czystość parsera / decode,
- `meter_window` mierzy realną skuteczność odbioru konkretnego licznika.

To była główna pułapka diagnostyczna w tych testach.

Druga pułapka to położenie. Dwa odbiorniki oddalone o 30-50 cm nie słyszą tych
samych liczników: na 868 MHz odbicia wygaszają się co ~17 cm, a każdy licznik ma
inny układ takich miejsc. Różnica między dwiema płytkami stojącymi w różnych
miejscach jest po części różnicą między miejscami (zmierzone 2026-10-20/21, zob.
CHIP_SELECTION, „Ograniczenia").

---

## 1. T1-only

## Główny wynik praktyczny

W tym środowisku bloku mieszkalnego:

- `SX1262` konsekwentnie wygrywał z `SX1276` dla częstych / dużych pakietów i gęstego RF,
- `SX1276` z `adaptive` był akceptowalny głównie dla wolniejszych liczników około **~120–150 s**,
- pozostały gap wyglądał już głównie na ograniczenie sprzętowe, a nie software’owe.

## Reprezentatywne wyniki pomiarów

| Licznik | Rozmiar | Interwał | SX1276 noc | SX1276 dzień | SX1262 dzień |
|---|---:|---:|---:|---:|---:|
| `12345678` | `143 B` | `~30 s` | `65%` | `~40%` | `~100%` |
| `23456789` | `56 B` | `~34 s` | `96%` | `~53%` | `~100%` |
| `34567890` | `77 B` | `~121 s` | — | `~88%` | `~100%` |
| `45678901` | `77 B` | `~121 s` | — | `~100%` | `~100%` |

## Co sugerowały dane

### Straty na `SX1276` były strukturalne, nie losowe

Dla `12345678` zaobserwowany wzorzec interwałów pokazywał powtarzalne straty, np.:

`30, 60, 30, 90, 60, 30, 89`

To wskazuje na krótkie cykle odzyskiwania, a nie na całkiem losowe gubienie.

### Niski `drop_pct` na `SX1276` bywał mylący

`SX1276` często pokazywał niski `drop_pct` w `summary`, ponieważ `adaptive` odcinał złe starty przed decode, więc te zdarzenia nie trafiały do `total`.

To **nie** oznaczało lepszego odbioru.

### Różnił się też noise floor

W identycznych warunkach RF liczba `false_start_like` nocą wynosiła około:

- `SX1276`: około `~75`,
- `SX1262`: około `~34`.

To sugeruje realną różnicę architektury / front-endu RX, a nie tylko różnicę tuningu softu.

## Próg praktyczny

Próg praktyczny rzędu **~120–150 s** był mocno potwierdzony **dla tego środowiska**.

Powyżej tego zakresu `SX1276` z `adaptive` potrafił zbliżyć się do `SX1262`.
Poniżej tego zakresu straty rosły szybko wraz z częstotliwością i rozmiarem pakietu.

To nie jest prawo uniwersalne. To jest próg potwierdzony terenowo dla tego budynku i tego profilu ruchu.

---

## 2. Tryb `both` (`T1+C1`)

> **Nieaktualne od 30.09.2026.** Wyniki w tej części pochodzą sprzed poprawki słowa synchronizacji. Koszt `both` dla T1 był skutkiem błędu; po poprawce `SX1262`, `LR1121` i `SX1276` nie mają mierzalnego kosztu T1 w `both`, więc wystarczy jedno urządzenie ([wybór układu radiowego](CHIP_SELECTION_PL.md)). Część zostaje jako zapis tamtych pomiarów.

## Uwaga metodologiczna

Wyników `both` nie wolno porównywać bezpośrednio z `T1-only`, jakby to był ten sam test.

Włączenie nasłuchu C1 zmienia model odbioru dla obu chipów.

Późniejszy fix rozdzielił statystyki liczników po `(meter_id, link_mode)`, więc mieszane dane T1/C1 dla tego samego ID nie zanieczyszczają już statystyk.

## Główne odkrycie

W `both` `summary` dawał obraz odwrotny do rzeczywistości:

| Radio | `ok` | `dropped` | `hint` |
|---|---:|---:|---|
| `SX1276` | `28/28` | `0` | `GOOD` |
| `SX1262` | `20/24` | `4` | `OK` |

Na papierze `SX1276` wyglądał lepiej.
`meter_window` pokazywał coś odwrotnego.

Czyli znowu:

- `summary` mierzył czystość decode,
- `meter_window` mierzył realną skuteczność odbioru.

## Reprezentatywne wyniki — dzień, `both`

| Licznik | Rozmiar | Interwał | SX1276 T1-only | SX1276 both | SX1262 T1-only | SX1262 both |
|---|---:|---:|---:|---:|---:|---:|
| `12345678` | `143 B` | `~30 s` | `~40%` | `~13%` | `~100%` | `~63%` |
| `23456789` T1 | `56 B` | `~35 s` | `~53%` | `~4%` | `~100%` | `~81%` |
| `34567890` | `77 B` | `~121 s` | `~88%` | `~95%`* | `~100%` | `~100%` |
| `45678901` | `77 B` | `~121 s` | `~100%` | `~41%` | `~100%` | `~54%` |

`*` `34567890` był przypadkiem specjalnym z wyjątkowo mocnym sygnałem około `-52 dBm`.

## Czysty koszt przełączania

W badanych oknach realny ruch C1 był mały lub epizodyczny, a mimo to sama obecność harmonogramu `both` wyraźnie obniżała skuteczność T1.

To znaczy, że degradacja wynikała z samego overheadu przełączania, a nie tylko z obsługi realnych pakietów C1.

### Zaobserwowany zakres kosztu

| Koszt | SX1276 | SX1262 |
|---|---|---|
| Szybkie liczniki (`~30–35 s`) | `-60%` do `-96%` | `-19%` do `-37%` |
| Wolniejsze liczniki (`~121 s`) | około `-46%` do `-59%`* | około `0%` do `-46%` |

`*` z wyłączeniem wyjątkowo mocnego przypadku `34567890`.

## Wniosek praktyczny dla `both` (przed poprawką z 30.09.2026)

- `SX1276 + both` jest generalnie **niezalecane**, jeśli zależy Ci na T1,
- `SX1262 + both` ma sens tylko wtedy, gdy korzyść z C1 uzasadnia koszt po stronie T1,
- **dwa urządzenia** (`T1-only` + `C1-only`) są najlepszym rozwiązaniem dla środowiska mieszanego.

---

## `summary` vs `meter_window` — dowód praktyczny

Bezpośrednie porównanie tego samego licznika (`12345678`) w tym samym środowisku bloku mieszkalnego, oba układy na 160 MHz T1-only, to samo okno 900 s:

| | SX1262 (Heltec) | SX1276 (Lilygo) |
|---|---|---|
| `summary drop_pct` | **12%** | **2%** |
| `summary hint` | OK | GOOD |
| `meter_window count` | **28 / 30** | **17 / 30** |
| `meter_window skuteczność` | **~93%** | **~57%** |
| RSSI | –74 dBm | –48 dBm |

Na pierwszy rzut oka `summary` sugeruje, że lepszy jest SX1276. `meter_window` pokazuje coś odwrotnego: SX1262 odbiera znacznie więcej realnych pakietów z tego samego licznika — mimo słabszego sygnału.

Kluczowa zasada:

- `summary` mierzy **czystość ścieżki decode**,
- `meter_window` mierzy **realną skuteczność odbioru konkretnego licznika**.

SX1276 może wyglądać lepiej w `summary`, bo `adaptive` odrzuca problematyczne próby odbioru zanim trafią do decode. To obniża raportowany `drop_pct` — ale nie oznacza lepszego odbioru w praktyce.

---

## 3. S1 na czystym sygnale (stanowisko tłumikowe, 17.11.2026)

To nie test terenowy: płytka-nadajnik wysyła poprawną ramkę S1 na 869,850 MHz
przez tłumiki 2×30 dB przed anteną, zmniejszając moc o 1 dB na krok, 20–30 ramek
na krok. Każdy odbiornik dzieli jedną antenę z `LR1121` przez rozgałęźnik; wynik
to moc, przy której odbiera połowę ramek, jako różnica wobec `LR1121` w tym samym
przebiegu.

| płytka | układ | wobec `LR1121` |
|---|---|---|
| Waveshare | LR1121 | 0 dB (odniesienie) |
| LilyGO T-Beam | SX1262 | 0 dB |
| LilyGO T3-S3 | SX1276 | ≈ −1 dB |
| Heltec V4 | SX1262 | ≈ −1 dB |
| SIH Reader | CC1101 | ≈ −5 dB |
| XIAO ESP32-S3 + Wio | SX1262 | ≈ −8 dB |

±1–2 dB. Progi, odczytanie wyniku i co zmienia w praktyce:
[CHIP_SELECTION, S1](CHIP_SELECTION_PL.md#s1-to-osobne-pytanie).

---

## Końcowy wniosek benchmarkowy

### `SX1276`

Akceptowalny głównie wtedy, gdy:

- środowisko jest łatwiejsze,
- liczniki są wolniejsze,
- pakiety są mniejsze,

### `SX1262`

Lepszy wybór domyślny, gdy:

- środowisko RF jest gęste,
- pakiety są częste,
- pakiety są duże,
- zależy Ci na maksymalnej niezawodności,
- ważny jest mieszany odbiór T1/C1.
