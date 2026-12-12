#pragma once
#include <stdint.h>
#include "OpenFmLevelMeter.hpp"

namespace openfm_engine {

enum class State : uint8_t { STOPPED, CONNECTING, PLAYING, ERROR, STOPPING };

bool start(uint16_t channel_id);
void stop();
void set_muted(bool muted);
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
struct SegmentInfo {
    uint32_t count;
    uint32_t bytes;
    int64_t sequence;
};
SegmentInfo segment_info();
struct Diagnostics {
    uint32_t http_status=0, download_ms=0, duration_ms=0, max_ms=0, rx_kbps=0;
    uint64_t download_sum_ms=0, total_bytes=0;
    uint32_t last_bytes=0;
    int64_t last_sequence=-1;
    uint32_t downloaded=0, errors=0, gaps=0, recoveries=0, decoder_errors=0, i2s_errors=0;
    uint32_t queue_ms=0, queue_unknown=0, queue_min=4, queue_samples=0;
    uint64_t queue_sum=0;
    uint32_t channels=0, bck_hz=0, lrck_hz=0, din_edges=0, tx_bps=0;
    uint32_t net_stack=0, audio_stack=0;
    uint64_t audio_us=0;
    int64_t started_us=0, first_pcm_us=0;
    int rssi=0;
    int64_t rssi_sample_us=0;
    bool rssi_valid=false, tls_ok=false, tls_known=false, http_busy=false;
    bool bck_valid=false,lrck_valid=false,din_valid=false;
    uint32_t queue_count=0;
};
Diagnostics diagnostics();
LevelInfo take_levels(); // RMS window and peaks since previous GUI read
const char *state_text();

} // namespace openfm_engine
