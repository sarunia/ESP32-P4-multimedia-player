#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
namespace OpenFmMetadata {
void reset();
void feed(const uint8_t *data, size_t size);
bool snapshot(std::string &artist, std::string &title, uint32_t &version);
struct DiagnosticInfo {uint32_t packets=0,tags=0,pes=0,pes_bad=0;uint16_t pmt=0x1fff,pid=0x1fff;};
DiagnosticInfo diagnostic_snapshot();
void publish_diagnostics();
void diagnostics();
}
