# RadioBrowser V0.1 FIX15 - Extended PSRAM & Memory Fragmentation Protection TEST

## Instalacja FIX15 (na FIX14b)

Wykonaj kopie `components/RadioBrowser`, `components/InternetRadio/RadioEngine.cpp`,
`components/InternetRadio/RadioEngine.hpp` i `sdkconfig` poza drzewem `components`.
Rozpakuj archiwum do katalogu `firmware/brookesia`, nadpisujac tylko dostarczone pliki.
Archiwum zawiera kompletny komponent RadioBrowser i trzy pliki wspolnego komponentu
InternetRadio: RadioEngine.cpp, RadioEngine.hpp, RadioExternalWorker.hpp. Nie usuwaj
pozostalych plikow InternetRadio; wymagane sa dotychczasowe kodeki, parsery, Artwork,
RadioPcmPolicy i RadioTlsGuard z dzialajacej konfiguracji V0.2f FIX3. Bazowy silnik
pochodzi z InternetRadio V0.2e Buffer Diagnostics TEST, uzywanego w tej konfiguracji.
Nie zmieniaj OpenFM, SDAudioPlayer, ESP-Hosted, sdkconfig ani tablicy partycji.

Potwierdzono w konfiguracji uzytkownika: `CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM=y`,
`CONFIG_SPIRAM_XIP_FROM_PSRAM=y`, `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y`,
`CONFIG_SPIRAM_RODATA=y`. Przy braku wymaganych opcji kod zachowuje tryb INTERNAL;
awaryjny profil 32 KiB nie jest dostepny bez zewnetrznego stosu API.

```powershell
Get-ChildItem components\RadioBrowser -File | ForEach-Object { $_.LastWriteTime = Get-Date }
$files = "RadioEngine.cpp", "RadioEngine.hpp", "RadioExternalWorker.hpp"
foreach ($file in $files) {
    (Get-Item "components\InternetRadio\$file").LastWriteTime = Get-Date
}
idf.py build
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "RadioBrowser_V01_FIX15_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```

### Zmiany FIX15 i kryteria odbioru

- API: zachowany sprawdzony stos 8 KiB PSRAM. Dodatkowo RadioBrowser uzywa
  `radio_engine::start_with_psram()`; dekoder (24 KiB) i siec audio (12 KiB)
  korzystaja z dwoch statycznych, wielokrotnie wykorzystywanych zadan FreeRTOS.
  Artwork ma osobny staly stos 8 KiB PSRAM. Wszystkie TCB sa w INTERNAL.
  PCM/I2S: 4 KiB INTERNAL, sprzetowa DMA pozostaje w INTERNAL. Stosy PSRAM
  pozostaja uspione po zakonczonej pracy az do restartu, nie przechowuja wtedy
  aktywnych polaczen HTTP, buforow audio ani uchwytow plikow. Dodatkowe 44 KiB
  to nominalna redukcja zajetosci stosow wewnetrznych, nie gwarantowany przyrost DMA.
  InternetRadio nadal wola `start()` z dotychczasowym trybem INTERNAL; wspolny
  silnik ma nowe logi i wewnetrzny statyczny blok kontrolny kolejki sieciowej.
- Zadania zewnetrzne tworzone tylko przy opt-in i odpowiednim XIP. Nie zmieniono
  globalnej polityki alokacji. Jesli tworzenie stosu PSRAM nie powiedzie sie,
  aplikacja raportuje blad zamiast po cichu zuzywac duzy stos wewnetrzny.
  Brak gwarancji zgodnosci wszystkich bibliotek i operacji sprzetowych ze stosem
  PSRAM; konieczny test kodekow, zapisu Artwork na SD, NVS z GUI i przelaczania aplikacji.
- Artwork: przed kazdym uruchomieniem sprawdzamy wiek sesji >=3 s, gotowosc PCM,
  zapas audio oraz dotychczasowe progi DMA 64/48 KiB przed startem i 48/36 KiB
  podczas HTTPS. Dotyczy takze pierwszej proby i odczytu cache, wiec okładka moze
  pojawic sie pozniej. Zachowano dopasowanie, cache i anulowanie generacji.
- API: normalny profil 20/33, maks. 6 porcji, 6 s budzetu dalszych porcji;
  podczas odtwarzania dotychczasowe minima 80 KiB RAM, 64 KiB DMA, 40 KiB
  najwiekszego bloku oraz kontrola zapasu PCM. Tryb zewnetrzny ma 1 KiB rezerwy
  przed startem (z uwzglednieniem wielkosci TCB), zatem 81/65/41 KiB.
- Nowy profil `STOPPED FRAGMENTED` TYLKO przy zatrzymanym audio i zewnetrznym
  stosie API: 10 rekordow na porcje, maks. 12 porcji, 12 s budzetu dalszych
  porcji; 80/64/32 KiB podczas HTTPS, 81/65/33 KiB przed startem. Nadal kontrola
  osobno RAM i DMA, najwiekszy blok, anulowanie, mutex HTTPS, timeout i pacing RX.
  Warunek profilu: DMA largest <48 KiB lub DMA free <72 KiB. Ponowne uruchomienie
  audio w trakcie tego profilu powoduje przerwanie. Jedno automatyczne przejscie
  na profil malych porcji, gdy normalny request przy zatrzymanym audio traci
  wymagany blok; ponowienie tego samego niezuzytego offsetu bez duplikatow.
  Jest to eksperymentalna rezerwa programowa, a nie fizyczne zarezerwowanie
  pamieci dla SDIO. Nie ma gwarancji, ze sterownik nie zaalokuje wiecej pamieci
  asynchronicznie. Nie obnizono progow wspolbieznosci z muzyka.
- Dotychczasowy automatyczny STOP, ponowienie i wznowienie tej samej stacji
  pozostaja. Gdy zasoby nadal ponizej bezpiecznych progow, zachowana poprzednia
  strona i kontrolowany blad, bez petli restartow. Zachowano GUI, presety i ulubione.
- `[ENGINE MEM]` przed/po HTTP open, naglowkach, dekoderze, I2S, zadaniach i cleanup
  pomaga ustalic wlasciciela ubytkow; pomiary wspolbiezne nie dowodza wycieku.

### Oczekiwane wpisy i testy sprzetowe

```text
[WORKER] stack=PSRAM bytes=8192 tcb=INTERNAL ...
[WORKER] rb_decode stack=PSRAM bytes=24576 tcb=INTERNAL ...
[WORKER] rb_net stack=PSRAM bytes=12288 tcb=INTERNAL ...
[STACK POLICY] decoder=PSRAM network=PSRAM PCM=INTERNAL
[WORKER] rb_artwork stack=PSRAM bytes=8192 tcb=INTERNAL ...
[PROFILE] STOPPED FRAGMENTED batch=10 largest_floor=32768
[PROFILE] downgrade to stopped 10 records offset=...
[ENGINE MEM] session resources released DMA=... largest=... PSRAM=...
```

Test od zimnego startu: 80s, kilka stron, 10-20 zmian stacji, 90s podczas muzyki;
powtarzac rozne presety i strony (co najmniej 50 zapytan), wlaczyc FLAC/Vorbis/Opus/AAC,
obserwowac okładki i zapis cache SD oraz ulubione, anulowanie, EXIT i ponowne otwarcie.
Sprawdzic tez InternetRadio, OpenFM, SD Audio Player po zamknieciu RadioBrowser.
Nie uznawac wersji za odebrana przy Guru Meditation, SDIO assert, PCM gap lub utracie
obslugi wyszukiwania. Jesli wystapi blad, zachowac pelny log od boot; nie wylaczac
kontroli zasobow. W razie potrzeby przywrocic oba komponenty z kopii i przebudowac.

