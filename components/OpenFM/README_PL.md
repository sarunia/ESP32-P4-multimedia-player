# OpenFM V0.9 FIX4 – Responsive RMS & Artwork Guard TEST

Komplet komponentu OpenFM dla istniejącego firmware ESP-Brookesia / Waveshare ESP32-P4-WIFI6-Touch-LCD-7B. Baza: dostarczone źródła OpenFM V0.8b. Wydanie testowe, 12.12.2026.

## Instalacja

1. Wykonaj kopię katalogu `components/OpenFM` poza katalogiem `components` (aby CMake nie wykrył kopii jako drugiego komponentu).
2. Rozpakuj archiwum w głównym katalogu `firmware/brookesia`, potwierdzając nadpisanie plików. Jest to pełny komponent, nie pełne firmware. Nie podmieniaj `main`, `sdkconfig`, `partitions.csv`, InternetRadio ani SDAudioPlayer.
3. W PowerShell z aktywnym ESP-IDF 5.5.5, w katalogu `brookesia`:

```powershell
Get-ChildItem components\OpenFM -File | ForEach-Object { $_.LastWriteTime = Get-Date }
idf.py build
```

Przy aktualizacji z FIX3 nie trzeba wykonywać reconfigure (CMakeLists.txt bez zmian). Przy migracji ze starszej wersji wykonaj reconfigure. Nie wykonuj `fullclean` bez potrzeby. Użyj istniejącej konfiguracji ESP Audio Codec 2.6.2, ESP Hosted i ESP Wi-Fi Remote; nie aktualizuj ich przy tej próbie.

Po poprawnym buildzie, dla wcześniej przygotowanego urządzenia z właściwą tablicą partycji:

