#include "online_protocol.h"

unsigned int racer_net_word(const unsigned char *p) {
    return (unsigned int)p[0]<<24|(unsigned int)p[1]<<16|(unsigned int)p[2]<<8|p[3];
}
void racer_net_put_word(unsigned char *p,unsigned int n) {p[0]=n>>24;p[1]=n>>16;p[2]=n>>8;p[3]=n;}
static void copy(void *output,const void *input,unsigned int size) {
    volatile unsigned char *to=output;const unsigned char *from=input;while(size--) *to++=*from++;
}
static void clear(void *output,unsigned int size) {volatile unsigned char *to=output;while(size--) *to++=0;}
static int unit(float n) {return n>=-1 && n<=1;}
static void put_float(unsigned char *p,float f) {union {float f;unsigned int u;} value={.f=f};racer_net_put_word(p,value.u);}
static float get_float(const unsigned char *p) {union {unsigned int u;float f;} value={.u=racer_net_word(p)};return value.f;}
unsigned int racer_net_checksum(const unsigned char *in,unsigned int size) {
    unsigned int value=~0u;
    for(unsigned int i=0;i<size;++i) {value^=in[i];for(unsigned int bit=0;bit<8;++bit) value=(value>>1)^((0u-(value&1))&0xEDB88320u);}
    return ~value;
}
int racer_net_sequence_newer(unsigned int next,unsigned int previous) {return (int)(next-previous)>0;}
unsigned int racer_net_write_message(unsigned char *out,unsigned int capacity,unsigned int type,
        unsigned int epoch,unsigned int sequence,const unsigned char *payload,unsigned int size) {
    if(!out || !epoch || type<RACER_NET_HELLO || type>RACER_NET_POD ||
       size>RACER_NET_PACKET_LIMIT-RACER_NET_HEADER_BYTES || capacity<size+RACER_NET_HEADER_BYTES || (!payload && size)) return 0;
    racer_net_put_word(out,0x524E4554u);racer_net_put_word(out+4,RACER_NET_VERSION);
    racer_net_put_word(out+8,type);racer_net_put_word(out+12,epoch);
    racer_net_put_word(out+16,sequence);racer_net_put_word(out+20,size);
    copy(out+24,payload,size);return size+24;
}
int racer_net_read_message(RacerNetMessageView *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size<24 || size>RACER_NET_PACKET_LIMIT || racer_net_word(in)!=0x524E4554u ||
       racer_net_word(in+4)!=RACER_NET_VERSION || racer_net_word(in+8)<RACER_NET_HELLO ||
       racer_net_word(in+8)>RACER_NET_POD || !racer_net_word(in+12) || racer_net_word(in+20)!=size-24) return 0;
    out->type=racer_net_word(in+8);out->epoch=racer_net_word(in+12);
    out->sequence=racer_net_word(in+16);out->size=size-24;out->payload=in+24;return 1;
}
static int valid_input(const RacerNetInput *in) {
    return in && !(in->flags&~4095u) && unit(in->steering) && unit(in->pitch) &&
        in->thrust>=0 && in->thrust<=1 && unit(in->charge_forward);
}
unsigned int racer_net_write_input(unsigned char *out,unsigned int capacity,const RacerNetInput *in) {
    if(!out || capacity<32 || !valid_input(in)) return 0;
    racer_net_put_word(out,in->flags);racer_net_put_word(out+4,in->accel_sequence);
    racer_net_put_word(out+8,in->boost_sequence);racer_net_put_word(out+12,in->taunt_sequence);
    put_float(out+16,in->steering);put_float(out+20,in->pitch);put_float(out+24,in->thrust);put_float(out+28,in->charge_forward);return 32;
}
int racer_net_read_input(RacerNetInput *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size!=32) return 0;
    RacerNetInput next={racer_net_word(in),racer_net_word(in+4),racer_net_word(in+8),racer_net_word(in+12),
        get_float(in+16),get_float(in+20),get_float(in+24),get_float(in+28)};
    if(!valid_input(&next)) return 0;copy(out,&next,sizeof(next));return 1;
}
int racer_net_valid_config(const RacerNetConfiguration *config) {
    if(!config || !config->epoch || !racer_race_type_supported(config->race_type) || config->entrants<2 || config->entrants>12 ||
       !config->rounds || config->rounds>32 || config->round>=config->rounds ||
       !racer_race_settings_valid(&config->settings) || config->settings.start_minute>=1440) return 0;
    unsigned int slots=0;
    for(unsigned int i=0;i<config->rounds;++i) {
        const RacerSeasonCourse *c=&config->schedule[i];
        if(c->source>=25 || c->laps<1 || c->laps>5 || c->mirror>1 || c->time_of_day>RACER_TRACK_TIME_RANDOM) return 0;
    }
    for(unsigned int i=0;i<config->entrants;++i) {
        const RacerNetEntrant *e=&config->racer[i];
        if(e->slot>=12 || (slots&(1u<<e->slot)) || (!e->key[0] && !e->key[1]) ||
           (!e->identity[0] && !e->identity[1]) || !e->name[0]) return 0;
        slots|=1u<<e->slot;
        if(!(config->human_mask&(1u<<e->slot)) &&
           (e->identity[0]!=0x4149424Fu || e->identity[1]!=(0x54000000u|e->slot))) return 0;
        for(unsigned int j=0;j<i;++j)
            if(e->identity[0]==config->racer[j].identity[0] && e->identity[1]==config->racer[j].identity[1]) return 0;
        int end=0;for(unsigned int j=0;j<49;++j) {
            unsigned char c=e->name[j];if(!c) {end=1;break;}
            if(c<32 || c==127 || c=='~') return 0;
        }
        if(!end) return 0;
        for(unsigned int j=0;j<7;++j) if(e->upgrades[j]>5) return 0;
    }
    return (config->human_mask&1) && !(config->human_mask&~slots);
}
unsigned int racer_net_grid_mask(const RacerNetConfiguration *config) {
    unsigned int mask=0;if(!config || config->entrants>12) return 0;
    for(unsigned int i=0;i<config->entrants;++i) {
        if(config->racer[i].slot>=12) return 0;
        mask|=1u<<config->racer[i].slot;
    }
    return mask;
}
unsigned int racer_net_human_count(const RacerNetConfiguration *config) {
    if(!config) return 0;
    unsigned int count=0,mask=config->human_mask;while(mask) {count+=mask&1;mask>>=1;}return count;
}
unsigned int racer_net_write_entrant(unsigned char *out,unsigned int capacity,const RacerNetEntrant *entrant) {
    if(!out || !entrant || capacity<84 || entrant->slot>=12 || !(entrant->key[0]|entrant->key[1]) ||
       !(entrant->identity[0]|entrant->identity[1]) || !entrant->name[0]) return 0;
    int end=0;for(unsigned int j=0;j<49;++j) {
        unsigned char c=entrant->name[j];if(!c) {end=1;break;}if(c<32 || c==127 || c=='~') return 0;
    }
    if(!end) return 0;for(unsigned int j=0;j<7;++j) if(entrant->upgrades[j]>5) return 0;
    clear(out,84);racer_net_put_word(out,entrant->slot);racer_net_put_word(out+4,entrant->key[0]);racer_net_put_word(out+8,entrant->key[1]);
    racer_net_put_word(out+12,entrant->identity[0]);racer_net_put_word(out+16,entrant->identity[1]);
    copy(out+20,entrant->upgrades,7);copy(out+27,entrant->condition,7);
    for(unsigned int j=0;j<49 && entrant->name[j];++j) out[34+j]=(unsigned char)entrant->name[j];return 84;
}
int racer_net_read_entrant(RacerNetEntrant *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size!=84 || in[83]) return 0;RacerNetEntrant next;clear(&next,sizeof(next));
    next.slot=racer_net_word(in);next.key[0]=racer_net_word(in+4);next.key[1]=racer_net_word(in+8);
    next.identity[0]=racer_net_word(in+12);next.identity[1]=racer_net_word(in+16);
    copy(next.upgrades,in+20,7);copy(next.condition,in+27,7);copy(next.name,in+34,49);
    unsigned char check[84];if(!racer_net_write_entrant(check,84,&next)) return 0;
    copy(out,&next,sizeof(next));return 1;
}
unsigned int racer_net_write_config(unsigned char *out,unsigned int capacity,const RacerNetConfiguration *config) {
    const unsigned int size=RACER_NET_CONFIG_BYTES;
    if(!out || capacity<size || !racer_net_valid_config(config)) return 0;
    clear(out,size);
    racer_net_put_word(out,config->epoch);racer_net_put_word(out+4,config->race_type);racer_net_put_word(out+8,config->entrants);
    racer_net_put_word(out+12,config->rounds);racer_net_put_word(out+16,config->round);
    racer_net_put_word(out+20,config->human_mask);
    const RacerRaceSettings *settings=&config->settings;
    racer_net_put_word(out+24,settings->difficulty);racer_net_put_word(out+28,settings->level_milli);
    racer_net_put_word(out+32,settings->spread_milli);racer_net_put_word(out+36,settings->rank_speed_milli);
    racer_net_put_word(out+40,settings->fill_ai);racer_net_put_word(out+44,settings->start_minute);
    racer_net_put_word(out+48,settings->day_seconds);
    racer_net_put_word(out+52,settings->native_speed);
    for(unsigned int i=0;i<config->rounds;++i) copy(out+56+i*4,&config->schedule[i],4);
    for(unsigned int i=0;i<config->entrants;++i) {
        const RacerNetEntrant *e=&config->racer[i];unsigned char *p=out+184+i*84;
        racer_net_put_word(p,e->slot);racer_net_put_word(p+4,e->key[0]);racer_net_put_word(p+8,e->key[1]);
        racer_net_put_word(p+12,e->identity[0]);racer_net_put_word(p+16,e->identity[1]);
        copy(p+20,e->upgrades,7);copy(p+27,e->condition,7);
        for(unsigned int j=0;j<49 && e->name[j];++j) p[34+j]=(unsigned char)e->name[j];
    }
    return size;
}
int racer_net_read_config(RacerNetConfiguration *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size!=RACER_NET_CONFIG_BYTES) return 0;
    RacerNetConfiguration next;clear(&next,sizeof(next));
    next.epoch=racer_net_word(in);next.race_type=racer_net_word(in+4);next.entrants=racer_net_word(in+8);
    next.rounds=racer_net_word(in+12);next.round=racer_net_word(in+16);
    next.human_mask=racer_net_word(in+20);
    RacerRaceSettings *settings=&next.settings;
    settings->difficulty=racer_net_word(in+24);settings->level_milli=racer_net_word(in+28);
    settings->spread_milli=racer_net_word(in+32);settings->rank_speed_milli=racer_net_word(in+36);
    settings->fill_ai=racer_net_word(in+40);settings->start_minute=racer_net_word(in+44);
    settings->day_seconds=racer_net_word(in+48);
    settings->native_speed=racer_net_word(in+52);
    if(next.entrants>12 || next.rounds>32) return 0;
    copy(next.schedule,in+56,128);
    for(unsigned int i=0;i<next.entrants;++i) {
        RacerNetEntrant *e=&next.racer[i];const unsigned char *p=in+184+i*84;
        e->slot=racer_net_word(p);e->key[0]=racer_net_word(p+4);e->key[1]=racer_net_word(p+8);
        e->identity[0]=racer_net_word(p+12);e->identity[1]=racer_net_word(p+16);
        copy(e->upgrades,p+20,7);copy(e->condition,p+27,7);copy(e->name,p+34,49);
        if(p[83]) return 0;
    }
    for(unsigned int i=56+next.rounds*4;i<184;++i) if(in[i]) return 0;
    for(unsigned int i=184+next.entrants*84;i<size;++i) if(in[i]) return 0;
    if(!racer_net_valid_config(&next)) return 0;copy(out,&next,sizeof(next));return 1;
}
int racer_net_read_legacy_config(RacerNetConfiguration *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size!=1160) return 0;
    unsigned char upgraded[RACER_NET_CONFIG_BYTES];
    copy(upgraded,in,24);
    const unsigned int settings[]={0,1200,5000,1001,0,720,600,1};
    for(unsigned int i=0;i<8;++i) racer_net_put_word(upgraded+24+i*4,settings[i]);
    copy(upgraded+56,in+24,size-24);
    RacerNetConfiguration next;
    if(!racer_net_read_config(&next,upgraded,sizeof(upgraded)) ||
       next.human_mask!=racer_net_grid_mask(&next)) return 0;
    copy(out,&next,sizeof(next));return 1;
}
static int valid_pod(const RacerNetPodState *p,unsigned int count) {
    if(p->slot>=12 || p->place>count || p->lap>5 ||
       p->total_ms>3600000u || p->physical_time_us>3600000000u || p->deaths>100000 || p->charge_state>2 || p->dnf>1 ||
       (p->dnf && (p->score_flags&2)) || !valid_input(&p->input)) return 0;
    for(unsigned int j=0;j<5;++j) if(p->lap_ms[j]>3600000u) return 0;
    for(unsigned int j=0;j<12;++j) if(!(p->pose[j]>=-1e7f && p->pose[j]<=1e7f)) return 0;
    for(unsigned int j=0;j<32;++j) if(!(p->motion[j]>=-1e7f && p->motion[j]<=1e7f)) return 0;
    for(unsigned int j=0;j<6;++j) if(!(p->health[j]>=0 && p->health[j]<=1) || (p->engine_status[j]&~31u)) return 0;
    return 1;
}
static void put_pod(unsigned char *to,const RacerNetPodState *p,unsigned int reserved) {
    unsigned int words[8]={p->slot,p->input_sequence,p->flags0,p->flags1,p->deaths,p->place,p->lap,p->total_ms};
    for(unsigned int j=0;j<8;++j) racer_net_put_word(to+j*4,words[j]);
    for(unsigned int j=0;j<5;++j) racer_net_put_word(to+32+j*4,p->lap_ms[j]);
    for(unsigned int j=0;j<12;++j) put_float(to+52+j*4,p->pose[j]);
    for(unsigned int j=0;j<32;++j) put_float(to+100+j*4,p->motion[j]);
    for(unsigned int j=0;j<6;++j) put_float(to+228+j*4,p->health[j]);
    for(unsigned int j=0;j<6;++j) racer_net_put_word(to+252+j*4,p->engine_status[j]);
    racer_net_write_input(to+276,32,&p->input);
    racer_net_put_word(to+308,p->charge_state);racer_net_put_word(to+312,p->score_flags);
    racer_net_put_word(to+316,p->dnf);racer_net_put_word(to+320,p->physical_time_us);
    racer_net_put_word(to+324,reserved);clear(to+328,RACER_NET_POD_BYTES-328);
}
static int get_pod(RacerNetPodState *p,const unsigned char *from,unsigned int *reserved) {
    p->slot=racer_net_word(from);p->input_sequence=racer_net_word(from+4);p->flags0=racer_net_word(from+8);
    p->flags1=racer_net_word(from+12);p->deaths=racer_net_word(from+16);p->place=racer_net_word(from+20);
    p->lap=racer_net_word(from+24);p->total_ms=racer_net_word(from+28);
    for(unsigned int j=0;j<5;++j) p->lap_ms[j]=racer_net_word(from+32+j*4);
    for(unsigned int j=0;j<12;++j) p->pose[j]=get_float(from+52+j*4);
    for(unsigned int j=0;j<32;++j) p->motion[j]=get_float(from+100+j*4);
    for(unsigned int j=0;j<6;++j) p->health[j]=get_float(from+228+j*4);
    for(unsigned int j=0;j<6;++j) p->engine_status[j]=racer_net_word(from+252+j*4);
    if(!racer_net_read_input(&p->input,from+276,32)) return 0;
    p->charge_state=racer_net_word(from+308);p->score_flags=racer_net_word(from+312);
    p->dnf=racer_net_word(from+316);p->physical_time_us=racer_net_word(from+320);
    unsigned int extra=racer_net_word(from+324);
    if(reserved) *reserved=extra;else if(extra) return 0;
    for(unsigned int j=328;j<RACER_NET_POD_BYTES;++j) if(from[j]) return 0;
    return 1;
}
unsigned int racer_net_write_pod(unsigned char *out,unsigned int capacity,const RacerNetPodState *pod,unsigned int one_way_us) {
    if(!out || !pod || capacity<RACER_NET_POD_BYTES || !valid_pod(pod,12) || one_way_us>1000000u) return 0;
    put_pod(out,pod,one_way_us);return RACER_NET_POD_BYTES;
}
int racer_net_read_pod(RacerNetPodState *out,unsigned int *one_way_us,const unsigned char *in,unsigned int size) {
    if(!out || !one_way_us || !in || size!=RACER_NET_POD_BYTES) return 0;
    RacerNetPodState next;clear(&next,sizeof(next));unsigned int latency=0;
    if(!get_pod(&next,in,&latency) || latency>1000000u || !valid_pod(&next,12)) return 0;
    copy(out,&next,sizeof(next));*one_way_us=latency;return 1;
}
static int valid_state(const RacerNetRaceState *state) {
    if(!state || state->count<2 || state->count>12 || state->phase>6 || state->clock_ms>3600000u) return 0;
    unsigned int pause=state->pause;
    if((pause&~0xFFFF0000u&~0xFF00u&~1u) || ((pause>>RACER_NET_PAUSE_OWNER_SHIFT)&0xFF)>=12 ||
       (!(pause&RACER_NET_PAUSED) && pause)) return 0;
    unsigned int slots=0,places=0;
    for(unsigned int i=0;i<state->count;++i) {
        const RacerNetPodState *p=&state->pod[i];
        if(!valid_pod(p,state->count) || (slots&(1u<<p->slot))) return 0;
        slots|=1u<<p->slot;
        if(p->place) {if(places&(1u<<p->place)) return 0;places|=1u<<p->place;}
    }
    return 1;
}
unsigned int racer_net_write_state(unsigned char *out,unsigned int capacity,const RacerNetRaceState *state) {
    if(!out || !valid_state(state)) return 0;
    unsigned int size=16+state->count*RACER_NET_POD_BYTES;if(capacity<size) return 0;
    racer_net_put_word(out,state->phase);racer_net_put_word(out+4,state->clock_ms);racer_net_put_word(out+8,state->count);
    racer_net_put_word(out+12,state->pause);
    for(unsigned int i=0;i<state->count;++i) put_pod(out+16+i*RACER_NET_POD_BYTES,&state->pod[i],0);
    return size;
}
int racer_net_read_state(RacerNetRaceState *out,const unsigned char *in,unsigned int size) {
    if(!out || !in || size<16) return 0;
    RacerNetRaceState next;clear(&next,sizeof(next));
    next.phase=racer_net_word(in);next.clock_ms=racer_net_word(in+4);next.count=racer_net_word(in+8);
    next.pause=racer_net_word(in+12);
    if(next.count<2 || next.count>12 || size!=16+next.count*RACER_NET_POD_BYTES) return 0;
    for(unsigned int i=0;i<next.count;++i) if(!get_pod(&next.pod[i],in+16+i*RACER_NET_POD_BYTES,0)) return 0;
    if(!valid_state(&next)) return 0;copy(out,&next,sizeof(next));return 1;
}
