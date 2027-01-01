#include "gameplay.h"
#include "fatal.h"
#include "roster.h"
#include "championship.h"
#include "online_game.h"
#include "profile_names.h"
#include "opponent_specs.h"
#include "hooks.h"
#include "pod_model.h"
#define RACER_API_IMPLEMENTATION
#include "../sdk/include/racer_api.h"

extern unsigned int racer_pilot_info[23][13];
extern volatile unsigned int racer_game_render_flags;
extern const float racer_base_pod_stats[23][15];
extern float racer_original_geometry[23][27];
extern const short racer_original_cheers[23],racer_original_booing[23];
extern int racer_visible_pilot_count;
unsigned int racer_roster_info[RACER_PILOTS][13];
float racer_roster_stats[RACER_PILOTS][15],racer_roster_geometry[RACER_PILOTS][27];
float racer_physics_geometry[RACER_PILOTS][27];
unsigned int racer_roster_selection[RACER_PILOTS][2];
short racer_roster_cheers[RACER_PILOTS],racer_roster_booing[RACER_PILOTS];
int racer_roster_voice_source[RACER_PILOTS];
int racer_catalog_registration_open;
unsigned int racer_catalog_info[RACER_CATALOG_CAPACITY][13];
float racer_catalog_stats[RACER_CATALOG_CAPACITY][15];
static float catalog_geometry[RACER_CATALOG_CAPACITY][27];
static unsigned short catalog_source[RACER_CATALOG_CAPACITY];
static unsigned char catalog_enabled[RACER_CATALOG_CAPACITY];
static unsigned int resident_catalog[RACER_PILOTS];

int racer_multiplayer_class(void) {
    if(!racer_hangar || (*(int *)(racer_hangar+8)==1) || (racer_game_render_flags&0x1000) || racer_hangar[0x6C] ||
       (!(racer_online_status.flags&2) && racer_hangar[0x70]!=2 && !racer_championship_racers()))return -1;
    RacerRaceSettings settings;racer_get_race_settings(&settings);
    return settings.native_speed<RACER_CLASS_COUNT?(int)settings.native_speed:RACER_CLASS_SUPER;
}
void racer_class_specifications(unsigned int speed_class,float *out) {
    void func_80032F2C(float *,const float *,const unsigned char *,const unsigned char *);
    static const unsigned char equipment[]={0,2,5};
    static const float pace[]={.85f,1.0f,1.10f};
    if(speed_class>=RACER_CLASS_COUNT)speed_class=RACER_CLASS_SUPER;
    unsigned char levels[7],condition[7];
    for(int i=0;i<7;++i){levels[i]=equipment[speed_class];condition[i]=255;}
    func_80032F2C(out,racer_base_pod_stats[0],levels,condition);
    out[4]*=pace[speed_class];out[7]*=pace[speed_class];
}
typedef struct {unsigned int a,b;} PilotKey;
static PilotKey catalog_keys[RACER_CATALOG_CAPACITY];
static PilotKey saved_keys[4] __attribute__((aligned(8)));
static int saved_keys_loaded,saved_keys_dirty;
static PilotKey intended_keys[4];
static unsigned int intended_mask;
static PilotKey unresolved_keys[12];
static unsigned char unresolved_slot[12]={[0 ... 11]=0xFF},unresolved_pilot[12],unresolved_name[12][3];
unsigned int racer_catalog_ids[RACER_CATALOG_CAPACITY];
int racer_catalog_cursor,racer_catalog_size;
char racer_native_menu_message[512];
_Static_assert(sizeof(RacerPilotInfo)==52,"Public N64 pilot layout");
_Static_assert(sizeof(RacerPilotSpecifications)==60,"Public N64 statistics layout");
static void key_bytes(PilotKey *key,const char *text) {
    for(const unsigned char *p=(const unsigned char *)text;p && *p;++p) {
        key->a=(key->a^*p)*16777619u;
        key->b=(key->b+*p)*65599u^(key->b>>16);
    }
    key->a=(key->a^0xFFu)*16777619u;key->b^=0x9E3779B9u;
}
static PilotKey pilot_key(unsigned int source,const char *first,const char *last) {
    PilotKey key={2166136261u^source,0x6D2B79F5u+source};
    key_bytes(&key,first);key_bytes(&key,last);return key;
}

