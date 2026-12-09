#pragma once
#include <string>
#include <cstdint>
namespace radio_artwork {
void request(const std::string& artist,const std::string& title);
void stop();
// GUI thread only. Returns 1 for new cover, -1 for fallback, 0 unchanged.
int poll(uint16_t* pixels);
}
