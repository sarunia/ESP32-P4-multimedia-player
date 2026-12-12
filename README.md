# ESP32-P4 Multimedia Player – ESP-Brookesia

**Trzy natywne aplikacje audio dla Waveshare ESP32-P4-WIFI6-Touch-LCD-7B, zintegrowane z fabrycznym pulpitem ESP-Brookesia: OpenFM, SD Audio Player i InternetRadio. Wspólny stereofoniczny tor audio I²S0 / PCM5102A, bez Arduino Core.**

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue) ![ESP32-P4](https://img.shields.io/badge/Target-ESP32--P4-red) ![LVGL](https://img.shields.io/badge/LVGL-9.5.0-green) ![OpenFM](https://img.shields.io/badge/OpenFM-V0.9%20FIX4-blue) ![SD Audio Player](https://img.shields.io/badge/SD%20Audio%20Player-V0.1f-blue) ![InternetRadio](https://img.shields.io/badge/InternetRadio-V0.2f%20FIX3-blue) ![Status](https://img.shields.io/badge/Status-development-orange)

**Aktualizacja: 12 grudnia 2026 r.**

## O projekcie

Celem projektu jest rozbudowa fabrycznego firmware Waveshare o trzy samodzielne aplikacje audio. Projekt wykorzystuje doświadczenia z wcześniejszych własnych odtwarzaczy ESP32-S3, jednak silniki, interfejs LVGL i warstwa sprzętowa zostały dostosowane do natywnego ESP-IDF na ESP32-P4. Fabryczny launcher i pozostałe aplikacje pozostają dostępne. Odtwarzacze korzystają ze wspólnych usług systemowych, Wi-Fi, ekranu dotykowego oraz zewnętrznego DAC.

| Aplikacja | Przeznaczenie | Najnowsza rewizja kodu | Stan |
| --- | --- | --- | --- |
| OpenFM | 200 pozycji katalogu, HLS/MPEG-TS/AAC, ID3, Artwork, RMS/Peak Hold, diagnostyka | V0.9 FIX4 Responsive RMS & Artwork Guard TEST | Test sprzętowy 12.12.2026; odtwarzanie czterech stacji, działające mierniki i okładki; dalszy odbiór stabilności |
| SD Audio Player | MP3, FLAC, WAV, AAC z microSD | V0.1f | V0.1d potwierdzona na sprzęcie; nowsze listy i liczniki TEST |
| InternetRadio | 18 banków, HTTP/HTTPS, MP3/AAC/FLAC/Ogg FLAC/Vorbis/Opus, M3U/PLS, okładki, ulubione, pogoda i kalendarz | V0.2f Favorites Timeout FIX3 | Test sprzętowy 12.12.2026: MP3/AAC, dodawanie ulubionych z różnych banków i odtwarzanie z listy; FLAC/Vorbis/Opus potwierdzone we wcześniejszych rewizjach |

Rewizje oznaczają najnowsze przygotowane poprawki, nie gwarancję pełnej zgodności wszystkich strumieni i formatów. Zmiany GUI, testy długotrwałe oraz odporność na błędy sieciowe są nadal rozwijane.

## Zdjęcia i ikony aplikacji

### Własne ikony na pulpicie ESP-Brookesia

[![Ikony OpenFM, SD Audio Player i InternetRadio](pictures/Multimedia_Icons_preview.png)](pictures/Multimedia_Icons_preview.png)

Podgląd zestawu trzech ikon. Każda ma 112 × 112 px, format LVGL ARGB8888 i przezroczyste narożniki. Dane bitmapowe są zapisane w nagłówkach C++ `img_app_openfm.hpp`, `img_app_sdaudioplayer.hpp` i `img_app_internetradio.hpp` oraz kompilowane do firmware. Pliki PNG nie są wymagane do uruchomienia.

### Fotografie urządzenia

| OpenFM V0.9 FIX4 – odtwarzanie | SD Audio Player – odtwarzacz microSD |
| :---: | :---: |
| [![OpenFM](pictures/20261212_152330.jpg)](pictures/20261212_152330.jpg) | [![SD Audio Player](pictures/20261205_162846.jpg)](pictures/20261205_162846.jpg) |

### OpenFM V0.9 FIX4 – ekran diagnostyki (12 grudnia 2026 r.)

[![OpenFM – rozszerzona diagnostyka HLS, audio, ID3 i pamięci](pictures/20261212_150704.jpg)](pictures/20261212_150704.jpg)

Przycisk DIAGNOSTYKA przełącza lewy panel pomiędzy odtwarzaniem i diagnostyką bez restartu transmisji.

### InternetRadio V0.2f FIX3 – ekran odtwarzania (12 grudnia 2026 r.)

[![InternetRadio – ESP32-P4 Multimedia Player](pictures/20261212_130326.jpg)](pictures/20261212_130326.jpg)

Kliknięcie fotografii otwiera plik w pełnej rozdzielczości. Ścieżki są względne wobec głównego katalogu repozytorium. Fotografie dokumentują poszczególne etapy rozwoju, więc mogą przedstawiać wcześniejsze wersje GUI.

## Spis treści

- [OpenFM – funkcjonalność](#funkcjonalność-openfm)
- [Platforma sprzętowa](#platforma-sprzętowa)
- [Architektura OpenFM](#architektura-openfm)
  - [Mierniki RMS i Peak Hold](#8-mierniki-rms-i-peak-hold)
  - [Okładki OpenFM](#9-okładki-openfm--artwork)
  - [Test sprzętowy FIX4](#10-test-sprzętowy-openfm-v09-fix4)
- [SD Audio Player](#sd-audio-player--odtwarzacz-plików-audio)
- [InternetRadio](#internetradio--uniwersalne-radio-internetowe)
  - [Lista ulubionych – V0.2f FIX3](#lista-ulubionych--v02f-fix3)
- [Struktura komponentów](#struktura-komponentów)
- [Kompilacja i instalacja](#kompilacja-i-instalacja)
- [Diagnostyka](#diagnostyka)
- [Plan dalszego rozwoju](#plan-dalszego-rozwoju)

## Funkcjonalność OpenFM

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

- V0.9 FIX4: okładki 128 × 128 px, iTunes PL/DE/US, cache JPEG microSD i ochrona dodatkowych połączeń HTTPS.
- Stereofoniczne mierniki RMS 150 ms oraz Peak Hold 750 ms, skala względna −40…+10 dB.
- Osobny widok DIAGNOSTYKA: HLS, kolejka, I²S, ID3, pamięć, stosy, czasy i liczniki Artwork.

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
| Aktualne wyjście audio trzech aplikacji | PCM5102A, I²S0, stereofoniczne wyjście liniowe do wzmacniacza |
| Fabryczny tor audio | ES8311 / I²S1, lokalny głośnik; zachowany dla pozostałych aplikacji |
| Pamięć masowa | microSD, FAT32, montowanie `/sdcard` przez BSP |
| Rozbudowa | odbiornik IR, wizualizacja audio |

## Podstawa programowa

Projekt bazuje na źródłach fabrycznego firmware Waveshare z katalogu `firmware/brookesia` oraz na wcześniejszym własnym projekcie OpenFM dla ESP32-S3. Zachowano oryginalną warstwę BSP i współpracę z systemowymi usługami urządzenia.

| Komponent | Wersja użyta w projekcie |
| --- | --- |
| ESP-IDF | 5.5.5 |
| ESP-Brookesia Core | 0.6.0 |
| LVGL | 9.5.0 |
| Espressif ESP Audio Codec | 2.6.2 |
| ESP Hosted | 1.4.7 |
| ESP Wi-Fi Remote | 0.14.5 |
| ESP Board Manager | 0.7.6 |
| Waveshare Boards | 0.2.0 |
| System budowania | CMake + Ninja, ESP-IDF Component Manager |
| Środowisko programistyczne | Visual Studio Code, ESP-IDF, Windows PowerShell |

Wersje stanowią konfigurację bazową projektu; ESP Audio Codec zaktualizowano z 2.4.1 do 2.6.2, a ESP-Hosted pozostawiono w wersji 1.4.7. W projekcie warto zachować `dependencies.lock` dla odtwarzalności środowiska.

## Architektura OpenFM

```mermaid
flowchart TD
    UI[OpenFM / LVGL] --> CAT[Katalog stacji]
    CAT --> ENG[Silnik OpenFM]
    WIFI[Systemowe Wi-Fi ESP-C6 / SDIO] --> NET
    ENG --> NET[Zadanie openfm_net: HTTPS / HLS]
    NET --> Q[Kolejka 4 segmentów w PSRAM]
    Q --> DEC[Zadanie openfm_hls: MPEG-TS / AAC]
    DEC --> PCM[Próbki PCM]
    PCM --> METER[RMS 150 ms / Peak Hold]
    METER --> UI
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
    ID3 --> ART[Artwork / TLS Guard / cache SD]
    ART --> API[iTunes Search API / JPEG]
    API --> ART
    ART --> UI
    DEC --> INFO[Parametry PCM / diagnostyka]
    INFO --> UI
```

### 1. Integracja z ESP-Brookesia

Klasa `OpenFM` dziedziczy po systemowej klasie aplikacji i jest rejestrowana przez `ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR`. Dzięki temu launcher odnajduje ją podczas inicjalizacji rejestru aplikacji. Komponent jest linkowany z opcją `WHOLE_ARCHIVE`, aby zachować mechanizm automatycznej rejestracji.

Interfejs LVGL jest podzielony na dwa panele. Lewy przełącza się między odtwarzaniem, przewijaną listą stacji i rozszerzoną diagnostyką. Prawy zachowuje pole numeru, klawiaturę (49% wysokości), sterowanie i zegar; dodano jedynie przycisk DIAGNOSTYKA nad LISTA STACJI. Numer wpisany przez użytkownika jest pozycją katalogu, a nie identyfikatorem OFM. Pozycja 1 odpowiada kanałowi OFM168.

```text
Numer stacji (1–200)            EXIT
  1       2       3       ↑
  4       5       6       ↓
  7       8       9       ←
  C       0       OK      →
  [MUTE]  [PLAY/PAUSE]
DIAGNOSTYKA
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
| DIAGNOSTYKA | Przełączenie lewego panelu; ponowne naciśnięcie wraca do odtwarzania, bez restartu audio |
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

### 6. Parametry techniczne audio i segmentów HLS (V0.9 FIX4)

Lewy panel zawiera trzy pola STACJA, IDENTYFIKATOR OFM i STATUS, nazwę stacji, okładkę 128 × 128 px, przewijane metadane, czas od zmiany ID3, czerwony wiersz parametrów audio, cztery segmenty wskaźnika bufora, diagnostykę sesji i pamięci, mierniki L/R oraz głośność systemową.

| Pole | Znaczenie |
| --- | --- |
| AAC / TS / Hz / bit | Kodek, przepływność kontenera MPEG-TS, parametry dekodera PCM |
| HTTP / TLS | Wynik żądania segmentu; TLS OK oznacza odpowiedź HTTP na żądanie HTTPS z weryfikacją certyfikatów |
| BUF / RES | Liczba segmentów (0–4) i suma EXTINF oczekujących segmentów, bez aktualnie dekodowanego |
| MIN / AVG / PRE | Minimum i średnia próbek kolejki, początkowy próg 3 segmentów |
| SEG / SIZE / SEQ / DUR | Licznik, rozmiar, sekwencja i długość ostatniego pobranego segmentu |
| DL / AVG / MAX | Czas pobierania ostatniego segmentu, średnia i maksimum sesji |
| RX / DL/RT / MB | Prędkość pobierania segmentu, stosunek czasu pobrania do długości audio, suma danych TS |
| P / ERR / GAP / REC | Ponowne buforowania, błędy HTTP, nieciągłości HLS, kolejne próby uzyskania adresu |
| DEC / I2S ERR | Błędy dekodera i inicjalizacji/zapisu I²S |
| TX / BCK / LRCK / DIN | Prędkość przekazywania PCM, pomiary zboczy GPIO przez PCNT |
| RAM / DMA / LARGEST / PSRAM | Dostępna pamięć i największy blok DMA; minima próbkowane co 2 s |
| WIFI | RSSI; brak aktualnego pomiaru oznaczony jako `--` |
| UTWÓR / ID3 | Czas od zmiany metadanych, nie pozycja w nagraniu |

TS nie jest bitrate samego AAC, a RX nie jest bitrate audio. Statystyki pobierania mogą wyprzedzać aktualnie odtwarzany materiał. Brak spójnej informacji o kolejce lub długości EXTINF może powodować wyświetlenie `--`.

### 7. Rozszerzony ekran diagnostyki

Sześć grup: HLS i sieć; kolejka i stabilność; PCM/I²S; parser ID3; pamięć i stosy FreeRTOS; czas pracy, sesji, PCM i startu. Dodatkowo liczniki Artwork T/A/SD/E. Przełączanie przyciskiem DIAGNOSTYKA nie zatrzymuje odtwarzania. Prawy panel zachowuje dotychczasowe wymiary i sterowanie.

### 8. Mierniki RMS i Peak Hold

| Parametr | FIX4 |
| --- | --- |
| Główny pasek L/R | RMS, 150 ms (3 × 50 ms) |
| Biały znacznik | Peak Hold 750 ms, opadanie 24 dB/s |
| Skala | −40…+10 dB, względna: 0 dB = −10 dBFS |
| Segmenty | 40 na kanał, 1,25 dB/segment |
| Odświeżanie | 50 ms |
| Pomiar | PCM przed regulacją głośności i MUTE |

Kolorowy pasek przedstawia energię sygnału, biały znacznik zapamiętany szczyt. Nie jest to analogowy VU meter ani analizator FFT. Przesunięcie skali o +10 dB nie zmienia amplitudy audio. Log `[LEVEL]` zawiera rzeczywiste wartości RMS150, PEAK150 w dBFS i CREST w dB, mierzone w tym samym oknie. Crest Factor to różnica Peak−RMS; odległość znacznika Peak Hold od paska nie musi jej dokładnie odpowiadać. Przy 48 kHz okno zawiera 7200 ramek.

### 9. Okładki OpenFM – Artwork

Mechanizm zaadaptowano z InternetRadio, lecz działa w osobnym module. Wyszukiwanie iTunes PL/DE/US, dopasowanie utworu lub zastępcze wykonawcy, JPEG 100 × 100 skalowany do RGB565 128 × 128. Cache skompresowanych JPEG na zamontowanej microSD: `/sdcard/ofm_artwork`, 16 utworów + 16 wykonawców. OpenFM samodzielnie nie montuje karty. Brak okładki lub SD nie blokuje audio.

| Warunek Artwork Guard | FIX4 |
| --- | --- |
| Kolejka HLS | min. 2 segmenty, zgodność liczników |
| Rezerwa | min. 8 s znanego EXTINF |
| Wiek sesji PCM | min. 3 s |
| Wolna RAM / największy blok | 64 / 16 KiB (dodatkowa rezerwa przy uruchamianiu zadania) |
| Wolna DMA / największy blok | 32 / 16 KiB (dodatkowa rezerwa przy uruchamianiu zadania) |
| Retry przy zajętym HTTP / za małej rezerwie | 1 / 2 s |

Zachowanie adresu dopasowanego JPEG umożliwia wznowienie bez ponownego wyszukiwania (`JPEG deferred`, `RESUME JPEG`). TLS PSRAM i programowy AES pozostają bez zmian. Guard sprawdza warunki przed operacją; nie gwarantuje wyłączności HTTPS ani braku mikroprzerw.

### 10. Test sprzętowy OpenFM V0.9 FIX4

12.12.2026, log `OpenFM_V09_FIX4_RMS_Artwork_2026-12-12_14-52-27.txt`. Potwierdzono poprawne wgranie, start PCM 48 kHz / 16 bit / stereo i raporty RMS150 z 7200 ramkami. W teście nie stwierdzono ponownego buforowania HLS ani błędów dekodowania/zapisu I²S. Odnotowano jeden incydent przyrostu historycznego licznika `DMA underrun delta=13` podczas operacji Artwork; licznik callbacku kolejki DMA nie jest bezpośrednim pomiarem słyszalnych przerw. Dalsza normalizacja tytułów (np. Short Mix i literówki), dostępność RSSI, kontrola pamięci po zamknięciu aplikacji i testy odsłuchowe pozostają otwarte. Nie deklaruje się pełnego odbioru wielogodzinnego.

## SD Audio Player – odtwarzacz plików audio

Nowa aplikacja powstała na bazie interfejsu OpenFM V0.8b i doświadczeń z FilePlayera dla ESP32-S3. Jest osobnym komponentem C++ w ESP-IDF, nie zastępuje OpenFM ani fabrycznego MusicPlayera. Wszystkie trzy aplikacje mają zbliżone proporcje paneli, styl klawiatury, cyfrowy zegar oraz systemowy suwak głośności.

### Funkcje i nawigacja

- Katalog główny i podfoldery karty SD; naturalne sortowanie nazw (np. 2 przed 10), pomijanie katalogów systemowych i ukrytych wpisów.
- Lista folderów i plików: od V0.1e ciągłe przewijanie dotykowe LVGL z bezwładnością, automatycznym paskiem przewijania i zaznaczeniem; wybór dotykiem, numerem lub strzałkami. OK na folderze otwiera listę plików; OK na pliku rozpoczyna odtwarzanie.
- Automatyczne przejście do następnego pliku i kolejnego folderu; po ostatnim utworze odtwarzanie kończy się.
- Wykonawca, tytuł, album, rok, format, pełna nazwa folderu i pliku; długie wartości przewijają się poziomo.
- Czas bieżącego utworu i jego całkowita długość oraz pasek postępu (wskaźnik, nie suwak przewijania).
- MUTE bez zmiany nastawy głośności, rzeczywista pauza z zachowaniem pozycji pliku i dekodera, EXIT z zatrzymaniem odtwarzania i zwolnieniem I²S.
- Zegar HH:MM:SS w prawym dolnym rogu, cyfry DS_DIGII35pt7b, CET/CEST; wymaga poprawnie ustawionego czasu systemowego.

| Klawisz | Działanie |
| --- | --- |
| 0–9, ↑ / ↓ | Wybór folderu lub pliku; w widoku odtwarzania otwarcie listy plików |
| ← / → | Poprzedni / następny utwór |
| OK | Otwarcie folderu lub odtworzenie wybranego pliku |
| C | Anulowanie wyboru |
| LISTA FOLDEROW / ODTWARZANIE / INFO | Przełączenie widoku lewego panelu |
| MUTE | Wyciszenie bez zmiany głośności |
| PLAY/PAUSE | Pauza i wznowienie od tego samego miejsca (w odróżnieniu od radia na żywo) |
| EXIT | Zakończenie odtwarzania i powrót do pulpitu |

### Metadane, formaty i parametry audio

| Format | Metadane / ustalanie czasu w V0.1b |
| --- | --- |
| MP3 | ID3v2.3/v2.4, uzupełnianie ID3v1; Xing/Info/VBRI lub oszacowanie na podstawie maks. 64 ramek |
| FLAC | Vorbis Comments (wykonawca, tytuł, album, rok), STREAMINFO (liczba próbek i częstotliwość) |
| WAV | Nagłówki RIFF/WAV, przede wszystkim nieskompresowany PCM |
| AAC | Surowy AAC ADTS, oszacowanie czasu na podstawie maks. 64 ramek |

Dekodery wymienionych formatów są zaimplementowane w kodzie z użyciem `esp_audio_simple_dec`; pełna macierz zgodności formatów i wariantów plików wymaga testów sprzętowych. M4A, ALAC, OGG i inne kontenery nie są deklarowane jako obsługiwane w tym wydaniu. Brak tytułu skutkuje wykorzystaniem nazwy pliku. Nietypowe tagi mogą zostać pominięte.

V0.1b wykorzystuje poprawną wartość bitrate zwróconą przez dekoder, a w razie jej braku oblicza średnią z rozmiaru danych i długości utworu. Zero nie nadpisuje poprawnej wartości; brak danych sygnalizuje `--`. Dla VBR bez nagłówka czasu wynik jest przybliżony. Czas odtwarzania jest liczony dla pojedynczego utworu, nie całego folderu; pauza nie zwiększa licznika. Po EOF wyświetlany jest faktyczny czas.

Przykład widoku informacji (wartości ilustracyjne):

```text
SD AUDIO PLAYER
[ PLIK  3 / 18 ]   [ FOLDER  5 / 42 ]
WYKONAWCA: Dire Straits
TYTUL UTWORU: Sultans of Swing
ALBUM: Dire Straits
ROK: 1978 | FORMAT: FLAC
FOLDER: Dire Straits - 1978
PLIK: 03 - Sultans of Swing.flac
912 kb/s | 44100 Hz | 16 bit | Stereo
Odtwarzanie z karty SD
02:14 / 05:48
```

Od V0.1f druga linia zawiera osobne pola PLIK i FOLDER w stylu Hi-Fi: aktualne numery w Montserrat 26 (cyjan `#00FFFF` i róż `#FF69B4`), liczby całkowite w Montserrat 16, kolor `#A0B4C5`. V0.1d rozdziela czas bieżący i całkowity nad paskiem postępu, z krótszym suwakiem głośności i procentem po prawej. Parametry audio są w magencie, status w pomarańczowym, zegar w cyjanie. Polskie znaki diakrytyczne są zamieniane na odpowiedniki ASCII wyłącznie w GUI; rzeczywiste ścieżki UTF-8 na karcie pozostają bez zmian. Docelowo można rozszerzyć fonty LVGL o polskie glify.

### Karta SD i konfiguracja FATFS

Karta FAT32 jest montowana przez istniejący BSP (`board_sdcard_mount()`, `/sdcard`). Skanowanie obejmuje podfoldery do głębokości 8; limity pierwszej wersji to 512 folderów, 4096 plików na folder i 20000 łącznie. Pierwsze skanowanie dużej karty może chwilowo blokować interfejs. Aplikacja nie zapisuje plików na karcie; przed wymianą karty zamknij odtwarzacz i wyłącz moduł. Używaj kopii danych, ponieważ ewentualne formatowanie zależy od konfiguracji BSP.

W fabrycznym `sdkconfig` wykryto wyłączone LFN (`CONFIG_FATFS_LFN_NONE=y`), co powodowało skracanie nazw do formatu 8.3. W `idf.py menuconfig` → Component config → FAT Filesystem support ustaw:

```ini
CONFIG_FATFS_LFN_HEAP=y
CONFIG_FATFS_MAX_LFN=255
CONFIG_FATFS_API_ENCODING_UTF_8=y
```

Opcjonalnie OEM Code Page CP852; nie jest konieczna dla nazw LFN kodowanych w UTF-8. Zapisz konfigurację i przebuduj firmware. Nie trzeba formatować karty ani zmieniać partycji Flash. Przykładowa organizacja:

```text
SD:/
  01 - Album A/
    01 - Track.mp3
    02 - Track.flac
  02 - Album B/
    01 - Track.wav
    02 - Track.aac
```

### Silnik audio i współpraca z OpenFM

```mermaid
flowchart TD
    SD[ microSD / FATFS / BSP ] --> CAT[SDFileCatalog]
    CAT --> GUI[SDAudioPlayer / LVGL]
    CAT --> ENG[SDAudioEngine / FreeRTOS]
    SD --> META[SDMetadata / ID3 / Vorbis Comments]
    META --> GUI
    SD --> ENG
    ENG --> DEC[ESP Audio Codec / MP3 FLAC WAV AAC]
    DEC --> PCM[PCM / głośność / MUTE]
    PCM --> I2S[I2S0 stereo 16 bit]
    I2S --> DAC[PCM5102A]
    DAC --> AMP[Wzmacniacz / głośniki L i R]
    ENG --> GUI
    RADIO[OpenFM] -. alternatywne użycie .-> I2S
```

Worker odczytuje plik porcjami 32 KiB w PSRAM, dekoduje i przesyła PCM do I²S0. DAC pracuje z częstotliwością wynikającą z pliku, bez wymuszania 48 kHz. Wyjście ma obecnie 16 bitów; próbki 24/32 bit są przeliczane, więc nie jest to tor bit-perfect dla materiału Hi-Res. Obsługiwane są mono i stereo. Limit pliku wynika m.in. z zakresu `fseek`/`ftell` (około 2 GiB). W trakcie pauzy do aktywnego DAC są przekazywane zera. SD Audio Player sprawdza stan OpenFM przed zajęciem I²S0; InternetRadio sprawdza oba pozostałe silniki. Zawsze należy zamykać aktywną aplikację przez EXIT przed przejściem do kolejnej. Aplikacje należy przełączać przez EXIT; jednoczesne odtwarzanie nie jest przewidziane. Testy przełączania w obu kierunkach pozostają częścią odbioru.

## InternetRadio – uniwersalne radio internetowe

Trzecia aplikacja, oparta na układzie SD Audio Player oraz bankach wcześniejszego projektu ESP32-S3. W odróżnieniu od OpenFM nie jest związana z jednym dostawcą HLS. Aktualna wersja: **V0.2f Favorites Timeout FIX3** (test sprzętowy 12.12.2026). Rozszerza V0.2e o wspólną listę ulubionych, zarządzanie jej kolejnością i automatyczne wygaszanie komunikatów oraz anulowanie niezatwierdzonego wyboru banku. Zachowuje architekturę V0.2c, konfigurację TLS PSRAM i diagnostykę V0.2d/e. Niezależny bufor PCM, osobne zadanie I²S, automatyczne pobieranie okładek i optymalizacja listy stacji ograniczają wpływ GUI i HTTPS na odtwarzanie.

### Banki i sterowanie

- 18 banków, do 99 poprawnych pozycji w każdym (maksymalnie 1782 miejsca, nie gwarantowana liczba aktywnych stacji).
- Podstawowe źródło: [ESP32_stream](https://github.com/sarunia/ESP32_stream), pliki `radio_v2_bank_01` … `radio_v2_bank_18` z gałęzi `main`. Awaryjnie `/sdcard/bank01.txt` … `/sdcard/bank18.txt` na microSD.
- Format: nazwa stacji i URL HTTP/HTTPS w jednym wierszu. Puste, komentarze i niepoprawne wpisy są pomijane. Końcowe oznaczenia `Bank X Stacja Y` usuwane są z prezentowanej nazwy. Adres strumienia pozostaje bez zmian.
- Banki buforowane w RAM w bieżącej sesji aplikacji: pierwszy odczyt banku z GitHuba, awaryjnie SD, kolejne wybory z RAM. Zmiana stacji nie pobiera ponownie banku. Ponowne otwarcie aplikacji umożliwia pobranie aktualnej listy. NVS `inet_radio` przechowuje ostatni bank i pozycje dla poszczególnych banków. Karta SD nie jest nadpisywana.
- Dwa pola Hi-Fi w drugiej linii: STACJA (cyjan), BANK (róż), wartości bieżące Montserrat 26, sumy Montserrat 16. Długie nazwy i metadane przewijają się poziomo.
- Od V0.1k lista stacji wykorzystuje ciągłe przewijanie LVGL, bezwładność, automatyczny pasek i przewijanie do zaznaczonej pozycji. V0.2c wykorzystuje pulę 15 wielokrotnie używanych wierszy zamiast tworzenia do 99 osobnych obiektów.

```text
Numer stacji / banku            EXIT
  1       2       3       ↑
  4       5       6       ↓
  7       8       9       ←
  C       0       OK      →
 MUTE    PLAY     B-      B+
LISTA ULUBIONYCH          F+
LISTA STACJI / INFO       HH:MM:SS
```

| Sterowanie | Działanie |
| --- | --- |
| Cyfry, ↑ / ↓, dotyk | Wybór pozycji w bieżącym banku |
| B− / B+ | Poprzedni / następny bank, zatwierdzenie OK; numeracja zapętlona, anulowanie po 15 s bez zatwierdzenia |
| F+ | Dodanie aktualnie wybranej do odtwarzania stacji do wspólnej listy ulubionych |
| LISTA ULUBIONYCH | Otwarcie listy ulubionych w lewym panelu |
| LISTA STACJI / INFO | Przełączenie zwykłej listy stacji i widoku odtwarzania |
| OK | Zatwierdzenie stacji albo banku, uruchomienie wybranej lub zapamiętanej stacji |
| C | Anulowanie wyboru |
| ← / → | Bezpośrednia zmiana stacji w bieżącym banku lub kolejnej pozycji ulubionych podczas odtwarzania z listy F |
| PLAY/PAUSE | Zatrzymanie lub ponowny start transmisji na żywo; bez timeshiftu |
| MUTE | Wyciszenie cyfrowe bez zmiany nastawy głośności |
| EXIT | Zatrzymanie audio i usług, zwolnienie zasobów, powrót do pulpitu |

### Lista ulubionych – V0.2f FIX3

[![InternetRadio – lista ulubionych i przyciski zarządzania](pictures/20261212_130316.jpg)](pictures/20261212_130316.jpg)

Fotografia ekranu listy ulubionych z 12 grudnia 2026 r. Kliknięcie otwiera zdjęcie w pełnej rozdzielczości.

Ulubione tworzą jeden osobisty bank **F**, niezależny od 18 zwykłych banków. Można mieszać stacje ze wszystkich banków, zarówno pobranych z GitHuba, jak i wczytanych z microSD. Lista mieści do 99 pozycji (z uwzględnieniem limitu rozmiaru danych). Przycisk **F+** dodaje aktualną stację na pierwszą wolną pozycję na końcu listy, bez restartu transmisji. Identyczny URL nie może zostać dodany ponownie. Przechowywana jest nazwa i pełny oryginalny URL, nie numer pozycji w banku ani tymczasowy adres po przekierowaniu. Zmiana kolejności banków na GitHubie nie zmienia ulubionych; zmiana adresu źródłowego nie aktualizuje ich automatycznie.

#### Obsługa listy i interfejs

| Przycisk | Działanie |
| --- | --- |
| LISTA ULUBIONYCH | Otwiera przewijaną listę w lewym panelu, z licznikiem pozycji / 99 |
| F+ | Dodaje aktualną stację, sygnalizuje duplikat, pełną listę lub błąd zapisu |
| USUN | Usuwa zaznaczoną pozycję; kolejne pozycje są automatycznie przenumerowane |
| ↑ GORA | Przenosi zaznaczoną stację o jedną pozycję wyżej |
| ↓ DOL | Przenosi zaznaczoną stację o jedną pozycję niżej |
| OK / PLAY | Uruchamia zaznaczoną stację i wraca do widoku odtwarzania |
| POWROT | Zamyka listę bez zatrzymywania ani przełączania transmisji |

Pozycje można zaznaczać dotykiem, cyframi oraz strzałkami. Podczas odtwarzania ulubionych pole BANK pokazuje `F`, a STACJA numer pozycji na liście i ich liczbę. Strzałki ← / → przełączają ulubione. Powrót do zwykłego banku następuje przez B−/B+ i OK lub wybór stacji z normalnej listy.

W prawym panelu zamieniono B+ i B− miejscami, F+ umieszczono pod B+, a LISTA ULUBIONYCH nad LISTA STACJI. Oba przyciski list mają identyczne wymiary (wysokość 48 px); klawiatura zachowuje 49% wysokości panelu. Nowe elementy ulubionych wyróżniono złotym `#FFD700`. Wspólna pula 15 wierszy LVGL obsługuje obie listy.

#### Automatyczne wygaszanie i anulowanie wyboru (FIX3)

- Komunikaty ulubionych, m.in. `Dodano do ulubionych`, `Stacja juz w ulubionych`, `Zapisano kolejnosc` i błędy zapisu NVS, znikają po 15 s. Nowy komunikat restartuje odliczanie.
- Jeżeli wybór B−/B+ nie zostanie zatwierdzony OK przez 15 s, przywracany jest widok odtwarzania i numer aktualnej stacji (także w banku F), bez zmiany transmisji. Kolejne naciśnięcie B−/B+ restartuje odliczanie.
- Dwa niezależne liczniki korzystają z istniejącego timera LVGL 250 ms; nie dodano zadań FreeRTOS ani zmian silnika audio.

#### Trwały zapis NVS

| Parametr | Wartość |
| --- | --- |
| Namespace / klucz | `inet_favorites` / `list` |
| Format | Binarny blob `FAV`, wersja 1, liczba pozycji i pary nazwa/URL |
| Limity | 99 pozycji, nazwa 512 B, URL 4096 B, blob 128 KiB |
| Zapis | Automatyczny po dodaniu, usunięciu lub zmianie kolejności, `nvs_set_blob` + `nvs_commit` |
| Odczyt | Podczas otwierania aplikacji, z walidacją danych |

Zmiany listy są przyjmowane po udanym zapisie; niepoprawne dane NVS blokują zapis zamiast nadpisywać istniejącą listę. Karta SD nie jest potrzebna do przechowywania ulubionych. Zwykłe `app-flash` pozostawia partycję NVS, natomiast pełny zapis Flash lub jej wymazanie może usunąć ulubione. Nie należy publikować kopii NVS ani prywatnych adresów URL. Zapis jest synchroniczny; jego wpływ na odsłuch warto nadal obserwować.

### Formaty transmisji i architektura

| Format | Stan implementacji |
| --- | --- |
| MP3, AAC/HE-AAC (ADTS) | Bezpośrednie strumienie HTTP/HTTPS |
| FLAC | Natywny strumień; zgodność zależy od dekodera i parametrów |
| Ogg FLAC | Rozpakowanie Ogg do natywnego FLAC, potwierdzony odsłuch 44,1 i 48 kHz |
| M3U, PLS | Rozwiązywanie adresów, również względnych i zagnieżdżonych; serwery alternatywne |
| HLS / M3U8 | Nieobsługiwane w InternetRadio; OpenFM posiada osobny silnik HLS |
| Ogg Vorbis / Opus | Rozpoznawanie kodeka na podstawie nagłówka BOS i dekodowanie przez ESP Audio Codec 2.6.2; Opus 48 kHz potwierdzony w V0.2c, start odtwarzania Vorbis potwierdzony w V0.2d FIX |

```mermaid
flowchart TD
    BANK[GitHub / microSD / NVS] --> UI[InternetRadio / LVGL]
    FAV[Ulubione / NVS] <--> UI
    UI --> URL[Oryginalny URL stacji]
    URL --> HTTP[HTTP / HTTPS / przekierowania / M3U / PLS]
    HTTP --> NET[inet_radio_net / ICY / Ogg probe]
    NET --> BUF[Bufor strumienia 512 KiB PSRAM]
    BUF --> DEC[inet_radio / dekoder Espressif]
    DEC --> PCM[Bufor PCM 256 KiB PSRAM]
    PCM --> TX[inet_radio_i2s / głośność / MUTE]
    TX --> DAC[I2S0 / PCM5102A / stereo]
    NET --> META[ICY / metadane FLAC i Ogg]
    META --> UI
    META --> ART[Artwork / cache SD / TLS Guard]
    ART --> API[iTunes Search API / JPEG]
    API --> ART
    ART --> UI
    DEC --> UI
    DEC -->|EOF / błąd / watchdog| RETRY[Auto Recovery / backoff]
    RETRY --> URL
    SERVICES[radio_services / pogoda / kalendarz] --> UI
```

Producent `inet_radio_net` pobiera dane i usuwa bloki ICY, konsument `inet_radio` dekoduje próbki, a niezależne zadanie `inet_radio_i2s` przekazuje PCM do DAC. Oba bufory danych znajdują się w PSRAM. Przy zmianie stacji i ponownym połączeniu tor jest inicjalizowany od nowa.

| Parametr | V0.2c–V0.2f |
| --- | --- |
| Zadanie sieciowe | Priorytet 4, stos 12 KiB |
| Dekoder audio | Priorytet 5, stos 24 KiB |
| Wyjście I²S | Priorytet 7, stos 4 KiB |
| Bufor sieciowy | 512 KiB PSRAM |
| Bufor zdekodowanego PCM | 256 KiB PSRAM |
| Początkowy zapas PCM | 120 ms |
| Roboczy zapas PCM | 500 ms, ograniczony pojemnością bufora przy wysokim próbkowaniu |
| I²S DMA | 8 × 256 ramek stereo, 8 KiB danych próbek |
| Prebuffer MP3/AAC/Vorbis/Opus | 10% (52 429 B) |
| Prebuffer FLAC/Ogg FLAC | 25% (131 072 B) |
| Adaptacyjne ponowne buforowanie | Stratne: 15/25/50%; bezstratne: 35/50% po niedoborach danych |
| Artwork | Osobne zadanie, stos 10 KiB |

Przy 44,1 kHz stereo 16 bitów bufor 256 KiB ma fizyczną pojemność ok. 1,49 s dźwięku, ale docelowy zapas roboczy wynosi 500 ms. Wyjście fizyczne I²S0 jest stereo 16-bit; nie jest to tor bit-perfect dla materiału 24/32-bit. Głośność i MUTE są realizowane cyfrowo w zadaniu wyjściowym. Wstępny próg sieciowy jest przywracany przy ręcznej zmianie stacji. Niezależny PCM ogranicza mikroprzerwy podczas pobierania okładek i obsługi GUI; nie eliminuje długotrwałego niedoboru danych z serwera.

Bitrate jest ustalany z pomiaru strumienia, ICY i informacji dekodera. Metadane ICY oraz FLAC/Ogg są rozdzielane na wykonawcę i tytuł, również gdy cały zapis `Wykonawca - Tytuł` znajduje się w polu TITLE. Dostępność i synchronizacja metadanych zależą od nadawcy. Obsługa zmian OpusTags w czasie transmisji wymaga dalszej weryfikacji.

### Ogg FLAC i playlisty

Parser `RadioOggFlac.hpp` składa pakiety ze stron Ogg, rozpoznaje mapowanie FLAC 1.0, przekazuje STREAMINFO oraz ramki do dekodera. Serwery live mogą odtworzyć nagłówki, po czym przeskoczyć z numeru strony 1 lub 2 do aktualnej strony transmisji. V0.1f–h umożliwiają taki start, V0.1l dodatkowo obsługuje nieznaną liczbę nagłówków (`00 00`) i rozpoznawanie metadanych. Kontrole ciągłości właściwego audio pozostają aktywne. Nie jest to ogólny demultiplekser wszystkich kodeków Ogg. Od V0.1y `RadioOggProbe.hpp` rozróżnia Ogg FLAC, Vorbis i Opus; Vorbis/Opus są przekazywane do odpowiedniego dekodera Espressif.

`RadioPlaylist.hpp` rozpoznaje M3U/PLS na podstawie MIME, URL lub treści, rozwiązuje adresy względne, usuwa powtórzenia i ogranicza zagnieżdżenie do czterech poziomów. HLS jest rozpoznawane i odrzucane, a nie interpretowane jako zwykła lista serwerów. V0.1l ręcznie obsługuje przekierowania HTTP/HTTPS, również HTTPS → HTTP; dla połączeń HTTPS zachowuje weryfikację certyfikatów. Przejście na HTTP oznacza brak szyfrowania transmisji. Limit sześciu prób w pętli przekierowań i 24 odwiedzonych adresów ogranicza zapętlenie. Playlisty są ograniczone do 32 KiB.

### Auto Recovery i adaptacyjne buforowanie

Po EOF, błędzie połączenia, parsera lub dekodowania silnik zwalnia zasoby, a następnie ponawia sesję od oryginalnego URL z banku, aby uzyskać świeżą playlistę, adres docelowy lub token (jeżeli dostawca wydaje go w odpowiedzi). Próby trwają, dopóki użytkownik nie zatrzyma transmisji lub nie wybierze innej stacji.

| Parametr | Wartość |
| --- | --- |
| Timeout klienta HTTP | 5 s |
| Watchdog braku danych sieciowych | 10 s |
| Watchdog braku postępu PCM | 15 s |
| Przerwy między próbami | 1, 3, 5, 10, następnie 30 s |
| Reset licznika prób | po sesji z co najmniej 60 s od pierwszego PCM do późniejszego PCM |
| User-Agent | `ESP32-P4 Internet Radio` |

Watchdog jest kontrolą postępu wykonywaną w pętli silnika, nie niezależnym nadzorcą wymuszającym przerwanie całkowicie zablokowanego dekodera. Zamykanie może czekać na zakończenie operacji sieciowej. HTTP 403 jest raportowane jako odmowa dostępu; ponawianie nie usuwa ograniczeń dostawcy. Adresy diagnostyczne są logowane bez części zapytania URL. Automatyczne odzyskiwanie i przełączanie alternatywnych serwerów wymagają dalszych testów długotrwałych.

### Okładki albumów – Artwork

- Źródło: Apple iTunes Search API (HTTPS), wyszukiwanie wykonawcy i tytułu w katalogach PL, DE i US. Nie wymaga klucza API.
- Normalizacja znaków diakrytycznych, współwykonawców, dopisków wersji oraz ostrożne dopasowanie różnic w pisowni. Preferowane jest dopasowanie utworu; w razie braku wyniku możliwa jest okładka wykonawcy.
- Pobranie JPEG z domeny `mzstatic.com`: 100 × 100 px, dekodowanie i skalowanie do 128 × 128 px RGB565 (32 KiB). Bufory odpowiedzi JSON i JPEG w PSRAM, limity odpowiednio 96 i 128 KiB.
- Trwały cache SD: 16 pozycji utworów i 16 pozycji wykonawców; oddzielne klucze, cache negatywny dla nieudanych wyszukiwań. Na karcie zapisywany jest skompresowany JPEG z nagłówkiem i kluczem identyfikacyjnym, a nie bitmapa RGB565. Po odczycie JPEG jest ponownie dekodowany do 128 × 128 px RGB565. Dane pozostają po wyłączeniu zasilania; ograniczona liczba slotów oznacza możliwość zastępowania starszych wpisów. Rozbudowa do 2000 + 500 pozycji jest planowana, nie wdrożona.
- TLS Guard ogranicza dodatkowe połączenia HTTPS na podstawie dostępnej pamięci, największych bloków, wieku sesji i zapasu audio. Przy znanym bitrate Artwork wymaga co najmniej 120 ms PCM i 1000 ms łącznego szacowanego zapasu sieciowego i PCM; nie wymaga już sztywnego zapełnienia bufora sieciowego 25%. Przy nieznanym bitrate pozostaje ostrożniejszy próg.
- Gdy warunki nie są spełnione, wyszukiwanie jest odraczane; poprzednia okładka może pozostać widoczna. Okładka rezerwowa nie musi przedstawiać właściwego wydania utworu.

### Diagnostyka ekranowa V0.2e / V0.2f FIX3

Cztery istniejące wiersze diagnostyczne (wartości poglądowe; kolejność pól zgodna z funkcjami diagnostycznymi):

```text
URL: https://example.org/stream
BUF 244/512K 47% | HTTP 200 | R:0 | P:0 | PCM:0
MIN/SR: 9/9% | RX: 192 kb/s | PCM: 496 ms | MIN: 420 ms | PRE: 10% | SUM: 2.71s
SESJA: 00:04:32 | ART: 8/10 T:5 A:1 SD:2 E:0 | PL 100% 2.8s | AVG: 4.2s
```

V0.2d zastępuje ekranowy czas AUDIO diagnostyką Artwork; czas audio nadal występuje w logu UART. V0.2e rozbudowuje wyłącznie wiersz MIN/SR. Oba wiersze używają Montserrat 16, kolorowania LVGL i pomiaru szerokości glifów; w razie potrzeby skracane są odstępy, jednostki i statusy. Diagnostykę zachowano w V0.2f FIX3. Zmiany GUI w V0.2f dotyczą obsługi banków i ulubionych; pogoda, kalendarz i suwak głośności pozostają bez zmian. Poprawność wszystkich kolorów i wartości PRE/SUM wymaga osobnego sprawdzenia na LCD. Długie URL: początek nieruchomy 2 s, przewijanie 25 px/s, pauza końcowa 3 s i powrót na początek.

| Pole | Znaczenie |
| --- | --- |
| BUF | Aktualne zapełnienie sieciowego bufora 512 KiB |
| HTTP | Kod odpowiedzi serwera |
| R | Ponowne połączenia |
| P | Ponowne buforowania |
| PCM (licznik w wierszu BUF) | Wykryte przerwy dostarczania próbek; wskaźnik programowy, nie pomiar DAC |
| MIN/SR | Minimalne i średnie zapełnienie bufora sieciowego; wartości kolorowane niezależnie |
| RX | Zmierzona szybkość odbioru danych, nie bitrate kodeka |
| PCM (ms) | Aktualny zapas zdekodowanego audio |
| MIN (ms) | Minimalny raportowany zapas PCM |
| PRE | Rzeczywisty aktualny próg prebuffer silnika, w procentach |
| SUM | Szacowany łączny zapas audio w buforze sieciowym i PCM |

`SUM_ms = buffer_bytes × 8000 / bitrate_bps + PCM_ms`, przy czym we wzorze bitrate w bit/s; równoważnie `buffer_bytes × 8 / bitrate_kbps + PCM_ms`. Kod wybiera większą z wartości bitrate zmierzonego i deklarowanego ICY, a nie RX. Dla 52 KiB i 192 kb/s oraz 496 ms PCM wynik wynosi około 2,71 s. Dla VBR jest to oszacowanie, bez dodatkowego zapasu DMA. Brak danych oznacza `--` w neutralnym kolorze `#A0B4C5`.

#### Dynamiczne kolory buforów (V0.2e)

| Pole | Zakres | Kolor HEX |
| --- | --- | --- |
| MIN/SR | ≥50% | `#9CFF29` |
| MIN/SR | 25–49% | `#FFD700` |
| MIN/SR | 10–24% | `#FFA600` |
| MIN/SR | <10% | `#FF5050` |
| RX | Dostępny pomiar | `#00FFFF` |
| PCM / MIN | ≥400 ms | `#00FF7B` |
| PCM / MIN | 250–399 ms | `#9CFF29` |
| PCM / MIN | 120–249 ms | `#FFD700` |
| PCM / MIN | 50–119 ms | `#FFA600` |
| PCM / MIN | <50 ms | `#FF5050` |
| PRE (stratne) | 10 / 15 / 25 / 50% | `#00FF7B` / `#FFD700` / `#FFA600` / `#FF5050` |
| PRE (FLAC) | 25 / 35 / 50% | `#00FF7B` / `#FFA600` / `#FF5050` |
| SUM | ≥2 s | `#FF69B4` |
| SUM | 1–<2 s | `#FFD700` |
| SUM | <1 s | `#FF5050` |

Kolory mają wyłącznie znaczenie diagnostyczne i nie zmieniają progów silnika ani TLS Guard. Czerwone MIN/SR przy stabilnym PCM i R=P=PCM=0 nie oznacza samo w sobie awarii; minimum historyczne nie musi odzwierciedlać aktualnej sytuacji. Przy wysokim próbkowaniu fizyczna pojemność PCM może ograniczać zapas poniżej 500 ms.

#### Liczniki Artwork (V0.2d FIX i V0.2e)

| Pole | Znaczenie | Kolor |
| --- | --- | --- |
| SESJA | Czas aktualnej sesji radiowej | `#B0C4DE` |
| ART | Uzyskane okładki / zgłoszone utwory (T+A+SD / total) | `#FFFFFF` |
| T | Okładki utworów pobrane z Internetu | `#00FF7B` |
| A | Okładki rezerwowe wykonawców pobrane z Internetu | `#FFD700` |
| SD | Okładki odczytane z cache microSD | `#00FFFF` |
| E | Błędy operacji Artwork; odroczenie Guard nie jest błędem | `#FF5050` |
| AVG | Średni czas uzyskania okładki internetowej, bez trafień SD | `#FF69B4` |

Liczniki narastają od otwarcia aplikacji, nie zerują się przy zmianie banku lub stacji. Podgląd wykonawcy zastąpiony właściwą okładką nie powinien być liczony podwójnie. Szybka zmiana stacji może przerwać wyszukiwanie, dlatego ART nie jest miarą skuteczności wyłącznie zakończonych operacji.

| Dynamiczny status | Znaczenie | Kolor HEX |
| --- | --- | --- |
| WAIT | Oczekiwanie | `#A0B4C5` |
| SEARCH PL / DE / US | Wyszukiwanie w katalogu iTunes, czas operacji | `#FFA600` |
| DOWNLOAD | Pobieranie JPEG | `#00BFFF` |
| DECODE | Dekodowanie obrazu | `#C084FC` |
| PL 100% 2.8s (przykład) | Dokładne dopasowanie algorytmu, kraj i czas | `#00FF7B` |
| DE 94% 8.2s (przykład) | Zaakceptowane dopasowanie przybliżone | `#9CFF29` |
| ARTIST | Okładka rezerwowa wykonawcy | `#FFD700` |
| SD HIT | Odczyt cache | `#00FFFF` |
| GUARD RAM / DMA / BUF | Odroczenie ze względu na zasoby | `#FFA600` |
| GUARD WAIT / BUSY / TLS | Odroczenie z powodu wieku sesji, zajętości lub TLS | `#FFA600` |
| NOT FOUND | Brak dopasowania | `#FF5050` |
| HTTP ERR | Błąd komunikacji HTTP/HTTPS | `#FF0000` |
| ART ERR | Inny błąd Artwork | `#FF5050` |

Punktacja 100% nie gwarantuje zgodności konkretnego wydania albumu. Status może być skrócony, aby zmieścić wszystkie pola. V0.2d FIX poprawia wywołanie LVGL `lv_obj_get_style_text_letter_space(label, LV_PART_MAIN)` zamiast niezgodnego typu `0`.

**Instrukcja szczegółowa:** przygotowano polski dokument `InternetRadio_V02e_Instrukcja_diagnostyki.pdf` (10 stron, 10.12.2026), obejmujący obie kolorowe linie i przykłady interpretacji. Plik PDF można dodać do repozytorium osobno.

### Pamięć TLS i stabilność SDIO

W ESP-Hosted 1.4.7 wystąpił restart `assert failed: sdio_rx_get_buffer` przy nieudanej alokacji 9216 B. Sterownik hosta wymaga pamięci INTERNAL/DMA/8BIT wyrównanej do 64 B. Przeniesienie dynamicznych alokacji mbedTLS do PSRAM zmniejszyło konkurencję o pamięć wewnętrzną. Zachowano programowy AES, sprzętowy MPI/SHA, rezerwę 4096 B i SDIO 4-bit/40 MHz, kolejki 20/20 oraz MEMPOOL. Nie zmieniano sterownika ani jego asercji.

```ini
CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y
# CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC is not set
# CONFIG_MBEDTLS_HARDWARE_AES is not set
CONFIG_MBEDTLS_HARDWARE_MPI=y
CONFIG_MBEDTLS_HARDWARE_SHA=y
CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=0
CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=4096
```

Zmiana dotyczy całego firmware, również pozostałych aplikacji. Wymaga ich testów regresji; dane TLS mogą trafiać do zewnętrznej pamięci, co należy uwzględnić przy ocenie bezpieczeństwa urządzenia.

### Pogoda i kalendarz

Pogodynka OpenWeatherMap dla Piły: temperatura, opis i ikona, rotacyjne informacje o ciśnieniu, wilgotności, temperaturze odczuwalnej, wietrze, porywach, wschodzie i zachodzie słońca. Pobieranie HTTPS co 10 minut; rotacja co 10 s. Aby włączyć pogodę, zapisz własny klucz API w jednej linii pliku `weather_key.txt` w katalogu głównym microSD. Nie publikuj go. Bez klucza radio nadal działa.

Kalendarz pobiera informacje z [Kalendarza Świąt](https://www.kalendarzswiat.pl/dzisiaj) co godzinę. Lokalna data, dzień roku, tydzień ISO i liczba dni do końca roku pochodzą z czasu systemowego; dane dodatkowe obejmują imieniny, święta, informacje astronomiczne, przysłowie i cytat, zależnie od dostępności strony. Dane astronomiczne z kalendarza dotyczą Warszawy, pogodowe Piły. Parser HTML oczyszcza znaczniki, encje i zbędne odstępy. Zmiana struktury witryny może ograniczyć dostępność informacji.

Od V0.1i usunięto małą kartkę kalendarza i przeznaczono pełną szerokość lewego panelu na tekst. Kolejne informacje nie są przełączane co sztywne 10 s: pauza początkowa 1 s, przewijanie 35 px/s do końca, pauza końcowa 3 s i następna informacja. Krótkie wpisy pozostają widoczne około 4 s. Zegar i data używają CET/CEST.

### Potwierdzone testy i otwarte zagadnienia

- Wcześniejsze testy: Joy Hits Radio, Dance Wave i Roxy Radio – Ogg FLAC, 44,1/48 kHz; kolejne starty Ogg FLAC potwierdzone w V0.2d FIX.
- V0.2c: MP3 do 320 kb/s, AAC do 320 kb/s, Ogg Opus 48 kHz (CRo Wave, Jazz, D-dur, Vltava). Ogg Vorbis uruchomiono w V0.2d FIX; testy wielogodzinne pozostają otwarte.
- W odsłuchu V0.2c użytkownik nie zgłaszał wcześniejszych mikroprzerw przy pobieraniu okładek i otwieraniu listy. Pierwsze utworzenie listy 99 stacji: około 41 ms; ponowne otwarcia około 3–6 ms (czas obsługi kodu, nie całego odświeżenia LCD).

Podsumowanie dwóch oddzielnych logów z 8 grudnia 2026 r. po przeniesieniu TLS do PSRAM:

| Parametr | Bank 18 | Bank 17 |
| --- | ---: | ---: |
| Czas pracy urządzenia | 34 min 15 s | 38 min 16 s |
| Testowane pozycje | 49 | 31 z 54 |
| Uruchomione strumienie | 41 | 31 |
| Operacje HTTPS Artwork | 122 | 105 |
| Wyświetlone okładki / nowe metadane | 41/51 | 34/38 |
| Minimalna raportowana wolna DMA | 37 011 B | 48 439 B |
| Minimalny największy blok DMA | 16 896 B | 36 864 B |
| Nieplanowane restarty | 0 | 0 |

Przed zmianą TLS odnotowano wolną DMA 9571 B i największy blok 7296 B podczas HTTPS. Powyższe minima pochodzą z różnych sesji, nie identycznego benchmarku. Łącznie 227 operacji HTTPS Artwork i ponad 72 minuty pracy w dwóch testach bez restartów. Nie stanowi to gwarancji stabilności wielogodzinnej ani pomiaru chwilowych minimów między próbkami.

New Clear Radio: powtarzające się opróżnienia bufora, wymaga analizy mechanizmu odzyskiwania. Radio MBOX: jeden niedobór danych, automatyczne wznowienie po ok. 4,94 s i zwiększeniu prebuffer do 15%. Pozostałe problematyczne adresy banku 18 pozostają do aktualizacji przez właściciela banków; HTTP 404, HTML zamiast audio, blokady regionalne oraz HLS nie są dowodem awarii dekodera.

#### Test V0.2d FIX – 10 grudnia 2026 r., bank 1

Wyniki policzone z pełnego logu `InternetRadio_V02d_FIX_2026-12-10_18-04-02.txt` (6627 linii tekstu, w tym puste wiersze i programowanie):

| Parametr | Wynik |
| --- | ---: |
| Czas od startu urządzenia | 24 min 17 s |
| Wybory stacji / różne pozycje | 50 / 48 |
| Różne pozycje z uruchomionym audio | 39/48 |
| Starty PCM | 40 (31 MP3, 6 Ogg FLAC, 3 Ogg Vorbis) |
| Zgłoszone utwory / wyświetlone okładki | 35 / 23 |
| Dopasowania utworu / wykonawcy / cache SD | 18 / 3 / 2 |
| Zapisy cache SD | 21 |
| Operacje HTTPS Artwork | 72 |
| Odroczenia Guard | 28 (27 wiek sesji, 1 zapas audio) |
| Najmniejsza raportowana wolna RAM wewnętrzna | 87 219 B |
| Najmniejsza raportowana wolna DMA | 48 119 B |
| Najmniejszy raportowany największy blok DMA | 36 864 B |
| Najmniejsza raportowana wolna PSRAM | 16 748 452 B |
| Nieplanowane restarty | 0 |

Pomiary pamięci obejmują 403 wpisy. Potwierdzono trafienia cache dla Righeira – Vamos a la Playa i The Beatles – It's All Too Much oraz start Ogg Vorbis m.in. dla THE RAVE ZONE 24h. W 148 z 149 raportów `[STATS]` liczniki R/P/PCM wynosiły 0/0/0 (wliczając raporty startowe); w jednym 0/2/1. The Hit Man Radio (poz. 93) wymaga analizy recovery po dwóch niedoborach danych i jednej wykrytej przerwie PCM. Nie zmieniano silnika z tego powodu. Dziewięć pozycji nie rozpoczęło audio: 56, 60, 65, 71, 73, 89, 90, 91, 97. Problemy z adresami należy weryfikować niezależnie; banków nie zmieniano.

Przykład niedoskonałości Artwork: skrócony tytuł `Mental As Anything - If You Leave Me` został odrzucony wobec pełnego tytułu `If You Leave Me Can I Come Too?`, a następnie użyto okładki wykonawcy. Filtrowanie sloganów, normalizacja wersji, aliasy i skrócone tytuły pozostają zadaniami rozwojowymi. Log potwierdza działanie pobierania i cache, ale nie zawiera bezpośredniego odczytu kolorów i nowych liczników LCD.

V0.2e przygotowano po tym teście; jego diagnostykę zachowano w V0.2f. Nie ma osobnego pełnego logu odbioru V0.2e.

#### Test V0.2f Favorites Timeout FIX3 – 12 grudnia 2026 r.

Log `InternetRadio_V02f_FIX3_2026-12-12_12-42-27.txt`, od otwarcia InternetRadio do ostatniego raportu około 11 min. Firmware zapisano i zweryfikowano poprawnie.

| Parametr | Wynik |
| --- | ---: |
| Banki | 18, 1, 12, 13 (12 z SD, pozostałe z GitHuba) |
| Wybory stacji / starty PCM | 46 / 36 |
| Raporty STATS z R=P=PCM=CHAIN=0 | 80/80 (w tym startowe) |
| Najniższy raportowany zapas PCM podczas odtwarzania | 449 ms |
| Nowe utwory / wyświetlone okładki | 34 / 14 |
| Blokady Artwork Guard | 30 |
| Ulubione odczytane / nowe / końcowy stan | 1 / 6 / 7 |
| Nieplanowane restarty | 0 |

Potwierdzono odczyt wcześniejszej pozycji (`[FAVORITES] loaded=1 valid=1`), dodawanie stacji z banków 1, 12 i 13 oraz uruchomienie z ulubionych (`favorite=1 name=The Disco Paradise Italo`). Zwykły numer `bank`/`station` w takim wpisie diagnostycznym nie jest numerem źródłowym ulubionej pozycji.

| Pozycja F | Bank źródłowy / stacja | Nazwa |
| ---: | --- | --- |
| 1 | wcześniej zapisana | The Disco Paradise Italo |
| 2 | 1 / 1 | Radio Pure Classix |
| 3 | 1 / 4 | Radio Italo 4 You |
| 4 | 12 / 30 | BeRock Radio |
| 5 | 12 / 36 | La Grosse Radio Rock Alt |
| 6 | 13 / 18 | Daydeeeurodance |
| 7 | 13 / 34 | Hot Dance Radio - Hits |

W teście nie odnotowano programowych niedoborów PCM. Nie zastępuje to odsłuchu ani testów wielogodzinnych. Po zmianach stacji i banków zmniejszała się dostępna pamięć wewnętrzna i największy blok DMA; należy rozróżnić cache, fragmentację i możliwy wyciek w dalszej diagnostyce. Dopasowanie Artwork wymaga dalszej normalizacji wersji utworów (Time, Blizzard), aliasów wykonawców (Sam Fox) i dopisków stacji (Rofo). Nie zmieniano silnika audio ani progów buforowania.

Otwarte testy: ponowny restart z wszystkimi siedmioma ulubionymi, usuwanie i zmiana kolejności, duplikaty, POWROT, oba czasy 15 s na LCD, FLAC/Vorbis/Opus w FIX3 oraz dłuższa praca z przełączaniem banków. Sam log nie potwierdza wszystkich zachowań GUI.

## Struktura komponentów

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
│   │   ├── OpenFmMetadata.h
│   │   ├── OpenFmLevelMeter.hpp
│   │   ├── OpenFmArtwork.cpp / .hpp
│   │   ├── OpenFmArtworkGuard.hpp
│   │   ├── OpenFmArtworkJpeg.c / .h
│   │   ├── OpenFmArtworkJpegConfig.h
│   │   ├── OpenFmArtworkJpeg_LICENSE.txt
│   │   ├── README_PL.md
│   │   └── img_app_openfm.hpp
│   ├── SDAudioPlayer/
│   │   ├── CMakeLists.txt
│   │   ├── SDAudioPlayer.cpp / .hpp
│   │   ├── SDAudioEngine.cpp / .hpp
│   │   ├── SDFileCatalog.cpp / .hpp
│   │   ├── SDMetadata.cpp / .hpp
│   │   ├── SDClockDigits.hpp
│   │   └── img_app_sdaudioplayer.hpp
│   ├── InternetRadio/
│   │   ├── CMakeLists.txt
│   │   ├── InternetRadio.cpp / .hpp
│   │   ├── RadioEngine.cpp / .hpp
│   │   ├── RadioServices.cpp / .hpp
│   │   ├── RadioFavorites.hpp
│   │   ├── RadioParsers.hpp
│   │   ├── RadioPlaylist.hpp
│   │   ├── RadioOggFlac.hpp
│   │   ├── RadioOggProbe.hpp
│   │   ├── RadioPcmPolicy.hpp
│   │   ├── RadioTlsGuard.hpp
│   │   ├── RadioArtwork.cpp / .hpp
│   │   ├── ArtworkJpeg.c / .h
│   │   ├── ArtworkJpegConfig.h
│   │   ├── ArtworkJpeg_LICENSE.txt
│   │   ├── RadioWeatherIcon.hpp
│   │   ├── RadioClockDigits.hpp
│   │   └── img_app_internetradio.hpp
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
| OpenFmLevelMeter.hpp | Obliczenia RMS i Peak na próbkach PCM |
| OpenFmArtwork / OpenFmArtworkGuard / OpenFmArtworkJpeg | Wyszukiwanie, cache, ochrona HTTPS i dekodowanie obrazu |
| SDAudioPlayer | GUI, nawigacja folderów i plików, cykl życia |
| SDAudioEngine | Odczyt plików, dekodowanie, pauza, PCM i I²S |
| SDFileCatalog | Skanowanie i naturalne sortowanie zawartości karty |
| SDMetadata | Metadane, formaty i obliczanie czasu utworu |
| SDClockDigits.hpp | Bitmapy cyfr zegara odtwarzacza SD |
| InternetRadio | GUI, wybór banków, stacje, ulubione, NVS ulubionych, timery UI, kalendarz i zegar |
| RadioFavorites.hpp | Kodowanie i walidacja binarnej listy ulubionych, limity danych |
| RadioEngine | HTTP/HTTPS, dekodowanie, niezależny PCM/I²S, ICY, Auto Recovery |
| RadioPcmPolicy / RadioTlsGuard | Polityka buforowania i ochrona operacji HTTPS |
| RadioArtwork / ArtworkJpeg | Wyszukiwanie okładek, cache SD, dekodowanie JPEG |
| RadioOggProbe | Identyfikacja FLAC/Vorbis/Opus w Ogg |
| RadioServices | Banki, NVS, pogoda, kalendarz |
| RadioParsers / RadioPlaylist / RadioOggFlac | Parsery tekstu, playlist i Ogg FLAC |
| img_app_*.hpp | Bitmapy ikon launchera |
| CMakeLists.txt | Rejestracja komponentów i zależności ESP-IDF |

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

Tablica partycji w tej kompilacji znajduje się pod `0x9000`. Dla porównania firmware V0.3 zajmował `0x836700` B (około 8,21 MiB), a V0.5b `0x8379C0` B. W V0.5b pozostawało `0x1C8640` B (około 18% partycji). Ostatnia udokumentowana udana kompilacja z SD Audio Player i zmianą FATFS: `0x84C3F0` B (8,30 MiB); wolne `0x1B3C10` B (1,70 MiB, 17%). Jest to pomiar historyczny. Log z 8 grudnia 2026 r. dla V0.2c: `0x8A7EA0` B (9 076 384 B, ok. 8,66 MiB), wolne `0x158160` B (ok. 1,34 MiB, 13%). Log z 10 grudnia dla V0.2d FIX: `0x8A9350` (9 081 680 B), wolne `0x156CB0` (13%); wzrost o 5296 B względem V0.2c. Rozmiar samodzielnej V0.2e nie jest potwierdzony. Log V0.2f FIX3 z 12 grudnia: `0x8AC750` (9 094 992 B), wolne `0x1538B0` (1 390 768 B, 13,3%); weryfikacja zapisu OK, czas 96,8 s. OpenFM FIX4: `0x8BF370` (9 171 824 B), wolne `0x140C90` (1 313 936 B, około 13%); zapis i weryfikacja OK, 97,4 s. Aktualny rozmiar należy kontrolować po każdej kompilacji. SPIFFS w tym logu: 5 678 875 / 5 775 761 B (98,3% wykorzystania).

> [!WARNING]
> Powyższy układ dotyczy zmodyfikowanego projektu, a nie wszystkich wersji fabrycznego firmware. Przed pierwszą instalacją należy wykonać kopię pełnej pamięci Flash i zweryfikować układ partycji. Samo `app-flash` nie przenosi STORAGE ani nie aktualizuje tablicy partycji.

## Kompilacja i instalacja

### Wymagania

- Źródła firmware ESP-Brookesia dla właściwej wersji sprzętowej Waveshare.
- ESP-IDF 5.5.5, poprawnie skonfigurowane narzędzia RISC-V i środowisko Pythona.
- Docelowy układ `esp32p4`, właściwa konfiguracja BSP dla `esp32_p4_wifi6_touch_lcd_7b`.
- Komponent OpenFM w `components/OpenFM` oraz zależność `espressif/esp_audio_codec` w wersji `2.6.2` w `main/idf_component.yml` oraz zgodna wersja w `components/XiaozhiApp/idf_component.yml`. Zachowaj `dependencies.lock`.
- Komponent `components/SDAudioPlayer` obok OpenFM, włączona obsługa LFN/UTF-8 w FATFS oraz odpowiednie dekodery plikowe. Komplet aktualnego komponentu SD V0.1f wraz z silnikiem i katalogiem z wcześniejszych rewizji.
- Komplet `components/InternetRadio` z poprawkami do V0.2f Favorites Timeout FIX3, w tym Artwork, Ogg probe, PCM policy i `RadioFavorites.hpp`. Zachowaj konfigurację TLS PSRAM z powyższej sekcji oraz włączone dekodery Opus, Vorbis i Ogg simple decoder. Zachowaj wszystkie nagłówki ikon i istniejące zależności. Archiwa poprawek są przyrostowe, nie stanowią samodzielnego projektu.
- Włączona obsługa dekodera TS i AAC w konfiguracji ESP Audio Codec; zachowane ustawienia fabrycznego BSP.
- Partycja aplikacji wystarczająca dla aktualnego firmware.
- Aktualny `board_codec.c` z obsługą głośności systemowej z etapu V0.6 oraz aktualny `CMakeLists.txt` komponentu OpenFM V0.9 FIX4 (m.in. zależności `esp_driver_pcnt`, `esp_timer`, `esp_driver_gpio`, `esp_http_client`, `json`, `mbedtls`).
- Aktualizacja OpenFM: pełny komponent `OpenFM_V0.9_FIX4_Responsive_RMS_Artwork_TEST.zip` (20 plików). Rozpakuj w `firmware/brookesia`, po wykonaniu kopii komponentu poza `components`. Z V0.8b wykonaj `idf.py reconfigure`, z FIX3 wystarczy `idf.py build` po aktualizacji znaczników czasu. Nie podmieniaj konfiguracji pozostałych aplikacji.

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

### Migracja projektu na inny komputer

Skopiuj kompletny katalog projektu (w tym `components`, `managed_components`, `main`, zasoby, `sdkconfig`, `sdkconfig.defaults`, `dependencies.lock`, tablicę partycji i `.vscode`). Zainstaluj ESP-IDF 5.5.5 wraz z narzędziami oraz rozszerzenie ESP-IDF w VS Code. Nie przenoś starego środowiska Python; katalog `build` można pominąć. Na nowym komputerze wykonaj `idf.py reconfigure` i `idf.py build`; jeśli przeniesiono `build`, usuń wygenerowane pliki lub użyj `idf.py fullclean`. Zweryfikuj ścieżki bezwzględne, target i port COM. Nie wykonuj `set-target` bez potrzeby, ponieważ może odtworzyć konfigurację.

Zapis monitoringu z datą i godziną rozpoczęcia:

```powershell
New-Item -ItemType Directory -Force -Path ".\LOGS" | Out-Null
idf.py -p COM4 monitor 2>&1 | Tee-Object -FilePath ".\LOGS\InternetRadio_V02f_FIX3_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

### Aktualizacja OpenFM V0.9 FIX4

```powershell
Get-ChildItem components\OpenFM -File | ForEach-Object { $_.LastWriteTime = Get-Date }
idf.py build
```

Po poprawnej kompilacji:

```powershell
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "OpenFM_V09_FIX4_RMS_Artwork_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

### Aktualizacja InternetRadio V0.2f FIX3

Archiwa przyrostowe należy stosować kolejno na kompletnej wersji V0.2c UI DIAG FIX z konfiguracją TLS PSRAM:

| Paczka | Pliki do podmiany w `components/InternetRadio` |
| --- | --- |
| `InternetRadio_V0.2d_Artwork_Diagnostics_FIX.zip` | InternetRadio.cpp, RadioArtwork.cpp, RadioArtwork.hpp |
| `InternetRadio_V0.2e_Buffer_Diagnostics_TEST.zip` | InternetRadio.cpp, RadioEngine.cpp, RadioEngine.hpp |
| `InternetRadio_V0.2f_Favorites_Timeout_FIX3.zip` | InternetRadio.cpp, InternetRadio.hpp, RadioFavorites.hpp (zawiera wcześniejsze poprawki V0.2f) |

Po rozpakowaniu aktualizacji w powyższej kolejności zachowaj pozostałe pliki. W PowerShell w katalogu `brookesia`:

```powershell
$files = "InternetRadio.cpp", "InternetRadio.hpp", "RadioFavorites.hpp", "RadioArtwork.cpp", "RadioArtwork.hpp", "RadioEngine.cpp", "RadioEngine.hpp"
foreach ($file in $files) {
    (Get-Item "components\InternetRadio\$file").LastWriteTime = Get-Date
}
idf.py build
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "InternetRadio_V02f_FIX3_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

Przy samej podmianie tych plików nie jest wymagane `fullclean` ani `reconfigure`. Wgraj firmware dopiero po poprawnym zakończeniu kompilacji.

### Gdy Ninja nie wykrywa nowych plików

Archiwa ZIP mogą zachowywać starsze daty modyfikacji plików. Jeżeli po podmianie kodu Ninja nie przebudowuje OpenFM, można zaktualizować znaczniki czasu:

```powershell
Get-ChildItem components\OpenFM, components\SDAudioPlayer, components\InternetRadio -File | ForEach-Object {
    $_.LastWriteTime = Get-Date
}
idf.py build
```

Błędy wyświetlane przez IntelliSense nie zawsze są błędami kompilatora. Podstawą oceny jest wynik `idf.py build`. W razie potrzeby należy odświeżyć bazę IntelliSense i sprawdzić konfigurację `compile_commands.json`.

### Instalacja pełnego obrazu bez środowiska programistycznego

Potwierdzono zapis kompletnego obrazu Flash 32 MiB za pomocą Espressif Flash Download Tool V3.9.11. Pobierz [Flash Download Tool](https://www.espressif.com/en/support/download/other-tools), rozpakuj i uruchom EXE. Wybierz ESP32-P4 / Develop / UART, wskaż pełny BIN (33 554 432 B) pod adresem `0x0`, zaznacz jego wiersz oraz DoNotChgBin, ustaw właściwy COM i np. 921600 lub 460800. Kliknij START. Nie odłączaj modułu podczas Download ani Verifying. Po FINISH zamknij narzędzie, zwolnij port COM i zresetuj moduł. Pełny obraz nadpisuje wszystkie partycje; przed instalacją wykonaj kopię urządzenia docelowego i zweryfikuj zgodność sprzętu. Prywatny dump zawiera NVS i może zawierać hasła Wi-Fi — nie publikuj go. Publiczny obraz wymaga osobnego przygotowania i testów. Obraz P4 nie obejmuje eFuse ani osobnej pamięci ESP32-C6.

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

W przypadku SD Audio Player szukaj komunikatów `SD_AUDIO` dotyczących otwierania pliku, formatu, czasu oraz konfiguracji `I2S0 stereo 16-bit`. Przy problemach z nazwami sprawdź LFN/UTF-8 w `sdkconfig`. Testuj osobno MP3, FLAC, WAV i AAC, pauzę, następny utwór oraz zwalnianie I²S przy EXIT.

### Diagnostyka InternetRadio i czas systemowy

W monitorze `idf.py -p COM4 monitor` szukaj `INET_RADIO`, `INET_ARTWORK`, `INET_SERVICES`, `AUD_Dec_Parse`. Aktualne logi obejmują `[STATS]`, `[PCM BUFFER]`, `[MEM]`, `[ARTWORK MEM]`, `[ARTWORK GUARD]`, `[ARTWORK RESERVE]`, `[UI LIST]`, `[FAVORITES]`, `[SELECT]` oraz wartości high water mark stosów. Przykładowe komunikaty:

```text
INET_RADIO: HTTP status 200, type=audio/ogg, ICY interval=0
AUD_Dec_Parse: FLAC sample_rate 44100 duration:0 max_frame:20480
INET_RADIO: I2S0 stereo 16-bit, 44100 Hz GPIO2/3/4
INET_RADIO: Session interrupted: ...
INET_RADIO: Session attempt ...
```

HTTP 200 nie gwarantuje prawidłowego audio. `OGG ERROR` dotyczy kontenera, HTTP 403 odmowy dostępu, a `Connection reset by peer` i `select() timeout` warstwy sieciowej. Przy zgłoszeniu podaj bank, stację, czas i log. Nie publikuj prywatnych tokenów.

Fabryczny zegar launchera może mieć ustawienie `CST-8` (UTC+8). Dla Polski w fabrycznym komponencie Settings należy zweryfikować i w razie potrzeby zmienić TZ na `CET-1CEST,M3.5.0/2,M10.5.0/3` oraz wykonać `tzset()`. Opcjonalny serwer NTP: `pl.pool.ntp.org`. To osobna poprawka systemowa; aplikacje przeliczają UTC na CET/CEST samodzielnie. Nie należy dodawać przesunięcia czasu do wyniku NTP.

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
- [x] OpenFM V0.9 FIX4: stereofoniczne RMS 150 ms i Peak Hold, rozszerzona diagnostyka oraz Artwork.
- [ ] OpenFM: dalsze dopasowanie okładek, koordynacja HTTPS, RSSI i diagnostyka pamięci.
- [ ] Analizator FFT.
- [ ] Obsługa pilota IR (planowane GPIO5).
- [ ] OpenFM: zapamiętywanie ostatniej stacji, ulubione i wyszukiwanie.
- [x] Osobny SD Audio Player i potwierdzony odsłuch plików z microSD.
- [x] Implementacja metadanych ID3 / FLAC, nawigacji po folderach i plikach oraz paska postępu.
- [x] Zmiana konfiguracji FATFS dla długich nazw i UTF-8; udana kompilacja.
- [x] Implementacja szybkiego startu i poprawki bitrate w SD V0.1b.
- [x] Potwierdzona praca SD V0.1d, czas i głośność.
- [x] Kod płynnych list SD V0.1e i liczników Hi-Fi V0.1f.
- [ ] Odbiór sprzętowy SD V0.1f, duże katalogi i wszystkie warianty formatów.
- [ ] SD: RANDOM, zapamiętywanie ostatniego pliku, odliczanie od końca, przewijanie utworu, dodatkowe formaty i asynchroniczne skanowanie.
- [x] Własne ikony wszystkich trzech aplikacji (112 × 112 ARGB8888).
- [x] InternetRadio: 18 banków, ICY, FLAC/Ogg, M3U/PLS, pogoda i kalendarz.
- [x] InternetRadio: kod Auto Recovery, ręczne przekierowania, watchdog postępu.
- [x] InternetRadio: bufor sieciowy 512 KiB, niezależny PCM 256 KiB, osobne zadanie I²S i wirtualizacja listy.
- [x] InternetRadio: Artwork iTunes, cache SD, dopasowanie rezerwowe wykonawcy, TLS Guard.
- [x] InternetRadio: Ogg probe, Opus/Vorbis w ESP Audio Codec 2.6.2; test Opus.
- [x] TLS PSRAM i dwa testy bez restartów SDIO.
- [x] Czterowierszowa diagnostyka, przewijanie URL.
- [x] V0.2d FIX: kolorowe liczniki Artwork, dynamiczne statusy i czas AVG; test sprzętowy.
- [x] V0.2e TEST: rozszerzona kolorowa diagnostyka buforów, PRE i SUM – kod przygotowany.
- [ ] Szczegółowa weryfikacja kolorów i wartości PRE/SUM na LCD (diagnostyka V0.2e zachowana w V0.2f).
- [x] V0.2f: wspólna lista ulubionych, trwały zapis NVS, F+, zarządzanie listą, POWROT i timery 15 s; test dodawania z różnych banków i odtwarzania z F.
- [ ] V0.2f: pełny odbiór zarządzania ulubionymi, trwałości wszystkich pozycji po restarcie i timerów UI.
- [ ] Trwały cache 2000 utworów i 500 wykonawców, raport liczników UART, szybszy cache SD.
- [ ] Aliasy, normalizacja wersji i roku, filtrowanie reklam, skrócone tytuły, szybsze okładki rezerwowe i dodatkowe źródło Artwork.
- [ ] Analiza ponownego buforowania New Clear Radio i The Hit Man Radio oraz diagnostyka fragmentacji pamięci.
- [ ] Wielogodzinne testy, FLAC/Vorbis/OpusTags, utrata Wi-Fi, regresja OpenFM i SD Audio Player po aktualizacji kodeka i TLS.
- [ ] InternetRadio: osobny etap obsługi HLS; ewentualny tryb lokalnych banków i synchronizacji SD.
- [ ] Fonty LVGL z polskimi znakami.
- [ ] Opcjonalne testy ciągłego I²S i docelowego 32-bitowego toru PCM.

## Historia wersji OpenFM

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
| V0.8b | Identyfikator OFM i pozycja w kolorze #FF5050, zachowane przewijanie wykonawcy i tytułu; baza V0.9 |
| V0.9 | Rozbudowany lewy panel, Artwork, mierniki Peak i osobny ekran diagnostyki HLS |
| V0.9 FIX1 | Zachowanie geometrii prawego panelu; poprawka typu std::max na RISC-V |
| V0.9 FIX2 | Skala względna −40…+10 dB |
| V0.9 FIX3 | RMS 300 ms, niezależny Peak Hold, logi LEVEL i Crest Factor; test sprzętowy |
| V0.9 FIX4 | RMS 150 ms, Peak Hold 750 ms, Guard 2 segmenty / 8 s, szybsze retry JPEG; test sprzętowy 12.12.2026 |

## Historia wersji SD Audio Player

| Wersja | Zakres |
| --- | --- |
| V0.1 | Samodzielna aplikacja, katalog microSD, ID3/FLAC, PCM5102A, zegar, klawiatura i sterowanie; po poprawce formatowania kodu potwierdzono kompilację i odsłuch plików |
| V0.1a | Pełne przewijane nazwy, transliteracja polskich znaków, poprawka czasu utworu; analiza pełnych MP3/AAC powodowała opóźnienie startu |
| FATFS | Wykrycie wyłączonego LFN, zmiana konfiguracji długich nazw i UTF-8, udana kompilacja firmware |
| V0.1b | Bitrate z dekodera lub wartość zastępcza, szybka analiza MP3/AAC bez skanowania całości, czerwony licznik PLIK/FOLDER; testy parsera na komputerze, test końcowy na sprzęcie nieudokumentowany |
| V0.1c | Zmiana kolorystyki, uporządkowanie GUI |
| V0.1d | Czas bieżący i całkowity, krótszy suwak i procent głośności; potwierdzona praca |
| V0.1e | Płynne listy folderów i plików LVGL – TEST |
| V0.1f | Osobne pola PLIK/FOLDER w stylu Hi-Fi – TEST |

## Historia wersji InternetRadio

| Wersja | Zakres |
| --- | --- |
| V0.1 | Samodzielna aplikacja, banki GitHub/SD, ICY, pogodynka i kalendarz |
| V0.1a–b | Rzymski miesiąc i pełna data; oczyszczanie HTML |
| V0.1c | B+/B− z zatwierdzaniem OK, usuwanie końcowych oznaczeń banku i stacji |
| V0.1d–e | Ogg FLAC i diagnostyka nagłówków |
| V0.1f | Live Join – potwierdzony odsłuch Joy Hits |
| V0.1g | M3U/PLS – potwierdzona praca Dance Wave |
| V0.1h | Live Join przy pominięciu opcjonalnych metadanych |
| V0.1i | Kalendarz pełnej szerokości, przewijanie do końca i 3 s pauzy |
| V0.1j | Pola STACJA/BANK w stylu Hi-Fi |
| V0.1k | Płynna lista stacji LVGL |
| V0.1l | Auto Recovery, ręczne przekierowania, watchdog, obsługa nieznanej liczby nagłówków Ogg FLAC – TEST |
| V0.1m–v | Etapy rozwoju buforowania, diagnostyki i Artwork; szczegółowa historia pośrednich rewizji niekompletna |
| V0.1w | Smart Artwork Search & Recovery, normalizacja i kolejne katalogi iTunes |
| V0.1x | Test zwiększonego DMA 12 × 512 w celu ograniczenia mikroprzerw |
| V0.1y | MultiCodec Ogg: rozpoznawanie FLAC/Vorbis/Opus, aktualizacja esp_audio_codec 2.6.2 |
| V0.1z | Dopasowanie współwykonawców, normalizacja wersji, adaptacyjny prebuffer 10/25% |
| V0.2a | Optymalizacja pamięci Artwork, stabilizacja metadanych, przewijanie URL |
| V0.2b | Znaki diakrytyczne, rozdzielanie metadanych, okładka rezerwowa wykonawcy |
| V0.2c | Niezależny PCM 256 KiB, zadanie I²S, DMA 8 × 256, lista 15 wierszy, czasowy TLS Guard |
| V0.2c UI DIAG FIX | Cztery wiersze diagnostyczne, przesunięcie pogody i kalendarza |
| V0.2c TLS PSRAM | Globalna zmiana alokacji mbedTLS; 227 operacji HTTPS Artwork w dwóch logach bez restartów |
| V0.2d | Artwork Diagnostics TEST: kolorowe liczniki ART/T/A/SD/E, statusy i AVG zamiast czasu AUDIO |
| V0.2d FIX | Poprawka typu LVGL `LV_PART_MAIN`; udana kompilacja, flash i test banku 1 (10.12.2026) |
| V0.2e | Buffer Diagnostics TEST: kolorowy MIN/SR, RX, PCM, MIN, PRE i SUM; bez zmian algorytmu audio; diagnostyka zachowana w V0.2f |
| V0.2f | Favorites TEST: wspólny bank F, F+, lista ulubionych, zapis NVS, usuwanie i zmiana kolejności; zamiana B+/B− |
| V0.2f Layout FIX | Przywrócenie wysokości klawiatury 49% |
| V0.2f Layout FIX2 | Identyczne wymiary przycisków list, przycisk POWROT |
| V0.2f Timeout FIX3 | Wygaszanie komunikatów i anulowanie wyboru banku po 15 s; test sprzętowy 12.12.2026: ulubione z różnych banków, 36 startów PCM, brak zarejestrowanych przerw PCM |

## Źródła i komponenty zewnętrzne

- [Waveshare ESP32-P4-WIFI6-Touch-LCD-7B – repozytorium bazowe](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B)
- [Dokumentacja sprzętowa Waveshare](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B)
- [ESP-IDF](https://github.com/espressif/esp-idf)
- [ESP-Brookesia](https://github.com/espressif/esp-brookesia)
- [ESP Audio Codec](https://components.espressif.com/components/espressif/esp_audio_codec)
- [LVGL](https://github.com/lvgl/lvgl)
- [Texas Instruments PCM5102A – dokumentacja producenta](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf)
- [OpenFM](https://open.fm/) – dostawca transmisji radiowych.
- [ESP32_stream](https://github.com/sarunia/ESP32_stream) – własne banki stacji.
- [Apple iTunes Search API](https://developer.apple.com/library/archive/documentation/AudioVideo/Conceptual/iTuneSearchAPI/) – wyszukiwanie okładek.
- [ESP-Hosted MCU](https://github.com/espressif/esp-hosted-mcu) – transport Wi-Fi; [zgłoszenie SDIO #144](https://github.com/espressif/esp-hosted-mcu/issues/144).
- [OpenWeatherMap](https://openweathermap.org/api) – API pogody.
- [Kalendarz Świąt](https://www.kalendarzswiat.pl/dzisiaj) – dodatkowe informacje kalendarzowe.
- [RFC 9639 – FLAC](https://www.rfc-editor.org/rfc/rfc9639.html) – specyfikacja formatu i mapowania Ogg.

Projekt jest niezależną modyfikacją, a nie oficjalną aplikacją Waveshare, Espressif ani OpenFM. Dostępność strumieni i sposób uzyskiwania adresów transmisji mogą zmieniać się niezależnie od projektu. Korzystanie z transmisji powinno respektować warunki usługodawcy i prawa do udostępnianych treści.

## Licencje i publikacja

Należy zachować oryginalne informacje o prawach autorskich oraz licencje kodu bazowego i bibliotek zewnętrznych. Licencję własnych modyfikacji należy określić w repozytorium zgodnie z licencjami wykorzystanych komponentów. Niniejszy README nie ustanawia nowej licencji. Przed publikacją bitmap czcionki DS_DIGII35pt7b należy zweryfikować warunki licencji i prawo do redystrybucji czcionki.

Do publicznego repozytorium nie należy dodawać kopii całej pamięci Flash, zawartości NVS, danych dostępowych Wi-Fi, aktywnych tokenów transmisji, `weather_key.txt` ani prywatnych logów urządzenia.