RECOMP_EXPORT unsigned int racer_get_pilot_count(void) {
    for(int i=RACER_CATALOG_CAPACITY-1;i>=0;--i) if(catalog_enabled[i]) return i+1;
    return 0;
}
RECOMP_EXPORT RacerPilotInfo *racer_get_pilot_info(unsigned int pilot) {
    return pilot<RACER_CATALOG_CAPACITY && catalog_enabled[pilot] ? (RacerPilotInfo *)racer_catalog_info[pilot] : 0;
}
RECOMP_EXPORT RacerPilotSpecifications *racer_get_pilot_specifications(unsigned int pilot) {
    return pilot<RACER_CATALOG_CAPACITY && catalog_enabled[pilot] ? (RacerPilotSpecifications *)racer_catalog_stats[pilot] : 0;
}

RECOMP_EXPORT int racer_clone_pilot(unsigned int slot,unsigned int source,
        const char *first,const char *last,const RacerPilotSpecifications *specifications) {
    if(!racer_catalog_registration_open || slot<25 || slot>=RACER_CATALOG_CAPACITY || source>=25 || !first || !last || !specifications ||
        catalog_enabled[slot]) return 0;
    unsigned int name_bytes=*first && *last ? 1:0;
    const char *parts[2]={first,last};
    for(int part=0;part<2;++part) for(const char *p=parts[part];*p;++p)
        if(++name_bytes>RACER_PILOT_NAME_BYTES) return 0;
    for(int j=0;j<15;++j) {
        float value=((const float *)specifications)[j];
        if(!(value>=0 && value<1.0e9f)) return 0;
    }
    for(int j=0;j<13;++j) racer_catalog_info[slot][j]=racer_catalog_info[source][j];
    for(int j=0;j<15;++j) racer_catalog_stats[slot][j]=((const float *)specifications)[j];
    for(int j=0;j<27;++j) catalog_geometry[slot][j]=catalog_geometry[source][j];
    racer_catalog_info[slot][0]=slot;
    racer_catalog_info[slot][5]=(unsigned int)first;racer_catalog_info[slot][6]=(unsigned int)last;
    catalog_source[slot]=source;catalog_enabled[slot]=1;
    catalog_keys[slot]=pilot_key(source,first,last);
    return 1;
}
RECOMP_EXPORT int racer_register_pilot(unsigned int source,const char *first,
        const char *last,const RacerPilotSpecifications *specifications) {
    if(!racer_catalog_registration_open) return -1;
    for(unsigned int slot=25;slot<RACER_CATALOG_CAPACITY;++slot) if(!catalog_enabled[slot])
        return racer_clone_pilot(slot,source,first,last,specifications) ? (int)slot : -1;
    return -1;
}
RECOMP_EXPORT int racer_register_pilot_key(const char *identity,unsigned int source,const char *first,
        const char *last,const RacerPilotSpecifications *specifications) {
    if(!identity || !*identity) return -1;
    int pilot=racer_register_pilot(source,first,last,specifications);
    if(pilot>=25) {
        PilotKey key={2166136261u,0x6D2B79F5u};key_bytes(&key,identity);
        catalog_keys[pilot]=key;
    }
    return pilot;
}
RECOMP_EXPORT int racer_set_pilot_model(unsigned int pilot,const RacerPodModel *model,const RacerPodAttachments *attachments) {
    enum {FOUR_ENGINES=29};
    enum {COCKPIT=0,ENGINE=3,VIEW=6,CABLE_COCKPIT=9,CABLE_ENGINE=12,BINDER=15,EXHAUST=21};
    if(!racer_catalog_registration_open || pilot<25 || pilot>=RACER_CATALOG_CAPACITY || !catalog_enabled[pilot]) return 0;
    unsigned int *info=racer_catalog_info[pilot];
    if(info[2]==FOUR_ENGINES || racer_rom_model((int)info[1])!=(int)info[1]) return 0;
    if(attachments) for(unsigned int j=0;j<sizeof(*attachments)/4;++j) {
        float value=((const float *)attachments)[j];
        if(!(value>-100.0f && value<100.0f)) return 0;
    }
    if(!racer_create_pod_model(model,&info[1])) return 0;
    if(attachments) for(int k=0;k<3;++k) {
        float *geometry=catalog_geometry[pilot];
        geometry[COCKPIT+k]=attachments->cockpit[k];
        geometry[ENGINE+k]=attachments->engine[k];
        geometry[VIEW+k]=attachments->view[k];
        geometry[CABLE_COCKPIT+k]=attachments->cable_cockpit[k];
        geometry[CABLE_ENGINE+k]=attachments->cable_engine[k];
        geometry[BINDER+k]=attachments->binder[k];
        geometry[EXHAUST+k]=attachments->exhaust[k];
    }
    return 1;
}
RECOMP_EXPORT int racer_get_catalog_pilot(unsigned int resident) {
    return resident<RACER_PILOTS ? (int)resident_catalog[resident] : -1;
}
unsigned int racer_resident_base_pilot(unsigned int resident) {
    if(resident<25 || resident>=RACER_PILOTS) return resident;
    unsigned int source=catalog_source[resident_catalog[resident]];
    return source<25 ? source:0;
}
RECOMP_EXPORT int racer_get_pilot_key(unsigned int pilot,unsigned int *key) {
    if(!key || pilot>=RACER_CATALOG_CAPACITY || !catalog_enabled[pilot]) return 0;
    if(pilot<25) {key[0]=0x52414345u;key[1]=pilot;return 1;}
    key[0]=catalog_keys[pilot].a;key[1]=catalog_keys[pilot].b;return 1;
}
RECOMP_EXPORT int racer_find_pilot_key(const unsigned int *key) {
    if(!key) return -1;
    int match=key[0]==0x52414345u && key[1]<25 && catalog_enabled[key[1]] ? (int)key[1]:-1;
    for(int i=25;i<RACER_CATALOG_CAPACITY;++i) if(catalog_enabled[i] &&
        catalog_keys[i].a==key[0] && catalog_keys[i].b==key[1]) {
        if(match>=0) return -1;match=i;
    }
    return match;
}

