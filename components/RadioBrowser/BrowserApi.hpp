#pragma once
#include "BrowserTypes.hpp"
namespace browser_api {
struct Result {
    Query query;
    std::vector<Station> stations;
    std::string error,server,warning;
    unsigned raw_count=0,skipped=0,next_offset=0,stack_free=0;
    bool has_next=false;
};
// GUI only starts/cancels/consumes work. The worker never touches LVGL.
bool search(const Query& q);
// Read-only launch guard; actual launch repeats the check.
const char* launch_block_reason();
std::string launch_block_detail();
bool report_click(const std::string& uuid);
bool busy();
void cancel();
void clear();
bool poll(Result& out);
}
