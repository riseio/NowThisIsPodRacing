#pragma once
#include "graphics.h"
#define RACER_SPRITE_CAPACITY 280
typedef struct {
    short x,y,pivot_x,pivot_y;
    float width,height,angle;
    u32 flags;
    unsigned char red,green,blue,alpha;
    void *texture;
} RacerSprite;
_Static_assert(sizeof(RacerSprite)==32,"Racer sprite ABI");
extern RacerSprite racer_sprites[RACER_SPRITE_CAPACITY];
void racer_retire_sprite_references(unsigned int first_free);
void racer_initialize_sprite_storage(void);