static void make_resident(unsigned int slot,unsigned int pilot) {
    unsigned int source=catalog_source[pilot];
    for(int j=0;j<13;++j) racer_roster_info[slot][j]=racer_catalog_info[pilot][j];
    for(int j=0;j<15;++j) racer_roster_stats[slot][j]=racer_catalog_stats[pilot][j];
    for(int j=0;j<27;++j) {racer_roster_geometry[slot][j]=catalog_geometry[pilot][j];racer_physics_geometry[slot][j]=catalog_geometry[pilot][j];}
    racer_roster_info[slot][0]=slot;resident_catalog[slot]=pilot;
    racer_roster_voice_source[slot]=source==23 ? 8 : source==24 ? 22 : source;
    racer_roster_cheers[slot]=racer_original_cheers[racer_roster_voice_source[slot]];
    racer_roster_booing[slot]=racer_original_booing[racer_roster_voice_source[slot]];
}
int racer_select_catalog_pilot(int index,int player) {
    if(index<0 || index>=racer_catalog_size || player<0 || player>1) return -1;
    unsigned int pilot=racer_catalog_ids[index],slot=pilot<25 ? pilot : 25+player;
    make_resident(slot,pilot);racer_catalog_cursor=index;
    racer_roster_selection[0][0]=slot;racer_roster_selection[0][1]=0xFF000000u;
    return slot;
}

