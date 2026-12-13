#pragma once
#include <string>
#include <cstdint>
namespace browser_artwork {
enum class Phase : uint8_t { Idle, Wait, Search, Download, Decode, Track, Artist, Cache, Missing, GuardRam, GuardDma, GuardBuf, GuardWait, GuardBusy, GuardTls, HttpError, Error };
struct Diagnostics {
    uint32_t total=0, tracks=0, artists=0, sd=0, errors=0;
    uint32_t last_ms=0, average_ms=0;
    unsigned score=0;
    char country[3]{};
    Phase phase=Phase::Idle;
};
// GUI takes a consistent snapshot; no LVGL access from the worker.
Diagnostics diagnostics();
void reset_diagnostics();
void request(const std::string& artist,const std::string& title);
void stop();
void pause_for_catalog();
bool busy();
// GUI thread only. Returns 1 for new cover, -1 for fallback, 0 unchanged.
int poll(uint16_t* pixels);
}
