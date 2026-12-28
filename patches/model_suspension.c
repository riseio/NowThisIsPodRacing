#include "hooks.h"

extern double racer_frame_delta_seconds;
void func_800155EC(float *,const float *,float,const float *);

static double frame_seconds;
static int steps_left;

void racer_begin_spring_steps(void) {
    double elapsed=racer_frame_delta_seconds;
    if(steps_left || elapsed<=1.0/30.0) return;
    frame_seconds=elapsed;
    if(elapsed>20) elapsed=20;
    steps_left=(int)(elapsed*60.0)+1;
    racer_frame_delta_seconds=elapsed/steps_left;
}
int racer_take_spring_step(float *out,float *position,const float *velocity) {
    func_800155EC(out,position,(float)racer_frame_delta_seconds,velocity);
    if(!steps_left) return 0;
    if(!--steps_left) {racer_frame_delta_seconds=frame_seconds;return 0;}
    for(int a=0;a<3;++a) position[a]=out[a];
    return 1;
}
void racer_spring_begin(RacerRegisters *h) {(void)h;racer_begin_spring_steps();}
int racer_spring_step(RacerRegisters *h) {
    float *position=(float *)(h->r[REG_S0]+0x1E48);
    return racer_take_spring_step(&HOOK_STACK(h,float,0x4C),position,position+3);
}