int func_80082BE0(void);
extern unsigned char racer_roster_ref_800A21B8[];
typedef struct {
    int index;unsigned int kind,flags;RacerProfile *profile;
    unsigned char controller0,controller1,reserved12[2];int race_index;
    unsigned int *pilot;float statistics[15];unsigned char remaining[0x30];
} CatalogScore;
_Static_assert(sizeof(CatalogScore)==0x88,"Original score constructor record");
_Static_assert(__builtin_offsetof(CatalogScore,statistics)==0x1C,"Original score statistics");

static unsigned int random_index(unsigned int count) {
    unsigned int index=(unsigned int)(((float)func_80082BE0()/2147483648.0f)*count);
    return index<count ? index : count-1;
}
int racer_choose_racers(RacerRegisters *h) {
    unsigned char *hang=(unsigned char *)h->r[REG_S4];
    unsigned int used[12];int used_count=0,count=0;
    for(int pilot=0;pilot<RACER_CATALOG_CAPACITY;++pilot)
        if(catalog_enabled[pilot]) racer_catalog_ids[count++]=pilot;
    racer_catalog_size=count;
    int players=hang[0x70],racers=hang[0x71];
    unsigned int online_racers=racer_online_racers();
    if(online_racers) {
        players=hang[0x70]=1;racers=hang[0x71]=online_racers;
        for(int racer=0;racer<racers;++racer) {
            int pilot=racer_online_pilot(racer);if(pilot<0 || pilot>=RACER_CATALOG_CAPACITY || !catalog_enabled[pilot]) racer_fatal("An online racer's pod is not available in the racer catalog.");
            unsigned int slot=25u+racer;make_resident(slot,pilot);hang[0x72+racer]=slot;
            racer_profiles[racer].pilot=slot;racer_online_profile(racer,&racer_profiles[racer]);
        }
    }
    unsigned int season_racers=racer_championship_racers();
    if(season_racers) {
        racers=hang[0x71]=season_racers;
        for(int player=0;player<players;++player) {
            int pilot=racer_championship_pilot(player);
            if(pilot<0 || pilot>=RACER_CATALOG_CAPACITY || !catalog_enabled[pilot]) racer_fatal("A selected racer is not available in the racer catalog.");
            unsigned int slot=pilot<25 ? (unsigned int)pilot:25u+player;
            make_resident(slot,pilot);hang[0x72+player]=slot;racer_profiles[player].pilot=slot;
        }
    }
    int mode=*(int *)(hang+0x64);
    if(players<0 || players>2 || racers<players || racers>12) racer_fatal("Invalid race grid size.");
    if(mode==2) hang[0x72]=(unsigned char)random_index(25);
    for(int player=0;player<players;++player) {
        unsigned int slot=hang[0x72+player];
        if(slot>=RACER_PILOTS) racer_fatal("Racer resident slot out of range.");
        used[used_count++]=resident_catalog[slot];
    }
    unsigned int rival=hang[0x5D]<25 ? racer_roster_ref_800A21B8[hang[0x5D]*12+10] : 0;
    for(int racer=players;racer<racers;++racer) {
        int season_pilot=online_racers?racer_online_pilot(racer):racer_championship_pilot(racer);
        unsigned int pilot=season_pilot>=0 ? (unsigned int)season_pilot:rival;
        int force=season_pilot>=0 || (racer==1 && rival<25);
        for(int i=0;i<used_count;++i) if(used[i]==rival) force=0;
        if(season_pilot>=0) force=1;
        if(!force) {
            int n=0;
            for(int i=0;i<count;++i) {
                int duplicate=0;for(int j=0;j<used_count;++j) if(racer_catalog_ids[i]==used[j]) duplicate=1;
                if(!duplicate) ++n;
            }
            if(!n) racer_fatal("No racer is available for an AI grid slot.");
            unsigned int rank=random_index(n);
            for(int i=0;i<count;++i) {
                int duplicate=0;for(int j=0;j<used_count;++j) if(racer_catalog_ids[i]==used[j]) duplicate=1;
                if(!duplicate) {if(!rank) {pilot=racer_catalog_ids[i];break;}--rank;}
            }
        }
        unsigned int slot=online_racers?25+racer:pilot<25 ? pilot : 25+racer;
        make_resident(slot,pilot);hang[0x72+racer]=slot;used[used_count++]=pilot;
    }
    h->r[REG_V0]=racers;
    return 0;
}