Testy hostowe: mock FreeRTOS/HTTP potwierdza dokladny stan FIX14b po STOP
(138391 B RAM, 99291 B DMA, 36864 B largest), profil 10 rekordow sklada 99 stacji,
zmiane profilu przy spadku largest w czasie HTTP i brak zgody ponizej 32 KiB.
Testy nie odtwarzaja prawdziwej wielozadaniowosci, SDIO, TLS ani pracy dekoderow.
Kompilacja docelowa ESP-IDF i odsluch na plytce nie zostaly wykonane w tym srodowisku.

Dokumentacja SDK: https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/api-guides/external-ram.html

---

## Informacje historyczne (poprzednie opisy, progi i stosy zastapione przez FIX15 powyzej)

Baza: kompletny FIX14a. Pakiet aktualizuje tylko komponent RadioBrowser i testy hosta. ESP-IDF 5.5.5 / ESP32-P4. Zachowano wszystkie filtry, okładki, listę ulubionych, cache, automatyczny STOP/wznowienie z FIX14 i wspólny silnik InternetRadio. Nie zmieniono innych aplikacji ani plików sdkconfig.

## FIX14b - stos API w PSRAM i kontrola fragmentacji

Zgłoszony przypadek: `API: RAM largest: brakuje 2048 B (47104/49152 B)` podczas wyszukiwania 80s. Dotychczasowy guard dodawał 8 KiB rezerwy (7 KiB stos + 1 KiB narzutu) zarówno do wolnej pamięci, jak i do największego bloku. STOP audio może odzyskać łączną pamięć, lecz nie gwarantuje połączenia wolnych bloków rozdzielonych przez żywe alokacje.

### Zalecany tryb PSRAM

- Jeden uśpiony pracownik API na cały czas od pierwszego zapytania do restartu firmware. Stos 8192 B jawnie przydzielany w PSRAM, wyrównanie 16 B; TCB jawnie przydzielany w RAM wewnętrznej. Utworzenie przez `xTaskCreateStatic()`. Nie tworzymy/niszczymy kolejnych stosów przy każdym wyszukiwaniu. Powiadomienia FreeRTOS budzą zadanie tylko na żądanie. Pracownik nie aktualizuje GUI ani nie zapisuje NVS bezpośrednio.
- Deskryptor Job, dane odpowiedzi JSON, cache stron i bufory pomocnicze są nadal zwalniane zgodnie z istniejącym cyklem życia. Jeden stos i TCB pozostają celowo przydzielone również po EXIT; nie ma trwałego klienta HTTP/TLS ani dodatkowych pracowników. To ograniczona alokacja przez cały czas od uruchomienia pierwszego wyszukiwania do restartu urządzenia, a nie zwalnianie całego zadania po każdej stronie.
- Przy typowym TCB (<=896 B) preflight: RAM 81 KiB, DMA 65 KiB, największy blok RAM/DMA 41 KiB. Jeżeli TCB jest większy, rezerwa jest automatycznie zwiększana do sizeof(StaticTask_t)+128 B. Rezerwa pozostaje również przy kolejnych użyciach pracownika. Podczas pracy, przed otwarciem połączenia oraz w trakcie odbioru nadal RAM 80 KiB, DMA 64 KiB, największy blok 40 KiB. Nie przenosimy buforów SDIO/I2S DMA do PSRAM. Nie obniżamy progów aktywnego HTTPS. To heurystyka kontroli zasobów, nie fizyczna rezerwacja dla sterownika.
- W porównaniu z dynamicznym stosem 7168 B można odzyskać około 7 KiB wewnętrznej pamięci w trakcie API. Rzeczywista różnica zależy od alokatora i TCB. Nie jest to usunięcie przyczyny pozostających alokacji sieciowych ani gwarancja każdego wyszukiwania. Jeśli po realnej alokacji lub w trakcie transmisji guard nie przejdzie, pozostaje recovery FIX14 i bezpieczne zakończenie.
- Ustawienia wymagane do włączenia tego trybu: `CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM=y`, obsługa statycznego tworzenia zadań, `CONFIG_SPIRAM_XIP_FROM_PSRAM=y` lub oba `CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y` i `CONFIG_SPIRAM_RODATA=y`. Z logów dotychczasowego firmware wynika, że .text i .rodata są już mapowane XIP do PSRAM. Nie zakładamy, że opcja zewnętrznych stosów jest włączona. Przed zmianą wykonaj kopię sdkconfig. W `idf.py menuconfig` wyszukaj symbol FreeRTOS (dokładnie `FREERTOS_TASK_CREATE_ALLOW_EXT_MEM`, klawisz `/`), włącz możliwość zewnętrznych stosów, zapisz, sprawdź konfigurację po kompilacji. Nie włączaj globalnego automatycznego przenoszenia wszystkich stosów. Pozostaw TLS PSRAM i XIP z dotychczasowej konfiguracji. Jeśli symbol lub wymagane XIP są niedostępne, kompiluje się tryb wewnętrzny. Weryfikuj log `[WORKER] stack=PSRAM bytes=8192 tcb=INTERNAL ...` (jednorazowo) oraz `[WORKER] dispatch stack=PSRAM` (na zapytanie). Nie wystarczy sam napis FIX14b na ekranie.
- Dokumentacja ESP-IDF 5.5 / P4: https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/api-guides/external-ram.html . Przy XIP z PSRAM cache pozostaje dostępny podczas operacji SPI1 flash; mimo to pełna zgodność zadania z bibliotekami i współbieżnością NVS/SDIO wymaga testu sprzętowego. Nie przenosimy stosów audio, Artwork ani GUI.

### Tryb bez zmiany sdkconfig (INTERNAL)

Gdy warunki kompilacji dla PSRAM nie są spełnione, nadal dynamiczny stos 7 KiB w RAM wewnętrznej. Preflight wolnej RAM 88 KiB i DMA 72 KiB bez zmian, największy blok 42 KiB zamiast 48 KiB. Alokator nie musi dzielić największego bloku na potrzeby stosu. Po utworzeniu zadania sprawdzana jest rzeczywista rezerwa 40 KiB, zanim rozpocznie się HTTP. Jeżeli stos podzieli blok 47104 B i pozostanie mniej niż 40 KiB, HTTPS nie ruszy; recovery może zadziałać lub zapytanie zostanie bezpiecznie zakończone. Dlatego wariant PSRAM jest zalecany do testu dokładnie zgłoszonego przypadku. Log `[WORKER] stack=INTERNAL bytes=7168; ...` oznacza ten wariant, a nie działający stos PSRAM.

### Test sprzętowy

1. Rozpakować w brookesia, nadpisując FIX14a. Włączyć opcję zewnętrznych stosów przy zachowaniu istniejącego XIP. `idf.py build`, `idf.py -p COM4 app-flash monitor`. Nie włączać heap tracing na pierwszy test. Sprawdzić `[WORKER] stack=PSRAM`.
2. Wyszukać 80s, przełączać gatunki i strony podczas audio. Zapisać logi. Sprawdzić przypadki największego bloku 41-48 KiB oraz DMA 65-72 KiB. Porównać `[MEM] launch` / `search worker` / `worker idle (PSRAM)` i `[HTTP DELTA]`.
3. Anulować wyszukiwanie, ponowić, ręcznie STOP, przetestować automatyczne recovery i wznowienie. EXIT, ponownie otworzyć aplikację, sprawdzić że używa tego samego pracownika. Sprawdzić ulubione (NVS), okładki (SD), OpenFM, InternetRadio i SD Audio Player.
4. Kontrolować `[STACK] API high water mark` (w trybie stałego zadania minimum narastające od utworzenia), błędy SDIO, PCM, Guru/Assert. Przy problemie wyłączyć zewnętrzne stosy i przywrócić kopię sdkconfig, a w razie potrzeby FIX14a. Nie zmniejszać progów aktywnej ochrony.

