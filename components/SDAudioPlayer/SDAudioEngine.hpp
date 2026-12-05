#pragma once
#include "SDMetadata.hpp"
#include <string>
#include <cstdint>
namespace sd_engine {
enum class State { Idle, Opening, Playing, Paused, Ended, Error, Stopped };
struct Info { State state=State::Idle; sd_meta::Tags tags; uint32_t rate=0, bitrate=0, bits=0, channels=0; uint64_t elapsed_ms=0, bytes=0; std::string error; };
bool start(const std::string& path);
void stop(); void pause(bool p); void mute(bool m); bool running(); Info info();
}
