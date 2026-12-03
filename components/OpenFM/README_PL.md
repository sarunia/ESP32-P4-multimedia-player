# OpenFM dla ESP-Brookesia – etap UI / katalog (V0.1-dev)

Ten komponent dodaje osobną aplikację OpenFM do rejestru ESP-Brookesia, wykorzystuje dostarczony katalog 200 stacji i zapewnia ekran wyboru stacji oraz regulację głośności systemowego kodeka.

## Ważne ograniczenie tej wersji

To jest **pierwszy etap integracji interfejsu i katalogu**, a nie gotowy odtwarzacz internetowy. Silnik HLS, pobieranie tokenu OpenFM, demultipleksowanie MPEG-TS, dekodowanie AAC i przekazywanie PCM do ES8311 nie są jeszcze podłączone. Ekran jawnie pokazuje ten stan; wybranie stacji nie uruchamia jeszcze strumienia.

## Integracja

- Katalog pochodzi z pliku użytkownika `OpenFmCatalog(4).cpp` (200 wpisów; ID=0 oznacza niepotwierdzone ID).
- Aplikacja jest automatycznie kompilowana przez glob katalogów komponentów w `main/CMakeLists.txt`.
- Rejestracja pluginu odbywa się przez `ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR`.
- Dodano `OpenFM` do grupy aplikacji multimedialnych w `main/main.cpp`.
- Głośność korzysta z istniejącego `board_codec_volume_set()`.
- Ikona na tym etapie używa tymczasowo zasobu MusicPlayer; docelowa grafika OpenFM wymaga konwersji do LVGL image descriptor i podmiany zasobu.

## Domyślna stacja

Pierwszy wpis katalogu: **90s Dance – OFM168**.
