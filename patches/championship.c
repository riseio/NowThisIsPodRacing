#include "championship.h"
#include "native_ui.h"
#include "roster.h"
#include "race_settings.h"

enum {PAGE_NONE,PAGE_EVENTS,PAGE_SETUP,PAGE_SCHEDULE,PAGE_ROUND,PAGE_COURSES,PAGE_STANDINGS,PAGE_REPLACE,PAGE_AI,PAGE_LIGHTING};
static RacerRaceSettings editing_settings;
static RacerRaceSettings season_settings=RACER_RACE_SETTINGS_DEFAULT;
static RacerSeason season;
static RacerSeasonCourse schedule[32];
static unsigned int catalog[12],rounds=7,racers=12;
static int loaded,load_attempted,stored_unknown,active,dirty,page,cursor,first,edit_round,event_kind,launching,race_seen,ending;
static const char *load_problem;
static char error[128];
static unsigned char wire[RACER_LOCAL_SEASON_WIRE_BYTES];
static unsigned int held;
static float repeat;
static int prompt_available;
extern int racer_circuit_course_ids[4][7],racer_course_leaving,racer_options_accepted;
extern int racer_roster_ref_800A4BBC;
extern unsigned char racer_course_cursor_state[],racer_roster_ref_800A21B8[],racer_roster_ref_80118F90[];
extern const float racer_course_leave_rate;
extern double racer_frame_delta_seconds;
extern unsigned char *racer_judge;
int recomp_load_racer_season(void *,unsigned int);
int recomp_save_racer_season(const void *,unsigned int);
int func_80082BE0(void);
void *func_8003F714(unsigned int,int);
void func_80024704(void *);
void func_80024874(void *);
void func_8004BAC8(void *,int);
void func_800503E8(void *,int,int,int);
void func_80064A88(float);
void func_800494D0(void *,unsigned char,float);
void racer_enter_menu_state(void *,int);
void func_8002D4C4(int);
const char *func_8002D598(signed char);

