#include "gameplay.h"
#include "hooks.h"
#include "online_game.h"

enum {
    SP_DEBUG_NEXT=0x5C,SP_DEBUG_PREVIOUS=0x60,SP_TAUNT=0x64,SP_CAMERA=0x70,SP_LOOK_BACK=0x74,
    SP_BOOST=0x7C,SP_ROLL_RIGHT=0x84,SP_ROLL_LEFT=0x88,SP_BRAKE=0x8C,SP_REPAIR=0x90,SP_TILT=0x94,
    SP_STEERING=0x9C,SP_ACCEL=0xA4,SP_IMPAIRED=0xA8,SP_PLAYER=0xD0,SP_ACCEL_EDGE=0xD8,
    SP_ACCEL_HELD=0xDC,SP_BOOST_READY=0xE0
};
#define PITCH 18
#define DECODED(offset) HOOK_STACK(h,int,offset)
#define FLAGS(pod) (*(unsigned int *)((pod)+0x60))
#define THRUST(pod) (*(float *)((pod)+0x18C))
#define SPEED(pod) (*(float *)((pod)+0x1A0))
#define SCORE(pod) (*(unsigned char **)((pod)+0x1E70))
#define PLAYER(pod) (SCORE(pod)[0x10])

extern unsigned int racer_game_render_flags;
int racer_update_boost_charge(void *pod,int player);
void func_8006C6D0(void *,int);
void func_800319F4(unsigned char player,int);

static struct {int twin,remote;float thrust;} control;
static int twin_was_accelerating[4];

int racer_controls_begin(RacerRegisters *h) {
    unsigned char *pod=(unsigned char *)h->r[REG_S0];
    RacerNetInput input;
    control.twin=0;control.thrust=0;
    if((unsigned int)h->r[REG_A1]>=8) h->r[REG_A1]=h->r[REG_T1]=0;
    control.remote=racer_online_input(pod,&input,0);
    if(!control.remote) return 0;
    DECODED(SP_PLAYER)=0;
    DECODED(SP_BOOST)=racer_update_boost_charge(pod,0);
    DECODED(SP_BOOST_READY)=FLAGS(pod)&0x200000;
    DECODED(SP_ACCEL_HELD)=DECODED(SP_ACCEL)=(input.flags&RACER_NET_ACCEL)!=0;
    DECODED(SP_ACCEL_EDGE)=(input.flags&RACER_NET_ACCEL_EDGE)!=0;
    DECODED(SP_BRAKE)=(input.flags&RACER_NET_BRAKE)!=0;
    DECODED(SP_REPAIR)=(input.flags&RACER_NET_REPAIR)!=0;
    DECODED(SP_LOOK_BACK)=(input.flags&RACER_NET_LOOK_BACK)!=0;
    DECODED(SP_ROLL_LEFT)=(input.flags&RACER_NET_ROLL_LEFT)!=0;
    DECODED(SP_ROLL_RIGHT)=(input.flags&RACER_NET_ROLL_RIGHT)!=0;
    DECODED(SP_TILT)=(input.flags&RACER_NET_TILT)!=0;
    DECODED(SP_TAUNT)=(input.flags&RACER_NET_TAUNT_EDGE)!=0;
    DECODED(SP_CAMERA)=DECODED(SP_DEBUG_NEXT)=DECODED(SP_DEBUG_PREVIOUS)=0;
    HOOK_STACK(h,float,SP_STEERING)=input.steering;
    HOOK_FLOAT(h,PITCH)=input.pitch;
    control.twin=(input.flags&RACER_NET_TWIN)!=0;
    control.thrust=input.thrust;
    return 1;
}
int racer_controls_single_pad(RacerRegisters *h) {
    control.twin=racer_uses_twin_engines(PLAYER((unsigned char *)h->r[REG_S0]));
    if(control.twin) h->r[REG_T8]&=~0x02000000;
    return 0;
}
int racer_controls_decoded(RacerRegisters *h) {
    unsigned char *pod=(unsigned char *)h->r[REG_S0];
    if(!control.remote && control.twin) {
        int player=PLAYER(pod);
        float left=recomp_get_racer_action(player,RACER_ACTION_LEFT_ENGINE);
        float right=recomp_get_racer_action(player,RACER_ACTION_RIGHT_ENGINE);
        float turn=(left-right)*0.5f;
        int held=left>0.05f || right>0.05f;
        control.thrust=(left+right)*0.5f;
        DECODED(SP_ACCEL_HELD)=DECODED(SP_ACCEL)=held;
        DECODED(SP_ACCEL_EDGE)=held && !twin_was_accelerating[player&3];
        twin_was_accelerating[player&3]=held;
        HOOK_STACK(h,float,SP_STEERING)=racer_game_render_flags&0x4000 ? -turn : turn;
    }
    if(!racer_online_active()) return 0;
    if(!control.remote) {
        RacerNetInput input;
        input.flags=(DECODED(SP_ACCEL_HELD) ? RACER_NET_ACCEL:0)|(DECODED(SP_ACCEL_EDGE) ? RACER_NET_ACCEL_EDGE:0)|
            (DECODED(SP_BRAKE) ? RACER_NET_BRAKE:0)|(DECODED(SP_REPAIR) ? RACER_NET_REPAIR:0)|
            (DECODED(SP_LOOK_BACK) ? RACER_NET_LOOK_BACK:0)|(DECODED(SP_ROLL_LEFT) ? RACER_NET_ROLL_LEFT:0)|
            (DECODED(SP_ROLL_RIGHT) ? RACER_NET_ROLL_RIGHT:0)|(DECODED(SP_TILT) ? RACER_NET_TILT:0)|
            (DECODED(SP_TAUNT) ? RACER_NET_TAUNT_EDGE:0)|(control.twin ? RACER_NET_TWIN:0);
        input.steering=HOOK_STACK(h,float,SP_STEERING);input.pitch=HOOK_FLOAT(h,PITCH);
        input.thrust=control.thrust;
        racer_online_input(pod,&input,1);
    }
    DECODED(SP_DEBUG_NEXT)=DECODED(SP_DEBUG_PREVIOUS)=0;
    return 0;
}
int racer_controls_thrust(RacerRegisters *h) {
    unsigned char *pod=(unsigned char *)h->r[REG_S0];
    if(!control.twin || (FLAGS(pod)&0x200)) return 0;
    int demo=(*(int *)(SCORE(pod)+8)&8)!=0;
    if(!DECODED(SP_ACCEL) && !demo && HOOK_FLOAT(h,PITCH)<-0.5f && SPEED(pod)<20) return 0;
    THRUST(pod)=DECODED(SP_IMPAIRED) ? control.thrust*0.5f : control.thrust;
    return 0;
}
void racer_controls_debug(void *pod,int player) {
    if(!racer_online_active()) func_8006C6D0(pod,player);
}
void racer_controls_rumble(unsigned char player,int effect) {
    if(!control.remote) func_800319F4(player,effect);
}
