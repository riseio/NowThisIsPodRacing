#include "gameplay.h"
#include "race_settings.h"
#include "hooks.h"

#define I(p,o) (*(int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
extern float racer_ai_level,racer_ai_spread,racer_ai_rank_speed_factor;
extern const float racer_ai_ref_800AD6C8;
static unsigned int difficulty;
static RacerRaceSettings local_settings=RACER_RACE_SETTINGS_DEFAULT;
static RacerRaceSettings online_settings;
static int local_settings_valid,online_settings_valid;
static int rank_override;
static float native_rank_factor,applied_rank_factor;
static void restore_rank_factor(void) {
    if(rank_override && racer_ai_rank_speed_factor==applied_rank_factor)
        racer_ai_rank_speed_factor=native_rank_factor;
    rank_override=0;
}

void racer_get_local_race_settings(RacerRaceSettings *out) {
    if(local_settings_valid) {*out=local_settings;return;}
    *out=(RacerRaceSettings)RACER_RACE_SETTINGS_DEFAULT;
    out->difficulty=recomp_get_racer_option(RACER_OPTION_DIFFICULTY);
    out->level_milli=recomp_get_racer_option(RACER_OPTION_AI_LEVEL_MILLI);
    out->spread_milli=recomp_get_racer_option(RACER_OPTION_AI_SPREAD_MILLI);
    out->start_minute=recomp_get_racer_option(RACER_OPTION_START_MINUTE);
    out->day_seconds=recomp_get_racer_option(RACER_OPTION_DAY_SECONDS);
}
void racer_get_race_settings(RacerRaceSettings *out) {
    if(online_settings_valid) {*out=online_settings;return;}
    racer_get_local_race_settings(out);
}
void racer_set_local_race_settings(const RacerRaceSettings *settings) {
    if(racer_race_settings_valid(settings)) {local_settings=*settings;local_settings_valid=1;}
}
void racer_reset_local_race_settings(void) {local_settings_valid=0;restore_rank_factor();}
void racer_set_online_race_settings(const RacerRaceSettings *settings) {
    if(racer_race_settings_valid(settings)) {online_settings=*settings;online_settings_valid=1;}
}
void racer_clear_online_race_settings(void) {online_settings_valid=0;restore_rank_factor();}
int racer_preset_ai_speed(int native_speed) {
    if(local_settings_valid || online_settings_valid) {
        RacerRaceSettings settings;racer_get_race_settings(&settings);
        return (int)settings.native_speed-1;
    }
    return native_speed;
}

void racer_native_ai_level(unsigned char *judge);
RECOMP_PATCH void func_80060668(unsigned char *judge) {
    restore_rank_factor();
    RacerRaceSettings settings;racer_get_race_settings(&settings);
    int native_speed=I(judge,0x1C4),speed_class=racer_multiplayer_class();
    I(judge,0x1C4)=speed_class>=0 ? 0:racer_preset_ai_speed(native_speed);
    racer_native_ai_level(judge);
    I(judge,0x1C4)=native_speed;
    difficulty=settings.difficulty;
    if(speed_class>=0) {
        racer_ai_level=1.0f;
        racer_ai_spread=0;difficulty=5;
    }
    else if(difficulty==1 || difficulty==2 || difficulty==4) {
        racer_ai_level=difficulty==1?1.05f:difficulty==2?1.15f:1.0f;
        racer_ai_spread=0;
    }
    else if(difficulty==3) {
        racer_ai_level=(float)settings.level_milli/1000.0f;
        racer_ai_spread=(float)settings.spread_milli/1000.0f;
    }
    if(difficulty && difficulty<3 && racer_ai_level>2.0f) racer_ai_level=2.0f;
    if((local_settings_valid || online_settings_valid) && settings.rank_speed_milli<=1000) {
        native_rank_factor=racer_ai_rank_speed_factor;
        applied_rank_factor=(float)settings.rank_speed_milli*.001f;
        racer_ai_rank_speed_factor=applied_rank_factor;rank_override=1;
    }
}

float func_8007EE40(unsigned char *pod);
float racer_ai_field_pace(unsigned char *pod) {return difficulty ? 1.0f:func_8007EE40(pod);}
int racer_ai_preset_pace(RacerRegisters *h) {
    if(!difficulty) return 0;
    unsigned char *pod=HOOK_STACK(h,unsigned char *,0x30);
    h->r[REG_A0]=(int)pod;
    int baseline=I(pod,0x238);
    if(baseline<1) baseline=1;if(baseline>12) baseline=12;
    F(pod,0x138)=0;
    float pace=1.0f-(float)(baseline-1)*(racer_ai_spread/racer_ai_ref_800AD6C8);
    if(pace<.05f) pace=.05f;
    F(pod,0x230)=racer_ai_level*pace;
    return 1;
}
int racer_ai_rank_pace(RacerRegisters *h) {
    float factor=racer_ai_rank_speed_factor;
    if(rank_override && 1.0f-(HOOK_FLOAT(h,6)-1.0f)*factor<.05f) HOOK_FLOAT(h,6)=1.0f+.95f/factor;
    return 0;
}
