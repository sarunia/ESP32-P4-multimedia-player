#include "RadioServices.hpp"
#include "RadioTlsGuard.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"
#include "board_storage.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <array>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <ctime>
#include <algorithm>
#include <utility>

namespace radio_services {
namespace {
constexpr char TAG[] = "INET_SERVICES";
std::atomic<bool> active{false}, quit{false};
std::atomic<int> requested{0};
std::mutex lock;
Data data;
unsigned generation = 0;

// The only callers are the service task. Never block the LVGL or audio tasks.
std::string get(const std::string &url, size_t limit) {
    std::unique_lock<std::mutex> gate(radio_tls_guard::auxiliary_mutex(),std::try_to_lock);
    if(!gate.owns_lock()||!radio_tls_guard::permitted(false)){
        ESP_LOGI(TAG,"[AUX TLS] Deferred: buffer, memory or auxiliary HTTPS busy");
        return {};
    }
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.timeout_ms = 5000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.user_agent = "Mozilla/5.0 ESP32-P4";
    auto http = esp_http_client_init(&config);
    if (!http) return {};
    esp_http_client_set_header(http, "Accept-Encoding", "identity");
    esp_http_client_set_header(http, "Accept-Language", "pl-PL,pl;q=0.9");
    std::string result;
    for (int redirect = 0; redirect < 5 && !quit; ++redirect) {
        if (esp_http_client_open(http, 0) != ESP_OK) break;
        esp_http_client_fetch_headers(http);
        int status = esp_http_client_get_status_code(http);
        if (status >= 300 && status < 400) {
            auto error = esp_http_client_set_redirection(http);
            esp_http_client_close(http);
            if (error != ESP_OK) break;
            continue;
        }
        if (status == 200) {
            char buffer[2048];
            // Bound the wall time as well as the amount of data accepted.
            const int64_t began = esp_timer_get_time();
            while (!quit) {
                int size = esp_http_client_read(http, buffer, sizeof(buffer));
                if (size == 0) break;
                if (size < 0 || result.size() + size > limit ||
                    esp_timer_get_time() - began > 20000000) {
                    result.clear();
                    break;
                }
                result.append(buffer, size);
            }
        }
        esp_http_client_close(http);
        break;
    }
    esp_http_client_cleanup(http);
    if (quit) result.clear();
    return result;
}

std::vector<Station> read_bank(int n) {
    char url[180];
    snprintf(url, sizeof(url), "https://raw.githubusercontent.com/sarunia/ESP32_stream/main/radio_v2_bank_%02d", n);
    auto stations = radio_parse::bank(get(url, 256 * 1024));
    if (!stations.empty() || quit) {
        ESP_LOGI(TAG, "Bank %02d GitHub: %u stations", n, (unsigned)stations.size());
        return stations;
    }
    if (board_sdcard_mount() != ESP_OK) return {};
    char path[80];
    snprintf(path, sizeof(path), "%s/bank%02d.txt", BOARD_SD_MOUNT_POINT, n);
    FILE *file = fopen(path, "rb");
    if (!file) return {};
    std::string body;
    char buffer[1024];
    while (!quit && body.size() < 256 * 1024) {
        auto count = fread(buffer, 1, sizeof(buffer), file);
        if (!count) break;
        body.append(buffer, count);
    }
    fclose(file);
    stations = radio_parse::bank(body);
    ESP_LOGI(TAG, "Bank %02d SD: %u stations", n, (unsigned)stations.size());
    return stations;
}

std::string weather_key() {
    if (board_sdcard_mount() != ESP_OK) return {};
    FILE *file = fopen(BOARD_SD_MOUNT_POINT "/weather_key.txt", "r");
    if (!file) return {};
    char buffer[160]{};
    fgets(buffer, sizeof(buffer), file);
    fclose(file);
    auto key = radio_parse::trim(buffer);
    if (key.compare(0, 3, "\xEF\xBB\xBF") == 0) key.erase(0, 3);
    // Reject malformed or placeholder keys; never write the key to logs.
    if (key.empty() || key.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return {};
    return key;
}

std::string hhmm(time_t epoch, long offset) {
    if (epoch <= 0) return "--:--";
    epoch += offset;
    tm local{};
    if (!gmtime_r(&epoch, &local)) return "--:--";
    char text[12]{};
    strftime(text, sizeof(text), "%H:%M", &local);
    return text;
}

double number(const cJSON *parent, const char *name) {
    auto *item = cJSON_GetObjectItem(parent, name);
    return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

void update_weather() {
    auto key = weather_key();
    if (key.empty()) {
        std::lock_guard<std::mutex> guard(lock);
        data.weather = "Brak weather_key.txt na SD";
        data.weather_icon.clear();
        data.weather_details = {"Wpisz swoj klucz OpenWeatherMap"};
        return;
    }
    auto body = get("https://api.openweathermap.org/data/2.5/weather?q=Pi%C5%82a,PL&units=metric&lang=pl&appid=" + key, 32768);
    auto *json = cJSON_Parse(body.c_str());
    auto *main = cJSON_GetObjectItem(json, "main");
    auto *wind = cJSON_GetObjectItem(json, "wind");
    auto *sys = cJSON_GetObjectItem(json, "sys");
    auto *temp = cJSON_GetObjectItem(main, "temp");
    std::string headline = "Pogoda niedostepna", icon;
    std::vector<std::string> details;
    if (cJSON_IsNumber(temp)) {
        char text[160];
        snprintf(text, sizeof(text), "%+.1f C", temp->valuedouble);
        headline = text;
        auto *weather = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "weather"), 0);
        auto *description = cJSON_GetObjectItem(weather, "description");
        auto *icon_item = cJSON_GetObjectItem(weather, "icon");
        if(cJSON_IsString(icon_item)&&icon_item->valuestring)icon=icon_item->valuestring;
        if (cJSON_IsString(description) && description->valuestring) {
            headline += " | ";
            headline += description->valuestring;
        }
        snprintf(text, sizeof(text), "Cisnienie: %.0f hPa | Wilgotnosc: %.0f%%", number(main, "pressure"), number(main, "humidity"));
        details.emplace_back(text);
        snprintf(text, sizeof(text), "Odczuwalna: %+.1f C | Wiatr: %.1f m/s", number(main, "feels_like"), number(wind, "speed"));
        details.emplace_back(text);
        auto *gust = cJSON_GetObjectItem(wind, "gust");
        if (cJSON_IsNumber(gust)) {
            snprintf(text, sizeof(text), "Porywy wiatru: %.1f m/s", gust->valuedouble);
            details.emplace_back(text);
        }
        long tz = static_cast<long>(number(json, "timezone"));
        auto sunrise = hhmm(static_cast<time_t>(number(sys, "sunrise")), tz);
        auto sunset = hhmm(static_cast<time_t>(number(sys, "sunset")), tz);
        details.push_back("Wschod: " + sunrise + " | Zachod: " + sunset);
        ESP_LOGI(TAG, "Weather updated");
    } else {
        details.emplace_back("Sprawdz API i Wi-Fi");
        ESP_LOGW(TAG, "Weather unavailable");
    }
    cJSON_Delete(json);
    std::lock_guard<std::mutex> guard(lock);
    data.weather = std::move(headline);
    data.weather_icon = std::move(icon);
    data.weather_details = std::move(details);
}

void update_calendar() {
    auto body = get("https://www.kalendarzswiat.pl/dzisiaj", 768 * 1024);
    std::vector<std::string> details;
    auto namedays = radio_parse::namedays(body);
    details.push_back(namedays.empty() ? "Imieniny niedostepne" : "Imieniny: " + namedays);
    // The following selectors come directly from the original ESP32-S3 sketch.
    auto get_text = [&](const char *marker, const char *end) {
        return radio_parse::html_text(radio_parse::between(body, marker, end));
    };
    auto sunrise = get_text("id=\"sunrise_time\">", "</strong>");
    auto sunset = get_text("id=\"sunset_time\">", "</strong>");
    auto length = get_text("id=\"day_duration\">", "</strong>");
    if (!sunrise.empty() && !sunset.empty()) {
        details.push_back("Slonce (Warszawa): " + sunrise + " - " + sunset + (length.empty() ? "" : " | Dzien: " + length));
    }
    auto moonrise = get_text("id=\"moonrise_time\">", "</dd>");
    auto moonset = get_text("id=\"moonset_time\">", "</dd>");
    if (!moonrise.empty() && !moonset.empty()) {
        details.push_back("Ksiezyc (Warszawa): " + moonrise + " - " + moonset);
    }
    size_t moon_panel = body.find("astronomy-panel--moon");
    if (moon_panel != std::string::npos) {
        size_t panel_end = body.find("</section>", moon_panel);
        if (panel_end == std::string::npos) panel_end = std::min(body.size(), moon_panel + 6000);
        auto panel = body.substr(moon_panel, panel_end - moon_panel);
        size_t details_pos = panel.find("moon-phase__details");
        size_t tag = details_pos == std::string::npos ? std::string::npos : panel.find("<strong", details_pos);
        if (tag != std::string::npos) {
            auto phase = radio_parse::html_text(radio_parse::between(panel, ">", "</strong>", tag));
            if (!phase.empty()) details.push_back("Faza Ksiezyca: " + phase);
        }
    }
    size_t holiday_section = body.find("id=\"day-observances-title\"");
    if (holiday_section != std::string::npos) {
        auto list = radio_parse::between(body, "<ul>", "</ul>", holiday_section);
        auto holidays = radio_parse::html_text(list);
        if (!holidays.empty()) details.push_back("Swieta: " + holidays);
    }
    size_t proverb_section = body.find("class=\"day-proverbs");
    if (proverb_section != std::string::npos) {
        auto proverb = radio_parse::html_text(radio_parse::between(body, "<blockquote>", "</blockquote>", proverb_section));
        if (!proverb.empty()) details.push_back("Przyslowie: " + proverb);
    }
    size_t quote_section = body.find("Cytat dnia");
    if (quote_section != std::string::npos) {
        size_t tag = body.find("<blockquote", quote_section);
        if (tag != std::string::npos) {
            auto quote = radio_parse::html_text(radio_parse::between(body, ">", "</blockquote>", tag));
            if (!quote.empty()) details.push_back("Cytat: " + quote);
        }
    }
    ESP_LOGI(TAG, "Calendar: %u items", (unsigned)details.size());
    std::lock_guard<std::mutex> guard(lock);
    data.calendar_details = std::move(details);
}

// Poland CET/CEST without altering the timezone of the factory applications.
void update_date() {
    time_t now = time(nullptr);
    if (now < 1704067200) return;
    tm local{};
    if (!gmtime_r(&now, &local)) return;
    int last = 31 - ((local.tm_wday + 31 - local.tm_mday) % 7);
    bool passed = local.tm_mday > last || (local.tm_mday == last && local.tm_hour >= 1);
    bool summer = (local.tm_mon > 2 && local.tm_mon < 9) ||
                  (local.tm_mon == 2 && passed) || (local.tm_mon == 9 && !passed);
    now += summer ? 7200 : 3600;
    if (!gmtime_r(&now, &local)) return;
    const char *days[] = {"Niedziela", "Poniedzialek", "Wtorek", "Sroda", "Czwartek", "Piatek", "Sobota"};
    const char *months[] = {"stycznia", "lutego", "marca", "kwietnia", "maja", "czerwca", "lipca", "sierpnia", "wrzesnia", "pazdziernika", "listopada", "grudnia"};
    const char *roman[] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII"};
    int year = local.tm_year + 1900;
    bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    char date[80], meta[100], week[8]{};
    snprintf(date, sizeof(date), "%s %d %s %04d", days[local.tm_wday], local.tm_mday, months[local.tm_mon], year);
    strftime(week, sizeof(week), "%V", &local);
    snprintf(meta, sizeof(meta), "Dzien %d | Tydzien %s | Do konca roku: %d", local.tm_yday + 1, week, (leap ? 366 : 365) - local.tm_yday - 1);
    std::lock_guard<std::mutex> guard(lock);
    data.date = date;
    data.day = std::to_string(local.tm_mday);
    data.month = roman[local.tm_mon];
    data.calendar2 = meta;
}

void service_task(void *) {
    // RAM-only bank cache, cleared when the radio is closed. Existing SD banks
    // are never overwritten, even if the GitHub version differs.
    {
        std::array<std::vector<Station>, BANK_COUNT> cache;
        int64_t last_weather = -900000000LL, last_calendar = -3600000000LL;
        while (!quit) {
            int bank = requested.exchange(0);
            if (bank >= 1 && bank <= BANK_COUNT) {
                auto &stations = cache[bank - 1];
                if (stations.empty()) stations = read_bank(bank);
                if (!quit) {
                    std::lock_guard<std::mutex> guard(lock);
                    data.bank = bank;
                    data.generation = ++generation;
                    data.stations = stations;
                }
            }
            update_date();
            auto now = esp_timer_get_time();
            if (!requested && !quit && now - last_weather >= 600000000LL) {
                if(radio_tls_guard::permitted(false)){
                    update_weather();
                    last_weather = esp_timer_get_time();
                }else last_weather=now-590000000LL;
            }
            if (!requested && !quit && now - last_calendar >= 3600000000LL) {
                if(radio_tls_guard::permitted(false)){
                    update_calendar();
                    last_calendar = esp_timer_get_time();
                }else last_calendar=now-3590000000LL;
            }
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
    active = false;
    vTaskDelete(nullptr);
}
}

void start() {
    if (active.exchange(true)) return;
    quit = false;
    requested = 0;
    { std::lock_guard<std::mutex> guard(lock); data = Data{}; }
    if (xTaskCreate(service_task, "radio_services", 16384, nullptr, 3, nullptr) != pdPASS) active = false;
}
void stop() { quit = true; }
bool running() { return active; }
void request_bank(int bank) { requested = bank; }
Data snapshot() { std::lock_guard<std::mutex> guard(lock); return data; }

int saved_bank() {
    nvs_handle_t handle;
    uint8_t bank = 1;
    if (nvs_open("inet_radio", NVS_READONLY, &handle) == ESP_OK) {
        nvs_get_u8(handle, "bank", &bank);
        nvs_close(handle);
    }
    return bank >= 1 && bank <= BANK_COUNT ? bank : 1;
}
size_t saved_station(int bank) {
    nvs_handle_t handle;
    uint8_t station = 0;
    if (nvs_open("inet_radio", NVS_READONLY, &handle) == ESP_OK) {
        char key[12];
        snprintf(key, sizeof(key), "s%02d", bank);
        nvs_get_u8(handle, key, &station);
        nvs_close(handle);
    }
    return station;
}
void save_selection(int bank, size_t station) {
    nvs_handle_t handle;
    if (nvs_open("inet_radio", NVS_READWRITE, &handle) == ESP_OK) {
        char key[12];
        snprintf(key, sizeof(key), "s%02d", bank);
        nvs_set_u8(handle, "bank", static_cast<uint8_t>(bank));
        nvs_set_u8(handle, key, static_cast<uint8_t>(station));
        nvs_commit(handle);
        nvs_close(handle);
    }
}
}