static void fail(const char *message) {racer_format(error,sizeof(error),"%s",message);}
static int persist(const RacerSeason *value,const RacerRaceSettings *settings) {
    unsigned int size=racer_local_season_encode(value,settings,wire,sizeof(wire));
    if(!size || recomp_save_racer_season(wire,size)!=1) {fail("Season could not be saved. Check the portable user folder, then retry.");return 0;}
    error[0]=0;dirty=0;loaded=1;stored_unknown=0;load_problem=0;return 1;
}
static void load(int entering) {
    if(loaded || (load_attempted && !entering)) return;
    load_attempted=1;
    int size=recomp_load_racer_season(wire,sizeof(wire));
    if(size<0) {stored_unknown=1;load_problem="Could not read the saved championship. Starting a new one replaces it.";return;}
    loaded=1;stored_unknown=0;load_problem=0;
    if(size) {
        int format=racer_local_season_decode(&season,&season_settings,wire,(unsigned int)size);
        if(!format) {
            racer_season_clear(&season);season_settings=(RacerRaceSettings)RACER_RACE_SETTINGS_DEFAULT;
            stored_unknown=1;load_problem="Saved championship is damaged or from another version. Starting a new one replaces it.";
        }
        else if(format==2) racer_get_local_race_settings(&season_settings);
    }
}
static int resolve(void) {
    for(unsigned int i=0;i<season.entrants;++i) {
        int pilot=racer_find_pilot_key(season.racer[i].key);
        if(pilot<0) {fail("A required racer mod is unavailable. Enable its mod before resuming this season.");return 0;}
        catalog[i]=(unsigned int)pilot;
    }
    return 1;
}
static void go(int next) {page=next;cursor=first=0;held=0;repeat=0;error[0]=0;}
static unsigned int buttons(void) {
    unsigned int pressed=racer_menu_buttons_pressed[0];
    extern unsigned int racer_menu_buttons_held[4];
    unsigned int direction=racer_menu_buttons_held[0]&(RACER_MENU_UP|RACER_MENU_DOWN|RACER_MENU_LEFT|RACER_MENU_RIGHT);
    if(direction!=held) {held=direction;repeat=.35f;}
    else if(direction) {
        float delta=(float)racer_frame_delta_seconds;if(delta<0) delta=0;if(delta>.15f) delta=.15f;
        repeat-=delta;if(repeat<=0) {pressed|=direction;repeat=.10f;}
    }
    return pressed;
}
static void browse(unsigned int pressed,int count) {
    if(pressed&RACER_MENU_UP) {if(cursor>0) --cursor;}
    else if(pressed&RACER_MENU_DOWN) {if(cursor+1<count) ++cursor;}
    if(cursor<first) first=cursor;if(cursor>=first+9) first=cursor-8;
}
static void course_name(unsigned int source,char *out,unsigned int capacity) {
    racer_plain_name(out,capacity,source<25 ? func_8002D598((signed char)source):"Unknown course","");
}
static void pilot_name(unsigned int index,char *out,unsigned int capacity) {
    if(index<season.entrants && catalog[index]<RACER_CATALOG_CAPACITY) {
        char name[256];racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[catalog[index]][5],(char *)racer_catalog_info[catalog[index]][6]);
        if(index<season.humans) racer_format(out,capacity,"P%u  %s",index+1,name);
        else racer_format(out,capacity,"%s",name);
    }
    else racer_format(out,capacity,"Racer %u",index+1);
}
static void select_source(unsigned char *hang,unsigned int source) {
    hang[0x5D]=source;
    for(int c=0;c<4;++c) for(int i=0;i<7;++i)
        if(racer_circuit_course_ids[c][i]==(int)source) {hang[0x5E]=c;return;}
}
static int start_round(unsigned char *hang) {
    if(!resolve()) return 0;
    if(season.state==RACER_SEASON_RACING || season.state==RACER_SEASON_STANDINGS)
        racer_season_continue(&season);
    if(season.state!=RACER_SEASON_READY || !racer_season_start_round(&season)) return 0;
    dirty=1;
    if(!persist(&season,&season_settings)) {racer_season_continue(&season);return 0;}
    RacerSeasonCourse *track=&season.schedule[season.next_round];
    RacerRaceSettings round_settings=season_settings;
    racer_apply_track_time(&round_settings,track->time_of_day,recomp_get_racer_option(RACER_OPTION_LOCAL_MINUTE));
    racer_set_local_race_settings(&round_settings);
    select_source(hang,track->source);func_80024704(hang);func_80024874(hang);
    select_source(hang,track->source);
    hang[0x71]=season.entrants;hang[0x8E]=track->laps;hang[0x6E]=track->mirror;
    if(hang[0x8F]<1 || hang[0x8F]>3) hang[0x8F]=2;
    func_8002D4C4(0x55);func_8004BAC8(hang,0);func_800503E8(hang,0x24,3,0);
    racer_options_accepted=1;racer_course_leaving=1;
    active=launching=1;race_seen=0;return 1;
}
static int stable_key(unsigned int pilot,unsigned int key[2]) {
    return racer_get_pilot_key(pilot,key) && racer_find_pilot_key(key)==(int)pilot;
}
static int create_season(unsigned char *hang) {
    enum {AVOID_CAPACITY=44};
    unsigned int keys[12][2],avoid[AVOID_CAPACITY];unsigned int avoided=0;
    for(int i=0;i<2;++i) {
        int pilot=racer_get_catalog_pilot(hang[0x72+i]);
        if(pilot<0 || !racer_get_pilot_key(pilot,keys[i])) {fail("Choose both racers before starting a championship.");return 0;}
        if(racer_find_pilot_key(keys[i])!=pilot) {fail("A selected racer mod shares its identity with another mod. Choose a different racer.");return 0;}
        avoid[avoided++]=(unsigned int)pilot;
    }
    for(unsigned int i=2;i<racers;++i) {
        int placed=0;
        while(!placed) {
            unsigned int n=0;
            for(int c=0;c<racer_catalog_size;++c) {
                unsigned int pilot=racer_catalog_ids[c];int duplicate=0;
                for(unsigned int j=0;j<avoided;++j) if(avoid[j]==pilot) duplicate=1;
                if(!duplicate) ++n;
            }
            if(!n || avoided>=AVOID_CAPACITY) {fail("Not enough available racers for this field.");return 0;}
            unsigned int pick=(unsigned int)(((float)func_80082BE0()/2147483648.0f)*n);
            if(pick>=n) pick=n-1;
            unsigned int pilot=0;
            for(int c=0;c<racer_catalog_size;++c) {
                unsigned int candidate=racer_catalog_ids[c];int duplicate=0;
                for(unsigned int j=0;j<avoided;++j) if(avoid[j]==candidate) duplicate=1;
                if(!duplicate && pick--==0) {pilot=candidate;break;}
            }
            avoid[avoided++]=pilot;
            placed=stable_key(pilot,keys[i]);
        }
    }
    static RacerSeason next;
    unsigned int id=(unsigned int)func_80082BE0();if(!id) id=1;
    if(!racer_season_create(&next,id,schedule,rounds,keys,racers,2)) {fail("Championship setup is invalid.");return 0;}
    RacerRaceSettings next_settings;racer_get_local_race_settings(&next_settings);
    if(!persist(&next,&next_settings)) return 0;
    unsigned char *to=(unsigned char *)&season,*from=(unsigned char *)&next;
    for(unsigned int i=0;i<sizeof(season);++i) to[i]=from[i];
    season_settings=next_settings;
    return start_round(hang);
}
static void preset(int circuit) {
    rounds=0;
    for(unsigned int i=0;i<7;++i) {
        int source=racer_circuit_course_ids[circuit][i];if(source<0 || source>=25)break;
        schedule[rounds++]=(RacerSeasonCourse){source,3,0,RACER_TRACK_TIME_RANDOM};
    }
}
int racer_championship_owns_screen(void) {
    return page && racer_hangar && *(int *)(racer_hangar+8)==12 && racer_hangar[0x70]==2;
}
unsigned int racer_championship_racers(void) {
    return active && season.state==RACER_SEASON_RACING && racer_hangar && racer_hangar[0x70]==2 ? season.entrants:0;
}
int racer_championship_pilot(unsigned int index) {
    return racer_championship_racers() && index<season.entrants ? (int)catalog[index]:-1;
}
int racer_championship_course(unsigned char *hang,int entering) {
    if(hang[0x70]!=2) return 0;
    load(entering);
    if(entering) {
        launching=0;
        if(active && season.state) go(PAGE_STANDINGS);
        else if(*(int *)(hang+0xC)==9) go(PAGE_EVENTS);
        if(load_problem && page) fail(load_problem);
    }
    if(!page) return 0;
    racer_retain_course_return(hang);
    if(launching) {func_80064A88(racer_course_leave_rate);return 1;}
    unsigned int preview=page==PAGE_COURSES ? cursor : page==PAGE_ROUND ? schedule[edit_round].source :
        page==PAGE_STANDINGS && season.next_round<season.rounds ? season.schedule[season.next_round].source:schedule[0].source;
    if(preview<25) {
        select_source(hang,preview);func_800494D0(hang,racer_roster_ref_800A21B8[preview*12+9],.5f);
    }
    if(entering || recomp_get_input_blocked()) return 1;
    unsigned int pressed=buttons();int accept=(pressed&3)==1,back=(pressed&3)==2;
    if(page==PAGE_EVENTS) {
        browse(pressed,4);
        if(back) {page=0;active=0;func_8004BAC8(hang,0);racer_enter_menu_state(hang,9);return 1;}
        if(accept) {
            if(cursor==0) {
                racer_resume_native_course(hang);
                page=0;active=0;return RACER_COURSE_NATIVE_CONSUMED;
            }
            if(cursor==1) {event_kind=1;ending=0;preset(0);racer_get_local_race_settings(&editing_settings);editing_settings.day_seconds=0;racer_set_local_race_settings(&editing_settings);go(PAGE_SETUP);}
            else if(cursor==2 && season.state) {
                if(resolve()) {active=1;go(PAGE_STANDINGS);}
            } else if(cursor==3 && season.state) {ending=1;go(PAGE_REPLACE);cursor=1;}
        }
    } else if(page==PAGE_SETUP) {
        browse(pressed,4);
        int direction=pressed&RACER_MENU_LEFT ? -1:pressed&RACER_MENU_RIGHT ? 1:0;
        if(cursor==0 && (direction || accept)) {
            int next=(int)racers+2*(direction ? direction:1);if(next<2)next=12;if(next>12)next=2;racers=next;
        }
        if(cursor==1 && (accept || direction)) {
            racer_get_local_race_settings(&editing_settings);racer_edit_race_setting(&editing_settings,7,direction?direction:1);racer_set_local_race_settings(&editing_settings);
        }
        if(cursor==2 && direction){event_kind=(event_kind-1+(direction>0?1:3))%4+1;preset(event_kind-1);}
        if(accept && cursor==2)go(PAGE_SCHEDULE);
        if(accept && cursor==3) {
            if(stored_unknown || (season.state && season.state!=RACER_SEASON_COMPLETE)){go(PAGE_REPLACE);cursor=1;}
            else create_season(hang);
        }
        if(back)go(PAGE_EVENTS);
    } else if(page==PAGE_AI || page==PAGE_LIGHTING) {
        int section=page==PAGE_LIGHTING?RACER_SETTINGS_LIGHTING:RACER_SETTINGS_OPPONENTS;
        if(racer_update_race_settings_menu(&editing_settings,&cursor,pressed,0,section)) {go(PAGE_SETUP);cursor=section==RACER_SETTINGS_LIGHTING?4:3;}
    } else if(page==PAGE_SCHEDULE) {
        browse(pressed,rounds+2);
        if(accept) {
            if((unsigned int)cursor<rounds) {edit_round=cursor;go(PAGE_ROUND);}
            else if((unsigned int)cursor==rounds && rounds<32) {
                event_kind=5;edit_round=rounds;schedule[rounds++]=(RacerSeasonCourse){0,3,0,RACER_TRACK_TIME_RANDOM};go(PAGE_ROUND);
            } else if((unsigned int)cursor==rounds+1) go(PAGE_SETUP);
        }
        if(back) go(PAGE_SETUP);
    } else if(page==PAGE_ROUND) {
        browse(pressed,8);int direction=pressed&RACER_MENU_LEFT ? -1:pressed&RACER_MENU_RIGHT ? 1:0;
        RacerSeasonCourse *track=&schedule[edit_round];
        if(accept && cursor==0) {go(PAGE_COURSES);cursor=track->source;return 1;}
        if(cursor==1 && (accept || direction)) track->mirror=!track->mirror;
        if(cursor==2 && (accept || direction)) {int laps=track->laps+(direction ? direction:1);track->laps=laps<1 ? 5:laps>5 ? 1:laps;}
        if(cursor==3 && (accept || direction))track->time_of_day=racer_next_track_time(track->time_of_day,direction);
        if(accept && cursor==4 && edit_round>0) {event_kind=5;RacerSeasonCourse swap=schedule[edit_round-1];schedule[edit_round-1]=*track;*track=swap;--edit_round;}
        if(accept && cursor==5 && (unsigned int)edit_round+1<rounds) {event_kind=5;RacerSeasonCourse swap=schedule[edit_round+1];schedule[edit_round+1]=*track;*track=swap;++edit_round;}
        if(accept && cursor==6 && rounds>1) {
            event_kind=5;for(unsigned int i=edit_round;i+1<rounds;++i) schedule[i]=schedule[i+1];--rounds;go(PAGE_SCHEDULE);
        } else if(back || (accept && cursor==7)) go(PAGE_SCHEDULE);
    } else if(page==PAGE_COURSES) {
        if(pressed&RACER_MENU_UP) --cursor;else if(pressed&RACER_MENU_DOWN) ++cursor;
        else if(pressed&RACER_MENU_LEFT) cursor-=9;else if(pressed&RACER_MENU_RIGHT) cursor+=9;
        if(cursor<0) cursor=0;if(cursor>24) cursor=24;
        if(accept) {if(schedule[edit_round].source!=cursor)event_kind=5;schedule[edit_round].source=cursor;go(PAGE_ROUND);}
        if(back) go(PAGE_ROUND);
    } else if(page==PAGE_STANDINGS) {
        if(accept) {
            if(dirty && !persist(&season,&season_settings)) return 1;
            if(season.state==RACER_SEASON_COMPLETE) {active=0;go(PAGE_EVENTS);}
            else start_round(hang);
        }
        if(back) {active=0;go(PAGE_EVENTS);}
    } else if(page==PAGE_REPLACE) {
        browse(pressed,2);if(back || (accept && cursor==1)) go(ending ? PAGE_EVENTS:PAGE_SETUP);
        else if(accept) {
            if(!ending) create_season(hang);
            else {
                RacerSeason empty;racer_season_clear(&empty);
                if(persist(&empty,&season_settings)) {racer_season_clear(&season);active=0;go(PAGE_EVENTS);}
            }
        }
    }
    return 1;
}

