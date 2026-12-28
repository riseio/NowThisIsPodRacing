#pragma once
void racer_lighting_geometry_reset(void);
void racer_lighting_geometry_step(const void *root, unsigned int command_budget);
const void *racer_lighting_geometry_catalogue(void);
void racer_lighting_geometry_set_quality(unsigned int quality);
