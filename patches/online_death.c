#include "gameplay.h"
#include "online_game.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))

void racer_native_death_request(unsigned char *);

RECOMP_PATCH void func_8006FDE4(unsigned char *pod) {
    if(racer_online_active() && racer_online_remote(pod)) {
        I(pod,0x60)&=~0x1000u;
        return;
    }
    racer_native_death_request(pod);
}