Testy hosta: 9 uruchomień (API INTERNAL i trace, PSRAM worker mock, historia, typy, presety, trace lifecycle, RMS, Artwork z rzeczywistym JPEG). Nowy test symuluje 47104 B, jedno utworzenie i wielokrotne użycie, odmowę przy <40 KiB w czasie pracy, błąd tworzenia i anulowanie. To nie jest rzeczywista alokacja ESP32-P4 ani test FreeRTOS współbieżności, TLS, SDIO, GUI lub kompilacji docelowej. Pełna kompilacja ESP-IDF 5.5.5 i test na urządzeniu pozostają konieczne.

## Wcześniejsze informacje techniczne (od FIX14a)

Poniższe sekcje zachowano dla kontekstu. Bieżące ustawienia opisane powyżej mają pierwszeństwo, szczególnie w zakresie stosów i progów preflight.

## FIX14a — formularz wyszukiwania
- Drugi rząd presetów: 80s, 90s, ITALO DISCO, EURODANCE, ROCK, JAZZ. Każdy preset zastępuje kryteria, a nie dodaje do poprzedniego filtra. Nadal wymagane SZUKAJ.
- INFO na dole pokazuje rozpoznany preset lub WLASNY, nazwę, gatunek, kraj, język, kodek, zakres bitrate, sortowanie i stan hidebroken. Aktualizacja po zmianach pól; długie wartości skracane tylko w podglądzie. WYCZYSC przywraca domyślny TOP.
- Rozszerzono listę gatunków i bitrate do 10000 kb/s. Bez zmian API, odzyskiwania pamięci, Artwork, cache, silnika i sdkconfig. Formularz nadal zwalniany po opuszczeniu.
- Test hosta test_search_presets.cpp sprawdza 11 presetów, podsumowania i kodowanie parametrów. Układ i zdarzenia LVGL wymagają testu na ekranie 1024x600.

## FIX14 — automatyczne odzyskiwanie zasobów
- Zachowane cache HIT bez HTTPS, dotychczasowe zwalnianie GUI/strony/Artwork oraz 5 s oczekiwania na pamięć. Jeżeli Guard nadal blokuje start, przy niestabilnej pamięci, nieudanym starcie zadania lub wyniku GUARD (także stronie częściowej), podczas aktywnego audio wykonywana jest najwyżej jedna próba awaryjna: STOP, oczekiwanie na zakończenie silnika i stabilny heap, ponowienie tego samego zapytania/offsetu. Przy częściowym wyniku GUARD ponowienie zaczyna stronę od początku. Bez zmiany progów i bez resetowania Wi-Fi. Nie jest to naprawa potencjalnych alokacji sterownika.
- Po sukcesie, błędzie lub anulowaniu następuje automatyczne wznowienie tej samej stacji istniejącą ścieżką startu, po co najmniej 500 ms i gdy zadania nie są aktywne. Ręczny STOP, pauza aplikacji i EXIT anulują automatyczny powrót. Wyszukiwanie może przerwać muzykę na kilka lub kilkanaście sekund; ponowienie może nie udać się przy dalszym braku pamięci lub awarii sieci. Logi [RECOVERY] STOP audio, recovery guard passed, resume queued, resume start=1. Potwierdzeniem faktycznego audio jest first PCM, nie samo start=1.
- Deskryptor Job API jawnie alokowany w PSRAM (placement new + destruktor/free, bez fallback do internal); jego stringi nadal używają zwykłego alokatora. Odpowiedź JSON 384 KiB, cache, obrazy, trace i bufory audio już korzystają z PSRAM. Nie przenosimy stosów zadań ani DMA do PSRAM w tym teście. Oszczędność samego Job niewielka i może być zerowa dla DMA przy obecnej polityce malloc.
- Testy hosta API z mock, cache, artwork, RMS i trace; ścieżka odzyskiwania GUI wymaga testu sprzętowego, brak kompilacji ESP-IDF/LVGL. Sprawdzić normalne wyszukiwanie, blokadę DMA podczas audio, anulowanie, STOP podczas recovery, EXIT, wznowienie po błędzie, cache HIT i ponowne wyszukiwanie. Nie włączać trace na pierwszy test stabilności.

## FIX13b — zwalnianie poprzedniego wyszukiwania i korekta GUI
- Po zatwierdzeniu nowego wyszukiwania, wykonaniu kopii aktualnej strony i przejściu dotychczasowego Guard, lecz PRZED uruchomieniem API, zwalniana jest cała historia starego wyszukiwania. Logi `[PAGE CACHE] CLEAR old search pages=... bytes=...` oraz `[MEM] before/after old search cache release`. Odczyty cache i stronicowanie nadal zachowują limit 30 stron / 1 MiB i LRU. Przy blokadzie przed startem API historia nie jest usuwana. Jeśli rozpoczęte nowe wyszukiwanie zawiedzie lub zostanie anulowane, poprzednia aktualna strona i kursory pozostają do przywrócenia, ale usunięte strony trzeba pobrać ponownie. Brak zmian ulubionych, aktywnej stacji i odtwarzania.
- Usunięty zdublowany dolny przycisk POWROT DO RADIA. Górny przycisk pozostaje, dolny rząd zawiera SZUKAJ i WYCZYSC (oba rozciągnięte przez istniejący flex).
- Cache jest w PSRAM, nie w DMA. Nie jest to naprawa niedoboru DMA; nie zmieniono progów, stosów, RX, Artwork ani wspólnego silnika. Gdy API blokuje DMA, można ręcznie zatrzymać odtwarzanie przyciskiem PLAY/STOP i ponowić wyszukiwanie, bez gwarancji powodzenia. Nie wykonujemy automatycznego STOP.
- Test hosta sprawdza zwolnienie starej historii i niezależność kopii rollback. Kompilacja GUI/ESP-IDF i rzeczywiste pomiary pamięci pozostają do testu sprzętowego.

## FIX13a (historia) — minimalna poprawka
- Stos API 7168 B zamiast 8192 B; narzut admission 1024 B bez zmian. Progi przed startem wynikające z rozmiaru stosu: RAM 88 KiB, DMA 72 KiB, największy blok 48 KiB. Podczas pracy nadal RAM 80 KiB, DMA 64 KiB, największy blok 40 KiB. Artwork i silnik audio bez zmian. Ostrzezenie przy HWM <2048 B: przywrocic stos 8 KiB.
- Przy blokadzie po 5 s raport brakujacych bajtow oraz wartosci dostepnej/wymaganej dla pierwszego niespelnionego warunku. Przy 72691 B DMA nadal brakuje 1037 B. Nie jest to naprawa pozostajacych alokacji.
- RX, porcje 20/33, cache, GUI, tracing i sdkconfig bez zmian. Test hosta nie potwierdza rzeczywistego zuzycia stosu ESP-IDF; sprawdzic HWM rowniez przy bledach TLS i aktywnym tracingu. W razie problemu wrocic do FIX13.

