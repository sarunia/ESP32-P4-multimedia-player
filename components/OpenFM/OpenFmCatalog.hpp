#pragma once
#include <stdint.h>
#include <stddef.h>
namespace esp_brookesia::apps::openfm {
struct Station { const char *name; const char *slug; uint16_t fixed_id; };
size_t station_count();
const Station &station(size_t index);
int find_index_by_id(uint16_t id);
}
