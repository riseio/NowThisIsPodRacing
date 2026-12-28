#include "roster.h"
#include "hooks.h"

extern unsigned int racer_pilot_info[23][13];

void racer_exhaust_pose(RacerRegisters *h) {
    static const unsigned char posed[]={4,6,8,10,16};
    int *racer=&HOOK_STACK(h,int,0xA0);
    unsigned int resident=(unsigned int)*racer;
    *racer=-1;
    if(resident>=RACER_PILOTS) return;
    for(unsigned int i=0;i<sizeof(posed);++i)
        if(racer_roster_info[resident][2]==racer_pilot_info[posed[i]][2]) *racer=posed[i];
}