## FIX13 (historia) — RX 20/33 i jeden przycisk SZUKAJ
- Wycofano porcje 50/99. Po utworzeniu zadania API: limit 33 przy DMA >=80 KiB i największym bloku >=56 KiB, inaczej 20, o ile dotychczasowe guardy dopuszczają połączenie. Limit zmniejszany do brakujących rekordów strony. Maks. 6 porcji, budżet startu kolejnych porcji 6 s, częściowe wyniki i rzeczywiste offsety bez zmian. Cache 30 stron / 1 MiB bez zmian. Bez trwałego klienta TLS.
- Odczyt HTTP nadal maks. 2048 B na wywołanie, po każdych odebranych 4 KiB pomiar [RX] i eksperymentalna przerwa 20 ms (min. jeden tick FreeRTOS), między porcjami 250 ms. [RX END] przed zamknięciem klienta. Pomiary całego heapu, nie konkretnego zadania. Nie jest to ogranicznik pakietów SDIO ani gwarancja zmniejszenia alokacji: TCP/lwIP/ESP-Hosted mogą buforować niezależnie od aplikacji. Progi SDIO, bufory, stosy, Artwork i silnik audio niezmienione.
- Na odtwarzaczu usunięto FILTR, poszerzono SZUKAJ na dwa dawne pola. SZUKAJ otwiera pełny formularz z nazwą, gatunkiem, krajem, językiem, kodekiem, bitrate min/max, sortowaniem, sprawdzonymi stacjami, presetami TOP/POLSKA/HI-FI/FLAC/TRENDY. SZUKAJ w formularzu waliduje, zatwierdza i uruchamia stronę 1; wyniki wyświetlane po powodzeniu. WYCZYSC resetuje pola, POWROT DO RADIA bez zatwierdzenia nie zmienia zapisanych kryteriów; podczas wyszukiwania POWROT anuluje. Niepowodzenie zachowuje poprzednią listę i cache. LISTA STACJI i nawigacja bez zmian.
- Heap Tracing opcjonalny: przy włączonym CONFIG_HEAP_TRACING_STANDALONE pierwszy rzeczywiście uruchomiony HTTP katalogu bez audio w danym starcie firmware rejestruje HEAP_TRACE_LEAKS (512 rekordów w PSRAM), od inicjalizacji klienta do jego zamknięcia, następnie pauza nowych alokacji i 250 ms na zwolnienia, stop, dump pamięci internal, deinicjalizacja i zwolnienie bufora. Nie obejmuje alokacji sprzed tego okna ani przerwań ISR (bufor PSRAM). Dump obejmuje internal, nie tylko DMA; zapis globalny, również innych zadań. Nie jest dowodem wycieku. Przy przepełnieniu trace niepełny. Śledzenie może zmienić timing i wynik testu, także przekroczyć budżet zapełniania strony. Nie uruchamia się podczas audio. Bez konfiguracji standalone pojawi się RB_TRACE disabled, nadal działają [RX]/[HEAP]/[HTTP DELTA]. Nie włączać innego jednoczesnego heap tracingu.
- [HTTP DELTA] końcowy pomiar bezpośrednio po fetch i cleanup, przed dodatkowym oczekiwaniem i dumpem śledzenia. [HEAP] HTTP closed po ewentualnym dumpie. Zachować ELF z tej samej kompilacji do dekodowania adresów.
- Najpierw test zwykły: nadpisać komponent, wymusić przebudowę datami plików, idf.py build, app-flash monitor. Wariant śledzenia: zrobić kopię sdkconfig, idf.py menuconfig -> Component config -> Heap Memory Debugging -> Enable heap tracing -> Standalone. Opcjonalnie głębokość 4 (wymaga frame pointers na ESP32-P4; zwiększa obciążenie i zmienia cały firmware). Bez automatycznej zmiany sdkconfig. Zbudować ponownie, wgrać i po restarcie pierwsze wyszukiwanie zrobić bez audio. Po teście wrócić do konfiguracji bez tracingu. Sprawdzić czy konfiguracja board manager nie nadpisuje ustawień. Dokumentacja: https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32p4/api-reference/system/heap_debug.html
- Testy hosta: API w obu wariantach konfiguracji mock, limit 20/33, przerwy RX, historia stron, typy, JPEG/Artwork, RMS i cykl życia trace. Brak kompilacji docelowej ESP-IDF/LVGL i prawdziwego Heap Tracing/SDIO. Żadna inna aplikacja nie została zmieniona; konfiguracja tracingu jest jednak globalna i wpływa na całe firmware.

## FIX12 (historia) — adaptacyjne API, rozdzielenie FILTR/SZUKAJ
- Przed każdą porcją dobór limitu: bez audio 99 przy DMA >=128 KiB i największym bloku >=96 KiB; podczas audio 50 przy DMA >=96 KiB, największym bloku >=72 KiB, gotowym PCM >=450 ms, znanym bitrate, rezerwie sumarycznej >=3000 ms, rate <=48 kHz i bez FLAC; w pozostałych przypadkach 33. Nadal ograniczenie do brakujących pozycji, do 6 porcji, budżet startu kolejnych porcji 6 s, ochrona SDIO i częściowe wyniki. Większa porcja jest eksperymentalna, nie jest gwarancją bezpiecznej alokacji SDIO. Brak trwałego połączenia TLS: klient zamykany po każdej porcji, jak FIX11. Nie zmieniono stosów, bufora odpowiedzi 384 KiB, RX/TX po 2048 B, limitów Guard, silnika audio ani sdkconfig.
- FILTR: pełnoekranowa edycja, ZAPISZ FILTR zatwierdza w RAM i wraca do INFO bez zapytania. POWROT odrzuca niezapisane zmiany (następne otwarcie odtwarza zatwierdzone kryteria). SZUKAJ uruchamia stronę 1 według zapisanych kryteriów i pokazuje listę; niepowodzenie zachowuje wcześniejszy katalog i cache. LISTA STACJI tylko pokazuje wyniki; przyciski stron korzystają z kryteriów aktywnego katalogu, nie z nowego nieużytego filtra. C lub systemowy BACK anuluje trwające wyszukiwanie. Zatwierdzone kryteria nie są zapisywane do NVS.
- [HEAP] HTTP open returned / HTTP headers returned oraz [HTTP DELTA] free DMA before/after/delta, bytes i limit. Pomiary obejmują całkowitą wolną DMA, także zmiany w innych zadaniach. Nie identyfikują właściciela alokacji, nie jest to heap tracing.
- Artwork: filtr reklam ESKA Warszawa i komunikatów Pobierz aplikację, usuwanie początkowego BOM oraz końcowych [Official Audio]/[Official Video] dla zapytania i dopasowania. GUI bez zmian. Brak rekonstruowania złożonych metadanych. Pozostawiono dotychczasowe progi odczytu SD; osobny tryb cache-only przy małej DMA odłożony. Cache kluczy niektórych oczyszczonych metadanych może się zmienić; nie kasować SD.
- Testy hosta: API 99/50/33, offsety, dotychczasowe guardy, stronicowanie, cache, parser, RMS i JPEG. Brak pełnego SDK, kompilacji GUI oraz rzeczywistego testu FreeRTOS/TLS/SDIO. Nie zmieniono innych aplikacji. Przy aktualizacji z FIX11 wystarczy build, bez reconfigure. Porównać liczbę [SEARCH] na stronę i [HTTP DELTA] z FIX11. Sprawdzić również FILTR -> ZAPISZ FILTR -> SZUKAJ i powroty stron z cache.