static int remote_record;
void racer_online_race_record(RacerRegisters *h) {
    remote_record=0;
    if(!racer_online_racers()) return;
    CatalogScore *score=(CatalogScore *)h->r[REG_S0];
    unsigned int racer=(unsigned int)h->r[REG_S1];
    score->profile=&racer_profiles[racer];
    score->kind=racer_online_score_kind(racer);
    if(racer) score->controller0=score->controller1=0;
    remote_record=score->kind!=0x4C6F636Cu;
}
void func_800320E0(float *,const float *);
void racer_local_specifications(float *out,const float *statistics) {
    if(!remote_record) func_800320E0(out,statistics);
}

void *racer_native_race_records(unsigned char *hang,int initialize);
RECOMP_PATCH void *func_8004F790(unsigned char *hang,int initialize) {
    if(!initialize) return racer_native_race_records(hang,initialize);
    for(int i=0;i<RACER_PILOTS;++i)for(int j=0;j<27;++j)
        racer_physics_geometry[i][j]=racer_roster_geometry[i][j];
    CatalogScore *scores=racer_native_race_records(hang,initialize);
    int racers=hang[0x71];
    racer_online_select_detail();
    if(racer_online_racers())
        for(int racer=0;racer<racers;++racer) scores[racer].race_index=(int)racer_online_grid_index(racer);
    int speed_class=racer_multiplayer_class();
    if(speed_class>=0) {
        float class_statistics[15];
        racer_class_specifications((unsigned int)speed_class,class_statistics);
        for(int racer=0;racer<racers;++racer) {
            for(int f=0;f<15;++f)scores[racer].statistics[f]=class_statistics[f];
            for(int f=0;f<27;++f)racer_physics_geometry[hang[0x72+racer]][f]=racer_original_geometry[0][f];
        }
    } else {
        RacerRaceSettings opponent_rules;racer_get_race_settings(&opponent_rules);
        float best[8]={0};int humans=0;
        for(int human=0;human<racers;++human)
            if(scores[human].kind!=0x41414949u) {racer_strongest_equipment(best,scores[human].statistics);++humans;}
        int speed=racer_preset_ai_speed((int)hang[0x8F]-2);
        if(humans)for(int racer=0;racer<racers;++racer)
            if(scores[racer].kind==0x41414949u)
                racer_balance_opponent_specs(scores[racer].statistics,best,opponent_rules.difficulty,speed);
    }
    return scores;
}

void func_80033C70(void);
void func_80033D30(void);
static void add_secret_racer(unsigned int slot,unsigned int host) {
    static char names[2][2][16];
    unsigned int info[13];float geometry[27];
    for(int j=0;j<13;++j) info[j]=racer_pilot_info[host][j];
    for(int j=0;j<27;++j) geometry[j]=racer_original_geometry[host][j];
    if(host==8) func_80033C70();
    else func_80033D30();
    for(int j=1;j<13;++j) racer_roster_info[slot][j]=racer_pilot_info[host][j];
    for(int j=0;j<27;++j) racer_roster_geometry[slot][j]=racer_original_geometry[host][j];
    for(int j=0;j<13;++j) racer_pilot_info[host][j]=info[j];
    for(int j=0;j<27;++j) racer_original_geometry[host][j]=geometry[j];
    for(int part=0;part<2;++part) {
        const char *name=(const char *)racer_roster_info[slot][5+part];
        char *out=names[slot-23][part];
        unsigned int length=2;out[0]=out[1]='~';
        while(*name && length<15) out[length++]=*name++;
        out[length]=0;racer_roster_info[slot][5+part]=(unsigned int)out;
    }
}

