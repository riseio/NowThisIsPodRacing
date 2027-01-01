#include "online_game.h"
#include "native_ui.h"
#include "roster.h"
#include "online_connection.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
enum {LOBBY,SCHEDULE,ROUND,COURSES,STANDINGS};
static RacerNetEntrant choices[12];
static RacerSeasonCourse schedule[32];
static unsigned int have_choices,rounds=1,ready_sent,loaded_sent,launch_pending,race_armed;
static unsigned int local_choice_changed;
static unsigned int visit_announced;
static unsigned int process_nonce,peer_nonce[28],save_retry;
static unsigned int lock_requested,lock_deadline,roster_lock_retry;
static unsigned int invite_notice;
static unsigned int invite_pending,invite_serial;
static RacerConnectionStatus invite_status;
static unsigned int next_ping,next_hello,ping_serial,ping_sent,best_rtt=~0u,sync_valid,start_received,mid_race;
static unsigned int smoothed_rtt;
static int host_offset,page,cursor,first,edit_round,initialized;
static int championship,track_set,course_return=ROUND;
static unsigned int clock_host[2];
static unsigned int held;static float repeat;
static int prompt_available;
static unsigned char wire[8192],saved[RACER_NET_CHECKPOINT_BYTES];
static RacerNetConfiguration saved_config;
static RacerSeason saved_season;
static int saved_loaded,saved_valid;
static RacerNetConfiguration result_config;
static RacerSeason result_season;
static int results_valid;
static RacerNetConfiguration deferred_config;
static RacerSeason deferred_season;
static unsigned int deferred_configuration,deferred_checkpoint;
static unsigned int loading_deadline;
static unsigned int joining_round;
static unsigned int recovery_pending;
static unsigned int leave_to_main;
static unsigned int had_room;
static char room_code[8];
static unsigned int hub_start_pending;
extern unsigned char racer_roster_ref_800A21B8[];
extern int racer_circuit_course_ids[4][7],racer_course_leaving,racer_options_accepted;
extern const float racer_course_leave_rate;
extern double racer_frame_delta_seconds;
void func_80024704(void *);void func_80024874(void *);void func_8004BAC8(void *,int);
void func_800503E8(void *,int,int,int);void func_80064A88(float);void func_800494D0(void *,unsigned char,float);
void racer_enter_menu_state(void *,int);int func_80082BE0(void);const char *func_8002D598(signed char);
int recomp_load_racer_online(void *,unsigned int);int recomp_save_racer_online(const void *,unsigned int);
int recomp_racer_network_command(unsigned int,unsigned int);
void func_800530CC(void *);
void *func_8003F714(unsigned int,int);