## FIX11 (historia) — cache stron i diagnostyka sterty
- Baza FIX10. Historia maks. 30 niepustych stron, limit 1 MiB zapisanych danych (bez bieżącego wektora, metadanych i tymczasowej kopii). Bufory serializowane jawnie w PSRAM, odtwarzane bez HTTPS i bez uruchamiania API; trafienia nie zwiększają licznika API OK. LRU według ostatniego użycia. Przechowywane są także rzeczywiste offsety, next_offset, liczba rekordów i status strony częściowej. Powrót zachowuje późniejsze kursory. Ponowne pobranie nieobecnej wcześniejszej strony unieważnia późniejsze wyniki; nowe poprawnie zakończone wyszukiwanie czyści poprzednią historię. Błąd nowego wyszukiwania zachowuje poprzednią historię i listę. EXIT/close czyści cache. Nie zapisuje do SD/NVS/flash. Pusta strona nie jest zapisywana. Zwykły wektor aktualnej strony pozostaje jak w FIX10.
- Trafienie cache nie anuluje Artwork i nie wymaga progów sieciowych. Nie zatrzymuje audio. Przy braku trafienia: anuluj oczekujące Artwork, poczekaj na flagi idle, odczekaj co najmniej 500 ms stabilnych próbek RAM/DMA (tolerancja 512 B, największy blok bez zmian), zwolnij stronę, ponownie odczekaj 500 ms. Jeżeli Guard nadal blokuje, czekaj w timerze do 5 s od zlecenia, bez tworzenia zadania. To heurystyka obserwacji, a nie potwierdzenie fizycznego zwolnienia wszystkich zasobów FreeRTOS/SDIO. W razie niestabilności lub braku rezerwy następuje rollback. Nie obniżono progów Guard ani nie zmieniono porcji 33 rekordów, HTTP RX/TX 2048 B, stosów 8 KiB, Artwork, RMS ani silnika audio.
- Nowe logi [PAGE CACHE] STORE/HIT/MISS/SKIP z liczbą stron i bajtami danych; [RESOURCE WAIT] timeout; [HEAP] RAM/DMA przed HTTP, po HTTP/nieudanym HTTP, po parsowaniu, zwolnieniu odpowiedzi, przed startem i po obserwacji idle. RAM i DMA to nakładające się zbiory capability, nie należy ich sumować. Pomiary nie identyfikują właściciela alokacji. Nie wykonano heap tracing.
- Testy hosta: historia stron (pełne/częściowe, offset, wielokrotny odczyt, LRU 30, limit bajtów, invalidacja, rollback), typy, API, RMS, Artwork. Brak pełnego SDK i kompilacji GUI/FreeRTOS na urządzeniu. Nowe zapytania nadal mogą zostać zablokowane, jeśli pamięć nie wróci. Nie zmieniono konfiguracji CMake. Testować identyczną stację, strony 1–5, potem 5–1–5 podczas audio, także po blokadzie Guard; trafienia nie mogą generować [SEARCH] RB_API. Następnie nowy filtr, anulowanie, błąd i EXIT.

## FIX10 (historia) — powrót do architektury FIX6 i czyste metadane
- BrowserApi.cpp i BrowserApi.hpp są identyczne z FIX6 (także w FIX8). Powrót do tymczasowych niezależnych zadań API/Artwork po eksperymencie FIX9; brak wspólnego workera. Stosy 8 KiB, bufory HTTP katalogu RX/TX po 2048 B, progi Guard bez zmian.
- Zachowano moduł Artwork FIX8, normalizację Special Ver i podobnych skrótów z FIX9, próg 85%, cache oraz zachowanie gotowej grafiki przy zmianie katalogu. Przywrócono plan zapytań FIX8, bez dodatkowego zapytania PL z tym samym tekstem.
- Tylko dwa oddzielne pola wykonawca/tytuł. Limit 96/128 bajtów UTF-8. Odrzucane są puste, identyczne, nieznane, reklamowe pola, wykonawca wyłącznie liczbowy, Various Artists, Power Play, adresy URL i typowe domeny, rekordy z separatorami |, *, " - ", tabulatorami i końcami linii. Nie próbujemy rekonstruować złożonych metadanych. Porównanie pojedynczych pól i ich połączenia z nazwą stacji. Filtr celowo konserwatywny: może pominąć prawdziwe długie tytuły lub nazwy z tymi znakami. Tekst GUI pozostaje oryginalny.
- Bez nowych źródeł okładek, zmian silnika audio i sdkconfig, bez przenoszenia stosów do PSRAM. Nie zmieniono progów preflight cache/HTTPS ani diagnostyki sterty na tym etapie. Odczyt cache nadal wymaga bezpiecznej rezerwy RAM/DMA. Nie ma gwarancji usunięcia ubytku pamięci obserwowanego w FIX8/9: potrzebny porównawczy test sprzętowy.
- Przy aktualizacji z FIX9 można usunąć nieużywany BrowserNetworkWorker.hpp; pakiet go nie zawiera. Wykonać reconfigure, build i app-flash. Cztery testy C++17 hosta przeszły (typy/API/RMS/Artwork z prawdziwym dekoderem JPEG, symulowane HTTP/FreeRTOS). Brak pełnego SDK i testu urządzenia.

## FIX8 — dopasowanie i pomiary DMA (historia)
- Normalizacja tytułu po obu stronach: & = and, końcowy rok 1900–2099 w nawiasach, rok z Remaster/Remastered w nawiasach, Duet With jako gość. Nie usuwamy numerów będących właściwym tytułem ani oznaczeń Part II. Próg 85%, wymóg zgodności głównego wykonawcy i dotychczasowe klucze cache bez zmian.
- Filtr jawnych oznaczeń dżingli (w tym = Jingiel =), serwisów informacyjnych, reklam. Wyliczamy znormalizowane metadane utworu raz na odpowiedź iTunes, zamiast dla każdego rekordu.
- Stos Artwork 8192 B zamiast 10240 B (oszczędność 2048 B w trakcie pracy); próg ostrzeżenia 2048 B wolnego stosu. Nie zmieniono progów DMA 64/48 przed startem i 48/36 podczas HTTPS ani Search Guard API 73/49 przed startem i 64/40 podczas pracy.
- Logi [ARTWORK TIME] completed, [ARTWORK MEM] before worker launch, [MEM] Artwork idle cleanup (GUI observation) po ok. 1 s bez zadania Artwork i API. To obserwacje, nie dowód braku wycieku ani fizyczna rezerwacja DMA. Pomiar może zostać pominięty przy szybkim wznowieniu pracy. Blokada katalogu przy 65779 B wolnej DMA nadal jest oczekiwana; zmniejszenie stosu Artwork nie odzyskuje pamięci, kiedy zadanie już nie działa.
- Nie zmieniono silnika audio, RMS, GUI, CMake ani innych aplikacji. Logo stacji oraz dodatkowe bazy okładek odłożone; na razie testujemy tylko iTunes. Przy aktualizacji z FIX7 wystarczy idf.py build.
- Testy hosta: wszystkie cztery zestawy (Artwork, typy/ulubione, API, RMS) przeszły z -Wall -Wextra -Werror. Dodatkowe przypadki: Amanda Lear, Sade, Youssou N'Dour, Meshuggah, dżingle i zachowanie tytułu Jingle Bell Rock. Brak pełnego SDK i testu na urządzeniu.

