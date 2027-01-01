#include "season.h"

static const unsigned int points[12]={15,12,10,9,8,7,6,5,4,3,2,1};
static void clear(void *out,unsigned int size) {
    volatile unsigned char *p=out;for(unsigned int i=0;i<size;++i) p[i]=0;
}
static void copy(void *out,const void *in,unsigned int size) {
    volatile unsigned char *to=out;const unsigned char *from=in;
    for(unsigned int i=0;i<size;++i) to[i]=from[i];
}
int racer_season_validate(const RacerSeason *s) {
    if(s && s->state==RACER_SEASON_EMPTY) {
        const unsigned char *bytes=(const unsigned char *)s;
        for(unsigned int i=0;i<sizeof(*s);++i) if(bytes[i]) return 0;
        return 1;
    }
    if(!s || s->state<RACER_SEASON_READY || s->state>RACER_SEASON_COMPLETE || !s->id ||
        !s->rounds || s->rounds>32 || s->entrants<2 || s->entrants>12 ||
        !s->humans || s->humans>s->entrants || s->next_round>s->rounds) return 0;
    if(s->state==RACER_SEASON_COMPLETE ? s->next_round!=s->rounds : s->next_round>=s->rounds) return 0;
    if(s->state==RACER_SEASON_STANDINGS && !s->next_round) return 0;
    if(s->race_token<s->next_round+(s->state==RACER_SEASON_RACING)) return 0;
    for(unsigned int i=0;i<32;++i) {
        const RacerSeasonCourse *c=&s->schedule[i];
        if(i<s->rounds) {if(c->source>=25 || c->laps<1 || c->laps>5 || c->mirror>1 || c->time_of_day>RACER_TRACK_TIME_RANDOM) return 0;}
        else if(c->source || c->laps || c->mirror || c->time_of_day) return 0;
    }
    for(unsigned int i=0;i<s->entrants;++i) {
        const RacerSeasonEntrant *r=&s->racer[i];unsigned int finishes=0,total_points=0;
        if(!(r->key[0]|r->key[1]) || r->last_place>s->entrants || r->last_time_ms>3000000 ||
           (!r->last_place && r->last_time_ms) || (r->last_place && !r->last_time_ms)) return 0;
        for(unsigned int p=0;p<12;++p) {
            if(r->places[p]>s->next_round || (p>=s->entrants && r->places[p])) return 0;
            finishes+=r->places[p];total_points+=r->places[p]*points[p];
        }
        if(finishes!=r->finishes || finishes>s->next_round || total_points!=r->points ||
           r->elapsed_ms>finishes*3000000u || (finishes && !r->elapsed_ms)) return 0;
        if(r->last_place && (!s->next_round || !r->places[r->last_place-1] || r->last_time_ms>r->elapsed_ms)) return 0;
    }
    return 1;
}
void racer_season_clear(RacerSeason *s) {if(s) clear(s,sizeof(*s));}
int racer_season_create(RacerSeason *out,unsigned int id,const RacerSeasonCourse *schedule,
        unsigned int rounds,const unsigned int (*keys)[2],unsigned int entrants,unsigned int humans) {
    if(!out || !schedule || !keys || !id || !rounds || rounds>32 || entrants<2 || entrants>12 || !humans || humans>entrants) return 0;
    RacerSeason s;clear(&s,sizeof(s));
    s.state=RACER_SEASON_READY;s.id=id;s.rounds=rounds;s.entrants=entrants;s.humans=humans;
    for(unsigned int i=0;i<rounds;++i) s.schedule[i]=schedule[i];
    for(unsigned int i=0;i<entrants;++i) {s.racer[i].key[0]=keys[i][0];s.racer[i].key[1]=keys[i][1];}
    if(!racer_season_validate(&s)) return 0;
    copy(out,&s,sizeof(s));return 1;
}
unsigned int racer_season_start_round(RacerSeason *s) {
    if(!racer_season_validate(s) || s->state!=RACER_SEASON_READY) return 0;
    ++s->race_token;if(!s->race_token) ++s->race_token;
    s->state=RACER_SEASON_RACING;return s->race_token;
}
int racer_season_commit_round(RacerSeason *s,unsigned int token,const RacerSeasonResult *results) {
    if(!racer_season_validate(s) || s->state!=RACER_SEASON_RACING || token!=s->race_token || !results) return 0;
    unsigned int taken=0;
    for(unsigned int i=0;i<s->entrants;++i) if(results[i].finished) {
        unsigned int rank=results[i].place,time=results[i].time_ms;
        if(!rank || rank>s->entrants || !time || time>3000000 || (taken&(1u<<rank))) return 0;
        taken|=1u<<rank;
    }
    for(unsigned int i=0;i<s->entrants;++i) {
        RacerSeasonEntrant *r=&s->racer[i];const RacerSeasonResult *result=&results[i];
        r->last_place=result->finished ? result->place:0;r->last_time_ms=result->finished ? result->time_ms:0;
        if(result->finished) {
            r->points+=points[result->place-1];++r->places[result->place-1];++r->finishes;r->elapsed_ms+=result->time_ms;
        }
    }
    ++s->next_round;s->state=s->next_round==s->rounds ? RACER_SEASON_COMPLETE:RACER_SEASON_STANDINGS;
    return 1;
}
int racer_season_continue(RacerSeason *s) {
    if(!racer_season_validate(s)) return 0;
    if(s->state!=RACER_SEASON_STANDINGS && s->state!=RACER_SEASON_RACING) return 0;
    s->state=RACER_SEASON_READY;return 1;
}
int racer_season_compare(const RacerSeason *s,unsigned int a,unsigned int b) {
    if(!s || a>=s->entrants || b>=s->entrants) return 0;
    const RacerSeasonEntrant *x=&s->racer[a],*y=&s->racer[b];
    if(x->points!=y->points) return x->points>y->points ? -1:1;
    for(unsigned int p=0;p<12;++p) if(x->places[p]!=y->places[p]) return x->places[p]>y->places[p] ? -1:1;
    if(x->elapsed_ms!=y->elapsed_ms) return x->elapsed_ms<y->elapsed_ms ? -1:1;
    return 0;
}
void racer_season_order(const RacerSeason *s,unsigned int *order) {
    if(!s || !order || s->entrants>12) return;
    for(unsigned int i=0;i<s->entrants;++i) {
        unsigned int j=i;while(j && racer_season_compare(s,i,order[j-1])<0) {order[j]=order[j-1];--j;}
        order[j]=i;
    }
}
static void put(unsigned char *out,unsigned int value) {
    out[0]=value>>24;out[1]=value>>16;out[2]=value>>8;out[3]=value;
}
static unsigned int get(const unsigned char *in) {
    return (unsigned int)in[0]<<24|(unsigned int)in[1]<<16|(unsigned int)in[2]<<8|in[3];
}
static unsigned int crc(const unsigned char *in,unsigned int length) {
    unsigned int value=~0u;
    for(unsigned int i=0;i<length;++i) {
        value^=in[i];for(unsigned int bit=0;bit<8;++bit) value=(value>>1)^((0u-(value&1))&0xEDB88320u);
    }
    return ~value;
}
unsigned int racer_season_encode(const RacerSeason *s,unsigned char *out,unsigned int capacity) {
    if(!out || capacity<RACER_SEASON_WIRE_BYTES || !racer_season_validate(s)) return 0;
    put(out,0x52534348u);put(out+4,2);
    put(out+8,s->state);put(out+12,s->rounds);put(out+16,s->next_round);
    put(out+20,s->entrants);put(out+24,s->humans);put(out+28,s->id);put(out+32,s->race_token);
    unsigned int at=36;
    for(unsigned int i=0;i<32;++i) {
        const RacerSeasonCourse *c=&s->schedule[i];out[at++]=c->source;out[at++]=c->laps;out[at++]=c->mirror;out[at++]=c->time_of_day;
    }
    for(unsigned int i=0;i<12;++i) {
        const RacerSeasonEntrant *r=&s->racer[i];
        put(out+at,r->key[0]);put(out+at+4,r->key[1]);put(out+at+8,r->points);
        put(out+at+12,r->finishes);put(out+at+16,r->elapsed_ms);at+=20;
        for(unsigned int w=0;w<12;++w) {put(out+at,r->places[w]);at+=4;}
        put(out+at,r->last_time_ms);put(out+at+4,r->last_place);at+=8;
    }
    if(at+4!=RACER_SEASON_WIRE_BYTES) return 0;
    put(out+at,crc(out,at));return at+4;
}
int racer_season_decode(RacerSeason *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size!=RACER_SEASON_WIRE_BYTES || get(in)!=0x52534348u || (get(in+4)!=1 && get(in+4)!=2) ||
        crc(in,size-4)!=get(in+size-4)) return 0;
    RacerSeason s;clear(&s,sizeof(s));
    s.state=get(in+8);s.rounds=get(in+12);s.next_round=get(in+16);s.entrants=get(in+20);
    s.humans=get(in+24);s.id=get(in+28);s.race_token=get(in+32);
    unsigned int at=36;
    for(unsigned int i=0;i<32;++i) {
        RacerSeasonCourse *c=&s.schedule[i];c->source=in[at++];c->laps=in[at++];c->mirror=in[at++];c->time_of_day=in[at++];
    }
    for(unsigned int i=0;i<12;++i) {
        RacerSeasonEntrant *r=&s.racer[i];r->key[0]=get(in+at);r->key[1]=get(in+at+4);
        r->points=get(in+at+8);r->finishes=get(in+at+12);r->elapsed_ms=get(in+at+16);at+=20;
        for(unsigned int w=0;w<12;++w) {r->places[w]=get(in+at);at+=4;}
        r->last_time_ms=get(in+at);r->last_place=get(in+at+4);at+=8;
    }
    if(get(in+4)==1)for(unsigned i=0;i<32;++i)if(s.schedule[i].time_of_day)return 0;
    if(!racer_season_validate(&s)) return 0;
    copy(out,&s,sizeof(s));return 1;
}

