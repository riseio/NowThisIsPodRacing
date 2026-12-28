#include "patches.h"

extern double racer_frame_delta_seconds;
extern const float racer_hover_airborne_distance;
double racer_hover_step_seconds;
void racer_native_hover_height(unsigned char *,float *,float);

RECOMP_PATCH void func_800672D4(unsigned char *pod,float *position,float clearance) {
    double elapsed=racer_frame_delta_seconds,previous_step=racer_hover_step_seconds;
    racer_hover_step_seconds=elapsed;
    if(!(elapsed>1.0/20.0)) {
        racer_native_hover_height(pod,position,clearance);
        racer_hover_step_seconds=previous_step;return;
    }
    unsigned int steps=16384;
    if(elapsed<16384.0/60.0) {
        steps=(unsigned int)(elapsed*60.0);
        if((double)steps<elapsed*60.0)++steps;
    }
    racer_hover_step_seconds=elapsed/(double)steps;
    int measured=clearance<=racer_hover_airborne_distance;
    float total=0;
    for(unsigned int i=0;i<steps;++i) {
        float before[3],direction[3],length=0;
        int surface=(*(unsigned int *)(pod+0x64)&0x400)!=0;
        for(int a=0;a<3;++a) {
            before[a]=position[a];
            direction[a]=surface?-*(float *)(pod+0x160+a*4):*(float *)(pod+0x194+a*4);
            length+=direction[a]*direction[a];
        }
        racer_native_hover_height(pod,position,clearance);
        float movement=0;
        for(int a=0;a<3;++a)movement+=(position[a]-before[a])*direction[a];
        if(measured && length>0)clearance-=movement/length;
        total+=*(float *)(pod+0x1B0);
    }
    *(float *)(pod+0x1B0)=total;
    racer_hover_step_seconds=previous_step;
}
