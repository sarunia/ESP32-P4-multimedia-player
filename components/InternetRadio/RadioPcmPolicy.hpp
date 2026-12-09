#pragma once
#include <cstddef>
#include <cstdint>

namespace radio_pcm_policy {
constexpr std::size_t capacity = 256U * 1024U;
constexpr unsigned frame_bytes = 4; // DAC: stereo signed PCM16
constexpr unsigned start_ms = 120;
constexpr unsigned high_ms = 500;
constexpr unsigned recovery_low_ms = 100;
constexpr unsigned artwork_pcm_ms = 120;
constexpr unsigned artwork_total_ms = 1000;
constexpr std::size_t bytes_for_ms(uint32_t rate, unsigned ms) {
    const uint64_t bytes = (uint64_t(rate) * ms / 1000U) * frame_bytes;
    return bytes > capacity ? capacity : static_cast<std::size_t>(bytes);
}
constexpr uint32_t duration_ms(std::size_t bytes, uint32_t rate) {
    return rate ? static_cast<uint32_t>(uint64_t(bytes) * 1000U / (uint64_t(rate) * frame_bytes)) : 0U;
}
constexpr uint32_t network_ms(uint32_t bytes, uint32_t bitrate) {
    return bitrate ? static_cast<uint32_t>(uint64_t(bytes) * 8000U / bitrate) : 0U;
}
constexpr bool artwork_reserve_ok(uint32_t pcm_ms, uint32_t net_bytes,
                                  uint32_t net_capacity, uint32_t bitrate) {
    if (pcm_ms < artwork_pcm_ms || !net_capacity) return false;
    if (!bitrate) return net_bytes >= net_capacity / 4U;
    return uint64_t(pcm_ms) + network_ms(net_bytes, bitrate) >= artwork_total_ms;
}
}
