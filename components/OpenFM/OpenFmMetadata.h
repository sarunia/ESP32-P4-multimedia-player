#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
namespace OpenFmMetadata {
void reset();
void feed(const uint8_t *data, size_t size);
bool snapshot(std::string &artist, std::string &title, uint32_t &version);
void diagnostics();
}
