#include "gameplay.h"
#include "fatal.h"
#include "hooks.h"

void func_800399F0(void);
void racer_native_new_profile(int mode,signed char index);
void racer_native_repairs(void *hang,void *score);
extern RacerProfile racer_saved_profiles[4];

RECOMP_PATCH void func_80029A3C(int mode,signed char index) {
    if(mode==0 && (unsigned int)index>=12) racer_fatal("Invalid racer profile index for pit droids.");
    if(mode==1 && (unsigned int)index>=4) racer_fatal("Invalid pit droid slot.");
    racer_native_new_profile(mode,index);
    if(mode==0) racer_profiles[(int)index].reserved2B=0;
    else if(mode==1) racer_saved_profiles[(int)index].reserved2B=0;
}

unsigned int racer_extra_droids(const RacerProfile *profile) {
    unsigned int data=profile->reserved2B;
    return (data & 0xFCu)==0xB0u ? data & 3u : 0;
}

unsigned int racer_droid_capacity(const RacerProfile *profile) {
    unsigned int count=profile->pit_droids;
    if(recomp_get_racer_option(RACER_OPTION_EXTRA_DROIDS)) count+=racer_extra_droids(profile);
    return count>7 ? 7 : count;
}

unsigned int racer_extra_droid_price(unsigned int extra_owned) {
    static const unsigned int prices[3]={10000,15850,20000};
    return extra_owned<3 ? prices[extra_owned] : 0;
}

static unsigned char droid_tag;
static unsigned int repair_crew;
RECOMP_PATCH void func_80027D24(void *hang,void *score) {
    droid_tag=racer_profiles[0].reserved2B;
    repair_crew=racer_droid_capacity(&racer_profiles[0]);
    racer_native_repairs(hang,score);
}
int racer_repair_budget(RacerRegisters *h) {
    h->r[REG_S3]=repair_crew;
    return 0;
}
int racer_repair_complete(RacerRegisters *h) {
    for(int i=0;i<7;++i) if(racer_profiles[0].condition[i]<255) return 0;
    h->r[REG_S3]=-1;
    return 0;
}
void racer_finish_repairs(void) {
    racer_profiles[0].reserved2B=droid_tag;
    func_800399F0();
}