## FIX7 — okładki i cache (tylko RadioBrowser)
- Własne pliki BrowserArtwork.cpp/.hpp i namespace browser_artwork, na bazie przetestowanej wersji RadioArtwork V0.2d FIX. Współdzielimy wyłącznie istniejący dekoder JPEG, snapshot silnika oraz mutex/Guard połączeń pomocniczych; nie modyfikujemy InternetRadio, OpenFM, SDAudioPlayer ani ich źródeł. Tag UART `RB_ARTWORK` odróżnia nowy moduł. CMake komponentu zawiera nowy plik źródłowy, dlatego **idf.py reconfigure** przed pierwszą kompilacją FIX7.
- Dopasowanie dokładnego tytułu preferowane w ramach odpowiedzi. Porównanie tytułu podstawowego dla rozpoznanych końcówek Extended Version, Extended Mix, Radio Edit, Remastered, opisów miksów w nawiasach i adnotacji Italo Disco. Różne rozpoznane miksy mają niższy priorytet niż wersja podstawowa. Zachowujemy integralne podtytuły, np. Part II. Goście Ft./feat./featuring (także bez nawiasów) są dodawani do listy wykonawców. Wymagamy zgodnego głównego wykonawcy. Wynik może reprezentować oryginalną wersję albumową zamiast nadawanej wersji Extended/Remix. Nie gwarantujemy identyfikacji konkretnego wydania. W pierwszej kolejności używana jest oryginalna fraza, następnie uproszczona, PL/DE/US. Odstępy między kolejnymi zapytaniami: 2 s zamiast 5 s; pierwsze wystarczająco dobre dopasowanie kończy wyszukiwanie, także jeśli dokładna wersja mogłaby występować w innym katalogu. Zachowano próg punktowy 85 i weryfikację domeny HTTPS grafiki.
- Przykłady z logu FIX6: Scotch - Mirage (Italo Disco) Extended Version / Mirage: A=100, T=90, score=94; Maysa - Silver Bells Ft. Gerald Albright / Silver Bells (feat. Gerald Albright): A=100, T=100, score=100. Wyniki testu na sztucznej odpowiedzi API, nie pomiar z Internetu.
- Filtr metadanych: znane dżingle, 4stream.pl, Unknown, puste pola i prefiks tiktok @ nie uruchamiają zapytań. Dla Various Artists i = POWER PLAY = z separatorem " - " w tytule próbujemy wydzielić wykonawcę i tytuł wyłącznie dla wyszukiwania okładki. Oryginalny tekst utworu na GUI bez zmian. Nie jest to ogólny parser reklam wszystkich stacji.
- Gotowy bitmap RGB565 (128x128, 32768 B PSRAM) zachowywany na ekranie po zmianie strony katalogu i otwarciu filtrów, bez ponownego zlecenia dla zakończonego utworu. Niezakończone zapytanie jest anulowane przed wyszukiwaniem katalogu, po powrocie może zostać wznowione od początku, bez powtórnego zwiększania licznika NEW TRACK tego samego utworu. API i zmiana stacji czekają na zakończenie zadania Artwork; jeśli zadanie nie zwolni zasobów w dotychczasowym limicie 5 s przed startem API, zapytanie katalogowe może zostać anulowane. Podczas nowego wyszukiwania zachowujemy poprzednią grafikę tej samej sesji; po nieudanym dopasowaniu pokazujemy grafikę wykonawcy lub domyślną ikonę. Przy zmianie stacji stara grafika jest czyszczona. Nie dodano etykiety "poprzednia okładka" ani logo stacji.
- Osobny cache `/sdcard/rb_artwork`: 32 sloty utworów + 32 sloty wykonawców, rotacja po hashu z weryfikacją pełnego klucza. Odczyt zgodnych kluczy ze starego `/sdcard/artwork` wyłącznie w trybie odczytu. Nie nadpisujemy cache InternetRadio. Zgodność starego cache nie oznacza, że wszystkie wcześniejsze wpisy będą dostępne (kolizje/rotacja). 16 wpisów RAM ujemnego cache przez 30 min także po potwierdzonym braku dokładnej okładki i dopasowaniu samego wykonawcy; nie zapisujemy ujemnego wyniku po błędzie TLS/HTTP lub Guard. Bez montowania/formatowania SD przez moduł Artwork.
- Search Guard FIX6, stos API 8 KiB, porcje 33 rekordów, RMS, PCM i GUI pozostają bez zmian. Moduł Artwork przed startem zadania wymaga 64 KiB wolnej DMA i 48 KiB największego bloku; podczas HTTPS dodatkowo min. 48/36 KiB, pełny wspólny TLS Guard i kontrola DMA na granicy odczytu. Bufory obrazu i odpowiedzi w PSRAM, stos Artwork nadal 10 KiB. Cache lokalny może być sprawdzony przed osiągnięciem wieku sesji 3 s, lecz HTTPS zachowuje kontrolę wieku i rezerwy audio. To pomiary chwilowe, nie fizyczna rezerwacja pamięci; możliwe opóźnienia okładek przy małej pamięci. Nie dodajemy równoległych źródeł, MusicBrainz ani CAA w FIX7.
- Testy hosta: rzeczywisty kod dopasowania, cJSON, dekoder JPEG z InternetRadio i syntetyczna grafika, cache lokalny i legacy tylko do odczytu, anulowanie oczekującej pracy, zachowanie gotowej grafiki, ponowienie bez duplikacji licznika, filtr dżingla, guard DMA. Testy API/RMS/typów nadal przechodzą. Kontrola składni GUI z mockami LVGL. Testy nie potwierdzają rzeczywistej sieci/TLS, konkurencji FreeRTOS ani kompilacji na ESP32-P4. Regresja pozostałych aplikacji nadal do wykonania (globalny tap linkera pozostał z FIX5).

## FIX6 — optymalizacja pamięci i RMS
- Stos API 8192 B zamiast 12288 B. Przy pracy zadania odzysk 4096 B; po zakończeniu zadania oba warianty zwalniają stos. Progi podczas pracy pozostają 80 KiB RAM / 64 KiB DMA / 40 KiB largest; przed startem 89 / 73 / 49 KiB (w tym 9 KiB stosu i narzutu). Nie obniżono rezerwy SDIO w zadaniu. Pomiar high water mark nadal aktywny; zbadać rzadkie ścieżki błędów TLS i fallback. Guard nadal może odmówić przy 61,5 KiB DMA z FIX5a.
- Panel diagnostyczny tworzony na żądanie, usuwany w timerze GUI po opuszczeniu. Uchwyty jego dzieci zerowane. Canvas RMS 37000 B PSRAM zwalniany poza odtwarzaczem, odtwarzany przy powrocie. Skala, pozycje i przyciski pozostają identyczne. Aktualizacja pogody i kalendarza GUI tylko w widoku Info, usługi pozostają aktywne. Miernik analizuje PCM także poza Info; rysowanie zmienia tylko segmenty, których stan się zmienił. Wspólne obliczenie amplitudy dla RMS i peak odczytu.
- [LEVEL] raportuje wyłącznie pełne okna 150 ms oraz PEAK150 i CREST z tego samego okna; peak animacji nadal osobny (od ostatniego odczytu GUI). Dla zerowej amplitudy RMS/PEAK -120 dBFS jako umowny dolny limit, crest 0 jako wartość zastępcza.
- [MEM] before diagnostics create / after diagnostics create / before diagnostics release / after diagnostics release / meter canvas released / before engine stop / engine stopped (GUI observation). Ostatni pomiar następuje w timerze po stwierdzeniu zatrzymania silnika; nie mierzy oddzielnego zwolnienia każdego dekodera ani nie gwarantuje zakończenia wszystkich alokacji asynchronicznych.
- Poprawka FIX5a std::max<uint32_t> w BrowserLevelMeter.hpp. Bez zmian wspólnego silnika, FLAC, konfiguracji SDIO, CMake i innych aplikacji. Globalny linker wrap z FIX5 pozostaje, dlatego test regresji nadal wymagany.
- Testy hosta C++17: parser/ulubione, API i progi (w tym największy blok 48/52 KiB), PCM/RMS i oddzielny peak okna. Kontrola składni GUI z mockami, nie test LVGL. Pełny ESP-IDF i sprzęt do weryfikacji.

