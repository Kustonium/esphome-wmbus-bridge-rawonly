# Szybki start: liczniki w Home Assistant w 15 minut

[English version](QUICKSTART.md)

Dla kogo: masz Home Assistant OS (albo Supervised), w domu liczniki z radiem (woda, ciepło,
podzielniki) i jedną płytkę z radiem z tabeli niżej. Nie musisz znać się na radiu ani pisać
konfiguracji od zera: gotowy plik kopiujesz i podmieniasz w nim kilka wartości.

Jak to działa:

```text
licznik -> płytka (odbiera) -> MQTT -> dodatek w HA (odczytuje) -> encje w Home Assistant
```

Płytka tylko słucha i przekazuje to, co usłyszy. Resztę robi dodatek w Home Assistant: rozpoznaje
typ licznika (w dodatku nazywa się to „driver”), odszyfrowuje go kluczem AES i tworzy encje.
Dlatego dodanie licznika albo zmiana klucza to kliknięcie w dodatku. Płytki nie trzeba wtedy
wgrywać od nowa.

MQTT to sposób, w jaki płytka przesyła wiadomości do Home Assistant. Program, który te wiadomości
przyjmuje, nazywa się brokerem; w Home Assistant jest nim dodatek Mosquitto.

## Czego potrzebujesz

- Home Assistant OS z dodatkiem **ESPHome**,
- jedną z płytek z tabeli niżej,
- odczyty z wyświetlaczy swoich liczników (numery liczników też się przydadzą),
- klucze AES, jeśli liczniki szyfrują. Klucz to ciąg znaków, który daje ten, kto licznik
  zamontował albo rozlicza.

| Płytka | Układ radiowy | Gotowy plik (wklejasz go w kroku 3) |
|---|---|---|
| **XIAO ESP32-S3 + Wio-SX1262** (polecana na start) | SX1262 | [`examples/SX1262/XIAO ESP32 S3/xiao_esp32_s3_clean.yaml`](../examples/SX1262/XIAO%20ESP32%20S3/xiao_esp32_s3_clean.yaml) |
| Heltec WiFi LoRa 32 V4 | SX1262 | [`examples/SX1262/Heltec V4/SX1262_Heltec_V4_clean.yaml`](../examples/SX1262/Heltec%20V4/SX1262_Heltec_V4_clean.yaml) |
| Heltec WiFi LoRa 32 V4-R8 | SX1262 | [`examples/SX1262/Heltec V4-R8/SX1262_Heltec_V4R8_clean.yaml`](../examples/SX1262/Heltec%20V4-R8/SX1262_Heltec_V4R8_clean.yaml) |
| Heltec WiFi LoRa 32 V3 | SX1262 | [`examples/SX1262/Heltec V3/SX1262_Heltec_V3_clean.yaml`](../examples/SX1262/Heltec%20V3/SX1262_Heltec_V3_clean.yaml) |
| Heltec V2 / LilyGO T3 | SX1276 | [`examples/SX1276/`](../examples/SX1276/) (otwórz folder swojej płytki i weź plik `*_clean.yaml`) |
| ESP32 + moduł CC1101 (eksperymentalnie, patrz niżej) | CC1101 | [`examples/CC1101/CC1101_clean.yaml`](../examples/CC1101/CC1101_clean.yaml) |

