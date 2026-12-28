#include "native_ui.h"
#include "roster.h"
#include "championship.h"
#include "online_game.h"
#define RACER_API_IMPLEMENTATION
#include "../sdk/include/racer_api.h"

typedef struct {const char *name;unsigned int source,laps,mirror;} TrackVariant;
static TrackVariant tracks[8];
static unsigned int track_count;
static int catalog,cursor,pending=-1;
static unsigned int pending_frame;
extern int racer_circuit_course_ids[4][7];
extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC,racer_course_leaving;
extern int racer_course_dialog_active;
void func_8002D4C4(int);
void func_8004BAC8(void *,int);
void racer_enter_menu_state(void *,int);

RECOMP_EXPORT int racer_register_track_variant(const char *name,unsigned int source,unsigned int laps,unsigned int mirror) {
    if(!racer_catalog_registration_open || !name || !*name || source>=25 || laps<1 || laps>5 || mirror>1 || track_count>=8) return -1;
    unsigned int length=0;while(name[length]) if(++length>255) return -1;
    unsigned int id=track_count++;tracks[id]=(TrackVariant){name,source,laps,mirror};return id;
}
int racer_track_ui_owns_screen(void) {
    return racer_hangar && *(int *)(racer_hangar+8)==12 &&
        !racer_championship_owns_screen() && !racer_online_owns_screen();
}
int racer_track_catalog_open(void) {return catalog;}
const char *racer_track_variant_action(void) {
    if(!track_count || !racer_hangar || racer_hangar[0x6C] || *(int *)(racer_hangar+8)!=12 ||
       racer_championship_owns_screen() || racer_online_owns_screen()) return 0;
    return catalog ? 0:"Course variants";
}
static void choose_track(void) {
    TrackVariant *track=&tracks[cursor];
    racer_retain_course_return(racer_hangar);
    for(int circuit=0;circuit<4;++circuit) for(int course=0;course<7;++course)
        if(racer_circuit_course_ids[circuit][course]==(int)track->source) racer_hangar[0x5E]=circuit;
    racer_hangar[0x5D]=track->source;
    func_8002D4C4(0x55);func_8004BAC8(racer_hangar,0);
    racer_enter_menu_state(racer_hangar,13);racer_course_leaving=1;
    pending=cursor;pending_frame=racer_graphics_frame_number;catalog=0;
}
void racer_update_track_variants(void) {
    racer_update_course_return();
    int state=racer_hangar ? *(int *)(racer_hangar+8) : -1;
    if(racer_championship_owns_screen() || racer_online_owns_screen()) {catalog=0;return;}
    if(pending>=0 && state==13 && pending_frame!=racer_graphics_frame_number) {
        racer_hangar[0x8E]=tracks[pending].laps;racer_hangar[0x6E]=tracks[pending].mirror;pending=-1;
    }
    if(!track_count || !racer_hangar || racer_hangar[0x6C]) {catalog=0;return;}
    if(state!=12) {catalog=0;return;}
}
int racer_track_variants_course(unsigned char *hang,int entering) {
    if(entering) catalog=0;
    if(!track_count || hang[0x6C]) return 0;
    if(recomp_get_input_blocked() || entering || racer_roster_ref_800A4BDC || racer_course_leaving || racer_course_dialog_active) return catalog;
    unsigned int pressed=racer_menu_buttons_pressed[0];
    if(pressed&RACER_MENU_Z) {catalog=!catalog;return 1;}
    if(!catalog) return 0;
    if((pressed&3)==2) {catalog=0;func_8002D4C4(0x4D);return 1;}
    if((pressed&3)==1) {choose_track();return 1;}
    int target=cursor;
    if(pressed&RACER_MENU_UP) {if(target>0) --target;}
    else if(pressed&RACER_MENU_DOWN) {if((unsigned int)(target+1)<track_count) ++target;}
    if(target!=cursor) {cursor=target;func_8002D4C4(0x57);}
    return 1;
}
void racer_render_track_variants(void) {
    if(!track_count || !racer_hangar || racer_hangar[0x6C] || *(int *)(racer_hangar+8)!=12 || racer_championship_owns_screen() || racer_online_owns_screen()) return;
    float left=racer_ui_left(),width=racer_ui_right()-left;
    if(!catalog) return;
    float x=left+width*.05f,w=width*.9f;
    racer_native_dialog(0x680,x,16,w,56+track_count*19,"SELECT COURSE VARIANT");
    char name[256];racer_plain_name(name,sizeof(name),tracks[cursor].name,"");
    float size=7,measure=racer_measure_text(name,size,0);
    if(measure<=w-16) racer_native_centered_text(0x690,name,x+8,47,w-16,size,RACER_UI_GOLD);
    else {
        size=5.5f;measure=racer_measure_text(name,size,0);
        if(measure>(w-16)*3.8f) size*=(w-16)*3.8f/measure;
        racer_native_wrap(0x690,name,x+8,37,w-16,size,4,RACER_UI_GOLD);
    }
    for(unsigned int i=0;i<track_count;++i) {
        float y=71+i*19;
        if((int)i==cursor) racer_native_rect(0x620+i,x+4,y-2,w-8,18,RACER_UI_HIGHLIGHT);
        racer_plain_name(name,sizeof(name),tracks[i].name,"");
        racer_native_name(0x1400+i*2,name,x+8,y+5,w*.7f-12,7,(int)i==cursor ? RACER_UI_GOLD : RACER_UI_INK);
        char line[48];racer_format(line,sizeof(line),"%u %s | %s",tracks[i].laps,
            tracks[i].laps==1 ? "lap" : "laps",tracks[i].mirror ? "Mirror" : "Normal");
        racer_native_text(0x1401+i*2,line,x+w*.71f,y+5,w*.29f-8,6,RACER_UI_INK);
    }
    racer_native_footer(0x612,0,"Race options","Courses",left+width*.02f,236,width*.96f,RACER_NAV_VERTICAL);
}
