#include "gameplay.h"
#include "hooks.h"
#include "online_game.h"

extern unsigned int racer_input_pressed[4];
extern float racer_input_forward[4];
int racer_native_boost_charge(unsigned char *pod,int player);
static int boost_player;
static float boost_forward;

RECOMP_PATCH int racer_update_boost_charge(unsigned char *pod,int player) {
    if((unsigned int)player>=4) return 0;
    boost_player=player;
    return racer_native_boost_charge(pod,player);
}
int racer_boost_intent(RacerRegisters *h) {
    unsigned char *pod=(unsigned char *)h->r[REG_S0];
    int held=h->r[REG_A2],activate=h->r[REG_A3];
    float forward=*(float *)((unsigned char *)racer_input_forward+h->r[REG_V1]);
    if(racer_uses_twin_engines(boost_player)) {
        float left=recomp_get_racer_action(boost_player,RACER_ACTION_LEFT_ENGINE);
        float right=recomp_get_racer_action(boost_player,RACER_ACTION_RIGHT_ENGINE);
        held=left>0.05f || right>0.05f;
        activate=racer_input_pressed[boost_player]&1;
        forward=left>right ? left : right;
    }
    if(held && recomp_get_racer_action(boost_player,RACER_ACTION_BOOST)>0.5f) {
        forward=1;
        if(*(int *)(pod+0x210)==2) activate=1;
    }
    racer_online_boost(pod,&held,&activate,&forward);
    boost_forward=forward;
    h->r[REG_A2]=held;h->r[REG_A3]=activate;
    h->r[REG_V1]=(unsigned char *)&boost_forward-(unsigned char *)racer_input_forward;
    return 0;
}
