#pragma once
#include <string>
#include <cstdint>
namespace radio_engine {
struct Info {std::string artist,title,format,status="Gotowy";uint32_t rate=0,bits=0,bitrate=0;
    // Snapshot only: no FreeRTOS buffer handle is exposed to LVGL.
    std::string url,last_error,icy_name,icy_description;
    uint32_t buffer_bytes=0,buffer_capacity=0,buffer_empty_events=0,reconnects=0;
    uint32_t buffer_min_percent=0,buffer_avg_percent=0,pcm_gaps=0;
    bool buffer_stats_valid=false;
    uint32_t declared_bitrate=0;
    uint32_t pcm_buffer_bytes=0,pcm_buffer_capacity=0,pcm_buffer_ms=0;
    uint32_t pcm_buffer_min_ms=0,pcm_buffer_avg_ms=0;
    bool pcm_output_ready=false, pcm_stats_valid=false;
    uint32_t prebuffer_percent=0, prebuffer_initial_percent=0;
    int http_status=0;
    uint32_t network_kbps=0, session_seconds=0, audio_seconds=0;
    bool network_sample_valid=false;
};
bool start(const std::string&);
// Opt-in for RadioBrowser; other callers keep internal stacks.
bool start_with_psram(const std::string&);void stop();void mute(bool);bool running();Info info();
}
