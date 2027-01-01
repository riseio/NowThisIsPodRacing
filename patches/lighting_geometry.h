#pragma once
void racer_lighting_geometry_reset(void);
void racer_lighting_geometry_step(const void *root, unsigned int command_budget);
const void *racer_lighting_geometry_catalogue(void);
unsigned int racer_lighting_route(float (*places)[3], unsigned int capacity);
int racer_lighting_geometry_floor(float *height);
void racer_lighting_geometry_set_quality(unsigned int quality);
