#include "patches.h"

extern unsigned int racer_input_held[4];
extern unsigned int racer_input_pressed[4];
extern unsigned int racer_controls_800d7710[4];
extern unsigned int racer_roster_ref_800A4BA4[4];
#define racer_menu_buttons_pressed racer_roster_ref_800A4BA4
void racer_native_menu_input(int player);
int racer_native_race_menu_pressed(int mask);

enum {RACER_MENU_DPAD=0x3C00u,RACER_MENU_DIRECTIONS=0x3C000u};

static unsigned int menu_directions(unsigned int word) {
    return (word&RACER_MENU_DIRECTIONS)|((word&RACER_MENU_DPAD)<<4);
}

RECOMP_PATCH void func_8004E0A0(int player) {
    unsigned int held=racer_input_held[player];
    racer_input_held[player]=held|((held&RACER_MENU_DPAD)<<4);
    racer_native_menu_input(player);
    racer_input_held[player]=held;
}

static unsigned int menu_pressed(int player) {
    unsigned int now=racer_input_held[player],pressed=racer_input_pressed[player];
    unsigned int previous=(now&~pressed)|racer_controls_800d7710[player];
    return (pressed&~RACER_MENU_DIRECTIONS)|(menu_directions(now)&~menu_directions(previous));
}

RECOMP_PATCH int func_80053220(int mask) {
    unsigned int pressed[4];
    for(int i=0;i<4;++i) pressed[i]=racer_input_pressed[i];
    for(int i=0;i<2;++i) racer_input_pressed[i]=menu_pressed(i);
    int result=racer_native_race_menu_pressed(mask);
    for(int i=0;i<4;++i) racer_input_pressed[i]=pressed[i];
    return result;
}

int racer_name_entry_accept(int player,int *letter) {
    if((unsigned int)player>=4)return 0;
    unsigned int pressed=racer_menu_buttons_pressed[player];
    if(pressed&0x200u) {*letter=26;return 1;}
    return (int)(pressed&1u);
}
