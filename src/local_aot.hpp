#pragma once
#include <chrono>
#include <cstdint>
#include <string>
#include "local_aot_abi.h"

namespace racer::local_aot {
bool prepare();
const RacerAotModule& module();

struct Status {
    bool active = false;
    bool cancelling = false;
    std::string stage;
    uint32_t completed = 0, total = 0;
    std::chrono::steady_clock::time_point started{};
    std::string error;
};
Status status();
void cancel();
void dismiss_error();

void create_page();
void show_page(bool shown);
}