void racer_initialize_roster(void) {
    racer_catalog_registration_open=1;
    saved_keys_loaded=saved_keys_dirty=0;intended_mask=0;
    for(int i=0;i<4;++i) saved_keys[i]=(PilotKey){0,0};
    for(int i=0;i<12;++i) unresolved_slot[i]=0xFF;
    for(int i=0;i<RACER_PILOTS;++i) {
        int original=i==23 ? 8 : i==24 ? 22 : i<23 ? i : 0;
        for(int j=0;j<13;++j) racer_roster_info[i][j]=racer_pilot_info[original][j];
        for(int j=0;j<15;++j) racer_roster_stats[i][j]=racer_base_pod_stats[original][j];
        for(int j=0;j<27;++j) racer_roster_geometry[i][j]=racer_original_geometry[original][j];
        for(int j=0;j<27;++j) racer_physics_geometry[i][j]=racer_original_geometry[original][j];
        racer_roster_cheers[i]=racer_original_cheers[original];
        racer_roster_booing[i]=racer_original_booing[original];
        racer_roster_info[i][0]=i;
        racer_roster_voice_source[i]=original;
    }
    add_secret_racer(23,8);
    add_secret_racer(24,22);
    for(int i=0;i<RACER_CATALOG_CAPACITY;++i) catalog_enabled[i]=0;
    for(int i=0;i<25;++i) {
        for(int j=0;j<13;++j) racer_catalog_info[i][j]=racer_roster_info[i][j];
        for(int j=0;j<15;++j) racer_catalog_stats[i][j]=racer_roster_stats[i][j];
        for(int j=0;j<27;++j) catalog_geometry[i][j]=racer_roster_geometry[i][j];
        catalog_source[i]=i;catalog_enabled[i]=1;
    }
    for(int i=0;i<RACER_PILOTS;++i) resident_catalog[i]=i<25 ? i : 0;
}

RECOMP_PATCH void func_800281F0(unsigned char *hang) {
    int count=0;
    for(int pilot=0;pilot<RACER_CATALOG_CAPACITY;++pilot)
        if(catalog_enabled[pilot]) racer_catalog_ids[count++]=pilot;
    racer_catalog_size=count;
    for(int i=0;i<25;++i) make_resident(i,i);
    for(int i=0;i<RACER_PILOTS;++i) {
        racer_roster_selection[i][0]=0xFFFFFFFFu;
        racer_roster_selection[i][1]=0xFF000000u;
    }
    unsigned int player=hang[0x6F]==1 ? 1 : 0,slot=racer_profiles[player].pilot;
    unsigned int selected=slot<RACER_PILOTS ? resident_catalog[slot] : 0;
    int index=0;for(int i=0;i<count;++i) if(racer_catalog_ids[i]==selected) index=i;
    racer_select_catalog_pilot(index,player);
    racer_visible_pilot_count=1;
}

extern int racer_save_io_disabled,racer_save_backup_checksum;
extern unsigned char racer_saved_profile_slots[];
extern RacerProfile racer_saved_profiles[4];
int func_80039340(void *,unsigned int,int);
int func_800393DC(const void *,unsigned int,int);
int func_8003931C(void *);
void racer_native_save_profiles(void);

