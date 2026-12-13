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
| **SD Audio Player** | Odtwarzanie plików z microSD | Lokalny odtwarzacz muzyki z karty microSD dla plików MP3, FLAC, WAV i AAC, z listami plików i podstawową obsługą biblioteki lokalnej. |
| **InternetRadio** | Gotowe banki stacji internetowych | Uniwersalne radio internetowe z bankami stacji, listą ulubionych, okładkami, pogodą, kalendarzem i diagnostyką pracy strumienia. |
| **RadioBrowser** | Swobodne wyszukiwanie stacji online | Wyszukiwarka i odtwarzacz globalnych stacji radiowych oparty na serwisie Radio Browser, z filtrami, ulubionymi, okładkami i pełnym ekranem wyszukiwania. |

---

## Spis treści

- [Platforma sprzętowa i programowa](#platforma-sprzętowa-i-programowa)
- [OpenFM](#openfm--radio-katalogowe-hls)
- [SD Audio Player](#sd-audio-player--odtwarzacz-plików-z-microsd)
- [InternetRadio](#internetradio--gotowe-banki-radia-internetowego)
- [RadioBrowser](#radiobrowser--globalna-wyszukiwarka-stacji)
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
| Procesor | ESP32-P4, dwurdzeniowy RISC-V |
| PSRAM | 32 MiB |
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

# OpenFM – radio katalogowe HLS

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

# SD Audio Player – odtwarzacz plików z microSD

[![SD Audio Player](pictures/20261205_162846.jpg)](pictures/20261205_162846.jpg)

**SD Audio Player** służy do odtwarzania lokalnych plików audio zapisanych na karcie microSD. Aplikacja jest przeznaczona do prostego i wygodnego odsłuchu muzyki z własnej biblioteki bez korzystania z Internetu.

### Aktualne funkcjonalności SD Audio Player

- integracja z launcherem ESP-Brookesia,
- odtwarzanie plików audio z karty **microSD**,
- obsługa formatów **MP3, FLAC, WAV i AAC**,
- przeglądanie zawartości karty i wybór plików z listy,
- obsługa katalogów i nawigacji po strukturze plików,
- sterowanie odtwarzaniem: start, pauza, stop, kolejny / poprzedni plik,
- wyświetlanie podstawowych informacji o aktualnym pliku,
- regulacja głośności systemowej,
- odtwarzanie przez wspólny tor audio **I²S0 / PCM5102A**,
- zachowanie spójnego interfejsu dotykowego z pozostałymi aplikacjami.

---

# InternetRadio – gotowe banki radia internetowego

[![InternetRadio – ekran odtwarzania](pictures/20261212_130326.jpg)](pictures/20261212_130326.jpg)

**InternetRadio** jest uniwersalną aplikacją do odtwarzania wcześniej przygotowanych banków stacji radiowych. Została zaprojektowana jako szybkie radio codziennego użytku, z prostym wyborem stacji, listą ulubionych i dużą ilością informacji pomocniczych na ekranie odtwarzania.

### Aktualne funkcjonalności InternetRadio

- integracja z launcherem ESP-Brookesia,
- obsługa gotowych **banków stacji** internetowych,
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

# RadioBrowser – globalna wyszukiwarka stacji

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
- gotowe prefiltry / presety, przyspieszające typowe wyszukiwanie,
- dolne pole informacji pokazujące aktualnie wybrane kryteria wyszukiwania,
- stronicowanie wyników,
- buforowanie stron wyników w **PSRAM**,
- automatyczne czyszczenie starych list wyników w celu odzyskiwania pamięci,
- automatyczne odzyskiwanie zasobów przy przechodzeniu między stronami wyników,
- lista **ULUBIONYCH** dla zapisanych stacji,
- odtwarzanie wybranej stacji na głównym ekranie,
- pobieranie metadanych wykonawcy i tytułu, gdy są dostępne w strumieniu,
- dopasowywanie i pobieranie okładek utworów,
- optymalizacje dopasowania artwork, cache i gospodarki pamięcią,
- osobny ekran **DIAGNOSTYKA** podobny koncepcyjnie do rozwiązania w OpenFM,
- mierniki audio RMS na głównym ekranie odtwarzania,
- pogodynka i kalendarz na ekranie głównym,
- ochrona zasobów DMA i kontrola użycia pamięci wewnętrznej oraz PSRAM,
- obsługa powrotu z wyszukiwarki do ekranu odtwarzania bez naruszania innych aplikacji systemu.

### Zasada działania wyszukiwarki

Wyszukiwarka korzysta z katalogu **Radio Browser** dostępnego publicznie przez Internet. Aplikacja wysyła zapytania API z zadanymi kryteriami i odbiera uporządkowaną listę stacji spełniających warunki użytkownika. Po stronie urządzenia wyniki są przetwarzane, prezentowane stronicowo i częściowo buforowane w pamięci **PSRAM**, aby ograniczyć zużycie pamięci wewnętrznej i poprawić płynność działania.

---

## Wspólny tor audio i sterowanie

Wszystkie aplikacje audio korzystają z tego samego wyjścia **I²S0 + PCM5102A** i wspólnej logiki głośności.

### Sprawdzone połączenie PCM5102A

| Złącze P3 na Waveshare | GPIO / sygnał | PCM5102A |
| --- | --- | --- |
| pin 10 | GPIO2 / BCK | BCK |
| pin 9 | GPIO3 / WS | LRCK / LCK |
| pin 8 | GPIO4 / DOUT | DIN |
| pin 11 | GND | GND |
| GND przy RS485 | masa odniesienia | SCK do GND |
| 5 V z modułu | zasilanie modułu DAC | VIN / 5V |

### Wspólne cechy obsługi

- regulacja głośności systemowej,
- dotykowa obsługa na ekranie 7",
- powrót do pulpitu bez wyłączania całego urządzenia,
- współdzielenie usług Wi‑Fi, czasu systemowego i pamięci,
- wykorzystanie PSRAM do buforów audio, list i danych pomocniczych.

---

## Struktura projektu

Najważniejsze komponenty projektu znajdują się w katalogu `components/`:

| Katalog / komponent | Rola |
| --- | --- |
| `components/OpenFM` | aplikacja OpenFM |
| `components/InternetRadio` | aplikacja InternetRadio |
| `components/RadioBrowser` | aplikacja RadioBrowser |
| `components/SDAudioPlayer` | aplikacja SD Audio Player |
| `components/brookesia_core` | rdzeń systemu ESP-Brookesia |
| `main/` | pliki startowe projektu |
| `spiffs/` | zasoby SPIFFS |

---

## Kompilacja i instalacja

### Wymagania

- Visual Studio Code,
- zainstalowane środowisko **ESP-IDF 5.5.5**,
- skonfigurowany toolchain Espressif,
- dostęp do projektu `brookesia`.

### Typowa procedura budowania

```powershell
cd C:\ESP32P4_PROJECT\ESP32-P4-WIFI6-Touch-LCD-7B-main\firmware\brookesia
idf.py set-target esp32p4
idf.py build
idf.py -p COMx flash monitor
```

### Przydatne polecenia

```powershell
idf.py fullclean
idf.py build
idf.py -p COMx flash
idf.py -p COMx monitor
```

### Zapis logów do pliku

```powershell
$ts = Get-Date -Format "yyyy-MM-dd_HH-mm-ss"; idf.py -p COMx monitor | Tee-Object -FilePath ".\log_$ts.txt"
```

---

## Uwagi eksploatacyjne

- Aplikacje sieciowe korzystają z jakości połączenia Wi‑Fi i dostępności zewnętrznych serwisów.
- Dostępność konkretnych stacji internetowych zależy od nadawców i aktualnych adresów strumieni.
- Skuteczność pobierania okładek zależy od jakości metadanych oraz dostępności wyników w usługach zewnętrznych.
- RadioBrowser i InternetRadio wykorzystują mechanizmy ochrony pamięci i automatycznego odzyskiwania zasobów, jednak dalsze testy długotrwałe są nadal prowadzone.
- Repozytorium dokumentuje **bieżący stan funkcjonalny** aplikacji, bez rozpisywania całej historii dochodzenia do kolejnych poprawek.

---

## Licencje i źródła zewnętrzne

- Projekt bazuje na firmware Waveshare / ESP-Brookesia oraz komponentach Espressif.
- **RadioBrowser** korzysta z publicznego katalogu stacji udostępnianego przez serwis [radio-browser.info](https://www.radio-browser.info/).
- Okładki utworów i grafiki pomocnicze są pobierane z usług zewnętrznych wyłącznie w celu prezentacji informacji o aktualnie odtwarzanym materiale.