unsigned int racer_local_season_encode(const RacerSeason *season,const RacerRaceSettings *settings,
        unsigned char *out,unsigned int capacity) {
    if(!out || capacity<RACER_LOCAL_SEASON_WIRE_BYTES || !racer_race_settings_valid(settings) || !racer_season_validate(season)) return 0;
    const unsigned int fields[8]={settings->difficulty,settings->level_milli,settings->spread_milli,
        settings->rank_speed_milli,settings->fill_ai,settings->start_minute,settings->day_seconds,settings->native_speed};
    put(out,0x524C4348u);put(out+4,3);
    for(unsigned int i=0;i<8;++i) put(out+8+i*4,fields[i]);
    if(!racer_season_encode(season,out+40,RACER_SEASON_WIRE_BYTES)) return 0;
    put(out+RACER_LOCAL_SEASON_WIRE_BYTES-4,crc(out,RACER_LOCAL_SEASON_WIRE_BYTES-4));
    return RACER_LOCAL_SEASON_WIRE_BYTES;
}
int racer_local_season_decode(RacerSeason *season,RacerRaceSettings *settings,
        const unsigned char *in,unsigned int size) {
    if(!season || !settings || !in) return 0;
    if(size==RACER_SEASON_WIRE_BYTES) {
        if(!racer_season_decode(season,in,size)) return 0;
        *settings=(RacerRaceSettings)RACER_RACE_SETTINGS_DEFAULT;return 2;
    }
    if(size!=RACER_LOCAL_SEASON_WIRE_BYTES || get(in)!=0x524C4348u || (get(in+4)!=2 && get(in+4)!=3) ||
       crc(in,size-4)!=get(in+size-4)) return 0;
    RacerRaceSettings next={get(in+8),get(in+12),get(in+16),get(in+20),get(in+24),get(in+28),get(in+32),get(in+36)};
    if(!racer_race_settings_valid(&next) || !racer_season_decode(season,in+40,RACER_SEASON_WIRE_BYTES)) return 0;
    *settings=next;return 1;
}
