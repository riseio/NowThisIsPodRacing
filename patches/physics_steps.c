#include "patches.h"

int racer_online_frozen(void);

extern unsigned char *racer_hangar;
extern double racer_frame_delta_seconds;
extern float racer_roster_ref_80120BF8;
void racer_native_body_pass(void);
void racer_native_contact_pass(void);

double racer_fire_extinguish_chance __attribute__((aligned(8))) = 0.03;
double racer_fire_hazard_chance __attribute__((aligned(8))) = 0.25;
static double exp_nonpositive(double x) {
    if(!(x<0)) return 1;
    if(x<-60) return 0;
    unsigned int halvings=0;
    while(x<-0.5){x*=0.5;++halvings;}
    double term=1,sum=1;
    for(unsigned int i=1;i<14;++i){term*=x/(double)i;sum+=term;}
    while(halvings--) sum*=sum;
    return sum;
}
static double retail_chance(double log_keep,double seconds) {
    if(!(seconds>0)) return 0;
    if(seconds>3600) seconds=3600;
    return 1-exp_nonpositive(log_keep*seconds*30.0);
}
void racer_update_fire_chances(double seconds) {
    racer_fire_extinguish_chance=retail_chance(-0.030459207484708574,seconds);
    racer_fire_hazard_chance=retail_chance(-0.2876820724517809,seconds);
}

static double source_seconds;
static float source_float_seconds;
static unsigned int remaining,substepped;

RECOMP_PATCH void func_8003F474(void) {
    double elapsed=racer_frame_delta_seconds;
    remaining=0;
    if(racer_online_frozen())return;
    if(racer_hangar && *(unsigned int *)(racer_hangar+8)==3 && elapsed>1.0/30.0) {
        unsigned int steps=16384;
        if(elapsed<16384.0/60.0) {
            steps=(unsigned int)(elapsed*60.0);
            if((double)steps<elapsed*60.0)++steps;
        }
        source_seconds=elapsed;source_float_seconds=racer_roster_ref_80120BF8;
        remaining=steps-1;substepped=1;
        racer_frame_delta_seconds=elapsed/(double)steps;
        racer_roster_ref_80120BF8=(float)racer_frame_delta_seconds;
    }
    racer_update_fire_chances(racer_frame_delta_seconds);
    racer_native_body_pass();
}

static void restore_source_interval(void) {
    if(!substepped)return;
    substepped=0;remaining=0;
    racer_frame_delta_seconds=source_seconds;
    racer_roster_ref_80120BF8=source_float_seconds;
    racer_update_fire_chances(racer_frame_delta_seconds);
}
RECOMP_PATCH void func_8003F560(void) {
    if(racer_online_frozen()){restore_source_interval();return;}
    racer_native_contact_pass();
    while(remaining) {
        --remaining;
        racer_native_body_pass();
        racer_native_contact_pass();
    }
    restore_source_interval();
}
