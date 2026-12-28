#include "patches.h"

void racer_material_alpha_threshold(unsigned char *material) {
    unsigned int flags=*(unsigned int *)material;
    unsigned int mode=*(unsigned int *)(material+0x18)|*(unsigned int *)(material+0x1C);
    if((mode&3u)!=1u || (flags&8u)) return;
    *(unsigned int *)material=flags|8u;
    material[0x2E]=0x80;material[0x2F]=0x80;material[0x30]=0x80;material[0x31]=0x10;
}
