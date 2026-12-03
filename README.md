# OpenFM Internet Radio – ESP32-P4 / ESP-Brookesia

**Natywne radio internetowe HLS/AAC dla modułu Waveshare ESP32-P4-WIFI6-Touch-LCD-7B, zintegrowane z fabrycznym środowiskiem ESP-Brookesia.**

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue) ![ESP32-P4](https://img.shields.io/badge/Target-ESP32--P4-red) ![LVGL](https://img.shields.io/badge/LVGL-9.5.0-green) ![Status](https://img.shields.io/badge/Status-development-orange)

## O projekcie

Celem projektu jest rozbudowa fabrycznego firmware Waveshare o samodzielną aplikację radia internetowego OpenFM, dostępną z systemowego pulpitu ESP-Brookesia. Projekt wykorzystuje doświadczenia i wybrane mechanizmy z wcześniejszego odtwarzacza OpenFM dla ESP32-S3, jednak warstwa sprzętowa, sieciowa i graficzna została dostosowana do natywnego ESP-IDF na ESP32-P4. Aplikacja nie wymaga Arduino Core.

Nie zastępujemy całego fabrycznego środowiska własnym interfejsem: OpenFM jest kolejną aplikacją w istniejącym launcherze, korzystającą ze wspólnych usług systemowych, ekranu dotykowego oraz systemowej obsługi dźwięku i Wi-Fi.

**Stan rozwoju:** V0.3 została sprawdzona na rzeczywistym sprzęcie – muzyka odtwarza się płynnie przez lokalny głośnik, a wykonawca i tytuł są odczytywane ze strumienia. V0.4a rozszerza kod o parametry techniczne audio oraz kolorystykę znaną z wersji ESP32-S3; jej końcowy test sprzętowy nie został jeszcze udokumentowany.

## Funkcjonalność

- Integracja z launcherem ESP-Brookesia i uruchamianie radia jako osobnej aplikacji.
- Korzystanie z istniejącego, systemowego połączenia Wi-Fi.
- Katalog 200 pozycji stacji OpenFM, wybór numeru pozycji 1–200 oraz poprzedniej/następnej stacji.
- Automatyczny start pierwszej pozycji katalogu: 90s Dance (OFM168).
- Pobieranie i odtwarzanie transmisji HLS w kontenerze MPEG-TS z dekodowaniem AAC/AAC+.
- Asynchroniczne buforowanie segmentów w PSRAM, niezależne od dekodowania i odtwarzania.
- Odczyt wykonawcy i tytułu z metadanych ID3 w strumieniu.
- Dotykowa regulacja systemowej głośności.
- Informacje o stanie odtwarzacza, zapełnieniu bufora i ponownym buforowaniu.
- W V0.4a: wyświetlanie przepływności TS, częstotliwości próbkowania oraz rozdzielczości PCM i zmieniona kolorystyka interfejsu.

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
| Aktualne wyjście audio | ES8311, lokalny głośnik modułu |
| Docelowe wyjście audio | Zewnętrzny stereofoniczny DAC PCM5102A, I²S, wyjście liniowe |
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
    PCM --> I2S[Systemowy sterownik I2S]
    I2S --> ES[ES8311 / głośnik]
    DEC --> ID3[Parser PAT / PMT / PES / ID3]
    ID3 --> UI
    DEC --> INFO[Parametry PCM / diagnostyka]
    INFO --> UI
    I2S -. planowana rozbudowa .-> DAC[PCM5102A / stereo line-out]
```

### 1. Integracja z ESP-Brookesia

Klasa `OpenFM` dziedziczy po systemowej klasie aplikacji i jest rejestrowana przez `ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR`. Dzięki temu launcher odnajduje ją podczas inicjalizacji rejestru aplikacji. Komponent jest linkowany z opcją `WHOLE_ARCHIVE`, aby zachować mechanizm automatycznej rejestracji.

Interfejs LVGL obejmuje nazwę stacji, identyfikator OFM, numer pozycji katalogu, stan odtwarzania, metadane utworu, głośność oraz klawiaturę 3 × 4. Numer wpisany przez użytkownika jest numerem pozycji w katalogu, a nie numerem OFM. Przykładowo pozycja 1 odpowiada kanałowi OFM168. Silnik otrzymuje właściwy identyfikator z katalogu.

Zmiana stacji powoduje zatrzymanie poprzedniej transmisji i uruchomienie nowej po zakończeniu poprzedniego zadania. Timer LVGL, wywoływany co 500 ms, pobiera stan silnika i metadane; zadania sieciowe i audio nie aktualizują bezpośrednio obiektów graficznych. Zamknięcie aplikacji inicjuje zatrzymanie silnika i usuwa timer interfejsu.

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

Parametry wyjściowe są odczytywane przez `esp_audio_simple_dec_get_info()`. Przy zmianie formatu silnik aktualizuje konfigurację kodeka za pomocą `board_codec_set_fs()`, a następnie przekazuje próbki przez `board_i2s_write()`. Regulacja głośności korzysta z `board_codec_volume_set()`.

W pierwszym potwierdzonym teście OFM168 dekoder zwracał PCM 48 000 Hz, 16 bitów, 2 kanały. Format cyfrowy dwóch kanałów nie oznacza jednak stereofonicznego odsłuchu: aktualnie używany lokalny tor ES8311 z pojedynczym głośnikiem jest monofoniczny.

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

### 6. Parametry techniczne audio (V0.4a)

Pod tytułem utworu przewidziano dodatkowy wiersz, np.:

```text
TS: 192 kb/s  |  Hz: 48000  |  PCM: 16 bit
```

| Pole | Sposób wyznaczenia |
| --- | --- |
| TS | Wielkość odtwarzanego segmentu × 8 / czas trwania z EXTINF w ms; wynik w kb/s |
| Hz | Częstotliwość próbkowania PCM zgłoszona przez dekoder |
| PCM | Liczba bitów próbki PCM zgłoszona przez dekoder |

**Ważne:** TS to przepływność kontenera MPEG-TS wraz z narzutem i metadanymi, nie sam bitrate AAC ani prędkość pobierania HTTPS. Rozdzielczość PCM nie oznacza rozdzielczości źródłowego nagrania. Podane wartości w przykładzie są ilustracyjne. Interfejs odświeża je co 500 ms i aktualizuje tekst tylko przy zmianie.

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

Tablica partycji w tej kompilacji znajduje się pod `0x9000`. Firmware V0.3 zajmuje `0x836700` B (około 8,21 MiB); wolne pozostaje `0x1C9900` B (około 1,79 MiB, 18% partycji).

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
$files = "OpenFM.cpp", "OpenFM.hpp", "OpenFmEngine.cpp", "OpenFmEngine.hpp"
foreach ($file in $files) {
    (Get-Item "components\OpenFM\$file").LastWriteTime = Get-Date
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
OpenFM_ENGINE: PCM output: 48000 Hz, 16 bit, 2 ch
[ID3] PMT: metadata PID=0x102 (stream_type=0x15)
OpenFM_ENGINE: Played HLS segment ...; queue=...; rebuffer=0; DMA underrun delta=0
```

`rebuffer` oznacza liczbę powrotów do buforowania po rozpoczęciu odtwarzania. `DMA underrun delta` wskazuje zmianę licznika niedoborów danych wyjściowych pomiędzy raportami. Przy prawidłowej transmisji oczekujemy braku słyszalnych przerw i stabilnego zapełnienia kolejki. Sam log nie zastępuje testu odsłuchowego.

## Plan dalszego rozwoju

- [x] Integracja aplikacji z ESP-Brookesia.
- [x] Natywne dekodowanie HLS/AAC i lokalny głośnik.
- [x] Wybór stacji według pozycji katalogu.
- [x] Buforowanie i potwierdzony płynny odsłuch V0.3.
- [x] Metadane wykonawcy i tytułu V0.3.
- [ ] Końcowa weryfikacja sprzętowa V0.4a (parametry audio i kolorystyka).
- [ ] Integracja zewnętrznego DAC PCM5102A.
- [ ] Stereofoniczne wskaźniki VU Meter i analizator FFT.
- [ ] Obsługa pilota IR.
- [ ] Przewijana lista stacji i wyszukiwanie.
- [ ] Odtwarzanie plików z microSD.
- [ ] Długotrwałe testy odporności na utratę sieci i zmianę stacji.

### Docelowy tor audio PCM5102A

Kolejny etap przewiduje podłączenie PCM5102A do ESP32-P4 przez I²S (BCLK, LRCK/WS, DATA oraz wspólna masa i odpowiednie zasilanie modułu DAC). Przetwornik ma zapewnić stereofoniczny sygnał liniowy dla zewnętrznego wzmacniacza. Nie jest to wyjście do bezpośredniego zasilania głośników pasywnych.

Przed wykonaniem połączeń należy zweryfikować dostępność GPIO i możliwości konfiguracji I²S w BSP konkretnej rewizji płytki, sposób współpracy z ES8311 i regulację głośności zewnętrznego toru. Przetwarzanie HLS, buforowanie oraz parser ID3 mogą pozostać niezależne od wybranego wyjścia audio. PCM5102A nie jest jeszcze podłączony ani przetestowany w tym projekcie.

## Historia wersji

| Wersja | Zakres |
| --- | --- |
| V0.00 | Kompilacja bazowego firmware Waveshare i weryfikacja sprzętu |
| V0.1 | Rejestracja aplikacji, interfejs LVGL i katalog |
| V0.2 | Natywny silnik HLS/AAC, pierwsze odtwarzanie na lokalnym głośniku; poprawka wyboru pozycji katalogu |
| V0.3 | Bufor PSRAM, niezależne zadania sieciowe i audio, metadane ID3; potwierdzony płynny odsłuch |
| V0.4 / V0.4a | Informacje TS/Hz/PCM i paleta kolorów z ESP32-S3; kod przygotowany do dalszych testów |

## Źródła i komponenty zewnętrzne

- [Waveshare ESP32-P4-WIFI6-Touch-LCD-7B – repozytorium bazowe](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B)
- [Dokumentacja sprzętowa Waveshare](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B)
- [ESP-IDF](https://github.com/espressif/esp-idf)
- [ESP-Brookesia](https://github.com/espressif/esp-brookesia)
- [ESP Audio Codec](https://components.espressif.com/components/espressif/esp_audio_codec)
- [LVGL](https://github.com/lvgl/lvgl)
- [OpenFM](https://open.fm/) – dostawca transmisji radiowych.

Projekt jest niezależną modyfikacją, a nie oficjalną aplikacją Waveshare, Espressif ani OpenFM. Dostępność strumieni i sposób uzyskiwania adresów transmisji mogą zmieniać się niezależnie od projektu. Korzystanie z transmisji powinno respektować warunki usługodawcy i prawa do udostępnianych treści.

## Licencje i publikacja

Należy zachować oryginalne informacje o prawach autorskich oraz licencje kodu bazowego i bibliotek zewnętrznych. Licencję własnych modyfikacji należy określić w repozytorium zgodnie z licencjami wykorzystanych komponentów. Niniejszy README nie ustanawia nowej licencji.

Do publicznego repozytorium nie należy dodawać kopii całej pamięci Flash, zawartości NVS, danych dostępowych Wi-Fi, aktywnych tokenów transmisji ani prywatnych logów urządzenia.
