#pragma once
#include "racer.h"
#include "../src/game_options.h"

unsigned int recomp_get_racer_option(unsigned int option);
float recomp_get_racer_action(int player, unsigned int action);
unsigned int recomp_get_input_blocked(void);
static inline int racer_uses_twin_engines(int player) {
    return recomp_get_racer_option(player==1 ? RACER_OPTION_TWIN_ENGINES_P2 : RACER_OPTION_TWIN_ENGINES)!=0;
}

typedef struct {
    char name[4];
    unsigned char kind, slot, controls, pilot;
    unsigned char courses[4];
    unsigned short places[4];
    unsigned int pilots, truguts;
    unsigned char pit_droids, upgrades[7], condition[7], reserved2B;
} RacerProfile;
_Static_assert(sizeof(RacerProfile) == 0x2C, "N64 profile layout");
_Static_assert(__builtin_offsetof(RacerProfile, truguts) == 0x18, "N64 prize account");
_Static_assert(__builtin_offsetof(RacerProfile, pit_droids) == 0x1C, "N64 droid ownership");
_Static_assert(__builtin_offsetof(RacerProfile, upgrades) == 0x1D, "N64 installed upgrade levels");
_Static_assert(__builtin_offsetof(RacerProfile, condition) == 0x24, "N64 component condition bytes");
extern RacerProfile racer_profiles[12];
extern unsigned char *racer_hangar;
extern short racer_results_flags;
extern signed char racer_result_rank, racer_result_course;
extern int racer_results_prize;
unsigned int racer_extra_droids(const RacerProfile *);
unsigned int racer_droid_capacity(const RacerProfile *);
unsigned int racer_extra_droid_price(unsigned int extra_owned);