Twojej płytki nie ma w tabeli? Zobacz [krok 3](#3-płytka): dodatek zbuduje część radiową dla własnej
płytki.

W tych plikach wszystko, co zależy od płytki, jest już ustawione. Nie mieszaj plików różnych
płytek: Heltec V4 to nie V3, i plik od jednej nie zadziała dobrze na drugiej.

### CC1101: tani, działa, eksperymentalny

Nie masz CC1101? Pomiń tę sekcję i przejdź do [kroku 1](#1-broker-mqtt).

Moduł CC1101 podłączony do płytki ESP32 działa z tym projektem, a reszta przewodnika jest dla niego
taka sama. Przed zakupem albo podłączeniem trzeba wiedzieć trzy rzeczy:

1. **Kup wersję 868 MHz.** Wiele tanich modułów jest zrobionych na 433 MHz. Taki moduł da się
   przestawić na 868 MHz, ale jego antena nie pasuje i płytka prawie nic nie słyszy. Szukaj
   napisu „868 MHz” na samym module, nie tylko w tytule ogłoszenia.
2. **Podłącz przewody według tabeli.** Przykład jest dla płytki ESP32-C3:

   | CC1101 | ESP32-C3 (przykład) |
   |---|---|
   | SCK | GPIO5 |
   | MOSI (SI) | GPIO6 |
   | MISO (SO) | GPIO7 |
   | CSN | GPIO4 |
   | GDO0 | GPIO3 |
   | GDO2 | GPIO2 |
   | VCC / GND | 3,3 V / GND |

   Muszą być podłączone oba wyprowadzenia GDO0 i GDO2. Na innej płytce ESP32 też powinno działać,
   ale wtedy trzeba zmienić numery pinów w pliku, a sprawdzana jest tylko ESP32-C3. Zasilanie
   musi mieć pełne 3,3 V: przy zbyt niskim napięciu moduł gubił ustawienia. Płytka
   powtarza je już sama, ale lepiej nie dopuszczać do tego.
3. **W pliku musi być `cc1101_allow_experimental: true`.** W gotowym pliku już jest. To potwierdzenie,
   że wiesz, że obsługa CC1101 jest eksperymentalna.

Czego się spodziewać: CC1101 jest na stanowisku tego projektu i działa z licznikami w trybie **T1**.
Przy wielu licznikach nadających naraz radzi sobie gorzej niż pozostałe radia, a liczniki S1 słyszy
o około 5 dB słabiej (porównanie w [wyborze układu radiowego](CHIP_SELECTION_PL.md)). Jeśli dopiero
kupujesz sprzęt, najpierw przeczytaj tamten dokument. Jeśli CC1101 już masz, używaj go. Wyniki
z Twojej okolicy w Discussions na GitHubie też się przydadzą.

## 1. Broker MQTT

Jeśli masz już MQTT w Home Assistant, pomiń ten krok. Sprawdzisz to w **Ustawienia → Urządzenia
i usługi**: jest tam integracja **MQTT**.

1. **Ustawienia → Dodatki → Sklep z dodatkami → Mosquitto broker** → Zainstaluj → Uruchom.
2. **Ustawienia → Urządzenia i usługi** → integracja **MQTT** pojawi się sama → Skonfiguruj.
3. Załóż w Home Assistant zwykłego użytkownika (np. `mqtt`). Jego login i hasło wpiszesz w kroku 3.

## 2. Dodatek wMBus MQTT Bridge

[![Dodaj repozytorium do Home Assistant](https://my.home-assistant.io/badges/supervisor_add_addon_repository.svg)](https://my.home-assistant.io/redirect/supervisor_add_addon_repository/?repository_url=https%3A%2F%2Fgithub.com%2FKustonium%2Fhomeassistant-wmbus-mqtt-bridge)

1. Kliknij przycisk wyżej. Jeśli nie działa, w sklepie z dodatkami dodaj ręcznie repozytorium
   `https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge`.
2. Zainstaluj **wMBus MQTT Bridge** → Uruchom. Listę liczników zostaw pustą.

Dodatek sam połączy się z Mosquitto.

## 3. Płytka

**Prościej:** dodatek z kroku 2 (wersja 1.6.33 lub nowsza) zbuduje ten plik za Ciebie. Otwórz w nim
zakładkę **YAML PŁYTKI**, wybierz płytkę, naciśnij **Generuj** i skopiuj wynik. Twojej płytki nie ma
na liście (składak)? Wybierz **Własna płytka (składak)**: dostaniesz samą część radiową. Wklej ją na
koniec YAML, który **+ New device** w ESPHome tworzy dla Twojego ESP32, wpisz swoje piny i naciśnij
**Validate**.

1. W ESPHome: **+ New device** → wklej gotowy plik `*_clean.yaml` dla swojej płytki.
2. W **Secrets** (prawy górny róg ESPHome) dopisz te wiersze. Jeśli któryś już tam jest, zostaw go:

   ```yaml
   wifi_ssid: "twoja_siec"
   wifi_password: "haslo_wifi"
   mqtt_broker: "192.168.1.10"   # adres IP Home Assistant
   mqtt_user: "mqtt"             # użytkownik z kroku 1
   mqtt_password: "haslo_mqtt"
   ```

3. **Install.** Za pierwszym razem przez USB: płytkę podłączasz do komputera, na którym masz
   otwarty Home Assistant w Chrome albo Edge. Kolejne razy już bez kabla.
4. Otwórz log płytki: w ESPHome przycisk **LOGS** przy płytce. Powinny pojawiać się linie
   `Have data ... id:XXXXXXXX`. Każda taka linia to jeden usłyszany licznik: Twój albo sąsiada.
   Ile czekać, zależy od otoczenia. W bloku zwykle pojawiają się w ciągu minuty, bo słychać wiele
   liczników naraz. W domu jednorodzinnym w zasięgu może być tylko Twój licznik, a niektóre
   nadają rzadko albo milkną w nocy, więc pierwsza linia może przyjść dopiero po kilkudziesięciu
   minutach, a nawet kilku godzinach.

## 4. Dodanie liczników

1. W dodatku: **OPEN WEB UI** → widok **Odbierane / Szukaj**.
2. Zobaczysz liczniki, które płytka słyszy. Przy każdym jest proponowany driver, a przy
   nieszyfrowanych także bieżący odczyt.
3. W bloku słychać dziesiątki cudzych liczników. Żeby znaleźć swój, wpisz w **Filtruj po
   wartości** odczyt z wyświetlacza, na przykład `123.45`. Wpisz sam odczyt, nie numer licznika.
   Na liście zostaną tylko pasujące.
4. **Dodaj licznik** → potwierdź driver → jeśli licznik szyfruje, wpisz klucz AES. Poznasz to po
   tym, że licznik jest na liście, ale bez odczytu. Klucz daje ten, kto licznik zamontował albo
   rozlicza: spółdzielnia, administrator, wodociągi, dostawca ciepła.
5. Powtórz dla każdego licznika.

Encje pojawią się w Home Assistant same, ze wszystkimi wartościami, jakie podaje licznik.

## Nie działa?

| Objaw | Co sprawdzić |
|---|---|
| W logu płytki nie ma `Have data` | czy wkleiłeś plik dla swojej płytki, czy antena jest podłączona, czy płytka nie leży tuż przy routerze |
| Płytka odbiera, a dodatek nic nie widzi | dane MQTT w Secrets, czy Mosquitto działa, czy w logu płytki widać połączenie z MQTT |
| Licznik nie pojawia się, chociaż inne są (np. część liczników Techem) | taki licznik może nadawać w trybie C1. W pliku płytki zmień `listen_mode: t1` na `listen_mode: both` i zrób ponownie **Install** |
| Licznik jest na liście, ale bez odczytu | licznik szyfruje, potrzebny klucz AES |
| Licznik prądu trójfazowego nie przechodzi | wysyła bardzo długie wiadomości. Na płytce z SX1262 ustaw w pliku `long_gfsk_packets: true`. Tylko wtedy, bo płytka słyszy przez to trochę gorzej |

Więcej: [rozwiązywanie problemów](TROUBLESHOOTING_PL.md) (zacznij od tabeli objawów na górze),
[od czego zacząć](START_HERE_PL.md), dokumentacja
[dodatku](https://github.com/Kustonium/homeassistant-wmbus-mqtt-bridge).

Home Assistant w Dockerze (bez dodatków): płytka działa tak samo, ale program `wmbusmeters`,
który odczytuje liczniki, musisz uruchomić sam. Opis jest w README dodatku, w sekcji Docker.
