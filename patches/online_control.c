#include "gameplay.h"
#include "online_game.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
void func_8006E6F8(unsigned char *);
void func_8006FA08(unsigned char *);

void racer_remote_controls(unsigned char *pod) {
    if(racer_online_remote(pod) && racer_online_human(pod)) func_8006E6F8(pod);
    else F(pod,0x1F0)=F(pod,0x1E88);
}
void racer_control_scales(unsigned char *pod) {
    if(racer_online_active() && !(I(pod,0x60)&0x80)) F(pod,0x22C)=F(pod,0x1AC)=1;
    else func_8006FA08(pod);
}
