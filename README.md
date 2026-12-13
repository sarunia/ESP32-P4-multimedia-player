# ESP32-P4 Multimedia Player – ESP-Brookesia

**Cztery natywne aplikacje audio dla Waveshare ESP32-P4-WIFI6-Touch-LCD-7B, zintegrowane z pulpitem ESP-Brookesia: OpenFM, SD Audio Player, InternetRadio i RadioBrowser. Wspólny stereofoniczny tor audio I²S0 / PCM5102A, pełny interfejs dotykowy LVGL i środowisko ESP-IDF bez Arduino Core.**

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue)
![ESP32-P4](https://img.shields.io/badge/Target-ESP32--P4-red)
![LVGL](https://img.shields.io/badge/LVGL-9.5.0-green)
![OpenFM](https://img.shields.io/badge/OpenFM-bieżąca%20wersja-blue)
![SD Audio Player](https://img.shields.io/badge/SD%20Audio%20Player-bieżąca%20wersja-blue)
![InternetRadio](https://img.shields.io/badge/InternetRadio-bieżąca%20wersja-blue)
![RadioBrowser](https://img.shields.io/badge/RadioBrowser-bieżąca%20wersja-blue)
![Status](https://img.shields.io/badge/Status-development-orange)

**Aktualizacja: 13 grudnia 2026 r.**

---

## O projekcie

Projekt rozbudowuje fabryczne oprogramowanie modułu **Waveshare ESP32-P4-WIFI6-Touch-LCD-7B** o cztery samodzielne aplikacje audio, działające natywnie w środowisku **ESP-IDF**. Każda aplikacja ma własny interfejs, ale wszystkie korzystają z tych samych usług systemowych: ekranu dotykowego, Wi‑Fi, pamięci PSRAM, czasu systemowego, karty microSD oraz wspólnego toru audio **I²S0 + PCM5102A**. Fabryczny launcher i pozostałe aplikacje ESP-Brookesia pozostają dostępne.

---

## Cztery aktualne aplikacje

[![Pulpit z czterema aplikacjami](pictures/20261213_145628.jpg)](pictures/20261213_145628.jpg)

| Aplikacja | Przeznaczenie | Krótki opis |
| --- | --- | --- |
| **OpenFM** | Katalog 200 stacji OpenFM | Radio katalogowe z odtwarzaniem HLS/AAC, okładkami, miernikami audio RMS/Peak i rozbudowaną diagnostyką transmisji oraz audio. |
| **SD Audio Player** | Odtwarzanie plików z microSD | Lokalny odtwarzacz muzyki z karty microSD dla plików MP3, FLAC, WAV i AAC, z listami plików i metadanymi, czasem utworu i nawigacją po folderach. |
| **InternetRadio** | Gotowe banki stacji internetowych | Uniwersalne radio internetowe z bankami stacji, listą ulubionych, okładkami, pogodą, kalendarzem i diagnostyką pracy strumienia. |
| **RadioBrowser** | Swobodne wyszukiwanie stacji online | Wyszukiwarka i odtwarzacz globalnych stacji radiowych oparty na serwisie Radio Browser, z filtrami, ulubionymi, okładkami i pełnym ekranem wyszukiwania. |

---

## Spis treści

- [Platforma sprzętowa i programowa](#platforma-sprzętowa-i-programowa)
- [OpenFM](#openfm--radio-katalogowe-hls)
- [SD Audio Player](#sd-audio-player--odtwarzacz-plików-z-microsd)
- [InternetRadio](#internetradio--gotowe-banki-radia-internetowego)
- [RadioBrowser](#radiobrowser--globalna-wyszukiwarka-stacji)
- [Szczegóły działania i algorytmy](#szczegóły-działania-i-algorytmy)
  - [Architektura OpenFM](#architektura-openfm)
  - [Architektura SD Audio Player](#architektura-sd-audio-player)
  - [Architektura InternetRadio](#architektura-internetradio)
  - [Architektura RadioBrowser](#architektura-radiobrowser)
- [Wspólny tor audio i sterowanie](#wspólny-tor-audio-i-sterowanie)
- [Struktura projektu](#struktura-projektu)
- [Kompilacja i instalacja](#kompilacja-i-instalacja)
- [Uwagi eksploatacyjne](#uwagi-eksploatacyjne)

---

## Platforma sprzętowa i programowa

### Sprzęt

| Element | Parametry / zastosowanie |
| --- | --- |
| Moduł | Waveshare ESP32-P4-WIFI6-Touch-LCD-7B |
| Procesor | ESP32-P4, dwurdzeniowy RISC-V, 400 MHz (testowany układ rev. v3.2) |
| PSRAM | 32 MiB, 250 MHz, XIP kodu i danych tylko do odczytu |
| Flash | 32 MiB |
| Łączność | ESP32-C6 / Wi‑Fi 6 przez ESP Hosted SDIO |
| Wyświetlacz | 7", IPS, 1024 × 600, MIPI-DSI |
| Dotyk | GT911 |
| Pamięć masowa | microSD / FAT32 |
| Wyjście audio aplikacji | PCM5102A przez I²S0 |
| Fabryczne audio modułu | ES8311 / I²S1 |

### Oprogramowanie

| Komponent | Wersja / rola |
| --- | --- |
| ESP-IDF | 5.5.5 |
| LVGL | 9.5.0 |
| ESP-Brookesia Core | 0.6.0 |
| ESP Audio Codec | 2.6.2 |
| ESP Hosted | 1.4.7 |
| Kompilacja | CMake + Ninja |
| Środowisko | Visual Studio Code + ESP-IDF |

---

## OpenFM – radio katalogowe HLS

[![OpenFM – ekran odtwarzania](pictures/20261212_152330.jpg)](pictures/20261212_152330.jpg)

[![OpenFM – ekran diagnostyki](pictures/20261212_150704.jpg)](pictures/20261212_150704.jpg)

**OpenFM** jest aplikacją przeznaczoną do odtwarzania katalogu 200 stacji dostępnych w usłudze OpenFM. Interfejs został zoptymalizowany pod stałą pracę na ekranie 7", z szybkim przełączaniem stacji, stałym zegarem i bardzo rozbudowaną diagnostyką.

### Aktualne funkcjonalności OpenFM

- integracja z launcherem ESP-Brookesia jako osobna aplikacja,
- wykorzystanie istniejącego połączenia Wi‑Fi systemu,
- katalog **200 pozycji OpenFM**, wybór z klawiatury numerycznej, z listy oraz przyciskami poprzednia / następna stacja,
- automatyczny start domyślnej pozycji po uruchomieniu aplikacji,
- odtwarzanie strumieni **HLS / MPEG-TS / AAC**,
- buforowanie segmentów HLS w **PSRAM**,
- automatyczne ponowne buforowanie po chwilowym braku danych,
- odczyt i wyświetlanie nazwy stacji, identyfikatora OFM oraz stanu transmisji,
- obsługa metadanych utworów: wykonawca, tytuł, przewijanie długich napisów,
- wyświetlanie czasu od ostatniej zmiany utworu,
- pobieranie i wyświetlanie okładek 128 × 128 px,
- pamięć podręczna okładek na karcie microSD,
- wyszukiwanie artwork z ochroną połączeń TLS i kontrolą zasobów,
- stereofoniczne mierniki poziomu audio **RMS / Peak Hold**,
- większe czerwone pole parametrów audio,
- regulacja głośności systemowej, MUTE, PLAY/PAUSE i EXIT,
- osobny ekran **DIAGNOSTYKA**, przełączany przyciskiem bez restartu odtwarzania.

### Zakres diagnostyki OpenFM

Widok diagnostyczny obejmuje bieżące informacje o:

- transmisji HLS i stanie sieci,
- buforowaniu i stabilności odtwarzania,
- parametrach audio / I²S0 / PCM5102A,
- metadanych ID3,
- pamięci i stosach FreeRTOS,
- czasie pracy aplikacji i aktualnej sesji,
- licznikach błędów, przerw, restartów i odtworzeń,
- pracy układu audio, buforów DMA oraz parametrów PCM.

---

## SD Audio Player – odtwarzacz plików z microSD

[![SD Audio Player](pictures/20261205_162846.jpg)](pictures/20261205_162846.jpg)

**SD Audio Player** służy do odtwarzania lokalnych plików audio zapisanych na karcie microSD. Aplikacja jest przeznaczona do prostego i wygodnego odsłuchu muzyki z własnej biblioteki bez korzystania z Internetu.

### Aktualne funkcjonalności SD Audio Player

- integracja z launcherem ESP-Brookesia,
- odtwarzanie plików audio z karty **microSD**,
- obsługa formatów **MP3, FLAC, WAV i AAC**,
- przeglądanie zawartości karty i wybór plików z listy,
- obsługa katalogów i nawigacji po strukturze plików,
- sterowanie odtwarzaniem: start, rzeczywista pauza, kolejny / poprzedni plik, zakończenie przez EXIT,
- wyświetlanie podstawowych informacji o aktualnym pliku,
- regulacja głośności systemowej,
- odtwarzanie przez wspólny tor audio **I²S0 / PCM5102A**,
- zachowanie spójnego interfejsu dotykowego z pozostałymi aplikacjami.

---

## InternetRadio – gotowe banki radia internetowego

[![InternetRadio – ekran odtwarzania](pictures/20261212_130326.jpg)](pictures/20261212_130326.jpg)

**InternetRadio** jest uniwersalną aplikacją do odtwarzania wcześniej przygotowanych banków stacji radiowych. Została zaprojektowana jako szybkie radio codziennego użytku, z prostym wyborem stacji, listą ulubionych i dużą ilością informacji pomocniczych na ekranie odtwarzania.

### Aktualne funkcjonalności InternetRadio

- integracja z launcherem ESP-Brookesia,
- obsługa **18 banków stacji** internetowych, maksymalnie 99 pozycji na bank,
- wybór banku i stacji z klawiatury ekranowej oraz z listy,
- odtwarzanie strumieni przez **HTTP i HTTPS**,
- obsługa formatów i kontenerów: **MP3, AAC, FLAC, Ogg FLAC, Vorbis, Opus**, a także list **M3U/PLS**,
- automatyczne rozpoznawanie i prezentacja nazwy stacji,
- pobieranie metadanych wykonawcy i tytułu,
- pobieranie i wyświetlanie okładek utworów,
- zapis okładek w pamięci podręcznej na karcie microSD,
- ekranowa lista stacji,
- lista **ULUBIONYCH**, obejmująca stacje z różnych banków,
- przycisk **F+** dodający aktualną stację do pierwszego wolnego miejsca listy ulubionych,
- osobny ekran listy ulubionych z przyciskami zarządzania listą,
- komunikaty ekranowe z automatycznym wygaszeniem po czasie,
- automatyczny powrót wyświetlacza banku / stacji do aktualnie odtwarzanej pozycji, jeśli użytkownik nie zatwierdzi nowego wyboru,
- bieżące dane diagnostyczne pracy strumienia,
- pogoda i kalendarz na ekranie odtwarzania,
- mierniki audio RMS nad suwakiem głośności,
- regulacja głośności, MUTE, PLAY/PAUSE i powrót do pulpitu.

### Diagnostyka InternetRadio

Aplikacja wyświetla między innymi:

- czas sesji,
- stan pobierania i skuteczność artwork,
- czasy pobierania,
- poziomy bufora i rebuforowania,
- przepływność i tempo odbioru danych,
- stan pamięci, rezerw PCM i zasobów sieciowych,
- liczniki błędów i zdarzeń odzyskiwania.

---

## RadioBrowser – globalna wyszukiwarka stacji

[![RadioBrowser – główne okno](pictures/20261213_145657.jpg)](pictures/20261213_145657.jpg)

[![RadioBrowser – pełnoekranowe okno wyszukiwania](pictures/20261213_145709.jpg)](pictures/20261213_145709.jpg)

**RadioBrowser** to czwarta aplikacja projektu, przeznaczona do swobodnego wyszukiwania stacji internetowych z całego świata. Korzysta z otwartego katalogu **Radio Browser** i jego publicznego API, bez potrzeby logowania czy stosowania klucza API.

### Aktualne funkcjonalności RadioBrowser

- integracja z launcherem ESP-Brookesia jako osobna aplikacja,
- zachowanie układu lewego i prawego panelu zgodnego stylistycznie z pozostałymi aplikacjami,
- odtwarzanie stacji internetowych znalezionych dynamicznie online,
- pobieranie list stacji z serwisu **Radio Browser**,
- pełnoekranowe okno **SZUKAJ**, zawierające wszystkie opcje wyszukiwania, filtrowania, zatwierdzania i powrotu,
- wyszukiwanie według nazwy stacji,
- filtrowanie według kraju, języka, tagów / gatunku, kodeka, bitrate i popularności,
- 11 gotowych prefiltrów: TOP, POLSKA, HI-FI, FLAC, TRENDY, 80s, 90s, ITALO DISCO, EURODANCE, ROCK, JAZZ,
- dolne pole informacji pokazujące aktualnie wybrane kryteria wyszukiwania,
- stronicowanie wyników, maksymalnie 99 zaakceptowanych stacji na stronę,
- buforowanie do 30 stron wyników w **PSRAM** (limit 1 MiB zapisanych rekordów),
- automatyczne czyszczenie starych list wyników w celu odzyskiwania pamięci,
- automatyczne odzyskiwanie zasobów, zatrzymanie i wznowienie tej samej stacji w razie potrzeby,
- lista **ULUBIONYCH** dla zapisanych stacji,
- odtwarzanie wybranej stacji na głównym ekranie,
- pobieranie metadanych wykonawcy i tytułu, gdy są dostępne w strumieniu,
- dopasowywanie i pobieranie okładek utworów,
- dopasowanie Artwork, oddzielny cache microSD i ochrona zasobów,
- wielokrotnie wykorzystywane stosy API, dekodera, sieci audio i Artwork w PSRAM (łącznie 52 KiB),
- adaptacyjne porcje API 33/20 rekordów oraz awaryjne 10 rekordów przy zatrzymanym audio,
- osobny ekran **DIAGNOSTYKA** podobny koncepcyjnie do rozwiązania w OpenFM,
- stereofoniczne mierniki RMS i Peak Hold na głównym ekranie odtwarzania,
- pogodynka i kalendarz na ekranie głównym,
- ochrona zasobów DMA i kontrola użycia pamięci wewnętrznej oraz PSRAM,
- obsługa powrotu z wyszukiwarki do ekranu odtwarzania bez naruszania innych aplikacji systemu.

### Zasada działania wyszukiwarki

Wyszukiwarka korzysta z katalogu **Radio Browser** dostępnego publicznie przez Internet. Aplikacja wysyła zapytania API z zadanymi kryteriami i odbiera uporządkowaną listę stacji spełniających warunki użytkownika. Po stronie urządzenia wyniki są przetwarzane, prezentowane stronicowo i częściowo buforowane w pamięci **PSRAM**, aby ograniczyć zużycie pamięci wewnętrznej i poprawić płynność działania.

---

## Szczegóły działania i algorytmy

Poniższe schematy Mermaid przedstawiają bieżącą architekturę logiczną oraz przebieg operacji. GitHub renderuje je bez dodatkowych plików graficznych. Diagramy nie przedstawiają dokładnego harmonogramu zadań FreeRTOS.

### Architektura OpenFM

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

#### Integracja z ESP-Brookesia

Klasa `OpenFM` dziedziczy po systemowej klasie aplikacji i jest rejestrowana przez `ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR`. Dzięki temu launcher odnajduje ją podczas inicjalizacji rejestru aplikacji. Komponent jest linkowany z opcją `WHOLE_ARCHIVE`, aby zachować mechanizm automatycznej rejestracji.

Interfejs LVGL jest podzielony na dwa panele. Lewy przełącza się między odtwarzaniem, przewijaną listą stacji i rozszerzoną diagnostyką. Prawy zachowuje pole numeru, klawiaturę (49% wysokości), sterowanie i zegar; znajduje się przycisk DIAGNOSTYKA nad LISTA STACJI. Numer wpisany przez użytkownika jest pozycją katalogu, a nie identyfikatorem OFM. Pozycja 1 odpowiada kanałowi OFM168.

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

##### Zegar cyfrowy

Zegar jest stale widoczny w prawym dolnym rogu niezależnie od widoku lewego panelu. Obszar LVGL Canvas ma 180 × 36 px (RGB565), cyfry są skalowane do wysokości około 32 px z bitmap czcionki `DS_DIGII35pt7b` zapisanych w `OpenFmClockDigits.hpp`. Kolor `#00FFFF`, czarne tło, format 24-godzinny HH:MM:SS. Obraz zmienia się tylko przy zmianie sekundy. Czas pochodzi z zegara systemowego; aplikacja oblicza polską strefę CET/CEST bez zmiany globalnej strefy Brookesia. Przed synchronizacją czasu wyświetla `--:--:--`.

#### Połączenie sieciowe i HLS

Aplikacja wykorzystuje istniejące połączenie Wi-Fi ESP-Brookesia. ESP32-P4 komunikuje się z koprocesorem ESP32-C6 przez SDIO za pośrednictwem ESP Hosted i ESP Wi-Fi Remote.

Silnik pobiera adres transmisji z usługi OpenFM, odczytując odpowiedź JSON zawierającą adres playlisty z tokenem. Następnie analizuje playlistę główną HLS (`.m3u8`), wybiera pierwszy dostępny wariant lub wykorzystuje bezpośrednią playlistę mediów. Rozwiązuje względne adresy URL i pobiera segmenty MPEG-TS.

Do komunikacji służy `esp_http_client`, z weryfikacją certyfikatów TLS przez `esp_crt_bundle`. Parser playlisty wykorzystuje `EXT-X-MEDIA-SEQUENCE` do identyfikacji kolejnych segmentów oraz `EXTINF` do określenia ich czasu trwania. Wygasłe segmenty (HTTP 404/410) są pomijane, a lista transmisji jest odświeżana. Przy kolejnych niepowodzeniach silnik podejmuje próbę ponownego uzyskania adresu transmisji; liczba prób jest ograniczona.

Obecna implementacja jest przeznaczona dla nieszyfrowanego MPEG-TS przesyłanego przez HTTPS. Nie obsługuje playlist z `EXT-X-KEY` ani `EXT-X-MAP` (m.in. fMP4). Nie implementuje adaptacyjnego wyboru wariantu według przepustowości.

#### Buforowanie i współbieżność FreeRTOS



Silnik wykorzystuje architekturę producent–konsument:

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

#### Dekodowanie audio i wyjście I²S

Wykorzystano bibliotekę Espressif `esp_audio_codec` i interfejs `esp_audio_simple_dec`. Dekoder pracuje w trybie `ESP_AUDIO_SIMPLE_DEC_TYPE_TS` z włączonym `aac_plus_enable`. Strumień MPEG-TS jest demultipleksowany i dekodowany do próbek PCM. Dekoder zwraca liczbę zużytych bajtów wejściowych i rozmiar danych wyjściowych.

Parametry wyjściowe są odczytywane przez `esp_audio_simple_dec_get_info()`. Aktualny silnik przekazuje próbki do dedykowanego kontrolera I²S0 przez `i2s_channel_write()`. I²S0 pracuje jako master TX w standardzie Philips I²S, stereo 16 bitów, z częstotliwością wynikającą z formatu dekodera. Przy zmianie próbkowania tor jest konfigurowany ponownie. Próbki mono są powielane na oba kanały; dane 32-bitowe są przeliczane do 16-bitowego wyjścia.

Głośność jest pobierana z systemowego `board_codec_volume_get()` i ustawiana przez `board_codec_volume_set()`. W torze PCM5102A stosowana jest programowa regulacja amplitudy o charakterystyce kwadratowej, obliczenia ze wzmocnieniem Q16, krótka rampa zmian głośności i kwantyzacja do 16 bitów. MUTE wymusza próbki zerowe bez zmiany nastawy głośności. Bufor DMA: 8 deskryptorów × 256 ramek stereo.

#### Metadane wykonawcy i tytułu

Parser został zaadaptowany z projektu ESP32-S3 do natywnego C++. Analizuje dane MPEG-TS przekazywane w miarę ich zużywania przez dekoder, aby informacje były związane z aktualnie odtwarzanym materiałem, a nie z segmentami pobranymi z wyprzedzeniem.

1. Synchronizacja pakietów MPEG-TS o długości 188 bajtów.
2. Odczyt PAT i ustalenie PID tablicy PMT.
3. Analiza PMT i identyfikacja strumienia metadanych `stream_type = 0x15`.
4. Analiza danych PES i składanie tagów ID3 z kolejnych fragmentów.
5. Odczyt ramek ID3v2.3/v2.4: `TPE1` (wykonawca), `TIT2` (tytuł).
6. Konwersja obsługiwanych kodowań tekstu do UTF-8 i publikacja aktualnych metadanych.
7. Odczyt spójnej kopii danych przez UI oraz aktualizacja po zmianie wersji metadanych.

Parser obsługuje m.in. UTF-8 i UTF-16 oraz rozdzielanie wykonawcy i tytułu w typowym zapisie „Wykonawca - Tytuł”. Tagi z rozszerzonym nagłówkiem lub unsynchronizacją są pomijane. Dostępność i poprawność informacji zależą od metadanych nadawcy.

#### Parametry techniczne audio i segmentów HLS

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

#### Rozszerzony ekran diagnostyki

Sześć grup: HLS i sieć; kolejka i stabilność; PCM/I²S; parser ID3; pamięć i stosy FreeRTOS; czas pracy, sesji, PCM i startu. Dodatkowo liczniki Artwork T/A/SD/E. Przełączanie przyciskiem DIAGNOSTYKA nie zatrzymuje odtwarzania. Prawy panel pozostaje dostępny do sterowania stacją i głośnością.

#### Mierniki RMS i Peak Hold

| Parametr | Wartość |
| --- | --- |
| Główny pasek L/R | RMS, 150 ms (3 × 50 ms) |
| Biały znacznik | Peak Hold 750 ms, opadanie 24 dB/s |
| Skala | −40…+10 dB, względna: 0 dB = −10 dBFS |
| Segmenty | 40 na kanał, 1,25 dB/segment |
| Odświeżanie | 50 ms |
| Pomiar | PCM przed regulacją głośności i MUTE |

Kolorowy pasek przedstawia energię sygnału, biały znacznik zapamiętany szczyt. Nie jest to analogowy VU meter ani analizator FFT. Przesunięcie skali o +10 dB nie zmienia amplitudy audio. Log `[LEVEL]` zawiera rzeczywiste wartości RMS150, PEAK150 w dBFS i CREST w dB, mierzone w tym samym oknie. Crest Factor to różnica Peak−RMS; odległość znacznika Peak Hold od paska nie musi jej dokładnie odpowiadać. Przy 48 kHz okno zawiera 7200 ramek.

#### Okładki OpenFM – Artwork

Mechanizm zaadaptowano z InternetRadio, lecz działa w osobnym module. Wyszukiwanie iTunes PL/DE/US, dopasowanie utworu lub zastępcze wykonawcy, JPEG 100 × 100 skalowany do RGB565 128 × 128. Cache skompresowanych JPEG na zamontowanej microSD: `/sdcard/ofm_artwork`, 16 utworów + 16 wykonawców. OpenFM samodzielnie nie montuje karty. Brak okładki lub SD nie blokuje audio.

| Warunek Artwork Guard | Wartość |
| --- | --- |
| Kolejka HLS | min. 2 segmenty, zgodność liczników |
| Rezerwa | min. 8 s znanego EXTINF |
| Wiek sesji PCM | min. 3 s |
| Wolna RAM / największy blok | 64 / 16 KiB (dodatkowa rezerwa przy uruchamianiu zadania) |
| Wolna DMA / największy blok | 32 / 16 KiB (dodatkowa rezerwa przy uruchamianiu zadania) |
| Retry przy zajętym HTTP / za małej rezerwie | 1 / 2 s |

Zachowanie adresu dopasowanego JPEG umożliwia wznowienie bez ponownego wyszukiwania (`JPEG deferred`, `RESUME JPEG`). TLS PSRAM i programowy AES pozostają bez zmian. Guard sprawdza warunki przed operacją; nie gwarantuje wyłączności HTTPS ani braku mikroprzerw.

### Architektura SD Audio Player

Samodzielny komponent C++ w ESP-IDF, niezależny od fabrycznego MusicPlayera. Interfejs zachowuje wspólny styl klawiatury, zegara i suwaka głośności.

#### Funkcje i nawigacja

- Katalog główny i podfoldery karty SD; naturalne sortowanie nazw (np. 2 przed 10), pomijanie katalogów systemowych i ukrytych wpisów.
- Lista folderów i plików: ciągłe przewijanie dotykowe LVGL z bezwładnością, automatycznym paskiem przewijania i zaznaczeniem; wybór dotykiem, numerem lub strzałkami. OK na folderze otwiera listę plików; OK na pliku rozpoczyna odtwarzanie.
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

#### Metadane, formaty i parametry audio

| Format | Metadane / ustalanie czasu |
| --- | --- |
| MP3 | ID3v2.3/v2.4, uzupełnianie ID3v1; Xing/Info/VBRI lub oszacowanie na podstawie maks. 64 ramek |
| FLAC | Vorbis Comments (wykonawca, tytuł, album, rok), STREAMINFO (liczba próbek i częstotliwość) |
| WAV | Nagłówki RIFF/WAV, przede wszystkim nieskompresowany PCM |
| AAC | Surowy AAC ADTS, oszacowanie czasu na podstawie maks. 64 ramek |

Dekodery wymienionych formatów są zaimplementowane w kodzie z użyciem `esp_audio_simple_dec`; pełna macierz zgodności formatów i wariantów plików wymaga testów sprzętowych. M4A, ALAC, OGG i inne kontenery nie są deklarowane jako obsługiwane w tym wydaniu. Brak tytułu skutkuje wykorzystaniem nazwy pliku. Nietypowe tagi mogą zostać pominięte.

Odtwarzacz wykorzystuje poprawną wartość bitrate zwróconą przez dekoder, a w razie jej braku oblicza średnią z rozmiaru danych i długości utworu. Zero nie nadpisuje poprawnej wartości; brak danych sygnalizuje `--`. Dla VBR bez nagłówka czasu wynik jest przybliżony. Czas odtwarzania jest liczony dla pojedynczego utworu, nie całego folderu; pauza nie zwiększa licznika. Po EOF wyświetlany jest faktyczny czas.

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

Druga linia zawiera osobne pola PLIK i FOLDER w stylu Hi-Fi: aktualne numery w Montserrat 26 (cyjan `#00FFFF` i róż `#FF69B4`), liczby całkowite w Montserrat 16, kolor `#A0B4C5`. Interfejs rozdziela czas bieżący i całkowity nad paskiem postępu, z krótszym suwakiem głośności i procentem po prawej. Parametry audio są w magencie, status w pomarańczowym, zegar w cyjanie. Polskie znaki diakrytyczne są zamieniane na odpowiedniki ASCII wyłącznie w GUI; rzeczywiste ścieżki UTF-8 na karcie pozostają bez zmian.

#### Karta SD i konfiguracja FATFS

Karta FAT32 jest montowana przez istniejący BSP (`board_sdcard_mount()`, `/sdcard`). Skanowanie obejmuje podfoldery do głębokości 8; limity katalogu to 512 folderów, 4096 plików na folder i 20000 łącznie. Pierwsze skanowanie dużej karty może chwilowo blokować interfejs. Aplikacja nie zapisuje plików na karcie; przed wymianą karty zamknij odtwarzacz i wyłącz moduł. Używaj kopii danych, ponieważ ewentualne formatowanie zależy od konfiguracji BSP.

Długie nazwy plików wymagają obsługi LFN i UTF-8. W `idf.py menuconfig` → Component config → FAT Filesystem support sprawdź:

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

#### Silnik audio i współpraca z pozostałymi aplikacjami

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

Worker odczytuje plik porcjami 32 KiB w PSRAM, dekoduje i przesyła PCM do I²S0. DAC pracuje z częstotliwością wynikającą z pliku, bez wymuszania 48 kHz. Wyjście ma obecnie 16 bitów; próbki 24/32 bit są przeliczane, więc nie jest to tor bit-perfect dla materiału Hi-Res. Obsługiwane są mono i stereo. Limit pliku wynika m.in. z zakresu `fseek`/`ftell` (około 2 GiB). W trakcie pauzy do aktywnego DAC są przekazywane zera.  Aplikacje należy przełączać przez EXIT; jednoczesne odtwarzanie nie jest przewidziane.

### Architektura InternetRadio

InternetRadio wykorzystuje własne banki stacji i nie jest związane z jednym dostawcą transmisji. Niezależny bufor PCM, osobne zadanie I²S, automatyczne pobieranie okładek i wirtualizacja listy stacji ograniczają wpływ GUI i HTTPS na odtwarzanie. Wspólny silnik audio jest również używany przez RadioBrowser, z odrębną polityką stosów.

#### Banki i sterowanie

- 18 banków, do 99 poprawnych pozycji w każdym (maksymalnie 1782 miejsca, nie gwarantowana liczba aktywnych stacji).
- Podstawowe źródło: [ESP32_stream](https://github.com/sarunia/ESP32_stream), pliki `radio_v2_bank_01` … `radio_v2_bank_18` z gałęzi `main`. Awaryjnie `/sdcard/bank01.txt` … `/sdcard/bank18.txt` na microSD.
- Format: nazwa stacji i URL HTTP/HTTPS w jednym wierszu. Puste, komentarze i niepoprawne wpisy są pomijane. Końcowe oznaczenia `Bank X Stacja Y` usuwane są z prezentowanej nazwy. Adres strumienia pozostaje bez zmian.
- Banki buforowane w RAM w bieżącej sesji aplikacji: pierwszy odczyt banku z GitHuba, awaryjnie SD, kolejne wybory z RAM. Zmiana stacji nie pobiera ponownie banku. Ponowne otwarcie aplikacji umożliwia pobranie aktualnej listy. NVS `inet_radio` przechowuje ostatni bank i pozycje dla poszczególnych banków. Karta SD nie jest nadpisywana.
- Dwa pola Hi-Fi w drugiej linii: STACJA (cyjan), BANK (róż), wartości bieżące Montserrat 26, sumy Montserrat 16. Długie nazwy i metadane przewijają się poziomo.
- Lista stacji wykorzystuje ciągłe przewijanie LVGL, bezwładność, automatyczny pasek i przewijanie do zaznaczonej pozycji. Pula 15 wielokrotnie używanych wierszy zastępuje tworzenie do 99 osobnych obiektów.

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

#### Lista ulubionych

[![InternetRadio – lista ulubionych i przyciski zarządzania](pictures/20261212_130316.jpg)](pictures/20261212_130316.jpg)

Fotografia listy ulubionych. Kliknięcie otwiera zdjęcie w pełnej rozdzielczości.

Ulubione tworzą jeden osobisty bank **F**, niezależny od 18 zwykłych banków. Można mieszać stacje ze wszystkich banków, zarówno pobranych z GitHuba, jak i wczytanych z microSD. Lista mieści do 99 pozycji (z uwzględnieniem limitu rozmiaru danych). Przycisk **F+** dodaje aktualną stację na pierwszą wolną pozycję na końcu listy, bez restartu transmisji. Identyczny URL nie może zostać dodany ponownie. Przechowywana jest nazwa i pełny oryginalny URL, nie numer pozycji w banku ani tymczasowy adres po przekierowaniu. Zmiana kolejności banków na GitHubie nie zmienia ulubionych; zmiana adresu źródłowego nie aktualizuje ich automatycznie.

##### Obsługa listy i interfejs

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

W prawym panelu F+ znajduje się pod B+, a LISTA ULUBIONYCH nad LISTA STACJI. Oba przyciski list mają wysokość 48 px; klawiatura zachowuje 49% wysokości panelu. Elementy ulubionych wyróżniono złotym `#FFD700`. Wspólna pula 15 wierszy LVGL obsługuje obie listy.

##### Automatyczne wygaszanie i anulowanie wyboru

- Komunikaty ulubionych, m.in. `Dodano do ulubionych`, `Stacja juz w ulubionych`, `Zapisano kolejnosc` i błędy zapisu NVS, znikają po 15 s. Nowy komunikat restartuje odliczanie.
- Jeżeli wybór B−/B+ nie zostanie zatwierdzony OK przez 15 s, przywracany jest widok odtwarzania i numer aktualnej stacji (także w banku F), bez zmiany transmisji. Kolejne naciśnięcie B−/B+ restartuje odliczanie.
Dwa niezależne liczniki korzystają z timera LVGL 250 ms, bez osobnych zadań FreeRTOS.

##### Trwały zapis NVS

| Parametr | Wartość |
| --- | --- |
| Namespace / klucz | `inet_favorites` / `list` |
| Format | Binarny blob `FAV`, wersja 1, liczba pozycji i pary nazwa/URL |
| Limity | 99 pozycji, nazwa 512 B, URL 4096 B, blob 128 KiB |
| Zapis | Automatyczny po dodaniu, usunięciu lub zmianie kolejności, `nvs_set_blob` + `nvs_commit` |
| Odczyt | Podczas otwierania aplikacji, z walidacją danych |

Zmiany listy są przyjmowane po udanym zapisie; niepoprawne dane NVS blokują zapis zamiast nadpisywać istniejącą listę. Karta SD nie jest potrzebna do przechowywania ulubionych. Zwykłe `app-flash` pozostawia partycję NVS, natomiast pełny zapis Flash lub jej wymazanie może usunąć ulubione. Nie należy publikować kopii NVS ani prywatnych adresów URL. Zapis jest synchroniczny; jego wpływ na odsłuch warto nadal obserwować.

#### Formaty transmisji i architektura

| Format | Stan implementacji |
| --- | --- |
| MP3, AAC/HE-AAC (ADTS) | Bezpośrednie strumienie HTTP/HTTPS |
| FLAC | Natywny strumień; zgodność zależy od dekodera i parametrów |
| Ogg FLAC | Rozpakowanie Ogg do natywnego FLAC, potwierdzony odsłuch 44,1 i 48 kHz |
| M3U, PLS | Rozwiązywanie adresów, również względnych i zagnieżdżonych; serwery alternatywne |
| HLS / M3U8 | Nieobsługiwane w InternetRadio; OpenFM posiada osobny silnik HLS |
| Ogg Vorbis / Opus | Rozpoznawanie kodeka na podstawie nagłówka BOS i dekodowanie przez ESP Audio Codec 2.6.2 |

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

InternetRadio wywołuje `radio_engine::start()` i zachowuje stosy zadań audio w pamięci wewnętrznej. RadioBrowser wybiera wariant ze stosami zewnętrznymi.

Producent `inet_radio_net` pobiera dane i usuwa bloki ICY, konsument `inet_radio` dekoduje próbki, a niezależne zadanie `inet_radio_i2s` przekazuje PCM do DAC. Oba bufory danych znajdują się w PSRAM. Przy zmianie stacji i ponownym połączeniu tor jest inicjalizowany od nowa.

| Parametr | InternetRadio |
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

#### Ogg FLAC i playlisty

Parser `RadioOggFlac.hpp` składa pakiety ze stron Ogg, rozpoznaje mapowanie FLAC 1.0, przekazuje STREAMINFO oraz ramki do dekodera. Obsługuje start transmisji live z przeskokiem numeru strony, nieznaną liczbę nagłówków i metadane. Kontrola ciągłości właściwego audio pozostaje aktywna. `RadioOggProbe.hpp` rozróżnia Ogg FLAC, Vorbis i Opus; Vorbis/Opus są przekazywane do odpowiedniego dekodera Espressif.

`RadioPlaylist.hpp` rozpoznaje M3U/PLS na podstawie MIME, URL lub treści, rozwiązuje adresy względne, usuwa powtórzenia i ogranicza zagnieżdżenie do czterech poziomów. HLS jest rozpoznawane i odrzucane, a nie interpretowane jako zwykła lista serwerów. Silnik ręcznie obsługuje przekierowania HTTP/HTTPS, również HTTPS → HTTP; dla połączeń HTTPS zachowuje weryfikację certyfikatów. Przejście na HTTP oznacza brak szyfrowania transmisji. Limit sześciu prób w pętli przekierowań i 24 odwiedzonych adresów ogranicza zapętlenie. Playlisty są ograniczone do 32 KiB.

#### Auto Recovery i adaptacyjne buforowanie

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

#### Okładki albumów – Artwork

- Źródło: Apple iTunes Search API (HTTPS), wyszukiwanie wykonawcy i tytułu w katalogach PL, DE i US. Nie wymaga klucza API.
- Normalizacja znaków diakrytycznych, współwykonawców, dopisków wersji oraz ostrożne dopasowanie różnic w pisowni. Preferowane jest dopasowanie utworu; w razie braku wyniku możliwa jest okładka wykonawcy.
- Pobranie JPEG z domeny `mzstatic.com`: 100 × 100 px, dekodowanie i skalowanie do 128 × 128 px RGB565 (32 KiB). Bufory odpowiedzi JSON i JPEG w PSRAM, limity odpowiednio 96 i 128 KiB.
- Trwały cache SD: 16 pozycji utworów i 16 pozycji wykonawców; oddzielne klucze, cache negatywny dla nieudanych wyszukiwań. Na karcie zapisywany jest skompresowany JPEG z nagłówkiem i kluczem identyfikacyjnym, a nie bitmapa RGB565. Po odczycie JPEG jest ponownie dekodowany do 128 × 128 px RGB565. Dane pozostają po wyłączeniu zasilania; ograniczona liczba slotów oznacza możliwość zastępowania starszych wpisów.
- TLS Guard ogranicza dodatkowe połączenia HTTPS na podstawie dostępnej pamięci, największych bloków, wieku sesji i zapasu audio. Przy znanym bitrate Artwork wymaga co najmniej 120 ms PCM i 1000 ms łącznego szacowanego zapasu sieciowego i PCM; nie wymaga już sztywnego zapełnienia bufora sieciowego 25%. Przy nieznanym bitrate pozostaje ostrożniejszy próg.
- Gdy warunki nie są spełnione, wyszukiwanie jest odraczane; poprzednia okładka może pozostać widoczna. Okładka rezerwowa nie musi przedstawiać właściwego wydania utworu.

#### Diagnostyka ekranowa

Cztery istniejące wiersze diagnostyczne (wartości poglądowe; kolejność pól zgodna z funkcjami diagnostycznymi):

```text
URL: https://example.org/stream
BUF 244/512K 47% | HTTP 200 | R:0 | P:0 | PCM:0
MIN/SR: 9/9% | RX: 192 kb/s | PCM: 496 ms | MIN: 420 ms | PRE: 10% | SUM: 2.71s
SESJA: 00:04:32 | ART: 8/10 T:5 A:1 SD:2 E:0 | PL 100% 2.8s | AVG: 4.2s
```

Czas AUDIO występuje w logu UART. Wiersze diagnostyczne wykorzystują Montserrat 16, kolorowanie LVGL i pomiar szerokości glifów; w razie potrzeby skracane są odstępy, jednostki i statusy. Długie URL: początek nieruchomy 2 s, przewijanie 25 px/s, pauza końcowa 3 s i powrót na początek.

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

##### Dynamiczne kolory buforów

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

##### Liczniki Artwork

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

Punktacja 100% nie gwarantuje zgodności konkretnego wydania albumu. Status może być skrócony, aby zmieścić wszystkie pola.


#### Pamięć TLS i stabilność SDIO

Sterownik ESP-Hosted wymaga odpowiedniego zapasu pamięci INTERNAL/DMA/8BIT, również bloków wyrównanych do 64 B. Dynamiczne alokacje mbedTLS są kierowane do PSRAM w celu ograniczenia konkurencji o pamięć wewnętrzną. Konfiguracja pozostawia programowy AES, sprzętowy MPI/SHA, rezerwę 4096 B i SDIO 4-bit/40 MHz, kolejki 20/20 oraz MEMPOOL.

```ini
CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y
# CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC is not set
# CONFIG_MBEDTLS_HARDWARE_AES is not set
CONFIG_MBEDTLS_HARDWARE_MPI=y
CONFIG_MBEDTLS_HARDWARE_SHA=y
CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=0
CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=4096
```

Konfiguracja dotyczy całego firmware. Dane TLS mogą trafiać do zewnętrznej pamięci, co należy uwzględnić przy ocenie bezpieczeństwa urządzenia.

#### Pogoda i kalendarz

Pogodynka OpenWeatherMap dla Piły: temperatura, opis i ikona, rotacyjne informacje o ciśnieniu, wilgotności, temperaturze odczuwalnej, wietrze, porywach, wschodzie i zachodzie słońca. Pobieranie HTTPS co 10 minut; rotacja co 10 s. Aby włączyć pogodę, zapisz własny klucz API w jednej linii pliku `weather_key.txt` w katalogu głównym microSD. Nie publikuj go. Bez klucza radio nadal działa.

Kalendarz pobiera informacje z [Kalendarza Świąt](https://www.kalendarzswiat.pl/dzisiaj) co godzinę. Lokalna data, dzień roku, tydzień ISO i liczba dni do końca roku pochodzą z czasu systemowego; dane dodatkowe obejmują imieniny, święta, informacje astronomiczne, przysłowie i cytat, zależnie od dostępności strony. Dane astronomiczne z kalendarza dotyczą Warszawy, pogodowe Piły. Parser HTML oczyszcza znaczniki, encje i zbędne odstępy. Zmiana struktury witryny może ograniczyć dostępność informacji.

Kalendarz wykorzystuje pełną szerokość lewego panelu na tekst. Pauza początkowa 1 s, przewijanie 35 px/s do końca, pauza końcowa 3 s i następna informacja. Krótkie wpisy pozostają widoczne około 4 s. Zegar i data używają CET/CEST.

### Architektura RadioBrowser

RadioBrowser jest samodzielnym klientem publicznego katalogu [Radio Browser](https://www.radio-browser.info/). Nie jest ograniczony do gotowych banków ani do jednego nadawcy. Katalog dostarcza metadane stacji i adresy strumieni; właściwe audio jest pobierane bezpośrednio od nadawcy. Klient nie wymaga konta ani klucza API. Wspólny silnik `RadioEngine` odpowiada za odtwarzanie, a moduły `BrowserApi`, `BrowserArtwork`, `BrowserPageHistory` i `BrowserFavorites` za funkcje specyficzne dla wyszukiwarki.

```mermaid
flowchart TD
    UI[RadioBrowser / LVGL 1024 x 600] --> FORM[Formularz i 11 presetów]
    FORM --> QUERY[Walidacja Query i rzeczywisty offset]
    QUERY --> CACHE{Strona w cache PSRAM?}
    CACHE -->|Tak| LIST[Wyniki / maks. 99 stacji]
    CACHE -->|Nie| GUARD[Kontrola RAM / DMA / PCM]
    GUARD --> API[BrowserApi / zadanie PSRAM]
    API --> WEB[Radio Browser REST API / HTTPS]
    WEB --> JSON[JSON / filtracja rekordów]
    JSON --> LIST
    JSON --> HIST[PageHistory / PSRAM]
    HIST --> CACHE
    LIST --> SEL[Wybór stacji / niezależna kopia]
    FAV[Ulubione / NVS] <--> UI
    FAV --> SEL
    SEL --> ENG[RadioEngine / dekoder i sieć w PSRAM]
    ENG --> PCM[PCM 256 KiB / PSRAM]
    PCM --> TX[I2S0 / stos INTERNAL]
    TX --> DAC[PCM5102A / stereo]
    PCM --> METER[RMS / Peak Hold]
    METER --> UI
    ENG --> META[ICY / FLAC / Ogg]
    META --> ART[BrowserArtwork / PSRAM / cache SD]
    ART --> ITUNES[iTunes Search API]
    ITUNES --> ART
    ART --> UI
    ENG --> DIAG[Diagnostyka audio i pamięci]
    API --> DIAG
    DIAG --> UI
```

#### 1. Obsługa interfejsu i wybór źródła

Aplikacja otwiera widok odtwarzacza, a użytkownik wybiera **SZUKAJ** lub **LISTA ULUBIONYCH**. Lewy panel zawiera informacje o stacji, metadane, okładkę, wskaźniki i pogodę oraz kalendarz; może zostać przełączony na listę lub diagnostykę. Prawy panel zawiera klawiaturę numeryczną i funkcje sterowania. Formularz wyszukiwania jest pełnoekranowy, z klawiaturą ekranową tworzoną na żądanie. Po zakończeniu używania formularza jego obiekty GUI są usuwane, a zatwierdzone kryteria pozostają w pamięci sesji.

| Element | Działanie |
| --- | --- |
| SZUKAJ (na odtwarzaczu) | Otwiera formularz, nie rozpoczyna jeszcze połączenia API |
| SZUKAJ (na formularzu) | Waliduje i zatwierdza kryteria, pobiera pierwszą stronę |
| WYCZYSC | Przywraca domyślne kryteria; nie jest automatycznym wyszukiwaniem |
| POWROT DO RADIA | Opuszcza formularz, anuluje oczekujące wyszukiwanie, wraca do odtwarzacza |
| LISTA STACJI / ODTWARZANIE / INFO | Przełącza wyniki i ekran informacji |
| Cyfry, góra/dół, dotyk | Wybór pozycji na liście |
| OK | Zatwierdzenie wyboru i uruchomienie stacji |
| C | Anulowanie wyboru |
| Strzałki lewo/prawo | Poprzednia / następna stacja |
| F+ | Dodaje zaznaczoną lub aktywną stację do ulubionych |
| LISTA ULUBIONYCH | Otwiera listę niezależną od aktualnych wyników |
| DIAGNOSTYKA | Przełącza lewy panel bez restartowania transmisji |
| PLAY/PAUSE | Zatrzymuje lub ponownie uruchamia transmisję na żywo; bez timeshiftu |
| MUTE | Wycisza cyfrowo bez zmiany nastawy suwaka |
| EXIT | Zatrzymuje audio, anuluje operacje i wraca do pulpitu |

Lista korzysta z puli 15 wielokrotnie używanych wierszy LVGL. Pojedyncza strona może zawierać 99 stacji, ale nie wymaga tworzenia 99 widżetów. Kraj aktywnej stacji oraz oznaczenie WYN/F wskazują źródło wyboru. Zmiana listy wyników nie unieważnia niezależnej kopii odtwarzanej stacji.

#### 2. Kryteria i prefiltry

| Prefiltr | Kryterium | Sortowanie |
| --- | --- | --- |
| TOP | Brak dodatkowego ograniczenia | Popularność (`clickcount`) malejąco |
| POLSKA | Kraj PL | Popularność |
| HI-FI | Minimum 320 kb/s | Bitrate malejąco |
| FLAC | Kodek FLAC | Bitrate malejąco |
| TRENDY | Brak dodatkowego ograniczenia | `clicktrend` malejąco |
| 80s | Tag `80s` | Popularność |
| 90s | Tag `90s` | Popularność |
| ITALO DISCO | Tag `italo disco` | Popularność |
| EURODANCE | Tag `eurodance` | Popularność |
| ROCK | Tag `rock` | Popularność |
| JAZZ | Tag `jazz` | Popularność |

Wybór presetu ustawia cały zestaw kryteriów, a nie tylko jedno pole. Każdy preset domyślnie pozostawia włączone sprawdzanie stacji. Po ręcznej modyfikacji formularz rozpoznaje filtr jako WLASNY, jeżeli nie odpowiada dokładnie żadnemu presetowi. Dolne pole INFO prezentuje aktualne kryteria przed zatwierdzeniem. Popularność nie jest oceną jakości dźwięku.

| Pole | Sposób działania |
| --- | --- |
| NAZWA | Tekst wyszukiwania nazwy stacji, maks. 128 B |
| GATUNEK | Tag nadawcy, maks. 96 B; lista 30 gotowych tagów albo ręczny wpis |
| KRAJ | Dwuliterowy kod ISO, np. PL, DE, GB, US; lista krajów i ręczne wprowadzenie |
| JĘZYK | Nazwa języka, np. `polish`, maks. 40 B |
| KODEK | Dowolny, MP3, AAC, AAC+, FLAC, OGG, VORBIS, OPUS |
| MIN / MAX | Dowolny albo wybrane wartości od 64 do 10 000 kb/s; minimum nie może przekraczać maksimum |
| SORT | Popularne, bitrate malejąco, nazwa A-Z, głosy, trendy |
| Tylko stacje sprawdzone przez API | Włączone domyślnie; wymagane `lastcheckok=1` |

Odznaczenie ostatniej opcji dopuszcza także stacje, dla których ostatni test katalogu nie był pozytywny. Nie wyłącza walidacji URL, filtracji kodeków, limitów bitrate, eliminacji duplikatów ani zabezpieczeń pamięci. Wyniki opierają się na danych społecznościowych i nie gwarantują aktualnej dostępności ani deklarowanej przepływności. Prefiltr HI-FI oznacza kryterium bitrate katalogu, a nie potwierdzoną jakość nagrania; fizyczne wyjście pozostaje 16-bitowe.

#### 3. REST API i algorytm pobierania wyników

Zapytanie wykorzystuje `/json/stations/search`, parametry `name`, `tag`, `countrycode`, `language`, `codec`, `bitrateMin`, `bitrateMax`, `order`, `reverse`, `hidebroken`, `limit` i `offset`. Pola tekstowe są kodowane procentowo. Przykład zapytania dla 80s:

```text
https://de1.api.radio-browser.info/json/stations/search?limit=33&offset=0&order=clickcount&reverse=true&hidebroken=true&tag=80s
```

Klient wykorzystuje trzy skonfigurowane serwery `de1`, `nl1` i `at1`, z możliwością ponowienia na innym serwerze. Weryfikacja certyfikatu HTTPS pozostaje aktywna. Brak zapisu statystyki CLICK jest świadomą cechą obecnej konfiguracji. Bufor odpowiedzi do 384 KiB jest jawnie przydzielany w PSRAM; parser analizuje tablicę JSON rekord po rekordzie za pomocą cJSON, zamiast budować pełne drzewo całej odpowiedzi. Każdy rekord przechodzi kontrolę adresu HTTP/HTTPS, UUID, nazwy, kraju, kodeka, HLS, ostatniego sprawdzenia, bitrate i duplikatów. Oryginalny URL jest zachowywany; poprawny `url_resolved` może służyć jako awaryjny adres przed pierwszym PCM. HLS jest odrzucany i pozostaje domeną osobnego silnika OpenFM.

```mermaid
flowchart TD
    START([SZUKAJ]) --> VALID{Kryteria poprawne?}
    VALID -->|Nie| ERR[Komunikat i pozostaw formularz]
    VALID -->|Tak| QUIET[Wstrzymaj Artwork / poczekaj na zasoby]
    QUIET --> BACKUP[Zapis poprzedniej strony w PSRAM i zwolnienie listy]
    BACKUP --> RES{Kontrola wstępna OK?}
    RES -->|Nie| REC[Kontrolowane odzyskiwanie zasobów]
    REC --> RES2{Ponowna kontrola OK?}
    RES2 -->|Nie| ROLLBACK[Przywróć poprzednią stronę / zgłoś błąd]
    RES2 -->|Tak| HTTP
    RES -->|Tak| HTTP[HTTPS: porcja 33 / 20 / 10]
    HTTP --> OK{Kompletna poprawna odpowiedź?}
    OK -->|Tak| FILTER[Waliduj rekordy / usuń niedozwolone i duplikaty]
    FILTER --> OFFSET[Przesuń offset o liczbę surowych rekordów]
    OFFSET --> NEXT{Brakuje do 99 i można pobrać dalej?}
    NEXT -->|Tak| HTTP
    NEXT -->|Nie| INSTALL[Zainstaluj stronę / zapisz cache]
    OK -->|Nie| RETRY{Dostępna bezpieczna próba lub częściowy wynik?}
    RETRY -->|Ponów| HTTP
    RETRY -->|Częściowy wynik| INSTALL
    RETRY -->|Brak wyniku| ROLLBACK
    INSTALL --> END([Pokaż wyniki])
    ROLLBACK --> END2([Pozostaw możliwość ponowienia])
```

Rzeczywisty offset jest liczony od liczby rekordów odebranych z API, nie od liczby rekordów zaakceptowanych. Dzięki temu odrzucenie np. dwóch pozycji HLS nie przesuwa błędnie kursora następnej strony. `>>` oznacza możliwość dalszego pobierania, a nie gwarancję pełnej kolejnej strony. Częściowy wynik może być prawidłowy po osiągnięciu końca katalogu, limitu czasu lub liczby porcji. Zmieniająca się baza zewnętrzna może mimo to powodować przesunięcia wyników między zapytaniami.

#### 4. Cache stron i przywracanie danych

| Parametr | Wartość |
| --- | --- |
| Maksymalna liczba zapamiętanych niepustych stron | 30 |
| Limit danych zapisanych w historii | 1 MiB |
| Lokalizacja zapisanych rekordów | PSRAM |
| Polityka usuwania najstarszych | LRU według ostatniego użycia |
| Jedna generacja wyszukiwania | Zestaw zatwierdzonych filtrów |
| Kopia awaryjna | Niezależna serializacja aktualnej strony |

Limit 1 MiB dotyczy zapisanych danych stron, nie wszystkich metadanych, aktywnego wektora ani chwilowych kopii. Cache obejmuje rekordy stacji, offset, następny offset, liczniki i status strony częściowej. Powrót do zapamiętanej strony nie wymaga HTTPS i nie zwiększa licznika udanych zapytań API. Gdy ponowne pobranie starszej strony zmienia kursory, późniejsze strony są unieważniane. Przed nowym zapytaniem po dopuszczeniu przez kontrolę zasobów czyszczona jest historia poprzedniego wyszukiwania. W razie błędu aktualna poprzednia strona wraca z kopii awaryjnej; usunięte starsze strony mogą wymagać ponownego pobrania. Po EXIT historia jest zwalniana; nie jest to trwała baza offline.

```mermaid
flowchart TD
    PAGE[Wybór strony] --> HIT{Cache: zgodny numer i offset?}
    HIT -->|Tak| LOAD[Odtwórz rekordy w RAM / aktualizuj LRU]
    LOAD --> DISPLAY[Pokaż stronę]
    HIT -->|Nie| SAVE[Zapis bieżącej strony jako kopii awaryjnej]
    SAVE --> RELEASE[Zwolnij poprzedni wektor i etykiety]
    RELEASE --> SEARCH[API po kontroli zasobów]
    SEARCH --> RESULT{Wynik do zainstalowania?}
    RESULT -->|Tak| STORE[Zapis w historii / LRU / limit 1 MiB]
    STORE --> DISPLAY
    RESULT -->|Nie| RESTORE[Przywróć kopię awaryjną]
    RESTORE --> DISPLAY
```

#### 5. Organizacja pamięci i zadań FreeRTOS

RadioBrowser używa `radio_engine::start_with_psram()`. Cztery statyczne, wielokrotnie używane zadania wykorzystują zewnętrzną pamięć na stosy. TCB pozostają w INTERNAL, a zadanie PCM/I²S oraz sprzętowe bufory DMA pozostają w pamięci wewnętrznej. Stosy zewnętrzne pozostają przydzielone w uśpionych zadaniach do restartu urządzenia; nie oznacza to przechowywania aktywnego połączenia, otwartego pliku lub buforów sesji. InternetRadio wywołuje zwykłe `start()` i zachowuje własną politykę INTERNAL. Nie zmieniono globalnie alokatora pozostałych aplikacji.

| Zadanie RadioBrowser | Stos | Lokalizacja |
| --- | ---: | --- |
| API | 8 KiB | PSRAM |
| Dekoder audio (`rb_decode`) | 24 KiB | PSRAM |
| Odbiór sieciowy (`rb_net`) | 12 KiB | PSRAM |
| Artwork (`rb_artwork`) | 8 KiB | PSRAM |
| PCM/I²S (`inet_radio_i2s`) | 4 KiB | INTERNAL |
| Łącznie stosy zewnętrzne | 52 KiB | PSRAM |

```mermaid
flowchart LR
    subgraph EXT[PSRAM 32 MiB]
        API[API stack 8 KiB]
        NET[Sieć audio stack 12 KiB]
        DEC[Dekoder stack 24 KiB]
        ART[Artwork stack 8 KiB]
        BUF[Strumień 512 KiB]
        PCM[PCM 256 KiB]
        HIST[Cache stron do 1 MiB]
        JSON[JSON do 384 KiB]
        TLS[Dynamiczne bufory TLS]
    end
    subgraph INT[RAM wewnętrzna]
        TCB[TCB i dane kontrolne]
        TX[Zadanie PCM / I2S 4 KiB]
        DMA[Bufory DMA / SDIO / I2S]
    end
    NET --> BUF --> DEC --> PCM --> TX --> DMA
    API --> JSON --> HIST
    API -. deskryptor .-> TCB
    NET -. deskryptor .-> TCB
    DEC -. deskryptor .-> TCB
    ART -. deskryptor .-> TCB
    DMA --> DAC[PCM5102A]
```

PSRAM przechowuje także zasoby graficzne, skompresowane odpowiedzi i dane pomocnicze. Nominalne 52 KiB stosów zewnętrznych nie jest gwarantowaną wartością odzyskanej DMA: rzeczywisty bilans zależy od narzutów, innych zadań, cache i fragmentacji. Warunki konfiguracji XIP i FreeRTOS podano w sekcji kompilacji. Przy braku odpowiedniej konfiguracji kod zachowuje tryb INTERNAL; awaryjny profil 10 rekordów nie jest wtedy dostępny. Nieudana alokacja wymaganego stosu zewnętrznego jest raportowana zamiast niejawnego zajęcia dużego stosu wewnętrznego.

#### 6. Adaptacyjny profil API i kontrola zasobów

Kontrola obejmuje oddzielnie wolną pamięć wewnętrzną, wolną DMA i największy ciągły blok obu typów. Duża całkowita ilość wolnych bajtów nie gwarantuje dostępności jednego odpowiednio dużego bloku. Progi są programową kontrolą dopuszczenia, nie fizyczną rezerwacją pamięci dla sterownika SDIO.

| Profil | Warunek doboru porcji | Rekordy / porcja |
| --- | --- | ---: |
| Normalny | DMA free ≥80 KiB i DMA largest ≥56 KiB | 33 |
| Oszczędny | Zasoby poniżej warunków profilu 33, ale wystarczające dla Guard | 20 |
| STOPPED FRAGMENTED | Audio zatrzymane, zewnętrzny stos API, DMA largest poniżej 48 KiB lub DMA free poniżej 72 KiB | 10 |

| Kontrola (stos API PSRAM) | Normalny / oszczędny | STOPPED FRAGMENTED |
| --- | ---: | ---: |
| RAM free przed startem | 81 KiB | 81 KiB |
| DMA free przed startem | 65 KiB | 65 KiB |
| RAM i DMA largest przed startem | 41 KiB | 33 KiB |
| RAM free w zadaniu | 80 KiB | 80 KiB |
| DMA free w zadaniu | 64 KiB | 64 KiB |
| RAM i DMA largest w zadaniu | 40 KiB | 32 KiB |
| Maks. porcji | 6 | 12 |
| Budżet rozpoczynania dalszych porcji | 6 s | 12 s |

Rezerwa startowa uwzględnia rzeczywistą wielkość TCB (typowo 1 KiB marginesu). Profil awaryjny zmniejsza jedynie wymaganie największego bloku; całkowite minima RAM i DMA pozostają bez zmian. Jest dostępny wyłącznie przy zatrzymanym audio. Podczas pracy normalnej możliwe jest przejście na profil 10 rekordów przy zatrzymanym audio i ponowienie niewykorzystanego offsetu; uruchomienie audio w profilu awaryjnym przerywa operację. Budżet dalszych porcji nie jest maksymalnym czasem całego wyszukiwania, ponieważ pojedyncze operacje HTTP i ponowienia mają własne limity.

| Parametr HTTPS | Wartość |
| --- | --- |
| Bufor RX / TX klienta | 2048 / 2048 B |
| Limit odpowiedzi JSON | 384 KiB |
| Timeout klienta | 3500 ms |
| Kontrola czasu odczytu odpowiedzi | 10 s (na granicach operacji) |
| Przerwa po kolejnych 4 KiB RX | Około 20 ms |
| Odstęp pomiędzy porcjami | 250 ms |
| Minimalna wolna PSRAM przy dopuszczeniu | 512 KiB |

Mutex wspólnych operacji pomocniczych HTTPS koordynuje API, Artwork, pogodę i kalendarz. Audio nie korzysta z tego mutexa, dlatego jego rezerwa jest kontrolowana niezależnie. Podczas muzyki wymagane jest PCM gotowe do wyjścia i co najmniej 300 ms zapasu PCM. Łączna szacowana rezerwa audio wynosi minimum 1200 ms dla zwykłych strumieni lub 2000 ms dla FLAC, próbkowania powyżej 96 kHz albo bitrate powyżej 2 Mb/s. Przy nieznanym bitrate wymagane jest co najmniej pół bufora sieciowego. Dodatkowo obowiązuje wspólny TLS Guard. Przy spadku PCM poniżej 120 ms lub naruszeniu progów pamięci operacja jest przerywana na granicy odczytu. Opóźnienia RX to ograniczenie tempa przetwarzania aplikacji, nie gwarantowana regulacja fizycznego transferu SDIO.

#### 7. Automatyczne odzyskiwanie zasobów

```mermaid
flowchart TD
    START[Żądanie wyszukania nowej strony] --> WAIT[Oczekuj na spokój zadań pomocniczych i pamięci]
    WAIT --> CHECK{Guard pozwala na API?}
    CHECK -->|Tak| SEARCH[Uruchom wyszukiwanie]
    CHECK -->|Nie, przed upływem limitu| WAIT
    CHECK -->|Nie, po ok. 5 s| PLAY{Audio gra i nie wykonano recovery?}
    PLAY -->|Tak| SNAP[Zachowaj kopię aktywnej stacji i zapytania]
    SNAP --> STOP[Zatrzymaj silnik audio]
    STOP --> QUIET[Oczekuj na zwolnienie zasobów]
    QUIET --> AGAIN{Ponowna kontrola zasobów}
    AGAIN -->|Dopuszczone| SEARCH
    AGAIN -->|Niedopuszczone po limicie| FAIL[Przywróć stronę / komunikat API]
    PLAY -->|Nie| FAIL
    SEARCH --> DONE[Wynik lub kontrolowany błąd / anulowanie]
    DONE --> RESUME{Zapamiętana sesja i brak ręcznego STOP / zmiany / EXIT?}
    FAIL --> RESUME
    RESUME -->|Tak| RESTART[Wznów tę samą stację na żywo]
    RESUME -->|Nie| END([Pozostań w bieżącym stanie])
    RESTART --> END
```

Mechanizm podejmuje jedną próbę awaryjnego odzyskania zasobów na zlecenie. Zachowuje oryginalne kryteria, numer strony, offset oraz niezależną kopię aktywnej stacji. Nie wykonuje restartu całego ESP32-P4. Jeżeli fragmentacja nadal uniemożliwia bezpieczne API, przywraca poprzednią stronę i zgłasza błąd. Wznowienie dotyczy aktualnej transmisji live, a nie dokładnego miejsca utworu. Ręczne zatrzymanie, wybór innej stacji lub wyjście anuluje automatyczne wznowienie.

#### 8. Silnik audio, metadane i miernik poziomu

RadioBrowser wykorzystuje opisany wcześniej wspólny silnik sieciowy: MP3, AAC/HE-AAC, FLAC, Ogg FLAC, Vorbis i Opus oraz rozwiązywanie M3U/PLS. Bufor strumienia ma 512 KiB, bufor PCM 256 KiB; start PCM następuje przy 120 ms, robocza rezerwa to około 500 ms. Początkowy prebuffer stratny 10%, bezstratny 25%; zwiększanie po niedoborach danych jest adaptacyjne. Wyjście I²S0 wykorzystuje stereo 16-bit i częstotliwość dekodera. Nie jest to tor bit-perfect dla materiału 24/32-bit. Nie gwarantuje zgodności ze wszystkimi wariantami kodeków i stacjami. Metadane są odczytywane ze strumienia i nie muszą odpowiadać informacjom statycznym z katalogu.

```mermaid
flowchart TD
    STREAM[HTTP / HTTPS / playlisty] --> NET[Sieć audio / ICY]
    NET --> RAW[Bufor strumienia 512 KiB PSRAM]
    RAW --> DEC[Dekoder ESP Audio Codec]
    DEC --> PB[Bufor PCM 256 KiB PSRAM]
    PB --> TAP[BrowserPcmTap / próbki PCM16]
    TAP --> VOL[Cyfrowa głośność / MUTE]
    VOL --> I2S[I2S0 stereo 16 bit / DMA]
    I2S --> DAC[PCM5102A]
    TAP --> RMS[3 okna po 50 ms / RMS150 / PEAK150]
    RMS --> UI[40 segmentów L/R / Peak Hold]
    NET --> META[Metadane ICY / FLAC / Ogg]
    META --> UI2[Wykonawca / tytuł / status]
    NET -->|Błąd lub EOF| REC[Auto Recovery / ponowienie oryginalnego URL]
    REC --> STREAM
```

`BrowserPcmTap` korzysta z opakowania `xStreamBufferReceive` przez linker (`--wrap`), ograniczając pomiar do zadania `inet_radio_i2s` i aktywnego RadioBrowser. Próbki nie są modyfikowane przez miernik. RMS jest obliczany z trzech przedziałów 50 ms. Skala względna −40…+10 dB, 40 segmentów na kanał; log `[LEVEL]` raportuje rzeczywiste wartości RMS i Peak w dBFS oraz Crest Factor w dB. Pomiar odbywa się przed zmianą głośności i MUTE. Nie jest to pomiar analogowego wyjścia DAC ani analizator FFT. W innych aplikacjach pomiar jest wyłączony.

#### 9. Artwork i metadane muzyczne

RadioBrowser korzysta z własnego modułu `BrowserArtwork`. Wstępnie odrzuca m.in. niepoprawne lub reklamowe metadane, adresy URL i slogany przypominające nazwę stacji. Normalizuje zapis wykonawcy i tytułu, dopiski wersji oraz współwykonawców. Najpierw wyszukuje dopasowanie utworu w katalogach iTunes PL, DE i US, a w razie braku dokładnego dopasowania może wykorzystać okładkę wykonawcy. JPEG jest dekodowany do RGB565 128 × 128 px, a pobrany skompresowany obraz jest przechowywany na karcie.

| Parametr | Wartość |
| --- | --- |
| Cache podstawowy | `/sdcard/rb_artwork` |
| Sloty utworów / wykonawców | 32 / 32 |
| Zgodność odczytu | Starszy wspólny cache `/sdcard/artwork`, tylko odczyt |
| Cache negatywny | 16 pozycji, do 30 min |
| Limit JPEG | 128 KiB |
| Stos zadania | 8 KiB PSRAM |
| Minimalny wiek sesji | 3 s |
| DMA free / largest przed startem | 64 / 48 KiB, z uwzględnieniem rezerwy zadania |
| DMA free / largest podczas HTTPS | 48 / 36 KiB, dodatkowo wspólny Guard |

```mermaid
flowchart TD
    META[Nowy wykonawca i tytuł] --> CLEAN{Metadane muzyczne?}
    CLEAN -->|Nie| CANCEL[Odrzuć / anuluj nieaktualną okładkę]
    CLEAN -->|Tak| GUARD{Sesja i zasoby gotowe?}
    GUARD -->|Nie| DEFER[Odrocz / zachowaj bitmapę]
    DEFER --> GUARD
    GUARD -->|Tak| CACHE{Dokładna okładka w cache SD?}
    CACHE -->|Tak| SHOW[Wyświetl 128 x 128]
    CACHE -->|Nie| LOOKUP[Szukaj iTunes / PL DE US]
    LOOKUP --> MATCH{Zaakceptowane dopasowanie utworu?}
    MATCH -->|Tak| JPEG[Pobierz i zdekoduj JPEG]
    MATCH -->|Nie| ARTIST{Dostępna okładka wykonawcy?}
    ARTIST -->|Tak| JPEG
    ARTIST -->|Nie| MISS[Brak wyniku / cache negatywny]
    JPEG --> SAVE[Zapis JPEG w cache]
    SAVE --> SHOW
```

Zmiana stacji lub utworu unieważnia nieaktualne zlecenie. Otwarcie katalogu wstrzymuje oczekujące wyszukiwanie okładek i pozostawia bitmapę; aktualnie wykonywana operacja HTTP kończy się zgodnie z mechanizmem anulowania i mutexem. Po powrocie można wznowić brakującą okładkę. Nie oznacza to gwarancji natychmiastowego zakończenia trwającej operacji. Brak obrazu, blokada Guard lub niedostępna karta SD nie powinny zatrzymywać odtwarzania. Okładka wykonawcy może nie przedstawiać właściwego albumu.

#### 10. Lista ulubionych

RadioBrowser przechowuje maksymalnie 99 pozycji w osobnym NVS, niezależnie od InternetRadio. Przycisk F+ działa na zaznaczonej pozycji wyników albo aktywnej stacji; w widoku ulubionych na zaznaczonej pozycji. Duplikaty są rozpoznawane według UUID lub oryginalnego URL. Jeżeli ponownie dodana stacja ma identyczny UUID, ale zmieniony URL, F+ może zaktualizować jej zapisany adres, o ile nie powstanie duplikat innej pozycji. Nie jest to automatyczna synchronizacja całej listy z API.

| Przycisk | Funkcja |
| --- | --- |
| F+ | Dodaj lub jawnie zaktualizuj adres stacji |
| USUN | Usuń zaznaczoną pozycję |
| GORA / DOL | Zmień kolejność o jedną pozycję |
| OK / PLAY | Uruchom zaznaczoną stację |
| POWROT | Wróć do odtwarzacza bez zmiany aktywnego strumienia |

| Parametr zapisu | Wartość |
| --- | --- |
| NVS namespace / klucz | `rb_favorites` / `list` |
| Format | `RBF1`, binarny blob, wersja 1 |
| Dane | Nazwa, URL, UUID, kraj, kodek, bitrate |
| Limity | 99 pozycji, 128 KiB blob, 512 B nazwa, 4096 B URL |
| Trwałość | Zapis NVS po udanej walidacji i zatwierdzeniu |

Adres alternatywny nie jest osobno zapisywany w RBF1. Niepoprawny odczyt listy blokuje zapis w celu ochrony danych. Ulubione nie wymagają karty SD i pozostają po zwykłym `app-flash`; wymazanie NVS lub zapis pełnego obrazu może je nadpisać.

#### 11. Diagnostyka i interpretacja danych

Panel DIAGNOSTYKA jest przewijany pionowo i pokazuje dane strumienia, PCM/I²S, API, pamięci i Artwork. Nie zawiera pomiaru częstotliwości BCK/LRCK/DIN przez PCNT charakterystycznego dla OpenFM. Brak danych nie powinien być interpretowany jako zero.

| Grupa | Parametry i znaczenie |
| --- | --- |
| Sieć | URL, HTTP, ICY, RX, bitrate deklarowane i mierzone; RX to szybkość odbioru, nie bitrate kodeka |
| Bufor sieciowy | BUF, MIN/AVG, PRE, liczba ponownych buforowań |
| PCM | Aktualny zapas w ms, minimum, średnia, gotowość wyjścia, wykryte przerwy dostarczania próbek |
| Audio | Kodek, częstotliwość, bity i kanały, wyjście I²S0 stereo 16-bit, RMS/PEAK |
| API | Liczba prób, sukcesów, błędów i anulowań, czas operacji, zaakceptowane i odrzucone rekordy |
| Pamięć | RAM, DMA, PSRAM, największe bloki i minima z próbek |
| Artwork | T/A/SD/E, czas, stan dopasowania i odroczenia Guard |
| Sesja | Czas połączenia i odtwarzania, start PCM obserwowany przez GUI |
| Stosy | High water mark – najmniejsza niewykorzystana przestrzeń stosu od uruchomienia zadania |

Łączna szacowana rezerwa audio wynosi `buffer_bytes * 8000 / bitrate_bps + pcm_ms`. Przy nieznanym bitrate nie można wyznaczyć jej w sposób wiarygodny. Niski historyczny MIN bufora nie musi oznaczać aktualnego problemu. Liczniki PCM są programowymi wskaźnikami, nie zastępują odsłuchu i pomiaru sygnału analogowego. Minima pamięci z logów nie stanowią gwarancji rzeczywistego najniższego stanu między próbkami.

| Komunikat UART | Znaczenie |
| --- | --- |
| `[WORKER] stack=PSRAM`, `rb_decode`, `rb_net`, `rb_artwork` | Potwierdzenie lokalizacji stosów |
| `[STACK POLICY] decoder=PSRAM network=PSRAM PCM=INTERNAL` | Wybrany wariant wspólnego silnika |
| `[PROFILE] NORMAL` / `STOPPED FRAGMENTED` | Profil API |
| `[HTTP DELTA]` | Różnica wolnej DMA przed/po operacji HTTPS, nie dowód wycieku |
| `[PAGE CACHE] STORE / HIT / MISS / CLEAR` | Zapis, trafienie, brak lub czyszczenie historii |
| `[FILTER]` / `[SEARCH DONE]` | Przyczyny odrzuceń i końcowy wynik |
| `[RESOURCE WAIT]` / `[RECOVERY]` | Oczekiwanie lub awaryjne zatrzymanie i wznowienie |
| `[ENGINE MEM]` | Pomiary na etapach HTTP, dekodera, I²S i zwalniania sesji |
| `[ARTWORK GUARD]` / `[ARTWORK RESERVE]` | Odroczenie obrazu dla ochrony audio |
| `[STATS]` / `[PCM BUFFER]` / `[LEVEL]` | Praca transmisji, zapas PCM, poziomy L/R |

#### 12. Aktualny stan weryfikacji

Test sprzętowy z 13 grudnia 2026 r. potwierdza uruchomienie aplikacji, zewnętrzne stosy API, dekodera, sieci audio i Artwork, wielokrotne wyszukiwanie podczas odtwarzania oraz pobieranie okładek. Wszystkie raportowane zakończone wyszukiwania w tej sesji przeszły bez lokalnej blokady pamięci. Dłuższy test wielogodzinny, wszystkie warianty kodeków, regresja pozostałych aplikacji i awaryjny profil 10 rekordów nadal wymagają osobnej weryfikacji sprzętowej. Profil awaryjny ma potwierdzenie testów komputerowych, nie należy go przedstawiać jako gwarancji stabilności SDIO. W razie problemu zachować pełny log od uruchomienia urządzenia i nie wyłączać zabezpieczeń pamięci.


---

## Wspólny tor audio i sterowanie

### Sprawdzone połączenie PCM5102A

| Złącze P3 na Waveshare | GPIO / sygnał | PCM5102A |
| --- | --- | --- |
| pin 10 | GPIO2 / BCK | BCK |
| pin 9 | GPIO3 / WS | LRCK / LCK |
| pin 8 | GPIO4 / DOUT | DIN |
| pin 11 | GND | GND (wspólna masa) |
| GND przy RS485 | GND | SCK (tryb PLL z BCK, bez zewnętrznego MCLK) |
| Złącze RS485, 5 V | Zasilanie modułu DAC | VIN / 5 V |

Zasilanie 5 V dotyczy konkretnego sprawdzonego modułu z odpowiednim torem zasilania, nie bezpośredniego zasilania układu scalonego PCM5102A. Logika I²S ma poziom 3,3 V. Sygnał liniowy L/R trafia do wejścia zewnętrznego wzmacniacza, a nie bezpośrednio do głośników pasywnych lub słuchawek niskoimpedancyjnych. GPIO5 pozostaje przewidziane dla przyszłego odbiornika IR.

Dla OFM168 potwierdzono PCM 48 kHz, 16 bitów, 2 kanały. Pomiar oscyloskopem na GPIO potwierdził BCK około 1,535 MHz (nominalnie 1,536 MHz), LRCK około 48 kHz oraz aktywny DIN, wszystkie na poziomie około 3,3 V. Odsłuch stereo przez wzmacniacz został potwierdzony 5 grudnia 2026 r. Fabryczny ES8311 pozostaje na osobnym I²S1.

Wszystkie cztery aplikacje wykorzystują I²S0 alternatywnie, a nie jednocześnie. Przed otwarciem innej aplikacji audio należy zakończyć bieżącą przyciskiem EXIT. Fabryczny tor ES8311/I²S1 pozostaje dostępny dla aplikacji systemowych.

## Struktura projektu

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
│   │   ├── RadioExternalWorker.hpp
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
│   ├── RadioBrowser/
│   │   ├── CMakeLists.txt
│   │   ├── RadioBrowser.cpp / .hpp
│   │   ├── BrowserApi.cpp / .hpp
│   │   ├── BrowserTypes.hpp
│   │   ├── BrowserSearchPresets.hpp
│   │   ├── BrowserPageCache.hpp
│   │   ├── BrowserPageHistory.hpp
│   │   ├── BrowserFavorites.hpp
│   │   ├── BrowserArtwork.cpp / .hpp
│   │   ├── BrowserLevelMeter.hpp
│   │   ├── BrowserPcmTap.cpp
│   │   ├── BrowserHeapInfo.hpp / BrowserHeapTrace.hpp
│   │   └── img_app_radiobrowser.hpp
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
| RadioBrowser | GUI, cykl życia, sterowanie, wyniki, ulubione, odzyskiwanie zasobów |
| BrowserApi / BrowserTypes / BrowserSearchPresets | HTTPS API, filtracja, rekordy, presety i kursory |
| BrowserPageCache / BrowserPageHistory | Serializacja, kopia awaryjna i historia stron PSRAM |
| BrowserFavorites | Walidacja i serializacja ulubionych RBF1 |
| BrowserArtwork | Metadane, pobieranie obrazów, cache i ochrona zasobów |
| BrowserPcmTap / BrowserLevelMeter | Pomiar PCM przed gain, RMS i Peak Hold |
| RadioExternalWorker | Wielokrotnie wykorzystywane zadania ze stosami w PSRAM |
| BrowserHeapInfo / BrowserHeapTrace | Diagnostyka alokacji, opcjonalne śledzenie heap |
| img_app_*.hpp | Bitmapy ikon launchera |
| CMakeLists.txt | Rejestracja komponentów i zależności ESP-IDF |

## Organizacja pamięci Flash

Aktualna partycja FACTORY ma 10 MiB, a STORAGE 6 MiB.

| Partycja | Offset | Rozmiar |
| --- | --- | --- |
| nvsfactory | `0xA000` | 200 KiB |
| nvs | `0x3C000` | 840 KiB |
| otadata | `0x10E000` | 8 KiB |
| phy_init | `0x110000` | 4 KiB |
| model | `0x111000` | 956 KiB |
| factory | `0x200000` | 10 MiB |
| storage | `0xC00000` | 6 MiB |

Tablica partycji znajduje się pod `0x9000`. Aktualny obraz z 13 grudnia 2026 r. ma 9 438 512 B (`0x900530`), a w partycji FACTORY pozostaje 1 047 248 B (`0xFFAD0`), około 10%. Rozmiar należy kontrolować po każdej kompilacji.

> [!WARNING]
> Powyższy układ dotyczy zmodyfikowanego projektu, a nie wszystkich wersji fabrycznego firmware. Przed pierwszą instalacją należy wykonać kopię pełnej pamięci Flash i zweryfikować układ partycji. Samo `app-flash` nie przenosi STORAGE ani nie aktualizuje tablicy partycji.


## Kompilacja i instalacja

### Wymagania i konfiguracja

- Kompletne źródła `firmware/brookesia`, ESP-IDF 5.5.5, target `esp32p4`, BSP `esp32_p4_wifi6_touch_lcd_7b`.
- Wszystkie cztery komponenty audio i aktualny wspólny silnik `RadioEngine.cpp/.hpp` wraz z `RadioExternalWorker.hpp`; nie usuwać pozostałych plików InternetRadio.
- `espressif/esp_audio_codec` 2.6.2 w `main/idf_component.yml` oraz zgodna wersja w `components/XiaozhiApp/idf_component.yml`; zachować `dependencies.lock`. Włączone dekodery TS, AAC, MP3, FLAC, WAV, Ogg, Vorbis i Opus zgodnie z używanymi aplikacjami.
- LFN i UTF-8 w FATFS, TLS PSRAM i programowy AES zgodnie z powyższymi ustawieniami.
- Konfiguracja zewnętrznych stosów i XIP (potwierdzona na testowanym urządzeniu):

```ini
CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM=y
CONFIG_SPIRAM_XIP_FROM_PSRAM=y
CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y
CONFIG_SPIRAM_RODATA=y
```

Weryfikacja ustawień:

```powershell
Select-String -Path .\sdkconfig -Pattern 'CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM','CONFIG_SPIRAM_XIP_FROM_PSRAM','CONFIG_SPIRAM_FETCH_INSTRUCTIONS','CONFIG_SPIRAM_RODATA'
```

Zachowaj zgodność `sdkconfig`, `board_manager.defaults`, zasobów i tablicy partycji. Nie wykonuj `set-target` bez potrzeby w już skonfigurowanym projekcie, ponieważ może odtworzyć konfigurację. Przy zmianach konfiguracji i komponentów wykonaj `idf.py reconfigure`, a następnie `idf.py build`.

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
idf.py -p COM4 monitor 2>&1 | Tee-Object -FilePath ".\LOGS\MultimediaPlayer_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

### Gdy Ninja nie wykrywa nowych plików

Archiwa ZIP mogą zachowywać starsze daty modyfikacji. W razie potrzeby odśwież znaczniki czasu plików czterech komponentów i przebuduj:

```powershell
Get-ChildItem components\OpenFM, components\SDAudioPlayer, components\InternetRadio, components\RadioBrowser -File | ForEach-Object {
    $_.LastWriteTime = Get-Date
}
idf.py build
```

Po poprawnej kompilacji i przy zgodnej tablicy partycji:

```powershell
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "MultimediaPlayer_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

Błędy IntelliSense nie zawsze są błędami kompilatora; podstawą oceny jest wynik `idf.py build`.

### Pełna kopia Flash ESP32-P4

Zakończ monitor `Ctrl + ]` i wykonaj odczyt 32 MiB pamięci. Przykład dla COM4:

```powershell
New-Item -ItemType Directory -Force "C:\ESP32P4_BACKUP"
esptool.py --chip esp32p4 -p COM4 -b 921600 read_flash 0x000000 0x2000000 "C:\ESP32P4_BACKUP\ESP32P4_FULL_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').bin"
```

Oczekiwany rozmiar: 33 554 432 B. W przypadku problemu z transmisją użyj 460800. Kopia zawiera bootloader, tablicę partycji, firmware, NVS, SPIFFS i inne partycje P4. Nie obejmuje karty microSD, eFuse ani osobnej pamięci ESP32-C6. Plik zawiera potencjalnie prywatne dane i hasła Wi-Fi, dlatego nie powinien trafiać do publicznego repozytorium.

### Instalacja pełnego obrazu bez środowiska programistycznego

Potwierdzono zapis kompletnego obrazu Flash 32 MiB za pomocą Espressif Flash Download Tool V3.9.11. Pobierz [Flash Download Tool](https://www.espressif.com/en/support/download/other-tools), rozpakuj i uruchom EXE. Wybierz ESP32-P4 / Develop / UART, wskaż pełny BIN (33 554 432 B) pod adresem `0x0`, zaznacz jego wiersz oraz DoNotChgBin, ustaw właściwy COM i np. 921600 lub 460800. Kliknij START. Nie odłączaj modułu podczas Download ani Verifying. Po FINISH zamknij narzędzie, zwolnij port COM i zresetuj moduł. Pełny obraz nadpisuje wszystkie partycje; przed instalacją wykonaj kopię urządzenia docelowego i zweryfikuj zgodność sprzętu. Prywatny dump zawiera NVS i może zawierać hasła Wi-Fi — nie publikuj go. Publiczny obraz wymaga osobnego przygotowania i testów. Obraz P4 nie obejmuje eFuse ani osobnej pamięci ESP32-C6.


## Uwagi eksploatacyjne

- Dostępność i jakość strumieni zależą od nadawcy, sieci i parametrów rzeczywistego kodeka. HTTP 200 nie gwarantuje audio; 403 lub 404 mogą oznaczać ograniczenia dostawcy albo nieaktualny adres.
- Wyszukiwanie i dopasowanie okładek zależy od jakości danych zewnętrznych. Blokada Guard jest celowym zabezpieczeniem, nie awarią katalogu.
- Stosy zewnętrzne RadioBrowser potwierdzono w logu sprzętowym, ale konfiguracja wymaga weryfikacji wszystkich kodeków, operacji SD i przełączania aplikacji. Brak błędów w pojedynczej sesji nie dowodzi stabilności wielogodzinnej.
- W przypadku problemów z czasem sprawdź synchronizację NTP i ustawienie CET/CEST. Fabryczny launcher może wymagać osobnej konfiguracji strefy `CET-1CEST,M3.5.0/2,M10.5.0/3`; nie dodawaj ręcznego przesunięcia do czasu NTP.
- Zamykaj aktywną aplikację przez EXIT przed przełączeniem na inną. Przy problemach z nazwami plików SD sprawdź LFN/UTF-8; przy błędach pamięci zachowaj pełny log.
- Instrukcja opisuje obecnie zaimplementowane funkcje; nie deklaruje obsługi pilota IR, FFT, timeshiftu, uniwersalnego HLS w InternetRadio lub RadioBrowser ani bit-perfect Hi-Res.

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
- [Radio Browser](https://www.radio-browser.info/) – publiczny katalog stacji.
- [Radio Browser API](https://api.radio-browser.info/) – dokumentacja API.
- [ESP-IDF: External RAM (ESP32-P4)](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/api-guides/external-ram.html) – konfiguracja PSRAM i ograniczenia stosów zewnętrznych.
- [ESP-Hosted MCU](https://github.com/espressif/esp-hosted-mcu) – transport Wi-Fi; [zgłoszenie SDIO #144](https://github.com/espressif/esp-hosted-mcu/issues/144).
- [OpenWeatherMap](https://openweathermap.org/api) – API pogody.
- [Kalendarz Świąt](https://www.kalendarzswiat.pl/dzisiaj) – dodatkowe informacje kalendarzowe.
- [RFC 9639 – FLAC](https://www.rfc-editor.org/rfc/rfc9639.html) – specyfikacja formatu i mapowania Ogg.

Projekt jest niezależną modyfikacją, a nie oficjalną aplikacją Waveshare, Espressif ani OpenFM. Dostępność strumieni i sposób uzyskiwania adresów transmisji mogą zmieniać się niezależnie od projektu. Korzystanie z transmisji powinno respektować warunki usługodawcy i prawa do udostępnianych treści.

## Licencje i publikacja

Należy zachować oryginalne informacje o prawach autorskich oraz licencje kodu bazowego i bibliotek zewnętrznych. Licencję własnych modyfikacji należy określić w repozytorium zgodnie z licencjami wykorzystanych komponentów. Niniejszy README nie ustanawia nowej licencji. Przed publikacją bitmap czcionki DS_DIGII35pt7b należy zweryfikować warunki licencji i prawo do redystrybucji czcionki.

Do publicznego repozytorium nie należy dodawać kopii całej pamięci Flash, zawartości NVS, danych dostępowych Wi-Fi, aktywnych tokenów transmisji, `weather_key.txt` ani prywatnych logów urządzenia.
