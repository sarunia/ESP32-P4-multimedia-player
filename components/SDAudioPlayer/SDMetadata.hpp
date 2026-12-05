#pragma once
#include <string>
#include <cstdint>
namespace sd_meta {
struct Tags { std::string artist,title,album,year; uint64_t duration_ms=0; uint64_t audio_offset=0; uint64_t audio_end=0; };
Tags read(const std::string &path);
}
