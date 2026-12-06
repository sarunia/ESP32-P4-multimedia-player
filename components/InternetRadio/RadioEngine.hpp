#pragma once
#include <string>
#include <cstdint>
namespace radio_engine {
struct Info {std::string artist,title,format,status="Gotowy";uint32_t rate=0,bits=0,bitrate=0;};
bool start(const std::string&);void stop();void mute(bool);bool running();Info info();
}
