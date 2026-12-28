#include "sprites.h"

void racer_native_hangar_update(void *);

RECOMP_PATCH void func_8004A880(unsigned char *hang) {
    if(*(unsigned int *)(hang+0x14)&1u)
        for(unsigned int i=200;i<RACER_SPRITE_CAPACITY;++i)
            racer_sprites[i].flags&=~0x20u;
    racer_native_hangar_update(hang);
}
