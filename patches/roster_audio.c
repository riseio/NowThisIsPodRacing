#include "racer.h"
#include "roster.h"

void racer_native_voice_bank_load(unsigned int,int);
int racer_native_voice_busy(unsigned int,int);
void racer_native_voice_playback(unsigned int,int,int,int);
int racer_native_voice_id(unsigned int,int,int);

static int voice_pilot(unsigned int group,int pilot) {
    if(group>=2) return pilot;
    if(pilot<0 || pilot>=RACER_PILOTS) return -1;
    pilot=racer_roster_voice_source[pilot];
    return pilot>=0 && pilot<23 ? pilot : -1;
}

RECOMP_PATCH void func_80007D44(unsigned int group,int pilot) {
    pilot=voice_pilot(group,pilot);
    if(group<2 && pilot<0) return;
    racer_native_voice_bank_load(group,pilot);
}
RECOMP_PATCH int func_80009134(unsigned int group,int pilot) {
    pilot=voice_pilot(group,pilot);
    return group<2 && pilot<0 ? 1 : racer_native_voice_busy(group,pilot);
}
RECOMP_PATCH void func_800091B0(unsigned int group,int pilot,int id,int sample) {
    pilot=voice_pilot(group,pilot);
    if(group<2 && pilot<0) return;
    racer_native_voice_playback(group,pilot,id,sample);
}

RECOMP_PATCH int func_80008F6C(unsigned int group,int pilot,int sample) {
    pilot=voice_pilot(group,pilot);
    return group<2 && pilot<0 ? -1 : racer_native_voice_id(group,pilot,sample);
}
