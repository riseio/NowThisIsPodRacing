#include "patches.h"

extern double racer_frame_delta_seconds;
void racer_native_steering_lean(float *lean,float input,float unused,float maximum_turn,float scale);

RECOMP_PATCH void func_800334F4(float *lean,float input,float unused,float maximum_turn,float scale) {
    double elapsed=racer_frame_delta_seconds,step=elapsed;
    unsigned int steps=1;
    if(!(elapsed>0)) return;
    if(!(maximum_turn>0)) {input=0;maximum_turn=1;}
    if(elapsed>=20) step=0.2;
    else if(elapsed>1.0/30.0) {
        steps=(unsigned int)(elapsed*60.0);
        if((double)steps<elapsed*60.0) ++steps;
        step=elapsed/(double)steps;
    }
    racer_frame_delta_seconds=step;
    for(unsigned int i=0;i<steps;++i) racer_native_steering_lean(lean,input,unused,maximum_turn,scale);
    racer_frame_delta_seconds=elapsed;
}
