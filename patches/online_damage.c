#include "gameplay.h"
#include "online_game.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))

void racer_native_engine_hit(unsigned char *,int);
void racer_online_native_engine_hit(unsigned char *,int);

RECOMP_PATCH void func_80070764(unsigned char *pod,int side) {
    if(racer_online_remote(pod) && racer_online_human(pod))return;
    if((I(pod,0x60)&0x40) && racer_online_human(pod))
        racer_online_native_engine_hit(pod,side);
    else racer_native_engine_hit(pod,side);
}

void racer_online_commit_engine_hit(unsigned char *pod,int side) {
    unsigned int flags0=I(pod,0x60),flags1=I(pod,0x64),timer=I(pod,0x310);
    I(pod,0x64)&=~0x1C000u;
    racer_online_native_engine_hit(pod,side);
    I(pod,0x60)=flags0;I(pod,0x64)=flags1;I(pod,0x310)=timer;
}
