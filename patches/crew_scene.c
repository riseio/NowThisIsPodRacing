#include "native_ui.h"
#include "roster.h"

void func_800517D8(int, int, int, float);
void racer_native_crew_pose(void);
extern unsigned char racer_roster_ref_8011A508[];
void *func_8003F800(unsigned int,int);
struct RacerNode;
int racer_reset_node_interpolation(struct RacerNode *);

void racer_update_crew_preview(void) {
    static unsigned char *owner;
    static int pending;
    if(!racer_hangar || *(int *)(racer_hangar+8)!=7 ||
       *(int *)(racer_hangar+0x10)!=1) {owner=0;pending=0;return;}
    if(owner!=racer_hangar) {owner=racer_hangar;pending=racer_profiles[0].pit_droids==4;}
    if(!pending || racer_profiles[0].pit_droids!=4)return;
    void **table=*(void ***)(racer_roster_ref_8011A508+0xD0);
    unsigned char *elmo=func_8003F800(0x456C6D6Fu,0x34);
    if(!table || !table[0] || !elmo || !(*(unsigned short *)(elmo+6)&1))return;
    racer_native_crew_pose();
    racer_reset_node_interpolation(table[0]);
    pending=0;
}

void racer_native_shop_sprites(void);
RECOMP_PATCH void func_8004B6E8(void) {
    racer_native_shop_sprites();
    if(racer_hangar && *(int *)(racer_hangar+8)==7 &&
       *(int *)(racer_hangar+0x10)==1 && racer_profiles[0].pit_droids==4) {
        func_800517D8(0x6D,0x34,1,-1.0f);
    }
}
