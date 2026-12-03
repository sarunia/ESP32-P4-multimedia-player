#pragma once
#include <stdint.h>

namespace openfm_engine {

enum class State : uint8_t { STOPPED, CONNECTING, PLAYING, ERROR, STOPPING };

bool start(uint16_t channel_id);
void stop();
bool is_running();
State state();
unsigned buffered_segments();
unsigned rebuffer_count();
struct AudioInfo {
    uint32_t ts_kbps;
    uint32_t sample_rate;
    uint8_t bits_per_sample;
};
AudioInfo audio_info();
const char *state_text();

} // namespace openfm_engine
