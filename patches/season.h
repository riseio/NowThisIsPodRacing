#pragma once
#include "race_settings.h"

enum {RACER_SEASON_ROUNDS=32,RACER_SEASON_ENTRANTS=12,RACER_SEASON_WIRE_BYTES=1080};
enum RacerSeasonState {RACER_SEASON_EMPTY,RACER_SEASON_READY,RACER_SEASON_RACING,
    RACER_SEASON_STANDINGS,RACER_SEASON_COMPLETE};
typedef struct {unsigned char source,laps,mirror,time_of_day;} RacerSeasonCourse;
static inline int racer_season_uniform_rule(const RacerSeasonCourse *courses,unsigned int count,int mirror) {
    if(!courses || !count || count>RACER_SEASON_ROUNDS)return -1;
    int value=mirror?courses[0].mirror:courses[0].laps;
    for(unsigned int i=1;i<count;++i)if((mirror?courses[i].mirror:courses[i].laps)!=value)return -1;
    return value;
}
typedef struct {
    unsigned int key[2],points,finishes,elapsed_ms,places[12],last_time_ms,last_place;
} RacerSeasonEntrant;
typedef struct {
    unsigned int state,rounds,next_round,entrants,humans,id,race_token;
    RacerSeasonCourse schedule[32];
    RacerSeasonEntrant racer[12];
} RacerSeason;
typedef struct {unsigned int place,finished,time_ms;} RacerSeasonResult;

int racer_season_create(RacerSeason *,unsigned int id,const RacerSeasonCourse *,
    unsigned int rounds,const unsigned int (*keys)[2],unsigned int entrants,unsigned int humans);
unsigned int racer_season_start_round(RacerSeason *);
int racer_season_commit_round(RacerSeason *,unsigned int token,const RacerSeasonResult *);
int racer_season_continue(RacerSeason *);
int racer_season_compare(const RacerSeason *,unsigned int a,unsigned int b);
void racer_season_order(const RacerSeason *,unsigned int *order);
int racer_season_validate(const RacerSeason *);
void racer_season_clear(RacerSeason *);
unsigned int racer_season_encode(const RacerSeason *,unsigned char *,unsigned int capacity);
int racer_season_decode(RacerSeason *,const unsigned char *,unsigned int size);
enum {RACER_LOCAL_SEASON_WIRE_BYTES=RACER_SEASON_WIRE_BYTES+44};
unsigned int racer_local_season_encode(const RacerSeason *,const RacerRaceSettings *,unsigned char *,unsigned int);
int racer_local_season_decode(RacerSeason *,RacerRaceSettings *,const unsigned char *,unsigned int);