static void copy(void *out,const void *in,unsigned int size) {volatile unsigned char *to=out;const unsigned char *from=in;while(size--) *to++=*from++;}
static void clear(void *out,unsigned int size) {volatile unsigned char *to=out;while(size--) *to++=0;}
static void error(const char *text) {racer_format(racer_online_error,128,"%s",text);}
static int host(void) {return (racer_online_status.flags&4)!=0;}
static RacerOnlineMember *member(unsigned int slot);
static unsigned int human_mask(void);
static void preset(int);
static int native_round_resident(void) {
    if(!racer_hangar)return 0;
    unsigned int screen=I(racer_hangar,8);
    if(screen==5 && results_valid)return 1;
    if(screen!=3)return 0;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    return judge && !(*(unsigned short *)(judge+6)&0x1000);
}
int racer_online_start_is_mid_race(void) {return mid_race!=0;}
unsigned int racer_online_one_way_us(void) {
    unsigned int rtt=smoothed_rtt?smoothed_rtt:(best_rtt!=~0u?best_rtt:0);
    return rtt<2000?rtt*500u:0;
}
static int close_confirm;
static void go(int next) {page=next;cursor=first=0;held=0;repeat=0;close_confirm=0;}
void racer_online_copy_invite(void) {
    if(invite_pending)return;
    if(recomp_racer_connection_status(&invite_status,sizeof(invite_status))!=(int)sizeof(invite_status))return;
    if(recomp_racer_connection_request(RACER_CONNECT_COPY,0,0,0)==1){invite_pending=1;invite_serial=invite_status.command_serial[RACER_CONNECT_COPY];}
}
int racer_online_invite_copied(void){return (int)(invite_notice-racer_online_now)>0;}
void racer_online_abort_room(void) {recovery_pending=1;}
void racer_online_host_cancel_round(void) {
    if(host()) {racer_online_send(RACER_NET_LEAVE,-1,0,0,1);recomp_racer_network_command(2,0);}
}
int racer_online_menu_recovery_pending(void) {return leave_to_main!=0;}
void racer_online_leave_game(void) {
    if(recomp_racer_connection_request(RACER_CONNECT_LEAVE,0,0,0)!=1){error("Could not leave the game yet. Please try again.");return;}
    leave_to_main=recovery_pending=1;racer_online_phase=RACER_ONLINE_ERROR;
}
int racer_online_recover_hub(unsigned char *hang) {
    if(!recovery_pending && !((racer_online_status.flags&2) && racer_online_phase==RACER_ONLINE_SETUP)) return 0;
    if(!(racer_online_status.flags&2) && !leave_to_main) return 0;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(judge && !(*(unsigned short *)(judge+6)&0x1000)) return 0;
    if(leave_to_main) {
        if(racer_online_status.flags&2)return 1;
        leave_to_main=recovery_pending=0;racer_online_phase=RACER_ONLINE_IDLE;
        func_8004BAC8(hang,0);racer_enter_menu_state(hang,1);return 1;
    }
    recovery_pending=0;
    ready_sent=loaded_sent=launch_pending=race_armed=start_received=lock_requested=joining_round=0;results_valid=0;
    racer_online_ready_mask=racer_online_loaded_mask=0;
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        const RacerNetEntrant *entry=&racer_online_configuration.racer[i];
        RacerOnlineMember *m=member(entry->slot);
        if(m && m->identity[0]==entry->identity[0] && m->identity[1]==entry->identity[1]) {
            copy(&choices[entry->slot],entry,sizeof(*entry));have_choices|=1u<<entry->slot;
        }
    }
    racer_online_phase=RACER_ONLINE_SETUP;go(LOBBY);
    func_8004BAC8(hang,0);racer_enter_menu_state(hang,12);return 1;
}
void racer_online_open_lobby(unsigned char *hang,int fresh) {
    void func_80029A3C(int,int);
    if(!(racer_online_status.flags&2))return;
    if(fresh) {
        func_80029A3C(0,0);racer_profiles[0].pilot=0;racer_profiles[0].reserved2B=0;
        hang[0x72]=0;hang[0x6F]=0;hang[0x70]=1;hang[0x6C]=hang[0x6D]=0;
        hang[0x5D]=hang[0x5E]=0;
        RacerRaceSettings rules;racer_get_local_race_settings(&rules);rules.day_seconds=0;racer_set_local_race_settings(&rules);
        if(host() && !racer_online_active()){championship=track_set=0;preset(-1);}
    }
    go(LOBBY);func_8004BAC8(hang,0);racer_enter_menu_state(hang,12);
}
static int lobby_can_start(void) {
    if(!host() || !(racer_online_status.flags&9) || racer_online_phase!=RACER_ONLINE_PREPARING || lock_requested)return 0;
    for(unsigned int i=0;i<racer_online_status.count;++i)
        if(racer_online_status.member[i].slot<12 && !(racer_online_status.member[i].flags&2))return 0;
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        const RacerNetEntrant *e=&racer_online_configuration.racer[i];
        if(!(racer_online_configuration.human_mask&(1u<<e->slot)))continue;
        RacerOnlineMember *m=member(e->slot);
        if(!m || m->identity[0]!=e->identity[0] || m->identity[1]!=e->identity[1])return 0;
    }
    return racer_online_configuration.human_mask==human_mask() &&
        (racer_online_ready_mask&racer_online_configuration.human_mask)==racer_online_configuration.human_mask;
}
static int lobby_can_ready(void) {
    RacerOnlineMember *owner=member(0);
    return racer_online_status.slot<12 && racer_online_phase==RACER_ONLINE_PREPARING &&
        sync_valid && owner && (owner->flags&2);
}
static int lobby_can_edit(void) {
    return !lock_requested && racer_online_phase<RACER_ONLINE_LOADING &&
        (!racer_online_active() || (racer_online_season.state==RACER_SEASON_READY &&
         !racer_online_season.next_round && !racer_online_season.race_token));
}
static int request_roster_lock(unsigned int intent) {
    RacerRoomRoster roster;clear(&roster,sizeof(roster));
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        const RacerNetEntrant *e=&racer_online_configuration.racer[i];
        if(!(racer_online_configuration.human_mask&(1u<<e->slot)))continue;
        RacerRoomRacer *r=&roster.racer[roster.count++];
        r->slot=e->slot;r->identity[0]=e->identity[0];r->identity[1]=e->identity[1];
    }
    roster_lock_retry=racer_online_now+1000;
    if(recomp_racer_network_command(5,(unsigned int)&roster)!=1)return 0;
    lock_requested=intent;lock_deadline=racer_online_now+10000;return 1;
}
static RacerOnlineMember *member(unsigned int slot) {
    for(unsigned int i=0;i<racer_online_status.count;++i) if(racer_online_status.member[i].slot==slot) return &racer_online_status.member[i];return 0;
}
static unsigned int room_visit_nonce(void) {
    if(!process_nonce) {process_nonce=(unsigned int)func_80082BE0();if(!process_nonce)process_nonce=1;}
    return process_nonce;
}
void racer_online_service_clock(void) {
    int have_connection=recomp_racer_connection_status(&invite_status,sizeof(invite_status))==(int)sizeof(invite_status);
    if(invite_pending && have_connection && invite_status.command_serial[RACER_CONNECT_COPY]!=invite_serial) {
        invite_pending=0;
        if(invite_status.command_failed&(1u<<RACER_CONNECT_COPY))error(invite_status.error[0]?invite_status.error:"Could not copy the invite.");
        else invite_notice=racer_online_now+2500;
    }
    if(!(racer_online_status.flags&2)) return;
    if(lock_requested && !(racer_online_status.flags&8) && (int)(racer_online_now-lock_deadline)>=0) {
        lock_requested=0;roster_lock_retry=racer_online_now+5000;error("The lobby could not confirm its racers. Reconnect the original players and try again.");
    }
    if(host() && racer_online_phase==RACER_ONLINE_PREPARING && !lobby_can_edit() &&
       !lock_requested && !(racer_online_status.flags&8) && (int)(racer_online_now-roster_lock_retry)>=0)
        request_roster_lock(2);
    RacerOnlineMember *owner=member(0);
    if(!host() && racer_online_status.slot>=12 && owner && (owner->flags&2) &&
       racer_online_phase>=RACER_ONLINE_SETUP && racer_online_phase<=RACER_ONLINE_LOADING &&
       (int)(racer_online_now-next_hello)>=0) {
        unsigned char hello[4];racer_net_put_word(hello,room_visit_nonce());
        if(racer_online_send(RACER_NET_HELLO,0,hello,sizeof(hello),1)) {visit_announced=1;next_hello=racer_online_now+1000;}
    }
    if(!host() && owner && (owner->flags&2) && (int)(racer_online_now-next_ping)>=0) {
        ++ping_serial;ping_sent=racer_online_now;next_ping=racer_online_now+(sync_valid?1000:250);
        unsigned char ping[8];racer_net_put_word(ping,ping_serial);racer_net_put_word(ping+4,ping_sent);
        racer_online_send(RACER_NET_PING,0,ping,sizeof(ping),1);
    }
    if(racer_online_phase==RACER_ONLINE_LOADING && loading_deadline && (int)(racer_online_now-loading_deadline)>=0) {
        if(host()) {racer_online_send(RACER_NET_LEAVE,-1,0,0,1);recomp_racer_network_command(2,0);}
        racer_online_phase=RACER_ONLINE_ERROR;launch_pending=hub_start_pending=0;
        error(joining_round?"Could not finish joining this race. Leave and rejoin to try again.":
              "A racer did not finish loading. This round has not been scored.");
    }
}
static unsigned int greeted_epoch[28],greeted_until[28];
static void reply_greeting(unsigned int sender,int new_visit) {
    if(sender>=28)return;
    if(new_visit || greeted_epoch[sender]!=racer_online_configuration.epoch || (int)(racer_online_now-greeted_until[sender])>=0) {
        unsigned int size=racer_net_write_config(wire,sizeof(wire),&racer_online_configuration);
        int sent=racer_online_send(RACER_NET_CONFIG,(int)sender,wire,size,1);
        size=racer_season_encode(&racer_online_season,wire,sizeof(wire));
        sent=racer_online_send(RACER_NET_CHECKPOINT,(int)sender,wire,size,1) && sent;
        if(sent) {greeted_epoch[sender]=racer_online_configuration.epoch;greeted_until[sender]=racer_online_now+5000;}
    }
    if(racer_online_phase==RACER_ONLINE_PREPARING) {
        racer_net_put_word(wire,racer_online_ready_mask);racer_net_put_word(wire+4,racer_online_loaded_mask);
        racer_online_send(RACER_NET_READY,(int)sender,wire,8,1);
    }
}
static unsigned int human_mask(void) {
    unsigned int mask=0;
    for(unsigned int i=0;i<racer_online_status.count;++i) {
        if(racer_online_status.member[i].slot<12) mask|=1u<<racer_online_status.member[i].slot;
    }
    return mask;
}
static void preset(int circuit) {
    rounds=0;
    for(unsigned int i=0;i<(circuit<0?1u:7u);++i) {
        int source=circuit<0?0:racer_circuit_course_ids[circuit][i];if(source<0 || source>=25)break;
        schedule[rounds++]=(RacerSeasonCourse){source,3,0,RACER_TRACK_TIME_RANDOM};
    }
}
static void course_name(unsigned int source,char *out,unsigned int capacity) {
    racer_plain_name(out,capacity,source<25?func_8002D598((signed char)source):"Unknown course","");
}
static int checkpoint_matches(const RacerNetConfiguration *config,const RacerSeason *season) {
    if(season->entrants!=config->entrants || season->humans!=racer_net_human_count(config) || season->rounds!=config->rounds ||
       season->state==RACER_SEASON_EMPTY) return 0;
    unsigned int next=config->round+((season->state==RACER_SEASON_STANDINGS || season->state==RACER_SEASON_COMPLETE)?1u:0u);
    if(season->next_round!=next) return 0;
    for(unsigned int i=0;i<season->rounds;++i) {
        RacerSeasonCourse a=season->schedule[i],b=config->schedule[i];
        if(a.source!=b.source || a.laps!=b.laps || a.mirror!=b.mirror || a.time_of_day!=b.time_of_day) return 0;
    }
    for(unsigned int i=0;i<season->entrants;++i)
        if(season->racer[i].key[0]!=config->racer[i].key[0] || season->racer[i].key[1]!=config->racer[i].key[1]) return 0;
    return 1;
}
static int store(const RacerNetConfiguration *config,const RacerSeason *season) {
    if(!checkpoint_matches(config,season)) {error("Online results do not match this race. No checkpoint was saved.");return 0;}
    clear(saved,sizeof(saved));racer_net_put_word(saved,0x524E4F31);racer_net_put_word(saved+4,2);
    unsigned int c=racer_net_write_config(saved+16,RACER_NET_CONFIG_BYTES,config);
    unsigned int s=racer_season_encode(season,saved+16+RACER_NET_CONFIG_BYTES,1080);
    if(c!=RACER_NET_CONFIG_BYTES || s!=1080) {error("Online championship could not be encoded.");return 0;}
    racer_net_put_word(saved+8,c);racer_net_put_word(saved+12,s);
    racer_net_put_word(saved+sizeof(saved)-4,racer_net_checksum(saved,sizeof(saved)-4));
    if(recomp_save_racer_online(saved,sizeof(saved))!=1) {error("Online championship could not be saved. Check the portable user folder.");return 0;}
    copy(&saved_config,config,sizeof(*config));copy(&saved_season,season,sizeof(*season));saved_loaded=saved_valid=1;return 1;
}
static void load_saved(void) {
    if(saved_loaded) return;saved_loaded=1;int bytes=recomp_load_racer_online(saved,sizeof(saved));
    if(!bytes) return;
    unsigned int version=bytes>=20?racer_net_word(saved+4):0;
    unsigned int c=version==1?1160:RACER_NET_CONFIG_BYTES;
    if(bytes!=(int)(20+c+1080) || racer_net_word(saved)!=0x524E4F31 || (version!=1 && version!=2) ||
       racer_net_word(saved+8)!=c || racer_net_word(saved+12)!=1080 ||
       racer_net_word(saved+bytes-4)!=racer_net_checksum(saved,bytes-4) ||
       !(version==1?racer_net_read_legacy_config(&saved_config,saved+16,c):racer_net_read_config(&saved_config,saved+16,c)) ||
       !racer_season_decode(&saved_season,saved+16+c,1080) ||
       !checkpoint_matches(&saved_config,&saved_season)) {
        error("Saved online championship is damaged or incompatible.");return;
    }
    saved_valid=1;
}
static void local_choice(void) {
    unsigned int slot=racer_online_status.slot;if(slot>=12) return;
    if(!host()) {
        RacerOnlineMember *owner=member(0);
        if(!owner || !(owner->flags&2) || (int)(racer_online_now-next_hello)<0) return;
        next_hello=racer_online_now+250;
    }
    RacerOnlineMember *m=member(slot);if(!m) return;RacerNetEntrant choice;clear(&choice,sizeof(choice));
    int pilot=racer_get_catalog_pilot(racer_hangar[0x72]);if(pilot<0 || !racer_get_pilot_key(pilot,choice.key)) return;
    choice.slot=slot;choice.identity[0]=m->identity[0];choice.identity[1]=m->identity[1];
    racer_format(choice.name,sizeof(choice.name),"%s",m->name);
    for(unsigned int i=0;i<7;++i) {choice.upgrades[i]=0;choice.condition[i]=255;}
    unsigned int size=racer_net_write_entrant(wire,sizeof(wire),&choice);if(!size) return;
    room_visit_nonce();
    if(host()) {
        if(!(have_choices&(1u<<slot)) || choices[slot].key[0]!=choice.key[0] || choices[slot].key[1]!=choice.key[1])local_choice_changed=1;
        copy(&choices[slot],&choice,sizeof(choice));have_choices|=1u<<slot;
    }
    else {racer_net_put_word(wire+size,process_nonce);if(racer_online_send(RACER_NET_HELLO,0,wire,size+4,1))visit_announced=1;}
}
unsigned int osGetCount_recomp(void);
static int announce_config(RacerNetConfiguration *config,const RacerSeason *resume) {
    static RacerSeason next_season;
    if(config->round<config->rounds)
        racer_apply_track_time(&config->settings,config->schedule[config->round].time_of_day,
            recomp_get_racer_option(RACER_OPTION_LOCAL_MINUTE));
    if(config->settings.start_minute==RACER_START_MINUTE_RANDOM)
        config->settings.start_minute=racer_random_start_minute(osGetCount_recomp()^config->epoch*2654435761u);
    if(!resume) {
        unsigned int keys[12][2];
        for(unsigned int i=0;i<config->entrants;++i) {keys[i][0]=config->racer[i].key[0];keys[i][1]=config->racer[i].key[1];}
        if(!racer_season_create(&next_season,config->epoch,config->schedule,config->rounds,keys,config->entrants,racer_net_human_count(config))) return 0;
    } else {
        copy(&next_season,resume,sizeof(next_season));
        if((next_season.state==RACER_SEASON_STANDINGS || next_season.state==RACER_SEASON_RACING) &&
           !racer_season_continue(&next_season))return 0;
    }
    if(!racer_season_validate(&next_season) || !checkpoint_matches(config,&next_season) ||
       !racer_online_can_broadcast(2) || !racer_online_install_config(config))return 0;
    copy(&racer_online_season,&next_season,sizeof(next_season));
    unsigned int size=racer_net_write_config(wire,sizeof(wire),config);
    if(!size || !racer_online_send(RACER_NET_CONFIG,-1,wire,size,1)) return 0;
    size=racer_season_encode(&racer_online_season,wire,sizeof(wire));
    if(!size || !racer_online_send(RACER_NET_CHECKPOINT,-1,wire,size,1))return 0;
    ready_sent=loaded_sent=launch_pending=race_armed=start_received=mid_race=joining_round=0;
    racer_online_ready_mask=1;
    racer_online_error[0]=0;
    if(page==STANDINGS)go(LOBBY);return 1;
}
static int create_configuration(void) {
    local_choice();unsigned int mask=human_mask();
    if((have_choices&mask)!=mask) {error("Waiting for every racer to choose a pod.");return 0;}
    RacerNetConfiguration next;clear(&next,sizeof(next));next.epoch=racer_online_configuration.epoch+1;if(!next.epoch) next.epoch=1;
    racer_get_local_race_settings(&next.settings);
    if(!(mask&1) || (!next.settings.fill_ai && (mask&(mask-1))==0)) {error("Invite another racer or enable AI to fill the grid.");return 0;}
    next.rounds=rounds;next.human_mask=mask;
    for(unsigned int i=0;i<rounds;++i) next.schedule[i]=schedule[i];
    for(unsigned int slot=0;slot<12;++slot) if(mask&(1u<<slot)) {
        RacerOnlineMember *m=member(slot);if(!m || !(m->flags&2)) {error("Waiting for peer connections.");return 0;}
        copy(&next.racer[next.entrants++],&choices[slot],sizeof(RacerNetEntrant));
    }
    if(next.settings.fill_ai) for(unsigned int slot=0;slot<12;++slot) if(!(mask&(1u<<slot))) {
        unsigned int count=racer_get_pilot_count();
        if(!count || count>RACER_CATALOG_CAPACITY) {error("No usable AI pods are available.");return 0;}
        unsigned int start=(unsigned int)func_80082BE0()%count,key[2];int selected=-1;
        for(unsigned int step=0;step<count;++step) {
            unsigned int pilot=(start+step)%count;if(!racer_get_pilot_key(pilot,key)) continue;
            if(selected<0) selected=(int)pilot;
            int duplicate=0;for(unsigned int j=0;j<next.entrants;++j)
                if(next.racer[j].key[0]==key[0] && next.racer[j].key[1]==key[1]) duplicate=1;
            if(!duplicate) {selected=(int)pilot;break;}
        }
        if(selected<0) {error("No usable AI pods are available.");return 0;}
        RacerNetEntrant *bot=&next.racer[next.entrants++];bot->slot=slot;
        racer_get_pilot_key((unsigned int)selected,bot->key);
        bot->identity[0]=0x4149424Fu;bot->identity[1]=0x54000000u|slot;
        char name[256];racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[selected][5],(char *)racer_catalog_info[selected][6]);
        racer_name_summary(bot->name,sizeof(bot->name),name,100000,5);
        for(unsigned int j=0;j<7;++j) bot->condition[j]=255;
    }
    return announce_config(&next,0);
}
static int revise_configuration(void) {
    if(racer_online_phase==RACER_ONLINE_PREPARING)racer_online_send(RACER_NET_LEAVE,-1,0,0,1);
    racer_online_phase=RACER_ONLINE_SETUP;racer_online_ready_mask=ready_sent=0;
    return create_configuration();
}
static int resume_configuration(void) {
    if(!saved_valid || saved_season.state==RACER_SEASON_COMPLETE) return 0;
    unsigned int mask=human_mask();if((have_choices&mask)!=mask) {error("Every racer must choose a pod before resuming.");return 0;}
    RacerNetConfiguration next;copy(&next,&saved_config,sizeof(next));
    for(unsigned int i=0;i<next.entrants;++i)for(unsigned int j=0;j<7;++j){next.racer[i].upgrades[j]=0;next.racer[i].condition[j]=255;}
    unsigned int old_humans=next.human_mask;next.human_mask=0;
    unsigned int matched=0;
    for(unsigned int i=0;i<next.entrants;++i) {
        if(!(old_humans&(1u<<saved_config.racer[i].slot))) continue;
        int found=-1;
        for(unsigned int slot=0;slot<12;++slot) if(mask&(1u<<slot)) {
            RacerOnlineMember *m=member(slot);if(!m) continue;
            if(m->identity[0]==next.racer[i].identity[0] && m->identity[1]==next.racer[i].identity[1]) found=(int)slot;
        }
        if(found<0 || (matched&(1u<<found))) {error("The season's original players must rejoin.");return 0;}
        matched|=1u<<found;next.racer[i].slot=(unsigned int)found;next.human_mask|=1u<<found;
    }
    if(matched!=mask) {error("The current lobby does not match this season's racers.");return 0;}
    unsigned int occupied=matched;
    for(unsigned int i=0;i<next.entrants;++i) if(!(old_humans&(1u<<saved_config.racer[i].slot))) {
        unsigned int slot=0;while(slot<12 && (occupied&(1u<<slot))) ++slot;
        if(slot>=12) {error("The saved grid does not fit the current lobby.");return 0;}
        occupied|=1u<<slot;next.racer[i].slot=slot;next.racer[i].identity[1]=0x54000000u|slot;
    }
    next.round=saved_season.next_round;++next.epoch;if(!next.epoch) ++next.epoch;
    int announced=announce_config(&next,&saved_season);
    if(!announced)return 0;
    rounds=next.rounds;championship=rounds>1;track_set=4;
    copy(schedule,next.schedule,rounds*sizeof(schedule[0]));
    if(announced && !(racer_online_status.flags&8))request_roster_lock(2);
    return announced;
}
static int prepare_round(void) {
    if(!lobby_can_start()) {error("Waiting for every racer to reconnect and ready up.");return 0;}
    if(!(racer_online_status.flags&8)) {
        if(!request_roster_lock(1)){error("The lobby could not confirm the start. Try again after reconnecting.");return 0;}
        return 1;
    }
    RacerSeason next;copy(&next,&racer_online_season,sizeof(next));
    if(next.state==RACER_SEASON_STANDINGS || next.state==RACER_SEASON_RACING) racer_season_continue(&next);
    if(!racer_season_start_round(&next) || !store(&racer_online_configuration,&next)) return 0;
    unsigned int bytes=racer_season_encode(&next,wire,sizeof(wire));
    if(!bytes || !racer_online_send(RACER_NET_ADVANCE,-1,wire,bytes,1)) return 0;
    copy(&racer_online_season,&next,sizeof(next));racer_online_phase=RACER_ONLINE_LOADING;
    racer_online_error[0]=0;
    joining_round=0;
    loading_deadline=racer_online_now+120000;
    launch_pending=1;loaded_sent=race_armed=start_received=0;return 1;
}
static void launch(unsigned char *hang) {
    results_valid=0;
    if(joining_round) loading_deadline=racer_online_now+120000;
    const RacerSeasonCourse *track=&racer_online_configuration.schedule[racer_online_configuration.round];
    hang[0x5D]=track->source;
    for(int circuit=0;circuit<4;++circuit) for(int i=0;i<7;++i)
        if(racer_circuit_course_ids[circuit][i]==track->source) hang[0x5E]=circuit;
    func_80024704(hang);func_80024874(hang);hang[0x5D]=track->source;
    hang[0x70]=1;hang[0x71]=racer_online_configuration.entrants;hang[0x8E]=track->laps;hang[0x6E]=track->mirror;
    hang[0x8F]=(unsigned char)(racer_online_configuration.settings.native_speed+1);
    func_8004BAC8(hang,0);func_800503E8(hang,0x24,3,0);racer_options_accepted=racer_course_leaving=1;
    launch_pending=0;race_armed=1;hub_start_pending=1;
}
static unsigned char *restartable_judge(void) {
    if(!racer_hangar || I(racer_hangar,8)!=3) return 0;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    extern unsigned char *racer_judge;
    if(!judge || judge!=racer_judge || (*(unsigned short *)(judge+6)&0x1000) || (I(judge,8)&15)==6) return 0;
    return judge;
}
static void restart_locally(unsigned char *judge) {
    void func_80051C80(void *,unsigned int);
    racer_online_reset_round();
    racer_online_phase=RACER_ONLINE_LOADING;
    race_armed=1;loaded_sent=start_received=launch_pending=hub_start_pending=joining_round=mid_race=0;
    racer_online_loaded_mask=0;loading_deadline=racer_online_now+120000;racer_online_error[0]=0;
    func_80051C80(judge,0x52537472u);
}
int racer_online_racers_present(void) {
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        const RacerNetEntrant *e=&racer_online_configuration.racer[i];
        if(e->slot==racer_online_status.slot || !(racer_online_configuration.human_mask&(1u<<e->slot)))continue;
        RacerOnlineMember *m=member(e->slot);
        if(!m || !(m->flags&2) || m->identity[0]!=e->identity[0] || m->identity[1]!=e->identity[1])return 0;
    }
    return 1;
}
void racer_online_request_restart(void) {
    if(!host() || racer_online_restarting() || !racer_online_racers_present() ||
       (racer_online_phase!=RACER_ONLINE_COUNTDOWN && racer_online_phase!=RACER_ONLINE_RACING)) return;
    unsigned char *judge=restartable_judge();
    if(!judge) return;
    if(!racer_online_can_broadcast(1) || !racer_online_send(RACER_NET_RESTART,-1,0,0,1)) {
        error("Could not restart the race yet. Check the player connections and try again.");return;
    }
    restart_locally(judge);
}
void racer_online_launch_hub(unsigned char *hang) {
    extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC,racer_pod_selection_destination;
    void func_8002D4C4(int);
    if(!hub_start_pending) return;
    if(!(racer_online_status.flags&2) || racer_online_phase!=RACER_ONLINE_LOADING) {hub_start_pending=0;return;}
    if(I(hang,8)!=3 || I(hang,0x10)!=0 || racer_roster_ref_800A4BBC || racer_roster_ref_800A4BDC || racer_pod_selection_destination!=-1) return;
    hub_start_pending=0;func_8002D4C4(0x55);racer_roster_ref_800A4BDC=-1;
}
void racer_online_members_changed(void) {
    RacerOnlineMember *owner=member(0);
    int different=0;for(unsigned int i=0;i<sizeof(room_code);++i)if(room_code[i]!=racer_online_status.code[i])different=1;
    int new_room=(racer_online_status.flags&2) && (!had_room || different ||
        (owner && (clock_host[0]!=owner->identity[0] || clock_host[1]!=owner->identity[1])));
    int lost_room=had_room && !(racer_online_status.flags&2);
    had_room=(racer_online_status.flags&2)!=0;
    copy(room_code,racer_online_status.code,sizeof(room_code));
    if(new_room) {
        if(native_round_resident())recovery_pending=1;
        if(leave_to_main==2)leave_to_main=0;
        racer_online_phase=RACER_ONLINE_SETUP;
        racer_online_reset_control_history();racer_season_clear(&racer_online_season);
        racer_online_error[0]=0;
        deferred_configuration=deferred_checkpoint=0;
        have_choices=local_choice_changed=lock_requested=results_valid=process_nonce=roster_lock_retry=visit_announced=0;
        ready_sent=loaded_sent=launch_pending=race_armed=start_received=mid_race=joining_round=0;
        hub_start_pending=loading_deadline=next_hello=next_ping=sync_valid=0;
        invite_pending=invite_notice=0;clear(peer_nonce,sizeof(peer_nonce));
    }
    if(!owner || clock_host[0]!=owner->identity[0] || clock_host[1]!=owner->identity[1]) {
        sync_valid=0;best_rtt=~0u;smoothed_rtt=0;next_ping=0;host_offset=0;
        clock_host[0]=owner?owner->identity[0]:0;clock_host[1]=owner?owner->identity[1]:0;
    }
    unsigned int mask=human_mask();have_choices&=mask;
    for(unsigned int slot=0;slot<12;++slot) if(have_choices&(1u<<slot)) {
        RacerOnlineMember *m=member(slot);
        if(!m || m->identity[0]!=choices[slot].identity[0] || m->identity[1]!=choices[slot].identity[1]) have_choices&=~(1u<<slot);
    }
    if(!(racer_online_status.flags&2)) {
        if(lost_room && racer_hangar && (I(racer_hangar,8)==12 || I(racer_hangar,8)==9 || I(racer_hangar,8)==3 || I(racer_hangar,8)==5)) {
            if(!leave_to_main)leave_to_main=2;recovery_pending=1;
        }
        deferred_configuration=deferred_checkpoint=0;
        racer_clear_online_race_settings();
        sync_valid=0;best_rtt=~0u;smoothed_rtt=0;next_ping=0;
        racer_online_ready_mask=racer_online_loaded_mask=0;ready_sent=loaded_sent=0;
        int unfinished=racer_online_active() && racer_online_phase>=RACER_ONLINE_LOADING && racer_online_phase<RACER_ONLINE_FINISHED;
        if(leave_to_main || unfinished) {
            racer_online_phase=RACER_ONLINE_ERROR;
            error(unfinished?"The online room closed. This round has not been scored.":"The online room closed.");
        } else racer_online_phase=RACER_ONLINE_IDLE;
        return;
    }
    if(!initialized) {initialized=1;preset(-1);}
    if(!racer_online_active()) {
        int was_setup=racer_online_phase==RACER_ONLINE_SETUP;racer_online_phase=RACER_ONLINE_SETUP;
        if(!was_setup) go(LOBBY);
    }
    else if(host()) {
        if(racer_online_phase==RACER_ONLINE_PREPARING && mask!=racer_online_configuration.human_mask && lobby_can_edit()) {
            racer_online_send(RACER_NET_LEAVE,-1,0,0,1);racer_online_phase=RACER_ONLINE_SETUP;
            lock_requested=0;recomp_racer_network_command(2,0);go(LOBBY);error("Players changed. Everyone must ready up again.");return;
        }
        unsigned int bytes=racer_net_write_config(wire,sizeof(wire),&racer_online_configuration);
        for(unsigned int i=0;i<racer_online_status.count;++i) if(racer_online_status.member[i].slot>=12) {
            unsigned int slot=racer_online_status.member[i].slot;
            racer_online_send(RACER_NET_CONFIG,(int)slot,wire,bytes,1);
            unsigned char checkpoint[1080];unsigned int size=racer_season_encode(&racer_online_season,checkpoint,sizeof(checkpoint));
            if(size) racer_online_send(RACER_NET_CHECKPOINT,(int)slot,checkpoint,size,1);
        }
    }
}
void racer_online_control_message(unsigned int sender,const RacerNetMessageView *message) {
    if(sender==0 && !host() && deferred_configuration && message->type==RACER_NET_CHECKPOINT &&
       message->epoch==deferred_config.epoch) {
        RacerSeason next;
        if(racer_season_decode(&next,message->payload,message->size) && checkpoint_matches(&deferred_config,&next)) {
            copy(&deferred_season,&next,sizeof(next));deferred_checkpoint=1;
        }
        return;
    }
    if(message->type==RACER_NET_PING && host() && message->size==8) {
        unsigned char pong[12];copy(pong,message->payload,8);racer_net_put_word(pong+8,racer_online_now);
        racer_online_send(RACER_NET_PONG,(int)sender,pong,sizeof(pong),1);return;
    }
    if(message->type==RACER_NET_PONG && !host() && sender==0 && message->size==12 && racer_net_word(message->payload)==ping_serial) {
        unsigned int sent=racer_net_word(message->payload+4),rtt=racer_online_now-sent;
        if(sent==ping_sent && rtt<2000) smoothed_rtt=smoothed_rtt?(smoothed_rtt*7+rtt+4)/8:rtt;
        if(sent==ping_sent && rtt<2000 && (!sync_valid || rtt<=best_rtt)) {
            best_rtt=rtt;host_offset=(int)(racer_net_word(message->payload+8)-(sent+rtt/2));sync_valid=1;
        }
        return;
    }
    if(message->type==RACER_NET_HELLO && host() && sender>=12 && sender<28 && message->size==4) {
        RacerOnlineMember *m=member(sender);unsigned int nonce=racer_net_word(message->payload);
        if(!m || !(m->flags&1) || !nonce)return;
        int new_visit=peer_nonce[sender]!=nonce;
        if(new_visit) {peer_nonce[sender]=nonce;racer_online_rejoin(sender);}
        if(racer_online_active())reply_greeting(sender,new_visit);
        return;
    }
    if(message->type==RACER_NET_HELLO && host() && sender<12 && message->size==88) {
        RacerNetEntrant choice;RacerOnlineMember *m=member(sender);
        if(!m || (m->flags&1) || !racer_net_read_entrant(&choice,message->payload,84) || choice.slot!=sender ||
           choice.identity[0]!=m->identity[0] || choice.identity[1]!=m->identity[1]) return;
        unsigned int nonce=racer_net_word(message->payload+84);if(!nonce) return;
        int new_visit=peer_nonce[sender]!=nonce;
        if(new_visit) {
            peer_nonce[sender]=nonce;racer_online_rejoin(sender);
            if(racer_online_phase==RACER_ONLINE_PREPARING)racer_online_ready_mask&=~(1u<<sender);
        }
        if(racer_online_active() && (racer_online_phase>=RACER_ONLINE_LOADING ||
           (racer_online_phase==RACER_ONLINE_PREPARING && !lobby_can_edit()))) {
            int found=0;for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
                RacerNetEntrant *e=&racer_online_configuration.racer[i];
                if(e->slot==sender && e->identity[0]==choice.identity[0] && e->identity[1]==choice.identity[1]) found=1;
            }
            if(!found) return;
            reply_greeting(sender,new_visit);
            return;
        }
        if(racer_find_pilot_key(choice.key)<0) {error("A joining player's racer mod is unavailable.");return;}
        for(unsigned int i=0;i<7;++i) {choice.upgrades[i]=0;choice.condition[i]=255;}
        int changed=!(have_choices&(1u<<sender));
        if(!changed) {
            unsigned char old[84],current[84];unsigned int size=racer_net_write_entrant(old,sizeof(old),&choices[sender]);
            changed=size!=84 || racer_net_write_entrant(current,sizeof(current),&choice)!=84;
            for(unsigned int i=0;i<84 && !changed;++i) if(old[i]!=current[i]) changed=1;
        }
        copy(&choices[sender],&choice,sizeof(choice));have_choices|=1u<<sender;
        if(changed && racer_online_phase==RACER_ONLINE_PREPARING && lobby_can_edit())revise_configuration();
        else if(new_visit && racer_online_phase==RACER_ONLINE_PREPARING) {
            unsigned int size=racer_net_write_config(wire,sizeof(wire),&racer_online_configuration);
            racer_online_send(RACER_NET_CONFIG,(int)sender,wire,size,1);
            size=racer_season_encode(&racer_online_season,wire,sizeof(wire));racer_online_send(RACER_NET_CHECKPOINT,(int)sender,wire,size,1);
            racer_net_put_word(wire,racer_online_ready_mask);racer_net_put_word(wire+4,racer_online_loaded_mask);
            racer_online_send(RACER_NET_READY,(int)sender,wire,8,1);
        }
        return;
    }
    if(message->type==RACER_NET_CONFIG && !host() && sender==0 && racer_online_phase!=RACER_ONLINE_RACING) {
        RacerNetConfiguration next;
        if(!racer_net_read_config(&next,message->payload,message->size) || next.epoch!=message->epoch) return;
        if(racer_online_active() && next.epoch==racer_online_configuration.epoch) return;
        for(unsigned int i=0;i<next.entrants;++i) {
            if(!(next.human_mask&(1u<<next.racer[i].slot))) continue;
            RacerOnlineMember *m=member(next.racer[i].slot);
            if((!m && !(racer_online_status.flags&8)) || (m &&
               (m->identity[0]!=next.racer[i].identity[0] || m->identity[1]!=next.racer[i].identity[1]))) {error("The host's roster does not match the lobby.");return;}
        }
        if(native_round_resident() || (recovery_pending && racer_hangar && I(racer_hangar,8)!=12)) {
            copy(&deferred_config,&next,sizeof(next));deferred_configuration=1;deferred_checkpoint=0;return;
        }
        if(racer_online_install_config(&next)) {
            racer_season_clear(&racer_online_season);results_valid=lock_requested=0;
            ready_sent=loaded_sent=launch_pending=race_armed=start_received=mid_race=joining_round=0;
            loading_deadline=hub_start_pending=0;racer_online_ready_mask=1;go(LOBBY);
        }
        return;
    }
    if(!racer_online_active() || message->epoch!=racer_online_configuration.epoch) return;
    if(message->type==RACER_NET_PAUSE) {
        if(host() && sender<12) racer_online_pause_request(sender,message);
        return;
    }
    if(message->type==RACER_NET_RESTART && !host() && sender==0) {
        racer_online_state_floor(message->sequence);
        if(racer_online_phase!=RACER_ONLINE_COUNTDOWN && racer_online_phase!=RACER_ONLINE_RACING) return;
        unsigned char *judge=restartable_judge();
        if(judge) restart_locally(judge);
        return;
    }
    if(message->type==RACER_NET_LEAVE && !host() && sender==0) {
        if(racer_online_phase>=RACER_ONLINE_LOADING && racer_online_phase<RACER_ONLINE_FINISHED) {
            racer_online_phase=RACER_ONLINE_ERROR;error("The host cancelled this round. It has not been scored.");
        } else {racer_online_phase=RACER_ONLINE_SETUP;ready_sent=0;go(LOBBY);}
        return;
    }
    if(message->type==RACER_NET_READY && !host() && sender==0 && message->size==8) {
        racer_online_ready_mask=racer_net_word(message->payload);racer_online_loaded_mask=racer_net_word(message->payload+4);return;
    }
    if(message->type==RACER_NET_READY && host() && message->size==4) {
        unsigned int phase=racer_net_word(message->payload);
        if(sender<12 && (racer_online_configuration.human_mask&(1u<<sender))) {
            if(phase==1) racer_online_ready_mask|=1u<<sender;
            else if(!phase) racer_online_ready_mask&=~(1u<<sender);
            else if(phase==2) {
                racer_online_loaded_mask|=1u<<sender;
                if(racer_online_phase>=RACER_ONLINE_COUNTDOWN) {
                    unsigned char start[8];racer_net_put_word(start,racer_online_phase==RACER_ONLINE_COUNTDOWN?racer_online_start_clock:racer_online_now);
                    racer_net_put_word(start+4,racer_online_phase>=RACER_ONLINE_RACING);
                    racer_online_send(RACER_NET_START,(int)sender,start,8,1);
                }
            }
        } else if(sender>=12 && phase==2 && racer_online_phase>=RACER_ONLINE_COUNTDOWN) {
            unsigned char start[8];racer_net_put_word(start,racer_online_phase==RACER_ONLINE_COUNTDOWN?racer_online_start_clock:racer_online_now);
            racer_net_put_word(start+4,racer_online_phase>=RACER_ONLINE_RACING);
            racer_online_send(RACER_NET_START,(int)sender,start,8,1);
            unsigned int bytes=racer_season_encode(&racer_online_season,wire,sizeof(wire));racer_online_send(RACER_NET_CHECKPOINT,(int)sender,wire,bytes,1);
        }
        racer_net_put_word(wire,racer_online_ready_mask);racer_net_put_word(wire+4,racer_online_loaded_mask);
        racer_online_send(RACER_NET_READY,-1,wire,8,1);
    } else if(message->type==RACER_NET_ADVANCE && !host() && sender==0) {
        RacerSeason next;
        if(!racer_season_decode(&next,message->payload,message->size) || next.state!=RACER_SEASON_RACING ||
           !checkpoint_matches(&racer_online_configuration,&next)) return;
        copy(&racer_online_season,&next,sizeof(next));store(&racer_online_configuration,&next);
        racer_online_phase=RACER_ONLINE_LOADING;launch_pending=1;race_armed=loaded_sent=start_received=0;
        joining_round=racer_online_status.slot>=12;
        loading_deadline=joining_round?0:racer_online_now+120000;
    } else if(message->type==RACER_NET_START && !host() && sender==0 && message->size==8) {
        racer_online_start_clock=racer_net_word(message->payload)-(unsigned int)host_offset;
        mid_race=racer_net_word(message->payload+4)!=0;start_received=1;
        if(race_armed && loaded_sent) racer_online_phase=RACER_ONLINE_COUNTDOWN;
    } else if((message->type==RACER_NET_RESULTS || message->type==RACER_NET_CHECKPOINT) && !host() && sender==0) {
        RacerSeason next;
        if(!racer_season_decode(&next,message->payload,message->size) || !checkpoint_matches(&racer_online_configuration,&next)) return;
        if(message->type==RACER_NET_RESULTS && next.state!=RACER_SEASON_STANDINGS && next.state!=RACER_SEASON_COMPLETE)return;
        copy(&racer_online_season,&next,sizeof(next));
        if(next.state!=RACER_SEASON_READY)store(&racer_online_configuration,&next);
        if(next.state==RACER_SEASON_STANDINGS || next.state==RACER_SEASON_COMPLETE) {
            copy(&result_config,&racer_online_configuration,sizeof(result_config));copy(&result_season,&next,sizeof(result_season));results_valid=1;
        }
        if(message->type==RACER_NET_RESULTS) {racer_online_phase=RACER_ONLINE_FINISHED;go(STANDINGS);}
        else if(next.state==RACER_SEASON_RACING && racer_online_phase==RACER_ONLINE_PREPARING) {
            racer_online_phase=RACER_ONLINE_LOADING;launch_pending=joining_round=1;
            loading_deadline=0;
        } else if(next.state==RACER_SEASON_STANDINGS || next.state==RACER_SEASON_COMPLETE) {
            racer_online_phase=RACER_ONLINE_FINISHED;go(STANDINGS);
        }
    }
}
static int apply_deferred_configuration(void) {
    if(!deferred_configuration || !deferred_checkpoint || native_round_resident())return 0;
    RacerNetMessageView message={RACER_NET_CONFIG,deferred_config.epoch,0,0,wire};
    message.size=racer_net_write_config(wire,sizeof(wire),&deferred_config);
    deferred_configuration=deferred_checkpoint=0;
    racer_online_control_message(0,&message);
    if(racer_online_configuration.epoch!=deferred_config.epoch)return -1;
    message.type=RACER_NET_CHECKPOINT;message.size=racer_season_encode(&deferred_season,wire,sizeof(wire));
    racer_online_control_message(0,&message);return 1;
}
void racer_online_native_ready(unsigned char *judge) {
    if(!race_armed || (!host() && !visit_announced)) return;
    if(!loaded_sent) {
        if(host()) {racer_online_loaded_mask|=1;loaded_sent=1;}
        else {racer_net_put_word(wire,2);loaded_sent=racer_online_send(RACER_NET_READY,0,wire,4,1)!=0;}
    }
    if(host() && racer_online_phase==RACER_ONLINE_LOADING &&
       (racer_online_loaded_mask&racer_online_configuration.human_mask)==racer_online_configuration.human_mask) {
        racer_online_start_clock=racer_online_now+1500;mid_race=0;start_received=1;
        racer_net_put_word(wire,racer_online_start_clock);racer_net_put_word(wire+4,0);
        if(racer_online_send(RACER_NET_START,-1,wire,8,1))racer_online_phase=RACER_ONLINE_COUNTDOWN;
    } else if(!host() && start_received && loaded_sent && racer_online_phase==RACER_ONLINE_LOADING)
        racer_online_phase=RACER_ONLINE_COUNTDOWN;
    (void)judge;(void)mid_race;
}
void racer_online_finish_round(unsigned char *judge) {
    if(!host() || racer_online_phase==RACER_ONLINE_FINISHED || (int)(racer_online_now-save_retry)<0) return;
    save_retry=racer_online_now+1000;
    extern unsigned char *racer_scores;RacerSeasonResult results[12];
    for(unsigned int i=0;i<racer_online_configuration.entrants && racer_online_season.state==RACER_SEASON_RACING;++i) {
        unsigned int slot=racer_online_configuration.racer[i].slot;int index=racer_online_native_index(slot);
        unsigned char *score=racer_scores+index*0x88;float seconds=F(score,0x74);
        results[i].finished=(I(score,8)&2)!=0 && !(racer_online_dnf_mask&(1u<<slot));
        results[i].place=*(short *)(score+0x5C);results[i].time_ms=seconds>=0 && seconds<=3000?(unsigned int)((double)seconds*1000+.5):0;
    }
    if(racer_online_season.state==RACER_SEASON_RACING && !racer_season_commit_round(&racer_online_season,racer_online_season.race_token,results)) {
        error("Host race results are invalid. No championship points were awarded.");return;
    }
    if(racer_online_season.state!=RACER_SEASON_STANDINGS && racer_online_season.state!=RACER_SEASON_COMPLETE) return;
    if(!store(&racer_online_configuration,&racer_online_season))
        error("Could not save the championship checkpoint. Results were still sent.");
    copy(&result_config,&racer_online_configuration,sizeof(result_config));copy(&result_season,&racer_online_season,sizeof(result_season));results_valid=1;
    if(!racer_online_publish_state(judge,1)) return;
    unsigned int bytes=racer_season_encode(&racer_online_season,wire,sizeof(wire));
    if(!bytes || !racer_online_send(RACER_NET_RESULTS,-1,wire,bytes,1)) return;
    racer_online_phase=RACER_ONLINE_FINISHED;go(STANDINGS);
}
static unsigned int buttons(void) {
    extern unsigned int racer_menu_buttons_held[4];unsigned int p=racer_menu_buttons_pressed[0];
    unsigned int direction=racer_menu_buttons_held[0]&(RACER_MENU_UP|RACER_MENU_DOWN|RACER_MENU_LEFT|RACER_MENU_RIGHT);
    if(direction!=held) {held=direction;repeat=.35f;}
    else if(direction) {float delta=(float)racer_frame_delta_seconds;if(delta<0) delta=0;if(delta>.15f) delta=.15f;
        repeat-=delta;if(repeat<=0) {p|=direction;repeat=.10f;}}
    return p;
}
static void browse(unsigned int pressed,int count) {
    if((pressed&RACER_MENU_UP) && cursor>0) --cursor;
    else if((pressed&RACER_MENU_DOWN) && cursor+1<count) ++cursor;
    if(cursor<first) first=cursor;if(cursor>=first+9) first=cursor-8;
}
int racer_online_owns_screen(void) {
    if(!(racer_online_status.flags&2) || !racer_hangar) return 0;
    unsigned int screen=I(racer_hangar,8);
    return screen==12 || (screen==5 && results_valid);
}
int racer_online_course_can_copy_invite(void) {
    return host() && racer_online_owns_screen() && I(racer_hangar,8)==12;
}
int racer_online_course(unsigned char *hang,int entering) {
    if(leave_to_main){racer_online_recover_hub(hang);return 1;}
    if(!(racer_online_status.flags&2)) return 0;
    if(apply_deferred_configuration()<0)return 1;
    local_choice();
    if(host() && local_choice_changed && lobby_can_edit()) {
        local_choice_changed=0;
        if(racer_online_phase==RACER_ONLINE_PREPARING)revise_configuration();
    }
    if(entering) {if(racer_online_phase==RACER_ONLINE_FINISHED) go(STANDINGS);else go(LOBBY);}
    if(host() && lock_requested && (racer_online_status.flags&8)) {
        unsigned int intent=lock_requested;lock_requested=0;
        if(intent==1)prepare_round();
        else racer_online_error[0]=0;
    }
    if(launch_pending) {if(host() || visit_announced)launch(hang);return 1;}
    if(racer_course_leaving) {func_80064A88(racer_course_leave_rate);return 1;}
    load_saved();
    if(host() && racer_online_phase==RACER_ONLINE_SETUP && (have_choices&human_mask())==human_mask()) {
        RacerRaceSettings rules;racer_get_local_race_settings(&rules);
        unsigned int humans=human_mask();
        if((humans&1) && (rules.fill_ai || (humans&(humans-1))))create_configuration();
    }
    unsigned int preview=page==COURSES?(unsigned int)cursor:page==ROUND?schedule[edit_round].source:
        racer_online_active()?racer_online_configuration.schedule[racer_online_configuration.round].source:schedule[0].source;
    if(preview<25) func_800494D0(hang,racer_roster_ref_800A21B8[preview*12+9],.5f);
    if(entering || recomp_get_input_blocked()) return 1;
    unsigned int pressed=buttons();int accept=(pressed&3)==1,back=(pressed&3)==2;
    if(host() && (pressed&RACER_MENU_Z)) {
        racer_online_copy_invite();
    }
    if(page==SCHEDULE && host()) {
        browse(pressed,rounds+2);
        if(accept) {
            if((unsigned int)cursor<rounds) {edit_round=cursor;go(ROUND);}
            else if((unsigned int)cursor==rounds && rounds<32) {track_set=4;edit_round=rounds;schedule[rounds++]=(RacerSeasonCourse){0,3,0,RACER_TRACK_TIME_RANDOM};go(ROUND);}
            else if((unsigned int)cursor==rounds+1) {revise_configuration();go(LOBBY);}
        }
        if(back) {revise_configuration();go(LOBBY);}
    } else if(page==ROUND && host()) {
        browse(pressed,championship?8:5);int dir=pressed&RACER_MENU_LEFT?-1:pressed&RACER_MENU_RIGHT?1:0;RacerSeasonCourse *track=&schedule[edit_round];
        if(accept && cursor==0) {course_return=ROUND;go(COURSES);cursor=track->source;return 1;}
        if(cursor==1 && (accept || dir)) track->mirror=!track->mirror;
        if(cursor==2 && (accept || dir)) {int laps=track->laps+(dir?dir:1);track->laps=laps<1?5:laps>5?1:laps;}
        if(cursor==3 && (accept || dir))track->time_of_day=racer_next_track_time(track->time_of_day,dir);
        if(championship && accept && cursor==4 && edit_round>0) {track_set=4;RacerSeasonCourse swap=schedule[edit_round-1];schedule[edit_round-1]=*track;*track=swap;--edit_round;}
        if(championship && accept && cursor==5 && (unsigned int)edit_round+1<rounds) {track_set=4;RacerSeasonCourse swap=schedule[edit_round+1];schedule[edit_round+1]=*track;*track=swap;++edit_round;}
        if(championship && accept && cursor==6 && rounds>1) {track_set=4;for(unsigned int i=edit_round;i+1<rounds;++i) schedule[i]=schedule[i+1];--rounds;go(SCHEDULE);}
        else if(back || (accept && cursor==(championship?7:4))) {if(championship)go(SCHEDULE);else {revise_configuration();go(LOBBY);}}
    } else if(page==COURSES && host()) {
        if(pressed&RACER_MENU_UP) --cursor;else if(pressed&RACER_MENU_DOWN) ++cursor;
        else if(pressed&RACER_MENU_LEFT) cursor-=9;else if(pressed&RACER_MENU_RIGHT) cursor+=9;
        if(cursor<0) cursor=0;if(cursor>24) cursor=24;
        if(accept) {if(schedule[edit_round].source!=(unsigned int)cursor)track_set=4;schedule[edit_round].source=cursor;int destination=course_return;
            if(destination==LOBBY)revise_configuration();go(destination);}
        if(back) go(course_return);
    } else if(page==LOBBY) {
        if(close_confirm) {
            if(!host())close_confirm=0;
            else if(accept)racer_online_leave_game();
            else if(back)close_confirm=0;
            return 1;
        }
        int count=host()?8+(saved_valid && saved_season.state!=RACER_SEASON_COMPLETE):3;
        browse(pressed,count);
        int direction=pressed&RACER_MENU_LEFT?-1:pressed&RACER_MENU_RIGHT?1:accept?1:0;
        if(host()) {
            int changed=0;
            RacerRaceSettings rules;racer_get_local_race_settings(&rules);
            if(cursor==0 && direction && lobby_can_edit()){championship=!championship;track_set=0;preset(championship?0:-1);changed=1;}
            else if(cursor==1 && championship && !accept && direction && lobby_can_edit()){track_set=(track_set+(direction>0?1:3))%4;preset(track_set);changed=1;}
            else if(cursor==1 && accept && lobby_can_edit()) {
                if(championship)go(SCHEDULE);
                else {edit_round=0;go(ROUND);}
            } else if(cursor==2 && direction && lobby_can_edit()) {
                racer_edit_race_setting(&rules,7,direction);racer_set_local_race_settings(&rules);changed=1;
            } else if(cursor==3 && direction && lobby_can_edit()) {
                racer_edit_race_setting(&rules,4,direction);racer_set_local_race_settings(&rules);changed=1;
            } else if(cursor==4 && accept && lobby_can_edit()) {
                func_8004BAC8(hang,0);racer_enter_menu_state(hang,9);
            } else if(cursor==5 && accept && invite_status.address[0]) {
                recomp_racer_connection_request(RACER_CONNECT_COPY_ADDRESS,0,0,0);
            }
            else if(cursor==6 && accept && lobby_can_start())prepare_round();
            else if(cursor==7 && accept)close_confirm=1;
            else if(cursor==8 && accept && lobby_can_edit())resume_configuration();
            if(changed){int selected=cursor;revise_configuration();go(LOBBY);cursor=selected;}
        } else {
            if(cursor==0 && accept && racer_online_status.slot<12 && lobby_can_edit()) {
                if(ready_sent){racer_net_put_word(wire,0);if(!racer_online_send(RACER_NET_READY,0,wire,4,1))return 1;ready_sent=0;}
                func_8004BAC8(hang,0);racer_enter_menu_state(hang,9);
            } else if(cursor==1 && accept && lobby_can_ready()) {
                unsigned int next=!ready_sent;racer_net_put_word(wire,next);
                if(racer_online_send(RACER_NET_READY,0,wire,4,1))ready_sent=next;
            } else if(cursor==2 && accept)racer_online_leave_game();
        }
        if(back) {if(host())close_confirm=1;else racer_online_leave_game();}
    } else if(page==STANDINGS) {
        if(accept && host()) {
            if(racer_online_season.state==RACER_SEASON_COMPLETE) {racer_online_phase=RACER_ONLINE_SETUP;recomp_racer_network_command(2,0);go(LOBBY);}
            else {
                RacerNetConfiguration next;copy(&next,&racer_online_configuration,sizeof(next));next.round=racer_online_season.next_round;
                ++next.epoch;if(!next.epoch) ++next.epoch;announce_config(&next,&racer_online_season);
            }
        }
        if(back) {
            if(!host())go(LOBBY);
            else if(racer_online_season.state==RACER_SEASON_COMPLETE) {racer_online_phase=RACER_ONLINE_SETUP;recomp_racer_network_command(2,0);go(LOBBY);}
        }
    }
    return 1;
}
static unsigned int widget(unsigned int key) {
    return 0x500000u+(unsigned int)page*0x10000u+(racer_hangar && I(racer_hangar,8)==5?0x80000u:0u)+key;
}
static void row(unsigned int key,const char *label,const char *value,int index,float x,float y,float width,int enabled) {
    if(cursor==index) prompt_available=enabled;
    if(cursor==index) racer_native_rect(widget(key),x,y-8,width,15,RACER_UI_HIGHLIGHT);
    unsigned int color=!enabled?RACER_UI_DISABLED:cursor==index?RACER_UI_GOLD:RACER_UI_INK;
    racer_native_text(widget(key+1),label,x+4,y,width*.55f-8,6,color);
    if(value) racer_native_value(widget(key+2),value,x+width*.57f,y,width*.40f,6,color);
}
static void time_text(char *out,unsigned int capacity,unsigned int millis) {
    racer_format(out,capacity,"%u:%02u.%03u",millis/60000,(millis/1000)%60,millis%1000);
}
static void render_lobby(float x,float w) {
    RacerRaceSettings rules;racer_get_local_race_settings(&rules);
    if(racer_online_active())rules=racer_online_configuration.settings;
    float controls=w*.52f,players_x=x+w*.55f,players_w=w*.45f;
    char label[256],value[128],name[256];
    RacerConnectionStatus *connection=&invite_status;
    const RacerSeasonCourse *track=racer_online_active()?&racer_online_configuration.schedule[racer_online_configuration.round]:&schedule[0];
    course_name(track->source,name,sizeof(name));
    racer_format(label,sizeof(label),"%s | %u lap%s%s",name,track->laps,track->laps==1?"":"s",track->mirror?" | Mirror":"");
    racer_native_name(widget(0x18),label,x,32,w,5,RACER_UI_GOLD);
    racer_native_panel(widget(0x20),x,36,controls,176,0);
    racer_native_panel(widget(0x30),players_x,36,players_w,176,"PLAYERS");
    if(host()) {
        const char *labels[]={"Event",championship?"Tracks":"Track","Speed class","Fill with AI","Choose pod",
            "Copy WAN IP","Start race","Leave game",saved_season.rounds>1?"Resume championship":"Resume race"};
        int count=8+(saved_valid && saved_season.state!=RACER_SEASON_COMPLETE);
        float step=156.0f/(float)(count-1);
        for(int i=0;i<count;++i) {
            value[0]=0;
            if(i==0)racer_format(value,sizeof(value),"%s",championship?"Championship":"Single race");
            if(i==1) {
                if(championship){const char *sets[]={"Amateur","Semi-Pro","Galactic","Invitational","Custom"};racer_format(value,sizeof(value),"%s",sets[track_set>=0 && track_set<5?track_set:4]);}
                else {course_name(schedule[0].source,name,sizeof(name));racer_name_summary(value,sizeof(value),name,controls*.40f,6);}
            }
            if(i==2)racer_format(value,sizeof(value),"%s",racer_speed_class_name(rules.native_speed));
            if(i==3)racer_format(value,sizeof(value),"%s",rules.fill_ai?"On":"Off");
            if(i==4) {
                int pilot=racer_get_catalog_pilot(racer_hangar[0x72]);
                if(pilot>=0){racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[pilot][5],(char *)racer_catalog_info[pilot][6]);racer_name_summary(value,sizeof(value),name,controls*.40f,6);}
            }
            if(i==5 && !connection->address[0])racer_format(value,sizeof(value),"Unknown");
            row(0x100+i*4,labels[i],value[0]?value:0,i,x+3,51+i*step,controls-6,i<5 || i==8?lobby_can_edit():i==6?lobby_can_start():i==5?connection->address[0]!=0:1);
        }
    } else {
        int spectator=racer_online_status.slot>=12;
        const char *labels[]={"Choose pod",ready_sent?"Not ready":"Ready","Leave game"};
        value[0]=0;int pilot=racer_get_catalog_pilot(racer_hangar[0x72]);
        if(pilot>=0){racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[pilot][5],(char *)racer_catalog_info[pilot][6]);racer_name_summary(value,sizeof(value),name,controls*.28f,6);}
        for(int i=0;i<3;++i)row(0x100+i*4,labels[i],i==0 && !spectator && value[0]?value:0,i,x+3,60+i*27,controls-6,
            i==2 || (!spectator && (i==0?lobby_can_edit():lobby_can_ready())));
        unsigned int source=racer_online_active()?racer_online_configuration.schedule[racer_online_configuration.round].source:0;
        course_name(source,name,sizeof(name));
        racer_native_wrap(widget(0x150),racer_online_active()?name:"Waiting for the host's track",x+7,150,controls-14,6,3,RACER_UI_GOLD);
        racer_native_wrap(widget(0x154),spectator?"Spectating this game":racer_speed_class_name(rules.native_speed),x+7,193,controls-14,5,2,RACER_UI_MUTED);
    }
    unsigned int racers=0,watchers=0;
    for(unsigned int i=0;i<racer_online_status.count;++i) {
        RacerOnlineMember *m=&racer_online_status.member[i];
        if(m->slot>=12){++watchers;continue;}
        unsigned int slot=m->slot;
        int direct=host() || slot==0 || slot==racer_online_status.slot;
        const char *status=direct && !(m->flags&2)?"Connecting":(racer_online_ready_mask&(1u<<slot))?"Ready":"Not ready";
        float y=65+racers*11.8f;
        racer_native_name(widget(0x500+racers*4),m->name,players_x+5,y,players_w*.62f-5,5.2f,slot==racer_online_status.slot?RACER_UI_GOLD:RACER_UI_INK);
        racer_native_text(widget(0x501+racers*4),status,players_x+players_w*.65f,y,players_w*.33f-3,4.5f,RACER_UI_MUTED);
        ++racers;
    }
    unsigned int present=racers;
    if(racer_online_active())for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        RacerNetEntrant *entry=&racer_online_configuration.racer[i];unsigned int slot=entry->slot;
        if(!(racer_online_configuration.human_mask&(1u<<slot)) || member(slot))continue;
        float y=65+racers*11.8f;
        racer_native_name(widget(0x500+racers*4),entry->name,players_x+5,y,players_w*.62f-5,5.2f,RACER_UI_MUTED);
        racer_native_text(widget(0x501+racers*4),"Disconnected",players_x+players_w*.65f,y,players_w*.33f-3,4.5f,RACER_UI_MUTED);
        ++racers;
    }
    unsigned int bots=0;
    if(racer_online_active())bots=racer_online_configuration.entrants-racer_net_human_count(&racer_online_configuration);
    if(present!=racers)racer_format(label,sizeof(label),"%u / %u players + %u AI%s",present,racers,bots,watchers?" + spectators":"");
    else if(bots)racer_format(label,sizeof(label),"%u player%s + %u AI%s",racers,racers==1?"":"s",bots,watchers?" + spectators":"");
    else racer_format(label,sizeof(label),"%u / 12 players%s",racers,watchers?" + spectators":"");
    racer_native_text(widget(0x50),label,players_x+5,202,players_w-10,4.6f,RACER_UI_MUTED);
    if(racer_online_error[0])racer_native_wrap(widget(0x400),racer_online_error,x+3,219,w-6,4.6f,2,RACER_UI_WORSE);
    else if(connection->error[0])racer_native_wrap(widget(0x401),connection->error,x+3,219,w-6,4.6f,2,RACER_UI_WORSE);
    else if(connection->notice[0])racer_native_wrap(widget(0x402),connection->notice,x+3,219,w-6,4.6f,2,RACER_UI_ACCENT);
    else if(host() && connection->address[0]) {
        racer_format(label,sizeof(label),"WAN IP: %s",connection->address);
        racer_native_text(widget(0x403),label,x+3,221,w-6,5,RACER_UI_MUTED);
    } else if(host() && connection->connection[0])
        racer_native_wrap(widget(0x404),connection->connection,x+3,219,w-6,4.6f,2,RACER_UI_MUTED);
    int adjustable=host() && lobby_can_edit() && (cursor==0 || (cursor==1 && championship) || (cursor==2 || cursor==3));
    int enabled=host()?(cursor<5 || cursor==8?lobby_can_edit():cursor==5?connection->address[0]!=0:cursor!=6 || lobby_can_start()):cursor==2 ||
        (racer_online_status.slot<12 && (cursor==0?lobby_can_edit():lobby_can_ready()));
    const char *action=host()?(cursor==6?"Start race":cursor==7?"Leave":adjustable?"Change":"Select"):
        cursor==1?(ready_sent?"Not ready":"Ready"):cursor==2?"Leave":"Select";
    if(close_confirm && host()) {
        float dw=w*.62f;if(dw>240)dw=240;float dx=x+(w-dw)*.5f;
        racer_native_dialog(widget(0x600),dx,84,dw,74,"CLOSE LOBBY?");
        racer_native_centered_text(widget(0x608),"All players will be disconnected.",dx+6,128,dw-12,5,RACER_UI_INK);
        racer_native_footer(widget(0x410),0,"Close lobby","Cancel",x,236,w,RACER_NAV_NONE);
        return;
    }
    racer_native_footer(widget(0x410),0,enabled?action:0,"Leave game",x,236,w,adjustable?RACER_NAV_GRID:RACER_NAV_VERTICAL);
}
void racer_render_online(void) {
    prompt_available=1;
    if(!racer_online_owns_screen()) return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.04f,w=width*.92f;
    char text[384],name[256],value[64];
    if(I(racer_hangar,8)==5) {
        racer_native_title(widget(0x10),"RACE RESULTS",x,20,w,9);
        racer_native_panel(widget(0x20),x,36,w,170,0);
        racer_native_text(widget(0x28),"PLAYER",x+5,52,w*.36f,4.5f,RACER_UI_MUTED);
        racer_native_text(widget(0x29),"POD",x+w*.39f,52,w*.38f,4.5f,RACER_UI_MUTED);
        racer_native_text(widget(0x2A),"RACE TIME",x+w*.80f,52,w*.18f,4.5f,RACER_UI_MUTED);
        const unsigned int count=result_season.entrants;
        if(count<2 || count>12 || result_config.entrants!=count) {
            racer_native_text(widget(0x100),"Race results are unavailable.",x+5,67,w-10,6,RACER_UI_WORSE);
            return;
        }
        unsigned int order[12];
        for(unsigned int i=0;i<count;++i) {
            unsigned int rank=result_season.racer[i].last_place,j=i;
            unsigned int sort=rank?rank:13;
            while(j) {
                unsigned int previous=result_season.racer[order[j-1]].last_place;
                if((previous?previous:13)<=sort) break;
                order[j]=order[j-1];--j;
            }
            order[j]=i;
        }
        for(unsigned int row=0;row<count;++row) {
            unsigned int index=order[row];RacerSeasonEntrant *entry=&result_season.racer[index];
            RacerNetEntrant *racer=&result_config.racer[index];float y=67+row*12;
            racer_native_rect(widget(0x104+row*8),x+3,y-7,w-6,9,0x06192370u);
            unsigned int color=racer->slot==racer_online_status.slot?RACER_UI_GOLD:RACER_UI_INK;
            if(entry->last_place) racer_format(text,sizeof(text),"%u. %s",entry->last_place,racer->name);
            else racer_format(text,sizeof(text),"--  %s",racer->name);
            racer_native_name(widget(0x100+row*8),text,x+5,y,w*.36f-6,5.5f,color);
            int pilot=racer_find_pilot_key(racer->key);
            if(pilot>=0) racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[pilot][5],(char *)racer_catalog_info[pilot][6]);
            else racer_format(name,sizeof(name),"Unavailable racer");
            racer_native_name(widget(0x101+row*8),name,x+w*.39f,y,w*.38f-4,5.2f,RACER_UI_INK);
            if(entry->last_place) time_text(value,sizeof(value),entry->last_time_ms);else racer_format(value,sizeof(value),"DNF");
            racer_native_value(widget(0x102+row*8),value,x+w*.80f,y,w*.18f,5.5f,color);
        }
        char a[128];racer_prompt_label(0,0,a,sizeof(a));
        RacerMenuPrompt prompt={a,"Standings",RACER_UI_GOLD};
        racer_native_prompt_row(widget(0x410),&prompt,1,x,236,w,5.5f);return;
    }
    const char *title=page==SCHEDULE?"CHAMPIONSHIP TRACKS":page==ROUND?"TRACK SETUP":
        page==COURSES?"SELECT TRACK":page==STANDINGS?"ONLINE STANDINGS":"ONLINE LOBBY";
    racer_native_title(widget(0x10),title,x,20,w,9);
    if(page==LOBBY){render_lobby(x,w);return;}
    if(page==ROUND) {
        float list_w=w*.56f;
        racer_native_panel(widget(0x20),x,36,list_w,182,0);
        racer_native_track_details(widget(0x900),x+w*.59f,36,w*.41f,218,schedule[edit_round].source,schedule[edit_round].laps,schedule[edit_round].mirror,schedule[edit_round].time_of_day);
        const char *labels[]={"Choose track","Mirror","Laps","Time of day",championship?"Move earlier":"Back to lobby","Move later","Remove race","Back to tracks"};
        int count=championship?8:5;float step=148.0f/(count-1);
        for(int i=0;i<count;++i) {
            const char *v=0;if(i==1)v=schedule[edit_round].mirror?"On":"Off";
            if(i==2){racer_format(value,sizeof(value),"%u",schedule[edit_round].laps);v=value;}
            if(i==3)v=racer_track_time_name(schedule[edit_round].time_of_day);
            row(0x100+i*4,labels[i],v,i,x+3,56+i*step,list_w-6,championship?(i==4?edit_round>0:i==5?(unsigned int)edit_round+1<rounds:i==6?rounds>1:1):1);
        }
    } else if(page==SCHEDULE) {
        float list_w=w*.56f;int shown=(int)rounds+2-first;if(shown>9)shown=9;
        float step=162.0f/shown;
        racer_native_panel(widget(0x20),x,36,list_w,182,"TRACKS");
        unsigned int preview=(unsigned int)cursor<rounds?(unsigned int)cursor:rounds-1;
        racer_native_track_details(widget(0x900),x+w*.59f,36,w*.41f,218,schedule[preview].source,schedule[preview].laps,schedule[preview].mirror,schedule[preview].time_of_day);
        for(int i=first;i<(int)rounds+2 && i<first+9;++i) {
            int enabled=i!=(int)rounds || rounds<32;float y=54+(i-first)*step;
            unsigned int color=!enabled?RACER_UI_DISABLED:cursor==i?RACER_UI_GOLD:RACER_UI_INK;
            if(cursor==i){prompt_available=enabled;racer_native_rect(widget(0x40),x+3,y,list_w-6,step-2,RACER_UI_HIGHLIGHT);}
            if((unsigned int)i<rounds) {
                course_name(schedule[i].source,name,sizeof(name));racer_format(text,sizeof(text),"%d. %s",i+1,name);
                racer_format(value,sizeof(value),"%u lap%s | %s",schedule[i].laps,schedule[i].laps==1?"":"s",schedule[i].mirror?"Mirror":"Normal");
            } else {racer_format(text,sizeof(text),"%s",i==(int)rounds?"Add race":"Back to lobby");value[0]=0;}
            racer_native_name(widget(0x100+i*4),text,x+7,y+8,list_w-14,5.8f,color);
            if(value[0])racer_native_text(widget(0x101+i*4),value,x+7,y+16,list_w-14,4.4f,RACER_UI_MUTED);
        }
    } else if(page==COURSES) {
        racer_native_track_picker(widget(0x800),x,36,w,218,cursor,schedule[edit_round].laps,schedule[edit_round].mirror,schedule[edit_round].time_of_day);
    } else if(page==STANDINGS) {
        racer_native_panel(widget(0x20),x,36,w,170,0);unsigned int order[12];racer_season_order(&racer_online_season,order);
        if(racer_online_season.state==RACER_SEASON_COMPLETE) {
            int tie=!racer_season_compare(&racer_online_season,order[0],order[1]);
            racer_format(text,sizeof(text),tie?"CHAMPIONSHIP DRAW":"WINNER: %s",racer_online_configuration.racer[order[0]].name);
        } else racer_format(text,sizeof(text),"%u / %u races complete",racer_online_season.next_round,racer_online_season.rounds);
        racer_native_name(widget(0x40),text,x+4,49,w-8,6.4f,RACER_UI_GOLD);
        racer_native_text(widget(0x28),"PLAYER",x+5,61,w*.5f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x29),"PTS",x+w*.54f,61,w*.1f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x2A),"LAST",x+w*.65f,61,w*.14f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x2B),"TOTAL TIME",x+w*.81f,61,w*.18f,4.1f,RACER_UI_MUTED);
        for(unsigned int i=0;i<racer_online_season.entrants;++i) {
            unsigned int index=order[i];RacerSeasonEntrant *entry=&racer_online_season.racer[index];RacerNetEntrant *racer=&racer_online_configuration.racer[index];
            float y=73+i*11.5f;unsigned int color=racer->slot==racer_online_status.slot?RACER_UI_GOLD:RACER_UI_INK;
            racer_native_rect(widget(0x104+i*8),x+3,y-7,w-6,9,0x06192370u);
            racer_format(text,sizeof(text),"%u. %s",i+1,racer->name);racer_native_name(widget(0x100+i*8),text,x+5,y,w*.52f-8,5.3f,color);
            racer_format(value,sizeof(value),"%u",entry->points);racer_native_value(widget(0x101+i*8),value,x+w*.54f,y,w*.09f,5.3f,color);
            if(entry->last_place) time_text(value,sizeof(value),entry->last_time_ms);else racer_format(value,sizeof(value),"DNF");
            racer_native_value(widget(0x102+i*8),value,x+w*.65f,y,w*.14f,4.9f,RACER_UI_INK);
            time_text(value,sizeof(value),entry->elapsed_ms);racer_native_value(widget(0x103+i*8),value,x+w*.81f,y,w*.18f,4.9f,RACER_UI_INK);
        }
    }
    if(racer_online_error[0]) racer_native_wrap(widget(0x400),racer_online_error,x+3,225,w-6,4.6f,1,RACER_UI_WORSE);
    else if(host() && (int)(invite_notice-racer_online_now)>0)
        racer_native_centered_text(widget(0x401),"Join link copied",x+3,225,w-6,4.6f,RACER_UI_ACCENT);
    if(page==STANDINGS) {
        char a[128],b[128];racer_prompt_label(0,0,a,sizeof(a));racer_prompt_label(0,1,b,sizeof(b));
        const char *action=racer_online_season.state==RACER_SEASON_COMPLETE?"Lobby":"Next race";
        RacerMenuPrompt prompts[]={{host()?a:0,host()?action:"Waiting for host",host()?RACER_UI_GOLD:RACER_UI_MUTED},
            {b,"Lobby",RACER_UI_INK}};
        int back_available=!host() || racer_online_season.state==RACER_SEASON_COMPLETE;
        racer_native_prompt_row(widget(0x410),prompts,back_available?2:1,x,236,w,5.5f);
    } else {
        int adjustable=page==COURSES || (page==ROUND && (cursor>=1 && cursor<=3));
        racer_native_footer(widget(0x410),0,prompt_available?"Select":0,
            page==SCHEDULE?"Lobby":page==ROUND?(championship?"Tracks":"Lobby"):"Back",x,236,w,adjustable?RACER_NAV_GRID:RACER_NAV_VERTICAL);
    }
}
