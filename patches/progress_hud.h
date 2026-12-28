#pragma once
#include "sprites.h"
void racer_prepare_progress_hud(void);
int racer_progress_map_hidden(const RacerSprite *);
void racer_draw_progress_map_group(const RacerSprite *);
float racer_progress_hud_bottom(void);
int racer_progress_hud_x(const RacerSprite *sprite,float *x);
int racer_progress_hud_text(unsigned int key,const char *text,short x,short y,const unsigned char color[4]);