static int load_saved_keys(void) {
    if(saved_keys_loaded) return 1;
    if(racer_save_io_disabled) return 0;
    PilotKey keys[4] __attribute__((aligned(8)));
    if(func_80039340(keys,0x3F0,16) || func_80039340(keys+2,0x7F0,16)) return 0;
    for(int i=0;i<4;++i) saved_keys[i]=keys[i];
    saved_keys_loaded=1;
    for(int i=0;i<4;++i) if(intended_mask&(1u<<i)) {
        if(saved_keys[i].a!=intended_keys[i].a || saved_keys[i].b!=intended_keys[i].b) {saved_keys[i]=intended_keys[i];saved_keys_dirty=1;}
    }
    intended_mask=0;return 1;
}

RECOMP_PATCH void func_80039984(int slot,int player) {
    if((unsigned int)player>=12) racer_fatal("Invalid racer profile index.");
    if(slot==255) return;
    if((unsigned int)slot>=4) racer_fatal("Invalid pit droid slot.");
    int loaded=load_saved_keys();
    racer_profile_names_prepare();
    racer_saved_profiles[slot]=racer_profiles[player];
    racer_profile_names_store((unsigned int)slot,(unsigned int)player);
    unsigned int resident=racer_profiles[player].pilot;
    PilotKey key={0,0};
    if(resident<RACER_PILOTS) {
        unsigned int pilot=resident_catalog[resident];
        racer_saved_profiles[slot].pilot=catalog_source[pilot];
        if(pilot>=25) key=catalog_keys[pilot];
    }
    if(unresolved_slot[player]==(unsigned int)slot && resident==unresolved_pilot[player] &&
       racer_profiles[player].name[0]==unresolved_name[player][0] && racer_profiles[player].name[1]==unresolved_name[player][1] &&
       racer_profiles[player].name[2]==unresolved_name[player][2]) key=unresolved_keys[player];
    else unresolved_slot[player]=0xFF;
    if(!loaded) {intended_keys[slot]=key;intended_mask|=1u<<slot;}
    else if(saved_keys[slot].a!=key.a || saved_keys[slot].b!=key.b) {
        saved_keys[slot]=key;saved_keys_dirty=1;
    }
}

int racer_get_saved_catalog_pilot(unsigned int slot) {
    if(slot>=4 || racer_saved_profiles[slot].kind!=1) return -1;
    unsigned int fallback=racer_saved_profiles[slot].pilot;
    if(load_saved_keys()) {
        unsigned int key[2]={saved_keys[slot].a,saved_keys[slot].b};
        int pilot=racer_find_pilot_key(key);
        if(pilot>=25) return pilot;
    }
    return fallback<25 ? (int)fallback:-1;
}

RECOMP_PATCH void func_80039914(int player,int slot) {
    if((unsigned int)slot>=4 || (unsigned int)player>=12) racer_fatal("Invalid racer profile or pit droid slot.");
    racer_profiles[player]=racer_saved_profiles[slot];
    racer_profile_names_load((unsigned int)player,(unsigned int)slot);
    int found=racer_get_saved_catalog_pilot((unsigned int)slot);
    unresolved_slot[player]=0xFF;
    if(found>=25) {
        unsigned int resident=25+player;make_resident(resident,found);
        racer_profiles[player].pilot=resident;
    } else if(saved_keys_loaded && (saved_keys[slot].a || saved_keys[slot].b)) {
        unresolved_keys[player]=saved_keys[slot];unresolved_slot[player]=(unsigned char)slot;
        unresolved_pilot[player]=racer_profiles[player].pilot;
        for(int i=0;i<3;++i) unresolved_name[player][i]=racer_profiles[player].name[i];
    }
}

RECOMP_PATCH void func_800398B8(void) {
    if(racer_save_io_disabled) return;
    int checksum=func_8003931C(racer_saved_profile_slots);
    if(!racer_profile_names_begin(racer_save_backup_checksum!=checksum))return;
    racer_native_save_profiles();
    load_saved_keys();
    if(saved_keys_dirty && !func_800393DC(saved_keys,0x3F0,16) && !func_800393DC(saved_keys+2,0x7F0,16))
        saved_keys_dirty=0;
    racer_profile_names_commit();
}
