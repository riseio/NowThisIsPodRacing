#include "gameplay.h"
#include "online_game.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
void racer_native_pod_contacts(unsigned char *);

void racer_online_native_pod_contacts(unsigned char *);
RECOMP_PATCH void func_8006C0D4(unsigned char *pod) {
    if(!(I(pod,0x60)&0x40) || !racer_online_human(pod)) {racer_native_pod_contacts(pod);return;}
    racer_online_native_pod_contacts(pod);
    if((I(pod,0x60)&0x4000) && F(pod,0x30C)<=7.5f) {
        I(pod,0x60)=(I(pod,0x60)&~0x4000u)|0x2000;
        F(pod,0x30C)=3;
    }
}