void racer_update_championship(void) {
    if(!active || season.state!=RACER_SEASON_RACING || !racer_hangar) return;
    if(racer_hangar[0x70]!=2) {
        racer_season_continue(&season);dirty=1;persist(&season,&season_settings);
        active=race_seen=launching=page=0;return;
    }
    int state=*(int *)(racer_hangar+8);
    unsigned char *judge=state==3 ? func_8003F714(0x4A646765u,0):0;
    if(judge && judge==racer_judge) race_seen=1;
    if(state==5 && race_seen && !racer_roster_ref_800A4BBC) {
        RacerSeasonResult results[12];
        for(unsigned int i=0;i<season.entrants;++i) {
            unsigned char *score=racer_roster_ref_80118F90+i*0x88;
            float seconds=*(float *)(score+0x74);
            results[i].place=*(short *)(score+0x5C);
            results[i].time_ms=seconds>=0 && seconds<=3000 ? (unsigned int)((double)seconds*1000+.5):0;
            results[i].finished=(*(unsigned int *)(score+8)&2)!=0 ||
                (i>=season.humans && *(unsigned int *)(score+4)==0x41414949u &&
                 results[i].place>=1 && results[i].place<=season.entrants && results[i].time_ms>0);
        }
        if(racer_season_commit_round(&season,season.race_token,results)) {dirty=1;persist(&season,&season_settings);}
        else fail("Race results are not ready. This round has not been scored.");
    } else if(race_seen && state!=3 && state!=5 && state!=17) {
        racer_season_continue(&season);dirty=1;persist(&season,&season_settings);race_seen=0;
    }
}

