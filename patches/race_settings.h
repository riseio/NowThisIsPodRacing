#pragma once

typedef struct {
    unsigned int difficulty,level_milli,spread_milli,rank_speed_milli;
    unsigned int fill_ai,start_minute,day_seconds;
    unsigned int native_speed;
} RacerRaceSettings;
#define RACER_RACE_SETTINGS_DEFAULT {4,1200,5000,1001,1,720,600,1}
enum {RACER_CLASS_SPORT,RACER_CLASS_SUPER,RACER_CLASS_HYPER,RACER_CLASS_COUNT};
enum {RACER_TRACK_TIME_DEFAULT,RACER_TRACK_TIME_NIGHT,RACER_TRACK_TIME_MORNING,
    RACER_TRACK_TIME_NOON,RACER_TRACK_TIME_EVENING,RACER_TRACK_TIME_REAL,RACER_TRACK_TIME_RANDOM};
#define RACER_START_MINUTE_RANDOM 1440u
const char *racer_speed_class_name(unsigned int);
const char *racer_track_time_name(unsigned int);
static inline unsigned int racer_track_time_for_settings(const RacerRaceSettings *s) {
    if(s->start_minute==RACER_START_MINUTE_RANDOM)return RACER_TRACK_TIME_RANDOM;
    if(s->day_seconds==86400)return RACER_TRACK_TIME_REAL;
    if(s->start_minute==0)return RACER_TRACK_TIME_NIGHT;
    if(s->start_minute==360 || s->start_minute==540)return RACER_TRACK_TIME_MORNING;
    if(s->start_minute==1020 || s->start_minute==1080)return RACER_TRACK_TIME_EVENING;
    return RACER_TRACK_TIME_NOON;
}
static inline unsigned int racer_next_track_time(unsigned int current,int direction) {
    return current?1+(current-1+(direction<0?5:1))%6:direction<0?6:1;
}
void racer_apply_track_time(RacerRaceSettings *,unsigned int,unsigned int);
unsigned int racer_random_start_minute(unsigned int seed);
int racer_multiplayer_class(void);
int racer_preset_ai_speed(int native_speed);
void racer_class_specifications(unsigned int,float *);
static inline int racer_race_settings_valid(const RacerRaceSettings *s) {
    return s && s->difficulty<=4 && s->level_milli<=10000 &&
        s->spread_milli<=200000 && s->rank_speed_milli<=1001 &&
        s->fill_ai<=1 && s->start_minute<=RACER_START_MINUTE_RANDOM && s->native_speed<=2 &&
        (!s->day_seconds || (s->day_seconds>=60 && s->day_seconds<=86400));
}
void racer_get_race_settings(RacerRaceSettings *);
void racer_get_local_race_settings(RacerRaceSettings *);
void racer_set_local_race_settings(const RacerRaceSettings *);
void racer_set_online_race_settings(const RacerRaceSettings *);
void racer_clear_online_race_settings(void);
void racer_reset_local_race_settings(void);
const char *racer_difficulty_name(unsigned int);
void racer_race_setting_value(const RacerRaceSettings *,unsigned int,char *,unsigned int);
void racer_edit_race_setting(RacerRaceSettings *,unsigned int,int);
enum {RACER_SETTINGS_OPPONENTS,RACER_SETTINGS_LIGHTING};
const char *racer_race_settings_action(int,int,int);
int racer_race_settings_editable(const RacerRaceSettings *,int,int,int);
int racer_race_settings_adjustable(const RacerRaceSettings *,int,int,int);
int racer_update_race_settings_menu(RacerRaceSettings *,int *,unsigned int,int,int);
void racer_render_race_settings_menu(const RacerRaceSettings *,int,int,int,unsigned int,float,float,float);
int racer_race_options_owns_screen(void);
void racer_render_race_options(void);
