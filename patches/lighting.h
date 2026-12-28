#pragma once
#include "graphics.h"
void racer_update_lighting(void);
void racer_begin_lighting_frame(void);
void racer_lighting_set_view(Gfx **,int view);
void racer_lighting_restore_view(Gfx **);
void racer_retire_lighting_references(unsigned int first_free);
void racer_reset_lighting_node(const void *node);
int racer_lighting_replaces_shadow(const void *node);
void racer_lighting_caster_only(int enabled);
void racer_lighting_material(const void *batch);
int racer_lighting_begin_node(const void *node);
void racer_lighting_end_node(void);
unsigned int racer_lighting_background(unsigned int native_color);
int racer_lighting_race_view_active(void);
