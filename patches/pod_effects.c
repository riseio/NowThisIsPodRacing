#include "roster.h"
#include "hooks.h"
#include "pod_model.h"

extern unsigned int racer_pilot_info[23][13];

void racer_exhaust_pose(RacerRegisters *h) {
    static const unsigned char posed[]={4,6,8,10,16};
    int *racer=&HOOK_STACK(h,int,0xA0);
    unsigned int resident=(unsigned int)*racer;
    *racer=-1;
    if(resident>=RACER_PILOTS) return;
    for(unsigned int i=0;i<sizeof(posed);++i)
        if(racer_rom_model((int)racer_roster_info[resident][2])==(int)racer_pilot_info[posed[i]][2]) *racer=posed[i];
}

void racer_flap_pose(RacerRegisters *h) {
    unsigned int resident=(unsigned int)h->r[REG_S0];
    if(resident>=RACER_PILOTS) return;
    int pod=racer_rom_model((int)racer_roster_info[resident][1]);
    if(resident<23 && (int)racer_pilot_info[resident][1]==pod) return;
    for(int i=0;i<23;++i) if((int)racer_pilot_info[i][1]==pod) {h->r[REG_S0]=i;return;}
    unsigned int base=racer_resident_base_pilot(resident);
    h->r[REG_S0]=base==23 ? 8:base==24 ? 22:(int)base;
}