## FIX5 — diagnostyka i mierniki stereo
- Wiersz nad zegarem: LISTA ULUBIONYCH (węższy, dwuwierszowy) | DIAGNOSTYKA | F+. Przycisk DIAGNOSTYKA podświetla się w aktywnym widoku; ponowne dotknięcie lub systemowy BACK wraca do odtwarzacza. Nie zatrzymuje muzyki. Prawy panel, lista i pełnoekranowe filtry zachowane.
- Pod statusem odtwarzania (y=290) jest pogoda; data y=365, kalendarz y=393. Mierniki L/R y=430, skala y=468, regulacja głośności pozostaje na dole. Geometria 40 segmentów, zielony/żółty/czerwony i biały Peak Hold jak OpenFM FIX4. Canvas 500x37 RGB565 = 37 000 B w PSRAM, zwalniany przez LV_EVENT_DELETE. Brak alokacji podczas analizy próbek. Odświeżanie 50 ms, ukryty canvas nie jest odrysowywany.
- RMS: trzy okna po 50 ms (150 ms), amplituda PCM16 pełna skala 32768, Peak Hold 750 ms, opadanie 24 dB/s. Skala względna -40...+10 dB (0 = -10 dBFS, +10 = 0 dBFS). W logu i diagnostyce rzeczywisty dBFS. Pomiar przed regulacją głośności, na stereo PCM16 po konwersji źródła, nie na oryginalnym 24-bitowym sygnale. Mono jest duplikowane przez istniejący silnik. Częstotliwość pochodzi z Info silnika (odświeżenie co 250 ms), zatem początek / zmiana częstotliwości może mieć krótką zwłokę. Pierwsze okna stopniowo zapełniają się; brak świeżych danych przez 300 ms wygasza wskazania. [LEVEL] co ok. 2 s podczas odtwarzania.
- Nie edytujemy InternetRadio, OpenFM, SDAudioPlayer ani sterownika. Aby uzyskać prawdziwe próbki bez zmiany wspólnego silnika, CMake dodaje globalną opcję linkera --wrap=xStreamBufferReceive. BrowserPcmTap.cpp przekazuje każde wywołanie do oryginalnej funkcji bez zmiany danych ani wyniku; tylko przy aktywnym RadioBrowser i zadaniu inet_radio_i2s z odczytem 512 B analizuje PCM przed gain. W pozostałych aplikacjach tap jest wyłączony. Jest to integracja na poziomie linkera całego firmware, wymaga testu regresji trzech aplikacji. Zależy od obecnego silnika V0.2e/V0.2f (nazwa zadania i rozmiar odczytu). Nie jest gwarancją identycznego timingu innych aplikacji. Nie dodano drugiego dekodera ani zadania audio.
- Diagnostyka lewego panelu: HTTP/ICY, URL, błędy R/P/PCM, bufor sieciowy, PCM i rezerwa, parametry źródła oraz I2S0 stereo 16 bit, RMS dBFS, API (liczba prób OK/błędy i anulowania, czas od zlecenia, wyniki, odrzucenia), RAM/PSRAM/DMA i największy blok, minima z próbek, sesja/audio, ICY, okładki, ostatni wynik API i high water mark stosu. Czas START PCM to przybliżony czas do obserwacji GUI (rozdzielczość timera 250 ms). Brak fałszywych liczników HLS, pomiarów BCK/LRCK/DIN lub RSSI — istniejący snapshot InternetRadio ich nie udostępnia. Panel przewijany pionowo.
- Progi Guard, stos API 12 KiB, porcje 33 rekordy, wyłączony CLICK, buforowanie, cache i ulubione zachowane z FIX4. Nie optymalizujemy stosu w tej iteracji, aby oddzielić wpływ nowego GUI i miernika. Dodatkowy log [MEM] GUI ready. Nie zmieniono metadanych i algorytmu okładek.

## FIX4 — ochrona SDIO i cykl życia GUI
- Log FIX3: przed awarią DMA free=62051 B, largest=28672 B; po starcie API free=49411 B, largest=16384 B. SDIO zażądało 27136 B i wystąpił assert. To przesłanka fragmentacji, nie dowód wycieku.
- Przed xTaskCreate wymagane: RAM free >=93 KiB, DMA free >=77 KiB, największe bloki RAM i DMA >=53 KiB (w tym 13 KiB marginesu na stos i narzut). W zadaniu i na granicach operacji HTTP: RAM free >=80 KiB, DMA free >=64 KiB, największe bloki >=40 KiB. GUARD chroni przed rozpoczynaniem zapytań w znanym niebezpiecznym stanie; nie rezerwuje pamięci dla SDIO i nie gwarantuje braku awarii asynchronicznych.
- Maksymalnie 33 rekordy na zapytanie, do 6 porcji, limit uruchamiania kolejnych porcji 6 s (nie całkowity timeout). Strona nadal maks. 99 pozycji; częściowa strona zachowuje offset. Bufor odpowiedzi nadal w PSRAM.
- Formularz tworzony na żądanie; po opuszczeniu widoku jego dzieci usuwane w timerze GUI, a wartości pól zachowane. Klawiatura tworzona dopiero przy edycji i usuwana w timerze po ukryciu. Podczas aktywnego formularza pozostają pola i przycisk powrotu. Lista wyników zachowuje mechanizm FIX2.
- W tej wersji diagnostycznej CLICK wyłączony. Artwork zatrzymuje oczekujące wyszukiwanie od razu przy wejściu w filtry lub zleceniu API. Aktywne HTTPS kończy się zgodnie z mechanizmem wspólnego mutexa. Nowe zlecenia Artwork wymagają dodatkowo DMA free >=64 KiB i largest >=48 KiB. Audio nie jest zatrzymywane na czas wyszukiwania. Pogoda i kalendarz bez zmian.
- Stos API pozostaje 12 KiB, zadanie nadal tymczasowe. Log [STACK] API high water mark pozwoli dobrać stos po testach. Nie przenosimy stosu do PSRAM bez weryfikacji konfiguracji i ograniczeń ESP-IDF.
- Nagłówek WYNIKI | STR. n | 99 STACJI >>. >> oznacza możliwość dalszego pobierania, nie gwarantuje kolejnej pełnej strony.
- Przy odmowie Guard poprzednie wyniki wracają. W razie potrzeby zatrzymać odtwarzanie ręcznie i ponowić. Jeżeli fragmentacja utrzymuje się także po zatrzymaniu, wyjść z aplikacji i ponownie uruchomić; zachować log.

## Zmiany FIX3 — pełny ekran
- Aplikacja otwiera się w widoku odtwarzacza. FILTR i SZUKAJ otwierają ten sam pełnoekranowy formularz 1024 × 600, niezależny od dwóch paneli odtwarzacza.
- Pola i listy wyboru 50 px, szybkie filtry 52 px, przyciski dolne 54 px; czcionki 22/24 px. Klawiatura 282 px wysokości pojawia się po dotknięciu pola. Cztery edytowalne pola pozostają nad klawiaturą; dolne filtry chwilowo są zasłonięte. Zatwierdzenie lub anulowanie klawiatury ją chowa.
- POWROT DO RADIA w nagłówku i na dole wraca do widoku odtwarzania, nie do launchera i nie do listy. Anuluje aktywne wyszukiwanie, nie zatrzymuje audio. Przycisk systemowy BACK w widoku filtrów ma tę samą funkcję.
- Po poprawnym wyszukaniu następuje powrót do dwupanelowego widoku wyników. Po błędzie formularz pozostaje widoczny; można ponowić próbę lub wrócić do odtwarzacza. Parametry filtrów pozostają zapamiętane w ramach sesji.
- Mechanizmy FIX2, silnik audio i pozostałe aplikacje niezmienione. Testy hosta nie weryfikują LVGL na LCD; sprawdzić w szczególności listy rozwijane, klawiaturę, powrót podczas wyszukiwania i rozmiar firmware.

