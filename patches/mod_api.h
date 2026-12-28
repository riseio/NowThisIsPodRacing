#pragma once
#define RACER_API_IMPLEMENTATION
#include "../sdk/include/racer_api.h"
#undef RACER_API_IMPLEMENTATION
void racer_on_frame(unsigned int frame);
void racer_on_graphics_begin(unsigned int frame);
void racer_on_arena_release(unsigned int first_free);
void racer_retire_node_extensions(unsigned int first_free);
