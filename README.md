# ESP32-P4 Multimedia Player – ESP-Brookesia

**Dwie natywne aplikacje audio dla Waveshare ESP32-P4-WIFI6-Touch-LCD-7B: radio internetowe OpenFM (HLS/AAC) oraz SD Audio Player (odtwarzanie plików z microSD), zintegrowane z fabrycznym środowiskiem ESP-Brookesia.**

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue) ![ESP32-P4](https://img.shields.io/badge/Target-ESP32--P4-red) ![LVGL](https://img.shields.io/badge/LVGL-9.5.0-green) ![OpenFM](https://img.shields.io/badge/OpenFM-V0.8b-blue) ![SD Audio Player](https://img.shields.io/badge/SD%20Audio%20Player-V0.1b-blue) ![Status](https://img.shields.io/badge/Status-development-orange)

**Aktualizacja: 5 grudnia 2026 r.**

## O projekcie

Celem projektu jest rozbudowa fabrycznego firmware Waveshare o dwie samodzielne aplikacje audio dostępne z systemowego pulpitu ESP-Brookesia: OpenFM i SD Audio Player. Projekt wykorzystuje doświadczenia i wybrane mechanizmy z wcześniejszego odtwarzacza OpenFM dla ESP32-S3, jednak warstwa sprzętowa, sieciowa i graficzna została dostosowana do natywnego ESP-IDF na ESP32-P4. Aplikacja nie wymaga Arduino Core.

Nie zastępujemy całego fabrycznego środowiska własnym interfejsem: OpenFM i SD Audio Player są odrębnymi aplikacjami w istniejącym launcherze, korzystającymi ze wspólnych usług systemowych, ekranu dotykowego oraz systemowej obsługi dźwięku i Wi-Fi.

**Stan rozwoju:** radio działa na rzeczywistym module Waveshare. Potwierdzono płynny odsłuch stereofoniczny przez zewnętrzny DAC PCM5102A, wzmacniacz i głośniki. V0.8 rozszerzyła działający interfejs o zegar cyfrowy, MUTE, PLAY/PAUSE i EXIT; wygląd został pozytywnie oceniony po wdrożeniu. Najnowsza rewizja kodu to **V0.8b**, obejmująca dodatkową diagnostykę segmentów HLS i poprawiony kolor identyfikatora stacji. Jej osobny test kompilacji i odsłuchu nie został jeszcze udokumentowany. V0.7 (Continuous I2S) pozostaje niewgraną wersją eksperymentalną i nie jest podstawą aktualnego silnika.

**SD Audio Player:** pierwsza wersja została skompilowana i uruchomiona na urządzeniu; potwierdzono odtwarzanie plików z karty. V0.1a dodaje pełne przewijane nazwy i normalizację polskich znaków, a V0.1b usuwa skanowanie całego MP3/AAC przed startem, poprawia prezentację bitrate i kolor licznika. Kompilację firmware po zmianie FATFS potwierdzono; końcowe testy V0.1b na urządzeniu nie zostały jeszcze udokumentowane.

## Zdjęcia aplikacji

| OpenFM – radio internetowe | SD Audio Player – odtwarzacz plików |
| :---: | :---: |
| [![OpenFM](pictures/20261205_123631.jpg)](pictures/20261205_123631.jpg) | [![SD Audio Player](pictures/20261205_162846.jpg)](pictures/20261205_162846.jpg) |

Zdjęcia modułu z 5 grudnia 2026 r. Kliknięcie fotografii otwiera plik w pełnej rozdzielczości. Ścieżki są względne wobec głównego katalogu repozytorium.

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
| Aktualne wyjście audio obu aplikacji | PCM5102A, I²S0, stereofoniczne wyjście liniowe do wzmacniacza |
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
| Espressif ESP Audio Codec | 2.4.1 |
| ESP Hosted | 1.4.7 |
| ESP Wi-Fi Remote | 0.14.5 |
| ESP Board Manager | 0.7.6 |
| Waveshare Boards | 0.2.0 |
| System budowania | CMake + Ninja, ESP-IDF Component Manager |
| Środowisko programistyczne | Visual Studio Code, ESP-IDF, Windows PowerShell |

Wersje powyżej odpowiadają logowi udanej kompilacji V0.3. W projekcie warto zachować `dependencies.lock` dla odtwarzalności środowiska.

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

## SD Audio Player – odtwarzacz plików audio

Nowa aplikacja powstała na bazie interfejsu OpenFM V0.8b i doświadczeń z FilePlayera dla ESP32-S3. Jest osobnym komponentem C++ w ESP-IDF, nie zastępuje OpenFM ani fabrycznego MusicPlayera. Obie aplikacje mają te same proporcje paneli, styl klawiatury, cyfrowy zegar oraz systemowy suwak głośności.

### Funkcje i nawigacja

- Katalog główny i podfoldery karty SD; naturalne sortowanie nazw (np. 2 przed 10), pomijanie katalogów systemowych i ukrytych wpisów.
- Lista folderów i plików z 12 widocznymi pozycjami, wybór dotykiem, numerem lub strzałkami. OK na folderze otwiera listę plików; OK na pliku rozpoczyna odtwarzanie.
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
PLIK 3/18 | FOLDER 5/42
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

Licznik plików i folderów ma kolor `#FF5050` i czcionkę Montserrat 22, analogicznie do identyfikatora OFM. Parametry audio są w magencie, status w pomarańczowym, zegar w cyjanie. Polskie znaki diakrytyczne są zamieniane na odpowiedniki ASCII wyłącznie w GUI; rzeczywiste ścieżki UTF-8 na karcie pozostają bez zmian. Docelowo można rozszerzyć fonty LVGL o polskie glify.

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

Worker odczytuje plik porcjami 32 KiB w PSRAM, dekoduje i przesyła PCM do I²S0. DAC pracuje z częstotliwością wynikającą z pliku, bez wymuszania 48 kHz. Wyjście ma obecnie 16 bitów; próbki 24/32 bit są przeliczane, więc nie jest to tor bit-perfect dla materiału Hi-Res. Obsługiwane są mono i stereo. Limit pliku wynika m.in. z zakresu `fseek`/`ftell` (około 2 GiB). W trakcie pauzy do aktywnego DAC są przekazywane zera. SD Audio Player sprawdza stan OpenFM przed zajęciem I²S0. Aplikacje należy przełączać przez EXIT; jednoczesne odtwarzanie nie jest przewidziane. Testy przełączania w obu kierunkach pozostają częścią odbioru.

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
│   │   └── OpenFmMetadata.h
│   ├── SDAudioPlayer/
│   │   ├── CMakeLists.txt
│   │   ├── SDAudioPlayer.cpp / .hpp
│   │   ├── SDAudioEngine.cpp / .hpp
│   │   ├── SDFileCatalog.cpp / .hpp
│   │   ├── SDMetadata.cpp / .hpp
│   │   └── SDClockDigits.hpp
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
| SDAudioPlayer | GUI, nawigacja folderów i plików, cykl życia |
| SDAudioEngine | Odczyt plików, dekodowanie, pauza, PCM i I²S |
| SDFileCatalog | Skanowanie i naturalne sortowanie zawartości karty |
| SDMetadata | Metadane, formaty i obliczanie czasu utworu |
| SDClockDigits.hpp | Bitmapy cyfr zegara odtwarzacza SD |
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

Tablica partycji w tej kompilacji znajduje się pod `0x9000`. Dla porównania firmware V0.3 zajmował `0x836700` B (około 8,21 MiB), a V0.5b `0x8379C0` B. W V0.5b pozostawało `0x1C8640` B (około 18% partycji). Ostatnia udokumentowana udana kompilacja z SD Audio Player i zmianą FATFS: `0x84C3F0` B (8,30 MiB); wolne `0x1B3C10` B (1,70 MiB, 17%). Nie jest to pomiar końcowej kompilacji V0.1b.

> [!WARNING]
> Powyższy układ dotyczy zmodyfikowanego projektu, a nie wszystkich wersji fabrycznego firmware. Przed pierwszą instalacją należy wykonać kopię pełnej pamięci Flash i zweryfikować układ partycji. Samo `app-flash` nie przenosi STORAGE ani nie aktualizuje tablicy partycji.

## Kompilacja i instalacja

### Wymagania

- Źródła firmware ESP-Brookesia dla właściwej wersji sprzętowej Waveshare.
- ESP-IDF 5.5.5, poprawnie skonfigurowane narzędzia RISC-V i środowisko Pythona.
- Docelowy układ `esp32p4`, właściwa konfiguracja BSP dla `esp32_p4_wifi6_touch_lcd_7b`.
- Komponent OpenFM w `components/OpenFM` oraz zależność `espressif/esp_audio_codec` w wersji `2.4.1` w istniejącym `main/idf_component.yml`.
- Komponent `components/SDAudioPlayer` obok OpenFM, włączona obsługa LFN/UTF-8 w FATFS oraz odpowiednie dekodery plikowe. Aktualizacja SD do V0.1b obejmuje `SDAudioPlayer.cpp`, `SDAudioEngine.cpp`, `SDMetadata.cpp`; pozostałe pliki z V0.1 należy zachować.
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
- [x] Osobny SD Audio Player i potwierdzony odsłuch plików z microSD.
- [x] Implementacja metadanych ID3 / FLAC, nawigacji po folderach i plikach oraz paska postępu.
- [x] Zmiana konfiguracji FATFS dla długich nazw i UTF-8; udana kompilacja.
- [x] Implementacja szybkiego startu i poprawki bitrate w SD V0.1b.
- [ ] Końcowe testy SD V0.1b: wszystkie formaty, bitrate, pełne nazwy, czas, pauza, przełączanie OpenFM/SD.
- [ ] SD: RANDOM, zapamiętywanie ostatniego pliku, odliczanie od końca, przewijanie utworu, dodatkowe formaty, własna ikona i asynchroniczne skanowanie.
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
| V0.8b | Identyfikator OFM i pozycja w kolorze #FF5050, zachowane przewijanie wykonawcy i tytułu; najnowszy kod, test sprzętowy nieudokumentowany |

## Historia wersji SD Audio Player

| Wersja | Zakres |
| --- | --- |
| V0.1 | Samodzielna aplikacja, katalog microSD, ID3/FLAC, PCM5102A, zegar, klawiatura i sterowanie; po poprawce formatowania kodu potwierdzono kompilację i odsłuch plików |
| V0.1a | Pełne przewijane nazwy, transliteracja polskich znaków, poprawka czasu utworu; analiza pełnych MP3/AAC powodowała opóźnienie startu |
| FATFS | Wykrycie wyłączonego LFN, zmiana konfiguracji długich nazw i UTF-8, udana kompilacja firmware |
| V0.1b | Bitrate z dekodera lub wartość zastępcza, szybka analiza MP3/AAC bez skanowania całości, czerwony licznik PLIK/FOLDER; testy parsera na komputerze, test końcowy na sprzęcie nieudokumentowany |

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