## Zachowane zmiany FIX2
- Przed wyszukiwaniem poprzednia strona jest serializowana bezpośrednio do PSRAM (maks. 1 MiB); rekordy i pojemność zwykłego wektora są zwalniane przez swap, etykiety starej listy czyszczone. Pula 15 obiektów LVGL pozostaje. Po błędzie lub anulowaniu poprzednia strona jest odtwarzana; po sukcesie kopia jest zwalniana. Aktywna stacja jest osobną kopią, ulubione i audio nie są usuwane.
- Uruchomienie zadania jest odroczone o cykl timera GUI po zwolnieniu strony. Stare wyniki nie są przechowywane jako drugi pełny katalog. W przypadku braku PSRAM na kopię wyszukiwanie nie startuje.
- 1200 ms łącznej rezerwy dla zwykłego audio, PCM min. 300 ms; FLAC, >96 kHz lub >2 Mbit/s i CLICK zachowują 2000 ms. Wspólny TLS Guard pozostaje; dodatkowe progi FIX4 opisano powyżej. Czekanie na zgodę Guard: 3 s, CLICK 0,5 s. Operacje HTTP mogą trwać dłużej (timeout i próby serwerów); nie jest to gwarancja przerwy krótszej niż 3 s. Przy spadku PCM/DMA podczas odczytu odpowiedzi zapytanie jest przerywane na granicy odczytu.
- CLICK wyłączony w FIX4. Nie uruchamia się nowych wyszukiwań okładek w widoku filtrów i w czasie aktywnego zapytania. Nie wywłaszczamy trwającej operacji HTTPS Artwork/pogody, nie zatrzymujemy odtwarzania.
- Do 6 porcji po maks. 33 rekordy API na jedną stronę (max 99 obsługiwanych wyników). Kolejne porcje pobierają co najwyżej brakującą liczbę pozycji, do 33 rekordów; offset liczony jest od rzeczywistych rekordów, nie od liczby zaakceptowanych. Dodatkowe porcje nie startują po 6 s od rozpoczęcia pobierania lub przy zajętym mutexie. Częściowy sukces nie wymusza dalszych prób; dostępna następna strona. Zmiana filtrów zeruje offset; powrót przelicza późniejsze kursory. Dane serwera mogą zmieniać się pomiędzy zapytaniami.
- Liczniki odrzuceń: invalid, HLS, codec, broken, bitrate, duplicate. HLS nadal nieobsługiwane w tej aplikacji. `url_resolved` zachowane jako drugi adres w RAM, pojedyncza próba alternatywy przed pierwszym PCM po nieudanym starcie strumienia. Nie wyłączono TLS. Zapis NVS RBF1 pozostaje zgodny z FIX1; adres alternatywny nie jest osobno zapisywany w NVS.
- Logi pamięci przed/po zwolnieniu strony, uruchomieniu zadania, zamknięciu HTTP, parsowaniu, zwolnieniu odpowiedzi, przed usunięciem zadania, po instalacji strony i po ok. 1 s. Na EXIT zwalniane także pojemności wektorów list i kalendarza.
- Rozmieszczenie paneli, ikona launchera i limity ulubionych 99 bez zmian. Napis SZUKAJ zamiast niedostępnej ikony LVGL. Własny piktogram lupy oraz zmiana buforów Hi-Res pozostają na później.

## Instalacja (PowerShell w katalogu brookesia)
Rozpakować ZIP z nadpisaniem `components/RadioBrowser`. Nie kopiować starych plików innych aplikacji. `RadioBrowser_TESTS` to opcjonalne testy hosta, nie komponent ESP-IDF.

```powershell
Get-ChildItem components\RadioBrowser -File | ForEach-Object { $_.LastWriteTime = Get-Date }
idf.py reconfigure
idf.py build
idf.py -p COM4 app-flash monitor 2>&1 | Tee-Object -FilePath "RadioBrowser_V01_FIX12_$(Get-Date -Format 'yyyy-MM-dd_HH-mm-ss').txt"
```
Przy aktualizacji z FIX7 reconfigure nie jest konieczne; przy aktualizacji ze starszej wersji wykonać reconfigure z powodu BrowserArtwork.cpp. Nie używać fullclean bez potrzeby.

## Testy na urządzeniu
1. TOP bez odtwarzania, przejść po 10 stronach w przód i 3 wstecz. Porównać logi [PAGE RELEASE], [PAGE], [MEM].
2. Uruchomić 4YOU.fm MP3 320 kb/s, wyszukiwać nowe strony i filtry przy aktywnym audio. Sprawdzić [RESERVE], R/P/PCM w INET_RADIO i ewentualne słyszalne przerwy.
3. Wyszukać FLAC, sprawdzić wyniki [FILTER] i częściowe strony; 192 kHz/24 bit nadal może buforować, wspólny silnik nie zmieniony. Bezpieczny Guard może odmówić API; wtedy zatrzymać odtwarzanie przyciskiem PLAY/PAUSE i ponowić.
4. Anulować wyszukiwanie C/POWROT; poprzednia lista powinna wrócić. Sprawdzić F+, zapis, odczyt ulubionych po restarcie i EXIT/powrót do InternetRadio.
5. Porównać RAM/DMA largest na tej samej stacji, po takim samym czasie i bez aktywnego Artwork, przed/po serii stron. Nie interpretować każdego spadku jako wycieku.

## Weryfikacja
Dodatkowo FIX4: oba testy hosta przeszły; test odtwarza stan DMA z logu i sprawdza blokadę przed startem zadania oraz spadek największego bloku po starcie, 6 porcji, zachowanie offsetu i brak CLICK. Nie jest to test rzeczywistego sterownika SDIO.
Dwa testy C++17 na komputerze przeszły z -Wall -Wextra -Werror: kodowanie filtrów, parser, limity, zmiana serwera w symulacji, 99 ulubionych, 1200 ms dla MP3, zachowanie Guard Hi-Res, uzupełnianie i kursory, częściowy wynik, kopia strony i przywracanie danych, adres alternatywny w parserze. Testy korzystają z mocków HTTP/FreeRTOS i systemowego cJSON, nie sprawdzają rzeczywistej sieci, LVGL, schedulera ani pamięci sprzętu. Kod GUI i fallback wymagają kompilacji i testu ESP-IDF na urządzeniu. Brak pełnego SDK w środowisku testów hosta.

## Dodatkowe testy FIX5
1. Odtworzyć znaną stację MP3, sprawdzić L/R, skale, Peak Hold, zmienić głośność i wyciszenie (miernik przed gain nie powinien się wyzerować). Pauza, zmiana stacji i EXIT wygaszają miernik.
2. DIAGNOSTYKA podczas odtwarzania; powrót tym samym przyciskiem; sprawdzić brak słyszalnych przerw i poprawne przewijanie URL. Sprawdzić również FILTR, SZUKAJ, F+, wybór z ulubionych oraz strony.
3. Porównać RAM/DMA po uruchomieniu GUI i przy kolejnych wyszukiwaniach; sprawdzić [LEVEL] oraz R/P/PCM. Wykonać test regresji InternetRadio, OpenFM i SD Audio Player po wyjściu z RadioBrowser.
4. Testy hosta FIX5: parser/ulubione, API/Guard, rzeczywiste linkowanie GNU --wrap z symulowanym odbiorem PCM, RMS dla 44,1/48/96/192 kHz, przekazanie próbek bez zmiany, wyłączenie pomiaru dla innych zadań, reset, wygaszenie i opróżnianie peak; kontrola składni GUI z mockami LVGL. Nie wykonano pełnej kompilacji ESP-IDF, testu sprzętowego, pomiaru obciążenia CPU ani oceny wyglądu LCD.