```powershell
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "OpenFM_V09_FIX4_RMS_Artwork_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

## Nowy GUI

- Lewy panel odtwarzania: STACJA (1–200), IDENTYFIKATOR OFM, STATUS, nazwa stacji, okładka 128 × 128 px, przewijany wykonawca i tytuł, czas od zmiany ID3, duża czerwona linia audio Montserrat 22, cztery kompaktowe prostokąty bufora 20 × 12 px (łącznie 92 × 12 px), HLS/HTTP, segmenty, czasy pobierania, sesja, RSSI, RAM/DMA, mierniki cyfrowe L/R oraz suwak.
- Prawy panel: zachowana klawiatura 49% i dotychczasowe przyciski; nowy przycisk DIAGNOSTYKA bezpośrednio nad LISTA STACJI, rozmiar pobrany z istniejącego przycisku. Powtórne naciśnięcie DIAGNOSTYKA wraca do odtwarzania. Brak osobnego POWROT. Widoki nie uruchamiają ponownie silnika ani nie resetują liczników.
- Lewy ekran diagnostyczny: sześć grup (HLS, kolejka i stabilność, PCM/I2S, ID3, pamięć/FreeRTOS, czasy), dodatkowo liczniki Artwork. Na niższym dostępnym obszarze możliwe przewijanie; przy dostępnej Montserrat 14 używana jest gęstsza typografia diagnostyczna. Weryfikacja rzeczywistych wymiarów na LCD konieczna.
- Kolory statusów i wskaźników są informacyjne; nie zmieniają progów odtwarzania. Brak pomiaru to `--` (liczniki są zerowane przy nowej sesji).

## Znaczenie pól

| Pole | Interpretacja |
| --- | --- |
| LIVE | Stan PLAYING po pierwszym poprawnym przekazaniu PCM do I2S. BUFFER/WAIT/PAUSE/ERROR/STOP/NO ID wskazują pozostałe stany. |
| TS | Przepływność odtwarzanego kontenera MPEG-TS, nie bitrate samego AAC. |
| Hz / bit / Stereo | Parametry dekodera; wyjście fizyczne I2S0 pozostaje zawsze stereo 16 bit. |
| HTTP / TLS | Ostatni wynik żądania segmentu; TLS OK oznacza otrzymanie odpowiedzi HTTP na żądanie z adresem HTTPS z istniejącą weryfikacją certyfikatów, nie niezależny audyt całego połączenia. |
| BUF / RES | Liczba segmentów oczekujących (0–4) i suma ich EXTINF w sekundach, bez segmentu aktualnie dekodowanego. RES może być chwilowo `--` przy niespójnej próbce kolejki lub brakującej długości EXTINF. |
| MIN/AVG | Minimalna i średnia liczba oczekujących segmentów z próbek pobieranych po odbiorze segmentu, podczas raportowania PCM i przy ponownym buforowaniu; nie średnia ważona czasem. |
| PRE | Próg początkowy: 3 segmenty, bez zmian. |
| SEG / SIZE / SEQ / DUR | Liczba poprawnie pobranych segmentów, bajty, sekwencja i długość ostatniego pobranego segmentu; mogą wyprzedzać aktualnie odtwarzany materiał. |
| DL / AVG / MAX | Czas pobierania ostatniego poprawnego segmentu, średnia i maksimum od startu sesji. Obejmuje istniejącą operację HTTP, nie czas oczekiwania na dostępność segmentu live. |
| RX | Rozmiar ostatniego segmentu × 8 / czas pobrania w ms; wynik w kb/s, nie szybkość całej sesji. |
| DL/RT | Czas pobrania / długość audio segmentu × 100%. Progi kolorystyczne 25 / 50 / 100%. |
| MB | Suma bajtów poprawnie pobranych segmentów TS, w dziesiętnych MB, bez dodatkowego narzutu sieci. |
| P | Istniejący licznik ponownego buforowania po rozpoczęciu odtwarzania. |
| ERR | Nieudane żądania HTTP (także token/playlisty), niepoprawne odpowiedzi segmentów; nie licznik przerw w odsłuchu. |
| GAP | Nieciągłości numeracji segmentów obsłużone w dekoderze. |
| REC | Kolejne próby uzyskiwania adresu transmisji po pierwszej próbie; nie gwarantowane wznowienia audio. |
| DEC / I2S ERR | Błędy dekodowania segmentów oraz odrębnie błędy inicjalizacji/zapisu I2S. Nie są bezpośrednim licznikiem rzeczywistych underrunów DAC. |
| TX | Średnia szybkość przekazywania PCM do sterownika I2S (B/s) w ostatnim oknie raportowania. Nominalne 192000 B/s przy 48 kHz stereo 16-bit. |
| BCK/LRCK/DIN | Odczyty istniejącego PCNT, narastające zbocza na GPIO 2/3/4, nie pomiar oscyloskopem na DAC. Brak pomiaru to `--`. |
| PMT/META PID/TAGI/PES/PES ERR | Snapshot istniejącego parsera ID3 publikowany po dekodowaniu segmentu; liczniki parsera zerują się również przy nieciągłości HLS. |
| UTWORY / OD ZMIANY | Liczba zmian odebranych metadanych w sesji i czas od ich ostatniej zmiany (odczyt LVGL co 500 ms). Nie liczba unikalnych piosenek ani rzeczywisty czas nagrania. |
| RAM/DMA/LARGEST/PSRAM | Wolna pamięć wewnętrzna, DMA, największy wolny blok DMA, PSRAM. Minima od startu sesji z pomiarów co 2 s, nie absolutne minima sterty. |
| STACK NET/AUDIO | High water mark stosów zadań, w bajtach ESP-IDF. |
| WIFI | RSSI z istniejącego połączenia, odczyt tylko przy pełnej kolejce i co najmniej 8 s rezerwy HLS; bez skanowania Wi-Fi. Niepoprawny, niedostępny lub przeterminowany pomiar pokazuje `--`. |
| UPTIME / SESJA | Czas od startu urządzenia / od ostatniego wyboru stacji lub wznowienia transmisji. |
| AUDIO | Czas próbek PCM poprawnie przekazanych do I2S, nie pomiar na wyjściu analogowym. |
| START PCM | Czas od wyboru stacji do pierwszego poprawnego zapisu PCM, w tym oczekiwanie na zwolnienie poprzedniego silnika. |
| ART / T / A / SD / E | Wyświetlone okładki / zapytania, trafienia utworu, wykonawcy, cache SD, błędy Artwork; liczniki od otwarcia aplikacji. |

## Artwork i mierniki L/R

Mechanizm iTunes PL/DE/US został zaadaptowany z InternetRadio V0.2d Artwork Diagnostics FIX. Osobny moduł i nazwy symboli dekodera JPEG, bez zależności cyklicznej od InternetRadio. Ikona OpenFM jest obrazem zastępczym. Cache skompresowanych JPEG na już zamontowanej microSD (`/sdcard/ofm_artwork`, 16 utworów + 16 wykonawców); brak karty lub montowania nie blokuje odtwarzania. Kod nie montuje ani nie formatuje karty samodzielnie. Guard odracza pobieranie przy braku odpowiedniego zapasu HLS (min. 2 zgodnie raportowane segmenty, 8 s EXTINF), podczas HTTP audio, pierwszych 3 s po PCM i przy niedoborze RAM/DMA. Zachowano konfigurację TLS PSRAM / software AES z projektu. Są to konserwatywne progi przyjęcia dodatkowego zadania, nie gwarancja bezprzerwowego audio. Jeśli warunki nie są spełnione, okładka może pozostać zastępcza.

Miernik L/R FIX4: główny pasek RMS (3 okna po 50 ms próbek, łącznie 150 ms po rozruchu), biały znacznik Peak Hold, przed regulacją głośności (również przy MUTE), 40 segmentów na kanał, -40…+10 dB (skala względna: 0 dB = -10 dBFS, +10 dB = 0 dBFS; bez zmiany amplitudy PCM), Peak Hold 750 ms, odświeżanie co 50 ms z opadaniem 24 dB/s. Mono jest powielane, tak jak w istniejącym torze. Jeden canvas RGB565 w PSRAM, bez FFT i bez dodatkowego zadania audio. Nie jest to klasyczny analogowy VU meter. Przełączenie widoku nie zatrzymuje zbierania danych.

## Zachowane parametry silnika

Kolejka 4 segmentów, prebuffer 3, limit 512 KiB/segment, zadania openfm_net (16 KiB, priorytet 4) i openfm_hls (24 KiB, priorytet 5), I2S0 Philips stereo 16 bit, DMA 8 × 256, GPIO2/3/4, istniejące pobieranie tokenów, parser HLS, dekoder TS/AAC+ i regulacja głośności. Zachowany katalog 200 pozycji, ikona i zegar. Dodano telemetrię w istniejących ścieżkach i osobne zadanie Artwork; nie zmieniono algorytmu buforowania. Nowy odczyt RSSI i operacje Artwork mogą wpływać na obciążenie i wymagają odsłuchu testowego.

## Test odbiorczy

1. Sprawdź build i rozmiar partycji FACTORY przed wgraniem.
2. Odtwórz 90s Dance, przejdź DIAGNOSTYKA → DIAGNOSTYKA kilkanaście razy, sprawdź ciągłość muzyki, brak zerowania liczników i identyczny rozmiar przycisków.
3. Zweryfikuj czerwony wiersz audio, odczyt wszystkich grup na LCD 1024 × 600, wskaźniki i brak zasłaniania klawiatury.
4. Zmieniaj stacje, w tym podczas Artwork, sprawdź MUTE, PLAY/PAUSE, LISTA STACJI, brak ID, EXIT i ponowne otwarcie OpenFM. Następnie sprawdź InternetRadio i SD Audio Player.
5. Po zmianie ID3 sprawdź pobranie okładki, następnie ewentualny cache SD po ponownym starcie. Sprawdź RAM/DMA i przerwy podczas dodatkowego HTTPS.
6. Uruchom co najmniej 30-minutowy odsłuch oraz częste przełączanie stacji. W logu szukaj `OPENFM_UI`, `OPENFM_DIAG [DIAG]`, `OpenFM_ENGINE [FIRST PCM]`, `OFM_ARTWORK`, `[ARTWORK GUARD]` oraz PCNT.

## Stan weryfikacji

- Wykonano kontrolę składni wszystkich pięciu plików C++ przy użyciu g++ C++17 i zastępczych nagłówków ESP-IDF/LVGL/FreeRTOS. Nie są to rzeczywiste nagłówki SDK, więc nie jest to potwierdzenie zgodności API/ABI ani udana kompilacja firmware.
- Test hostowy na kodzie silnika: EXTINF o różnych długościach, sumowanie i odejmowanie rezerwy, brak EXTINF, statystyki kolejki, maksimum L/R, warunki guard i snapshot/reset parsera ID3 – zaliczone.
- Rzeczywista kompilacja C dekodera JPEG na hoście oraz dekodowanie obrazu 100×100 RGB565; równoczesne linkowanie z oryginalnym dekoderem InternetRadio bez konfliktu symboli – zaliczone.
- Kompilacja w ESP-IDF 5.5.5, linkowanie pełnego firmware, fizyczny LCD, działanie sieci, RSSI, cache SD, audio i stabilność długotrwała: do wykonania na sprzęcie.

### FIX4 – Responsive RMS + Artwork Guard

Log `[LEVEL]` raz na około sekundę audio: RMS150 i PEAK150 w rzeczywistych dBFS, CREST w dB (różnica peak i RMS z tego samego okna), osobno L/R. Cisza: -inf, crest --. Pasek pozostaje na skali względnej -40…+10 dB (offset +10 dB), bez zmiany sygnału audio. Okno jest zerowane przy zmianie formatu, stacji, nieciągłości i ponownym buforowaniu. Próbki 32-bitowe analizowane z precyzją amplitudy 16 bitów.

FIX4: próg Artwork 2 segmenty i co najmniej 8000 ms znanego EXTINF, zgodność liczników kolejki obowiązkowa. Próg prebuffer audio nadal 3. Retry przy zajętym HTTP 1 s, przy zbyt małym zapasie 2 s, pozostałe bez zmian. FIX3 już zachowywał URL JPEG w SearchState dla tej samej generacji metadanych; FIX4 zachowuje ten mechanizm i dodaje komunikaty JPEG deferred / RESUME JPEG bez ujawniania URL. Odczyt http_busy jest warunkiem wejścia, nie gwarantuje wyłączności HTTP audio przez cały transfer JPEG. RSSI i diagnostyka pamięci bez zmian. Testy na urządzeniu wymagane, szczególnie odsłuch podczas Artwork.
