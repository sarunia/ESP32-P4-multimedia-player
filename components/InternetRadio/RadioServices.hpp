#pragma once
#include "RadioParsers.hpp"
#include <cstdint>
#include <ctime>
namespace radio_services {
constexpr int BANK_COUNT = 18;
struct Data {
    int bank = 0;
    unsigned generation = 0;
    std::vector<Station> stations;
    std::string weather = "Pobieranie pogody...", weather_icon;
    std::vector<std::string> weather_details;
    std::string date = "--", day = "--", month = "---", calendar2 = "-";
    std::vector<std::string> calendar_details;
};
void start();
void stop();
bool running();
void request_bank(int);
Data snapshot();
int saved_bank();
size_t saved_station(int);
void save_selection(int, size_t);
}