static void row(unsigned int key,const char *label,const char *value,int index,float x,float y,float w,int enabled) {
    if(cursor==index) prompt_available=enabled;
    key+=(unsigned int)page*0x10000u;
    if(cursor==index) racer_native_rect(key,x,y-8,w,15,RACER_UI_HIGHLIGHT);
    unsigned int color=!enabled ? RACER_UI_DISABLED:cursor==index ? RACER_UI_GOLD:RACER_UI_INK;
    racer_native_text(key+1,label,x+4,y,w*.65f-8,6,color);
    if(value) racer_native_value(key+2,value,x+w*.67f,y,w*.30f,6,color);
}
static void time_text(char *out,unsigned int size,unsigned int ms) {
    racer_format(out,size,"%u:%02u.%03u",ms/60000,(ms/1000)%60,ms%1000);
}
static unsigned int widget(unsigned int key) {return key+(unsigned int)page*0x10000u;}
void racer_render_championship(void) {
    prompt_available=1;
    if(!racer_championship_owns_screen()) return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.04f,w=width*.92f;
    char line[384],name[272],value[64];
    const char *title=page==PAGE_EVENTS ? "LOCAL SPLIT-SCREEN":page==PAGE_STANDINGS ? "CHAMPIONSHIP STANDINGS":
        page==PAGE_COURSES ? "SELECT CHAMPIONSHIP TRACK":page==PAGE_SCHEDULE ? "CHAMPIONSHIP TRACKS":page==PAGE_AI?"OPPONENT DIFFICULTY":page==PAGE_LIGHTING?"TIME OF DAY":
        page==PAGE_ROUND ? "TRACK SETUP":page==PAGE_REPLACE ? ending ? "END SAVED CHAMPIONSHIP?":"REPLACE SAVED CHAMPIONSHIP?":
        "CHAMPIONSHIP SETUP";
    racer_native_title(widget(0x6800),title,x,20,w,9);
    if(page==PAGE_EVENTS) {
        racer_native_panel(widget(0x6804),x,36,w*.56f,157,0);
        const char *labels[]={"Single race","Championship","Resume championship","End saved championship"};
        for(int i=0;i<4;++i) row(0x6820+i*4,labels[i],0,i,x+3,57+i*39,w*.56f-6,i<2 || season.state);
        racer_native_panel(widget(0x6840),x+w*.60f,36,w*.4f,season.state?102:66,"SEASON");
        if(season.state) {
            racer_format(line,sizeof(line),"%u / %u races complete",season.next_round,season.rounds);
            racer_native_wrap(widget(0x6848),line,x+w*.62f,66,w*.36f,6,2,RACER_UI_INK);
            racer_format(line,sizeof(line),"%u racers",season.entrants);
            racer_native_text(widget(0x684C),line,x+w*.62f,94,w*.36f,6,RACER_UI_MUTED);
        } else racer_native_wrap(widget(0x6848),"No championship in progress",x+w*.62f,66,w*.36f,6,2,RACER_UI_MUTED);
    } else if(page==PAGE_AI || page==PAGE_LIGHTING) {
        racer_render_race_settings_menu(&editing_settings,cursor,0,page==PAGE_LIGHTING?RACER_SETTINGS_LIGHTING:RACER_SETTINGS_OPPONENTS,widget(0x6A00),x,36,w);
    } else if(page==PAGE_SETUP || page==PAGE_ROUND || page==PAGE_REPLACE) {
        racer_native_panel(widget(0x6850),x,36,w*.48f,157,0);
        if(page==PAGE_SETUP) {
            racer_format(value,sizeof(value),"%u",racers);row(0x6860,"Racers",value,0,x+3,61,w*.48f-6,1);
            racer_get_local_race_settings(&editing_settings);
            row(0x6864,"Speed class",racer_speed_class_name(editing_settings.native_speed),1,x+3,96,w*.48f-6,1);
            static const char *sets[]={"Amateur","Semi-Pro","Galactic","Invitational","Custom"};
            row(0x6868,"Tracks",sets[event_kind>=1 && event_kind<=5?event_kind-1:4],2,x+3,131,w*.48f-6,1);
            row(0x686C,"Start championship",0,3,x+3,166,w*.48f-6,1);
        } else if(page==PAGE_REPLACE) {
            row(0x6860,ending ? "End season":"Replace season",0,0,x+3,66,w*.48f-6,1);row(0x6864,"Keep current season",0,1,x+3,94,w*.48f-6,1);
        } else {
            const char *labels[]={"Choose track","Mirror","Laps","Time of day","Move earlier","Move later","Remove race","Back to tracks"};
            for(int i=0;i<8;++i) {
                const char *v=0;
                if(i==1) v=schedule[edit_round].mirror ? "On":"Off";
                if(i==2) {racer_format(value,sizeof(value),"%u",schedule[edit_round].laps);v=value;}
                if(i==3)v=racer_track_time_name(schedule[edit_round].time_of_day);
                row(0x6860+i*4,labels[i],v,i,x+3,54+i*19,w*.48f-6,
                    i==4 ? edit_round>0:i==5 ? (unsigned int)edit_round+1<rounds:i==6 ? rounds>1:1);
            }
        }
        if(page==PAGE_ROUND) {
            racer_native_track_details(widget(0x6C00),x+w*.52f,36,w*.48f,218,
                schedule[edit_round].source,schedule[edit_round].laps,schedule[edit_round].mirror,schedule[edit_round].time_of_day);
        } else {
        racer_native_panel(widget(0x6880),x+w*.52f,36,w*.48f,157,"TRACKS");
        unsigned int start=page==PAGE_ROUND && edit_round>3 ? edit_round-3:0;
        if(start+7>rounds) start=rounds>7 ? rounds-7:0;
        for(unsigned int i=start;i<rounds && i<start+7;++i) {
            course_name(schedule[i].source,name,sizeof(name));racer_format(line,sizeof(line),"%u. %s",i+1,name);
            racer_native_text(widget(0x6900+(i-start)*4),line,x+w*.54f,63+(i-start)*17,w*.44f,5.2f,page==PAGE_ROUND && (int)i==edit_round ? RACER_UI_GOLD:RACER_UI_INK);
            racer_format(line,sizeof(line),"%u lap%s  %s",schedule[i].laps,schedule[i].laps==1?"":"s",schedule[i].mirror ? "Mirror":"Normal");
            racer_native_text(widget(0x6901+(i-start)*4),line,x+w*.54f,70+(i-start)*17,w*.44f,4,RACER_UI_MUTED);
        }
        }
    } else if(page==PAGE_SCHEDULE) {
        float list_w=w*.56f;int shown=(int)rounds+2-first;if(shown>9)shown=9;
        float step=162.0f/shown;
        racer_native_panel(widget(0x6850),x,36,list_w,182,"TRACKS");
        unsigned int preview=(unsigned int)cursor<rounds?(unsigned int)cursor:rounds-1;
        racer_native_track_details(widget(0x6C00),x+w*.59f,36,w*.41f,218,schedule[preview].source,schedule[preview].laps,schedule[preview].mirror,schedule[preview].time_of_day);
        for(int i=first;i<(int)rounds+2 && i<first+9;++i) {
            int enabled=i!=(int)rounds || rounds<32;float y=54+(i-first)*step;
            unsigned int color=!enabled?RACER_UI_DISABLED:cursor==i?RACER_UI_GOLD:RACER_UI_INK;
            if(cursor==i){prompt_available=enabled;racer_native_rect(widget(0x6890),x+3,y,list_w-6,step-2,RACER_UI_HIGHLIGHT);}
            if(i<(int)rounds) {
                course_name(schedule[i].source,name,sizeof(name));racer_format(line,sizeof(line),"%d. %s",i+1,name);
                racer_format(value,sizeof(value),"%u lap%s | %s",schedule[i].laps,schedule[i].laps==1?"":"s",schedule[i].mirror ? "Mirror":"Normal");
            } else {racer_format(line,sizeof(line),"%s",i==(int)rounds ? "Add race":"Back to setup");value[0]=0;}
            racer_native_name(widget(0x6900+i*4),line,x+7,y+8,list_w-14,5.8f,color);
            if(value[0])racer_native_text(widget(0x6901+i*4),value,x+7,y+16,list_w-14,4.4f,RACER_UI_MUTED);
        }
    } else if(page==PAGE_COURSES) {
        racer_native_track_picker(widget(0x6B00),x,36,w,218,cursor,schedule[edit_round].laps,schedule[edit_round].mirror,schedule[edit_round].time_of_day);
    } else if(page==PAGE_STANDINGS) {
        unsigned int order[12];racer_season_order(&season,order);
        racer_native_panel(widget(0x6850),x,36,w,170,0);
        if(season.state==RACER_SEASON_COMPLETE) {
            int draw=season.entrants>1 && !racer_season_compare(&season,order[0],order[1]);
            if(draw) racer_format(line,sizeof(line),"CHAMPIONSHIP DRAW");
            else {pilot_name(order[0],name,sizeof(name));racer_format(line,sizeof(line),"WINNER: %s",name);}
        } else racer_format(line,sizeof(line),"%u / %u races complete",season.next_round,season.rounds);
        racer_native_name(widget(0x68A0),line,x+4,49,w-8,6.4f,RACER_UI_GOLD);
        racer_native_text(widget(0x68A4),"RACER",x+5,61,w*.5f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x68A5),"PTS",x+w*.54f,61,w*.1f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x68A6),"LAST",x+w*.65f,61,w*.14f,4.1f,RACER_UI_MUTED);
        racer_native_text(widget(0x68A7),"TOTAL TIME",x+w*.81f,61,w*.18f,4.1f,RACER_UI_MUTED);
        for(unsigned int i=0;i<season.entrants;++i) {
            unsigned int r=order[i];RacerSeasonEntrant *entry=&season.racer[r];float y=73+i*11.5f;
            racer_native_rect(widget(0x6904+i*8),x+3,y-7,w-6,9,0x06192370u);
            unsigned int color=r<season.humans || (season.state==RACER_SEASON_COMPLETE && !racer_season_compare(&season,r,order[0])) ? RACER_UI_GOLD:RACER_UI_INK;
            pilot_name(r,name,sizeof(name));racer_format(line,sizeof(line),"%u. %s",i+1,name);
            racer_native_name(widget(0x6900+i*8),line,x+5,y,w*.52f-8,5.3f,color);
            racer_format(value,sizeof(value),"%u",entry->points);racer_native_value(widget(0x6901+i*8),value,x+w*.54f,y,w*.09f,5.3f,color);
            if(entry->last_place) time_text(value,sizeof(value),entry->last_time_ms);else racer_format(value,sizeof(value),season.next_round ? "DNF":"--");
            racer_native_value(widget(0x6902+i*8),value,x+w*.65f,y,w*.14f,4.9f,RACER_UI_INK);
            time_text(value,sizeof(value),entry->elapsed_ms);racer_native_value(widget(0x6903+i*8),value,x+w*.81f,y,w*.18f,4.9f,RACER_UI_INK);
        }
    }
    if(error[0]) {
        racer_native_rect(widget(0x69F0),x,220,w,11,RACER_UI_PANEL);
        racer_native_wrap(widget(0x69F1),error,x+3,226,w-6,4.6f,1,RACER_UI_WORSE);
    }
    if(page==PAGE_STANDINGS) {
        char a[128],b[128];racer_prompt_label(0,0,a,sizeof(a));racer_prompt_label(0,1,b,sizeof(b));
        RacerMenuPrompt prompts[]={{a,dirty ? "Retry save":season.state==RACER_SEASON_COMPLETE ? "Events":"Next race",RACER_UI_GOLD},
            {b,"Back",RACER_UI_INK}};
        racer_native_prompt_row(widget(0x69F8),prompts,2,x,236,w,5.5f);
    } else {
        int editor=page==PAGE_AI || page==PAGE_LIGHTING;
        int section=page==PAGE_LIGHTING?RACER_SETTINGS_LIGHTING:RACER_SETTINGS_OPPONENTS;
        if(editor) prompt_available=racer_race_settings_editable(&editing_settings,cursor,0,section);
        int adjustable=editor ? racer_race_settings_adjustable(&editing_settings,cursor,0,section):
            page==PAGE_COURSES || (page==PAGE_SETUP && cursor<3) || (page==PAGE_ROUND && (cursor>=1 && cursor<=3));
        racer_native_footer(widget(0x69F8),0,!prompt_available ? 0:editor ? racer_race_settings_action(cursor,0,section):"Select","Back",x,236,w,
            adjustable && prompt_available ? RACER_NAV_GRID:RACER_NAV_VERTICAL);
    }
    if(page==PAGE_SETUP && !error[0])
        racer_native_text(widget(0x69F4),"Points: 15 / 12 / 10 / 9 / 8 / 7 / 6 / 5 / 4 / 3 / 2 / 1",x,218,w,4.6f,RACER_UI_MUTED);
}
