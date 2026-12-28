#include "sprites.h"

RacerSprite racer_sprites[RACER_SPRITE_CAPACITY];
void racer_initialize_sprite_storage(void) {
    unsigned int *words=(unsigned int *)racer_sprites;
    for(unsigned int i=0;i<sizeof(racer_sprites)/sizeof(*words);++i) words[i]=0;
}
void racer_retire_sprite_references(unsigned int first_free) {
    for(unsigned int i=200;i<RACER_SPRITE_CAPACITY;++i) {
        unsigned int source=(unsigned int)racer_sprites[i].texture;
        if(source>=first_free && source<RACER_BASE_RDRAM_END) {
            racer_sprites[i].texture=0;racer_sprites[i].flags&=~0x20u;
        }
    }
}
