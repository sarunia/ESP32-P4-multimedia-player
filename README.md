# OpenFM Internet Radio – ESP32-P4 / ESP-Brookesia

**Natywne radio internetowe HLS/AAC dla modułu Waveshare ESP32-P4-WIFI6-Touch-LCD-7B, zintegrowane z fabrycznym środowiskiem ESP-Brookesia.**

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue) ![ESP32-P4](https://img.shields.io/badge/Target-ESP32--P4-red) ![LVGL](https://img.shields.io/badge/LVGL-9.5.0-green) ![Version](https://img.shields.io/badge/Version-V0.8b-blue) ![Status](https://img.shields.io/badge/Status-development-orange)

**Aktualizacja: 5 grudnia 2026 r.**

## O projekcie

Celem projektu jest rozbudowa fabrycznego firmware Waveshare o samodzielną aplikację radia internetowego OpenFM, dostępną z systemowego pulpitu ESP-Brookesia. Projekt wykorzystuje doświadczenia i wybrane mechanizmy z wcześniejszego odtwarzacza OpenFM dla ESP32-S3, jednak warstwa sprzętowa, sieciowa i graficzna została dostosowana do natywnego ESP-IDF na ESP32-P4. Aplikacja nie wymaga Arduino Core.

Nie zastępujemy całego fabrycznego środowiska własnym interfejsem: OpenFM jest kolejną aplikacją w istniejącym launcherze, korzystającą ze wspólnych usług systemowych, ekranu dotykowego oraz systemowej obsługi dźwięku i Wi-Fi.

**Stan rozwoju:** radio działa na rzeczywistym module Waveshare. Potwierdzono płynny odsłuch stereofoniczny przez zewnętrzny DAC PCM5102A, wzmacniacz i głośniki. V0.8 rozszerzyła działający interfejs o zegar cyfrowy, MUTE, PLAY/PAUSE i EXIT; wygląd został pozytywnie oceniony po wdrożeniu. Najnowsza rewizja kodu to **V0.8b**, obejmująca dodatkową diagnostykę segmentów HLS i poprawiony kolor identyfikatora stacji. Jej osobny test kompilacji i odsłuchu nie został jeszcze udokumentowany. V0.7 (Continuous I2S) pozostaje niewgraną wersją eksperymentalną i nie jest podstawą aktualnego silnika.

## Funkcjonalność

- Integracja z launcherem ESP-Brookesia i uruchamianie radia jako osobnej aplikacji.
- Korzystanie z istniejącego, systemowego połączenia Wi-Fi.
- Katalog 200 pozycji OpenFM, wybór numeru pozycji 1–200, poprzedniej i następnej stacji oraz przewijana lista dotykowa.
- Automatyczny start pierwszej pozycji katalogu: 90s Dance (OFM168).
- Odtwarzanie HLS w kontenerze MPEG-TS, dekodowanie AAC/AAC+ i niezależne buforowanie w PSRAM.
- Stereofoniczne wyjście liniowe przez PCM5102A i zewnętrzny wzmacniacz.
- Metadane wykonawcy i tytułu ID3 z niezależnym przewijaniem poziomym długich napisów.
- Dotykowa regulacja systemowej głośności oraz programowe wyciszenie MUTE bez zmiany nastawy suwaka.
- PLAY/PAUSE: zatrzymanie i ponowne rozpoczęcie transmisji na żywo; EXIT: zakończenie silnika i powrót do pulpitu.
- Stały zegar cyfrowy HH:MM:SS w kolorze cyjan, z cyframi pochodzącymi z wcześniejszego projektu ESP32-S3.
- Wyświetlanie TS, Hz, PCM, stanu odtwarzacza, zapełnienia bufora i liczby ponownych buforowań.
- W V0.8a/b: liczba pobranych segmentów, rozmiar ostatniego segmentu w bajtach, numer sekwencji HLS i identyfikator stacji w kolorze `#FF5050`.

Katalog nie stanowi gwarancji dostępności wszystkich 200 transmisji: identyfikatory i dostępność kanałów zależą od usługodawcy.

## Platforma sprzętowa

| Element | Parametry / zastosowanie |
| --- | --- |
| Moduł | Waveshare ESP32-P4-WIFI6-Touch-LCD-7B |
| Procesor | ESP32-P4, dwurdzeniowy RISC-V; testowany egzemplarz rev. v3.2 |
| PSRAM | 32 MiB, m.in. bufory HLS i zasoby graficzne |
| Flash | 32 MiB |
| Łączność | ESP32-C6, Wi-Fi 6 w paśmie 2,4 GHz; komunikacja z P4 przez SDIO |
| Wyświetlacz | 7 cali, IPS, 1024 × 600, MIPI-DSI |
| Kontroler LCD / dotyku | EK79007 / GT911 |
| Aktualne wyjście audio OpenFM | PCM5102A, I²S0, stereofoniczne wyjście liniowe do wzmacniacza |
| Fabryczny tor audio | ES8311 / I²S1, lokalny głośnik; zachowany dla pozostałych aplikacji |
| Rozbudowa | microSD, odbiornik IR, wizualizacja audio |

## Podstawa programowa

Projekt bazuje na źródłach fabrycznego firmware Waveshare z katalogu `firmware/brookesia` oraz na wcześniejszym własnym projekcie OpenFM dla ESP32-S3. Zachowano oryginalną warstwę BSP i współpracę z systemowymi usługami urządzenia.

| Komponent | Wersja użyta w projekcie |
| --- | --- |
| ESP-IDF | 5.5.5 |
| ESP-Brookesia Core | 0.6.0 |
| LVGL | 9.5.0 |
| Espressif ESP Audio Codec | 2.4.1 |
| ESP Hosted | 1.4.7 |
| ESP Wi-Fi Remote | 0.14.5 |
| ESP Board Manager | 0.7.6 |
| Waveshare Boards | 0.2.0 |
| System budowania | CMake + Ninja, ESP-IDF Component Manager |
| Środowisko programistyczne | Visual Studio Code, ESP-IDF, Windows PowerShell |

Wersje powyżej odpowiadają logowi udanej kompilacji V0.3. W projekcie warto zachować `dependencies.lock` dla odtwarzalności środowiska.

## Architektura aplikacji

```mermaid
flowchart TD
    UI[OpenFM / LVGL] --> CAT[Katalog stacji]
    CAT --> ENG[Silnik OpenFM]
    WIFI[Systemowe Wi-Fi ESP-C6 / SDIO] --> NET
    ENG --> NET[Zadanie openfm_net: HTTPS / HLS]
    NET --> Q[Kolejka 4 segmentów w PSRAM]
    Q --> DEC[Zadanie openfm_hls: MPEG-TS / AAC]
    DEC --> PCM[Próbki PCM]
    PCM --> VOL[Programowa głośność / MUTE]
    VOL --> I2S[I2S0 stereo 16 bit]
    I2S --> DAC[PCM5102A / stereo line-out]
    DAC --> AMP[Wzmacniacz / głośniki L i R]
    SYS[Fabryczne aplikacje] --> ES[I2S1 / ES8311 / głośnik]
    NET --> STAT[Liczniki pobranych segmentów]
    STAT --> UI
    TIME[Czas systemowy / CET-CEST] --> UI
    DEC --> ID3[Parser PAT / PMT / PES / ID3]
    ID3 --> UI
    DEC --> INFO[Parametry PCM / diagnostyka]
    INFO --> UI
```

### 1. Integracja z ESP-Brookesia

Klasa `OpenFM` dziedziczy po systemowej klasie aplikacji i jest rejestrowana przez `ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR`. Dzięki temu launcher odnajduje ją podczas inicjalizacji rejestru aplikacji. Komponent jest linkowany z opcją `WHOLE_ARCHIVE`, aby zachować mechanizm automatycznej rejestracji.

Interfejs LVGL jest podzielony na dwa panele. Lewy przełącza się między informacjami o odtwarzaniu i przewijaną listą stacji. Prawy zawiera pole numeru, klawiaturę, sterowanie i zegar. Numer wpisany przez użytkownika jest pozycją katalogu, a nie identyfikatorem OFM. Pozycja 1 odpowiada kanałowi OFM168.

```text
Numer stacji (1–200)            EXIT
  1       2       3       ↑
  4       5       6       ↓
  7       8       9       ←
  C       0       OK      →
  [MUTE]  [PLAY/PAUSE]
LISTA STACJI / INFO       HH:MM:SS
```

| Sterowanie | Działanie |
| --- | --- |
| Cyfry, ↑ / ↓ | Otwarcie listy i wybór oczekującej pozycji |
| Dotknięcie pozycji | Zaznaczenie stacji na liście |
| OK | Zatwierdzenie wyboru, uruchomienie stacji i powrót do informacji |
| C | Anulowanie wyboru i powrót do informacji |
| ← / → | Bezpośrednia zmiana na poprzednią / następną stację |
| LISTA STACJI / ODTWARZANIE / INFO | Przełączenie widoku lewego panelu |
| MUTE | Wyciszenie PCM bez zmiany głośności systemowej; ikona zmienia stan i kolor |
| PLAY/PAUSE | Zatrzymanie silnika lub ponowny start aktualnej stacji na żywo; nie jest to timeshift |
| EXIT | Oddzielny czerwony klawisz przy polu numeru; zatrzymanie transmisji i powrót do pulpitu po zwolnieniu zasobów |

MUTE i PLAY/PAUSE są wyświetlane jako ikony bez podpisów. Zmiana stacji powoduje zatrzymanie poprzedniej transmisji i uruchomienie nowej po zakończeniu poprzedniego zadania. Timer LVGL (500 ms) pobiera stan silnika, metadane, diagnostykę i czas; zadania sieciowe i audio nie aktualizują bezpośrednio obiektów graficznych. EXIT wycisza sygnał i oczekuje na zatrzymanie zadania, zwolnienie I²S0 i liczników PCNT. Operacja sieciowa w toku może wydłużyć zamykanie aplikacji.

#### Zegar cyfrowy

Zegar jest stale widoczny w prawym dolnym rogu niezależnie od widoku lewego panelu. Obszar LVGL Canvas ma 180 × 36 px (RGB565), cyfry są skalowane do wysokości około 32 px z bitmap czcionki `DS_DIGII35pt7b` zapisanych w `OpenFmClockDigits.hpp`. Kolor `#00FFFF`, czarne tło, format 24-godzinny HH:MM:SS. Obraz zmienia się tylko przy zmianie sekundy. Czas pochodzi z zegara systemowego; aplikacja oblicza polską strefę CET/CEST bez zmiany globalnej strefy Brookesia. Przed synchronizacją czasu wyświetla `--:--:--`.

### 2. Połączenie sieciowe i HLS

Aplikacja wykorzystuje istniejące połączenie Wi-Fi ESP-Brookesia. ESP32-P4 komunikuje się z koprocesorem ESP32-C6 przez SDIO za pośrednictwem ESP Hosted i ESP Wi-Fi Remote.

Silnik pobiera adres transmisji z usługi OpenFM, odczytując odpowiedź JSON zawierającą adres playlisty z tokenem. Następnie analizuje playlistę główną HLS (`.m3u8`), wybiera pierwszy dostępny wariant lub wykorzystuje bezpośrednią playlistę mediów. Rozwiązuje względne adresy URL i pobiera segmenty MPEG-TS.

Do komunikacji służy `esp_http_client`, z weryfikacją certyfikatów TLS przez `esp_crt_bundle`. Parser playlisty wykorzystuje `EXT-X-MEDIA-SEQUENCE` do identyfikacji kolejnych segmentów oraz `EXTINF` do określenia ich czasu trwania. Wygasłe segmenty (HTTP 404/410) są pomijane, a lista transmisji jest odświeżana. Przy kolejnych niepowodzeniach silnik podejmuje próbę ponownego uzyskania adresu transmisji; liczba prób jest ograniczona.

Obecna implementacja jest przeznaczona dla nieszyfrowanego MPEG-TS przesyłanego przez HTTPS. Nie obsługuje playlist z `EXT-X-KEY` ani `EXT-X-MAP` (m.in. fMP4). Nie implementuje adaptacyjnego wyboru wariantu według przepustowości.

### 3. Buforowanie i współbieżność FreeRTOS

Pierwsza wersja silnika pobierała segment, odtwarzała go, a dopiero następnie pobierała kolejny. Powodowało to słyszalne przerwy związane z czasem zestawienia HTTPS i pobrania nowych danych.

Od V0.3 zastosowano architekturę producent–konsument:

| Parametr | Wartość |
| --- | --- |
| Producent | `openfm_net`, priorytet 4, stos 16 384 B |
| Konsument | `openfm_hls`, priorytet 5, stos 24 576 B |
| Kolejka FreeRTOS | 4 segmenty |
| Bufor początkowy | 3 segmenty |
| Limit pojedynczego segmentu | 512 KiB |
| Lokalizacja danych segmentów | PSRAM (`MALLOC_CAP_SPIRAM`) |
| Limit playlisty | 32 KiB |

Odpowiedź HTTP z danymi segmentu jest zapisywana bezpośrednio do przydzielonego obszaru PSRAM. Kolejka przekazuje wskaźnik, długość, numer sekwencyjny i czas trwania, bez kopiowania całego segmentu pomiędzy zadaniami. Cztery segmenty oczekujące i jeden przetwarzany zajmują maksymalnie około 2,5 MiB pamięci na same bufory segmentów (nie obejmuje to stosów, TLS, dekodera i GUI).

Odtwarzanie rozpoczyna się po zgromadzeniu trzech segmentów, o ile producent nadal pracuje. Gdy kolejka jest pełna, zadanie sieciowe czeka na zwolnienie miejsca. Gdy zabraknie danych, konsument przechodzi w tryb ponownego buforowania. Przy nieciągłości numerów sekwencyjnych resetowany jest parser metadanych i ponownie otwierany dekoder MPEG-TS.

Buforowanie zwiększa opóźnienie względem transmisji na żywo, ale pozwala ograniczyć wpływ chwilowych opóźnień sieciowych. Nie gwarantuje ciągłości przy dowolnie długiej utracie Internetu.

### 4. Dekodowanie audio i wyjście I²S

Wykorzystano bibliotekę Espressif `esp_audio_codec` i interfejs `esp_audio_simple_dec`. Dekoder pracuje w trybie `ESP_AUDIO_SIMPLE_DEC_TYPE_TS` z włączonym `aac_plus_enable`. Strumień MPEG-TS jest demultipleksowany i dekodowany do próbek PCM. Dekoder zwraca liczbę zużytych bajtów wejściowych i rozmiar danych wyjściowych.

Parametry wyjściowe są odczytywane przez `esp_audio_simple_dec_get_info()`. Aktualny silnik przekazuje próbki do dedykowanego kontrolera I²S0 przez `i2s_channel_write()`. I²S0 pracuje jako master TX w standardzie Philips I²S, stereo 16 bitów, z częstotliwością wynikającą z formatu dekodera. Przy zmianie próbkowania tor jest konfigurowany ponownie. Próbki mono są powielane na oba kanały; dane 32-bitowe są przeliczane do 16-bitowego wyjścia.

Głośność jest pobierana z systemowego `board_codec_volume_get()` i ustawiana przez `board_codec_volume_set()`. W torze PCM5102A stosowana jest programowa regulacja amplitudy o charakterystyce kwadratowej, obliczenia ze wzmocnieniem Q16, krótka rampa zmian głośności i kwantyzacja do 16 bitów. MUTE wymusza próbki zerowe bez zmiany nastawy głośności. Bufor DMA: 8 deskryptorów × 256 ramek stereo.

#### Połączenie PCM5102A – sprawdzona konfiguracja

| Złącze P3 na Waveshare | GPIO / sygnał | PCM5102A |
| --- | --- | --- |
| pin 10 | GPIO2 / BCK | BCK |
| pin 9 | GPIO3 / WS | LRCK / LCK |
| pin 8 | GPIO4 / DOUT | DIN |
| pin 11 | GND | GND (wspólna masa) |
| — | GND | SCK (tryb PLL z BCK, bez zewnętrznego MCLK) |
| — | Oddzielne zasilanie 5 V DC | Wejście zasilania użytego modułu DAC |

Zasilanie 5 V dotyczy konkretnego sprawdzonego modułu z odpowiednim torem zasilania, nie bezpośredniego zasilania układu scalonego PCM5102A. Logika I²S ma poziom 3,3 V. Sygnał liniowy L/R trafia do wejścia zewnętrznego wzmacniacza, a nie bezpośrednio do głośników pasywnych lub słuchawek niskoimpedancyjnych. GPIO5 pozostaje przewidziane dla przyszłego odbiornika IR.

Dla OFM168 potwierdzono PCM 48 kHz, 16 bitów, 2 kanały. Pomiar oscyloskopem na GPIO potwierdził BCK około 1,535 MHz (nominalnie 1,536 MHz), LRCK około 48 kHz oraz aktywny DIN, wszystkie na poziomie około 3,3 V. Odsłuch stereo przez wzmacniacz został potwierdzony 5 grudnia 2026 r. Fabryczny ES8311 pozostaje na osobnym I²S1.

Obecny silnik zatrzymuje i zwalnia I²S0 przy zakończeniu stacji lub aplikacji. V0.7 z nieprzerwanym zegarem i osobnym zadaniem TX nie została wdrożona. Ewentualna docelowa transmisja ciągła, stałe 48 kHz, 32-bitowe sloty i resampling pozostają przedmiotem przyszłych testów, nie funkcjami obecnego wydania.

### 5. Metadane wykonawcy i tytułu

Parser został zaadaptowany z projektu ESP32-S3 do natywnego C++. Analizuje dane MPEG-TS przekazywane w miarę ich zużywania przez dekoder, aby informacje były związane z aktualnie odtwarzanym materiałem, a nie z segmentami pobranymi z wyprzedzeniem.

1. Synchronizacja pakietów MPEG-TS o długości 188 bajtów.
2. Odczyt PAT i ustalenie PID tablicy PMT.
3. Analiza PMT i identyfikacja strumienia metadanych `stream_type = 0x15`.
4. Analiza danych PES i składanie tagów ID3 z kolejnych fragmentów.
5. Odczyt ramek ID3v2.3/v2.4: `TPE1` (wykonawca), `TIT2` (tytuł).
6. Konwersja obsługiwanych kodowań tekstu do UTF-8 i publikacja aktualnych metadanych.
7. Odczyt spójnej kopii danych przez UI oraz aktualizacja po zmianie wersji metadanych.

Parser obsługuje m.in. UTF-8 i UTF-16 oraz rozdzielanie wykonawcy i tytułu w typowym zapisie „Wykonawca - Tytuł”. Tagi z rozszerzonym nagłówkiem lub unsynchronizacją są pomijane. Dostępność i poprawność informacji zależą od metadanych nadawcy.

### 6. Parametry techniczne audio i segmentów HLS (V0.8b)

Pod tytułem utworu wyświetlane są kolejno parametry audio, status HLS i diagnostyka pobranych segmentów. Przykład:

```text
TS: 212 kb/s  |  Hz: 48000  |  PCM: 16 bit
Odtwarzanie HLS/AAC | Bufor: 3/4 | Przerwy: 0
Seg.: 128 | Bajty: 140920 | Seq: 31083269
```

| Pole | Sposób wyznaczenia |
| --- | --- |
| TS | Wielkość odtwarzanego segmentu × 8 / czas trwania z EXTINF w ms; wynik w kb/s |
| Hz | Częstotliwość próbkowania PCM zgłoszona przez dekoder |
| PCM | Liczba bitów próbki PCM zgłoszona przez dekoder |
| Bufor | Liczba segmentów oczekujących w kolejce (maks. 4) |
| Przerwy | Liczba ponownych buforowań |
| Seg. | Liczba poprawnie pobranych segmentów od startu transmisji |
| Bajty | Rozmiar ostatniego poprawnie pobranego segmentu TS (nie suma sesji ani wielkość pakietu TCP) |
| Seq | Numer sekwencji ostatniego pobranego segmentu HLS |

**Ważne:** TS to przepływność kontenera MPEG-TS wraz z narzutem i metadanymi, nie sam bitrate AAC ani prędkość pobierania HTTPS. Rozdzielczość PCM nie oznacza rozdzielczości źródłowego nagrania. Podane wartości w przykładzie są ilustracyjne. Interfejs odświeża je co 500 ms i aktualizuje tekst tylko przy zmianie. Liczniki segmentów są resetowane przy uruchomieniu transmisji. Dane pobrania mogą wyprzedzać aktualnie odtwarzany segment z uwagi na buforowanie. W V0.8b statystyki są publikowane przez zadanie sieciowe pod blokadą mutex.

### 7. Kolorystyka i układ informacji

| Element | Kolor |
| --- | --- |
| Nagłówek OpenFM | `#00FF7B` |
| Nazwa stacji | `#FFD700` |
| Identyfikator i pozycja (np. OFM168 \| 1/200) | `#FF5050` |
| Nagłówki WYKONAWCA / TYTUL UTWORU | `#00FFFF` |
| Wykonawca i tytuł (Montserrat 24) | `#FFFFFF` |
| Parametry TS / Hz / PCM | `#FF00FF` |
| Status HLS/AAC | `#FFA600` |
| Diagnostyka segmentów | `#B0C4DE` |
| Głośność | `#9CFF29` |
| Klawiatura i zegar | `#00FFFF` |

Identyfikator i pozycja katalogowa pozostają w jednym wierszu, w czcionce Montserrat 22. Długie nazwy wykonawcy i tytułu przewijają się niezależnie przez `LV_LABEL_LONG_SCROLL_CIRCULAR`; krótkie napisy pozostają nieruchome. Zmiany V0.8a/b dotyczą lewego panelu oraz udostępniania statystyk pobierania; prawy panel i konfiguracja I²S pozostają jak w V0.8.

## Struktura komponentu

```text
firmware/brookesia/
├── components/
│   ├── OpenFM/
│   │   ├── CMakeLists.txt
│   │   ├── OpenFM.cpp
│   │   ├── OpenFM.hpp
│   │   ├── OpenFmCatalog.cpp
│   │   ├── OpenFmCatalog.hpp
│   │   ├── OpenFmEngine.cpp
│   │   ├── OpenFmEngine.hpp
│   │   ├── OpenFmClockDigits.hpp
│   │   ├── OpenFmMetadata.cpp
│   │   └── OpenFmMetadata.h
│   ├── board/
│   └── ... (pozostałe komponenty fabryczne)
├── main/idf_component.yml
├── partitions.csv
├── sdkconfig
└── dependencies.lock
```

| Moduł | Odpowiedzialność |
| --- | --- |
| OpenFM | Cykl życia aplikacji, GUI, klawiatura, wybór stacji, timer |
| OpenFmCatalog | Nazwy i mapowanie pozycji na identyfikatory kanałów |
| OpenFmEngine | HTTPS, HLS, kolejka PSRAM, zadania FreeRTOS, dekodowanie i PCM |
| OpenFmClockDigits.hpp | Bitmapy cyfr i renderowanie zegara na Canvas |
| OpenFmMetadata | Parser MPEG-TS/PES/ID3 i udostępnianie metadanych |
| CMakeLists.txt | Rejestracja komponentu i zależności ESP-IDF |

## Organizacja pamięci Flash

W stosunku do wcześniejszego układu projektu powiększono partycję FACTORY z 8 MiB do 10 MiB. Było to konieczne po dołączeniu biblioteki dekodowania audio. Partycja STORAGE została przesunięta z `0xA00000` na `0xC00000`, przy zachowaniu jej rozmiaru 6 MiB.

| Partycja | Offset | Rozmiar |
| --- | --- | --- |
| nvsfactory | `0xA000` | 200 KiB |
| nvs | `0x3C000` | 840 KiB |
| otadata | `0x10E000` | 8 KiB |
| phy_init | `0x110000` | 4 KiB |
| model | `0x111000` | 956 KiB |
| factory | `0x200000` | 10 MiB |
| storage | `0xC00000` | 6 MiB |

Tablica partycji w tej kompilacji znajduje się pod `0x9000`. Dla porównania firmware V0.3 zajmował `0x836700` B (około 8,21 MiB), a V0.5b `0x8379C0` B. W V0.5b pozostawało `0x1C8640` B (około 18% partycji). Rozmiar najnowszego firmware należy odczytać z aktualnej kompilacji; nie zakłada się, że pozostał niezmieniony.

> [!WARNING]
> Powyższy układ dotyczy zmodyfikowanego projektu, a nie wszystkich wersji fabrycznego firmware. Przed pierwszą instalacją należy wykonać kopię pełnej pamięci Flash i zweryfikować układ partycji. Samo `app-flash` nie przenosi STORAGE ani nie aktualizuje tablicy partycji.

## Kompilacja i instalacja

### Wymagania

- Źródła firmware ESP-Brookesia dla właściwej wersji sprzętowej Waveshare.
- ESP-IDF 5.5.5, poprawnie skonfigurowane narzędzia RISC-V i środowisko Pythona.
- Docelowy układ `esp32p4`, właściwa konfiguracja BSP dla `esp32_p4_wifi6_touch_lcd_7b`.
- Komponent OpenFM w `components/OpenFM` oraz zależność `espressif/esp_audio_codec` w wersji `2.4.1` w istniejącym `main/idf_component.yml`.
- Włączona obsługa dekodera TS i AAC w konfiguracji ESP Audio Codec; zachowane ustawienia fabrycznego BSP.
- Partycja aplikacji wystarczająca dla aktualnego firmware.
- Aktualny `board_codec.c` z obsługą głośności systemowej z etapu V0.6 oraz `CMakeLists.txt` komponentu OpenFM z etapu V0.6g (m.in. zależności `esp_driver_pcnt`, `esp_timer`, `esp_driver_gpio`, `esp_http_client`, `json`, `mbedtls`).
- Przy aktualizacji z V0.8 do V0.8b należy podmienić cztery pliki `OpenFM.cpp`, `OpenFM.hpp`, `OpenFmEngine.cpp`, `OpenFmEngine.hpp`, zachowując `OpenFmClockDigits.hpp` z V0.8 i pozostałe pliki komponentu. Archiwum poprawki nie jest samodzielnym pełnym firmware.

### Windows PowerShell / VS Code

Przykład dla lokalnej instalacji ESP-IDF (ścieżki należy dopasować do swojego komputera):

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
& 'C:\Espressif\tools\Microsoft.v5.5.5.PowerShell_profile.ps1'
chcp 65001
$env:PYTHONUTF8 = "1"
$env:PYTHONIOENCODING = "utf-8"
idf.py --version
```

W katalogu `firmware/brookesia`:

```powershell
idf.py reconfigure
idf.py build
```

Jeżeli urządzenie ma już zgodną tablicę partycji i zasoby projektu, aktualizujemy samą aplikację (przykładowy port COM4):

```powershell
idf.py -p COM4 app-flash
idf.py -p COM4 monitor
```

Monitor zatrzymujemy klawiszami `Ctrl + ]`. Przy pierwszej instalacji lub zmianie układu partycji konieczna jest osobna procedura migracji i odtworzenia danych; nie należy stosować powyższego `app-flash` jako kompletnej instalacji na nieprzygotowanej płytce.

### Gdy Ninja nie wykrywa nowych plików

Archiwa ZIP mogą zachowywać starsze daty modyfikacji plików. Jeżeli po podmianie kodu Ninja nie przebudowuje OpenFM, można zaktualizować znaczniki czasu:

```powershell
Get-ChildItem components\OpenFM -File | ForEach-Object {
    $_.LastWriteTime = Get-Date
}
idf.py build
```

Błędy wyświetlane przez IntelliSense nie zawsze są błędami kompilatora. Podstawą oceny jest wynik `idf.py build`. W razie potrzeby należy odświeżyć bazę IntelliSense i sprawdzić konfigurację `compile_commands.json`.

## Diagnostyka

Silnik udostępnia komunikaty UART dotyczące pobierania playlist, bufora, dekodera, metadanych i błędów. Przykładowe wzorce komunikatów (numery i wartości są poglądowe):

```text
OpenFM_ENGINE: Starting channel OFM168
OpenFM_ENGINE: HLS queued ..., buffered=3/4, download=... ms
OpenFM_ENGINE: HLS playback start, buffered=3
OpenFM_ENGINE: V0.6g PCM5102A: I2S0, 48000 Hz, stereo 16-bit Philips, BCK=2 WS=3 DOUT=4, no MCLK
OpenFM_ENGINE: Decoder PCM: 48000 Hz, 16 bit, 2 ch
OpenFM_ENGINE: PCM5102A TX: vol=44% peak=... frames=48000
[ID3] PMT: metadata PID=0x102 (stream_type=0x15)
OpenFM_ENGINE: Played HLS segment ...; queue=...; rebuffer=0; DMA underrun delta=0
```

`rebuffer` oznacza liczbę powrotów do buforowania po rozpoczęciu odtwarzania. Historyczna etykieta `DMA underrun delta` w logu aktualnego silnika odnosi się do licznika callbacku `on_send_q_ovf`; nie jest bezpośrednim pomiarem rzeczywistych niedoborów próbek DAC. Diagnostyka PCNT liczy zbocza BCK, LRCK i DIN na GPIO; dodatkowo raportowane są szczytowa amplituda PCM i liczba ramek. Nie zastępuje to pomiaru na samym wejściu DAC. Przy prawidłowej transmisji oczekujemy braku słyszalnych przerw i stabilnego zapełnienia kolejki. Sam log nie zastępuje testu odsłuchowego.

## Plan dalszego rozwoju

- [x] Integracja aplikacji z ESP-Brookesia.
- [x] Natywne dekodowanie HLS/AAC, buforowanie i metadane ID3.
- [x] Katalog 200 pozycji, klawiatura i przewijana lista stacji.
- [x] Informacje techniczne audio oraz kolorystyka interfejsu.
- [x] Integracja PCM5102A i potwierdzony odsłuch stereo przez wzmacniacz.
- [x] Zegar cyfrowy i kod obsługi MUTE, PLAY/PAUSE oraz EXIT (V0.8).
- [x] Implementacja statystyk HLS i nowej kolorystyki (V0.8a/b).
- [ ] Pełne testy sprzętowe V0.8b, w tym długie metadane, przełączanie stacji, MUTE, PLAY/PAUSE, EXIT i zegar.
- [ ] Długotrwałe testy odporności na utratę sieci i zmianę stacji.
- [ ] Stereofoniczne wskaźniki VU Meter i analizator FFT.
- [ ] Obsługa pilota IR (planowane GPIO5).
- [ ] Zapamiętywanie ostatniej stacji, ulubione i wyszukiwanie.
- [ ] Odtwarzanie plików z microSD.
- [ ] Opcjonalne testy ciągłego I²S i docelowego 32-bitowego toru PCM.

## Historia wersji

| Wersja | Zakres |
| --- | --- |
| V0.00 | Kompilacja bazowego firmware Waveshare i weryfikacja sprzętu |
| V0.1 | Rejestracja aplikacji, interfejs LVGL i katalog |
| V0.2 | Natywny silnik HLS/AAC, pierwsze odtwarzanie na lokalnym głośniku; poprawka wyboru pozycji katalogu |
| V0.3 | Bufor PSRAM, niezależne zadania sieciowe i audio, metadane ID3; potwierdzony płynny odsłuch |
| V0.4 / V0.4a | Informacje TS/Hz/PCM i paleta kolorów z ESP32-S3 |
| V0.5 / V0.5a | Przewijana lista i rozbudowana klawiatura 4 × 4; przeniesienie listy do lewego panelu |
| V0.5b | Zatwierdzanie OK, anulowanie C, strzałki i powrót do widoku odtwarzania; potwierdzona praca |
| V0.6 / V0.6a–e | Próby wyjścia PCM5102A na różnych GPIO, kontrolerach I²S i formatach; diagnostyka problemu braku dźwięku |
| V0.6f / V0.6g | GPIO2/3/4, I²S0, diagnostyka PCNT, pomiary oscyloskopowe; potwierdzony odsłuch stereo 5.12.2026 |
| V0.7 | Eksperymentalny Continuous I2S; przygotowany, niewgrany |
| V0.8 | Zegar HH:MM:SS, MUTE, PLAY/PAUSE i EXIT; oparta na silniku V0.6g, pozytywna ocena wyglądu na sprzęcie |
| V0.8a | Status HLS pod TS/Hz/PCM, licznik segmentów, bajty i sekwencja HLS; przygotowana poprawka |
| V0.8b | Identyfikator OFM i pozycja w kolorze #FF5050, zachowane przewijanie wykonawcy i tytułu; najnowszy kod, test sprzętowy nieudokumentowany |

## Źródła i komponenty zewnętrzne

- [Waveshare ESP32-P4-WIFI6-Touch-LCD-7B – repozytorium bazowe](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B)
- [Dokumentacja sprzętowa Waveshare](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B)
- [ESP-IDF](https://github.com/espressif/esp-idf)
- [ESP-Brookesia](https://github.com/espressif/esp-brookesia)
- [ESP Audio Codec](https://components.espressif.com/components/espressif/esp_audio_codec)
- [LVGL](https://github.com/lvgl/lvgl)
- [Texas Instruments PCM5102A – dokumentacja producenta](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf)
- [OpenFM](https://open.fm/) – dostawca transmisji radiowych.

Projekt jest niezależną modyfikacją, a nie oficjalną aplikacją Waveshare, Espressif ani OpenFM. Dostępność strumieni i sposób uzyskiwania adresów transmisji mogą zmieniać się niezależnie od projektu. Korzystanie z transmisji powinno respektować warunki usługodawcy i prawa do udostępnianych treści.

## Licencje i publikacja

Należy zachować oryginalne informacje o prawach autorskich oraz licencje kodu bazowego i bibliotek zewnętrznych. Licencję własnych modyfikacji należy określić w repozytorium zgodnie z licencjami wykorzystanych komponentów. Niniejszy README nie ustanawia nowej licencji. Przed publikacją bitmap czcionki DS_DIGII35pt7b należy zweryfikować warunki licencji i prawo do redystrybucji czcionki.

Do publicznego repozytorium nie należy dodawać kopii całej pamięci Flash, zawartości NVS, danych dostępowych Wi-Fi, aktywnych tokenów transmisji ani prywatnych logów urządzenia.
