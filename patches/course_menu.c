#include "native_ui.h"
#include "roster.h"
#include "championship.h"
#include "online_game.h"
#include "sprites.h"
#include "hooks.h"

#define I(p,o) (*(int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
extern int racer_course_leaving,racer_roster_ref_800A4BBC;
extern unsigned char racer_course_cursor_state[];
extern unsigned char racer_roster_ref_800A21B8[],racer_course_planet_labels[];
extern int racer_circuit_course_ids[4][7];
int func_8002DB20(void *,int);
const char *func_8002D598(signed char);
int racer_championship_course(unsigned char *,int entering);
int racer_track_variants_course(unsigned char *,int entering);
int racer_track_ui_owns_screen(void);
int racer_track_catalog_open(void);
extern unsigned char racer_saved_profile_slots[];

void racer_native_course_record(unsigned int key,unsigned int source,int total,float x,float y,float width,int detailed) {
    unsigned int mirror=racer_hangar[0x6E]!=0;
    unsigned int time_at=(total?0xC4u:0x18Cu)+source*8+mirror*4;
    float seconds=*(float *)(racer_saved_profile_slots+time_at);
    char line[64],initials[4];
    unsigned int text_at=(total?0x254u:0x2EAu)+source*6+mirror*3;
    for(int i=0;i<3;++i) {unsigned char c=racer_saved_profile_slots[text_at+i];initials[i]=c>=32 && c<127?c:' ';}initials[3]=0;
    extern const float racer_roster_ref_800A9D3C,racer_roster_ref_800A9D40;
    int valid=seconds>=0 && seconds<(total ? racer_roster_ref_800A9D3C:racer_roster_ref_800A9D40);
    if(valid) {
        unsigned int ms=(unsigned int)((double)seconds*1000+.5);
        racer_format(line,sizeof(line),"%u:%02u.%03u",ms/60000,(ms/1000)%60,ms%1000);
    } else {racer_format(line,sizeof(line),"--:--.---");initials[0]=0;}
    racer_native_text(key,total?"Race":"Lap",x,y,width*.23f,6,RACER_UI_INK);
    racer_native_value(key+1,line,x+width*.25f,y,width*.54f,6,RACER_UI_GOLD);
    racer_native_text(key+2,initials,x+width*.82f,y,width*.18f,5,RACER_UI_MUTED);
    if(detailed && valid) {
        unsigned int pilot=racer_saved_profile_slots[(total ? 0x380:0x3B2)+source*2+mirror];
        if(pilot<25) {
            char name[256];racer_plain_name(name,sizeof(name),(const char *)racer_catalog_info[pilot][5],(const char *)racer_catalog_info[pilot][6]);
            racer_native_text(key+3,name,x,y+9,width,4.2f,RACER_UI_MUTED);
        }
    }
}
void racer_native_course_grid(unsigned int key,float x,float top,float width,float bottom,int selected) {
    RacerUiRows rows=racer_ui_rows(top,bottom,9,4);
    float cell=(width-16)/3;
    for(int i=0;i<25;++i) {
        float cx=x+4+(i%3)*(cell+4),cy=rows.top+(i/3)*rows.step;
        unsigned int child=key+i*8;int active=i==selected;
        racer_native_rect(child,cx,cy,cell,rows.height,active ? RACER_UI_HIGHLIGHT:0x06192370u);
        if(active)racer_native_rect(child+1,cx,cy,1.2f,rows.height,RACER_UI_GOLD);
        char name[256];racer_plain_name(name,sizeof(name),func_8002D598((signed char)i),"");
        racer_native_wrap(child+2,name,cx+4,cy+5.2f,cell-8,4.8f,2,active ? RACER_UI_GOLD:RACER_UI_INK);
    }
}
extern const char racer_course_ref_800A8F60[4][0x24];
static const char *plain_label(const char *label) {
    while(label[0]=='~' && label[1]) {label+=2;while(*label>='0' && *label<='9')++label;}
    return label;
}
void racer_render_course_menu(void) {
    if(!racer_track_ui_owns_screen() || racer_track_catalog_open())return;
    unsigned int source=racer_hangar[0x5D],circuit=racer_hangar[0x5E];if(source>=25 || circuit>=4)return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.03f,w=width*.94f;
    const char *event=racer_hangar[0x6C]?"TOURNAMENT":racer_hangar[0x6D]?"TIME ATTACK":racer_hangar[0x70]==2?"LOCAL SPLIT-SCREEN":"FREE PLAY";
    racer_native_title(0x7600,event,x,23,w,10);
    char title[48];const char *circuit_name=plain_label(racer_course_ref_800A8F60[circuit]);
    unsigned int letters=0;
    for(;circuit_name[letters] && letters+1<sizeof(title);++letters)
        title[letters]=circuit_name[letters]-(circuit_name[letters]>='a' && circuit_name[letters]<='z' ? 32:0);
    title[letters]=0;
    racer_native_centered_text(0x7610,title,x,43,w,6.5f,RACER_UI_MUTED);
    char name[256];racer_plain_name(name,sizeof(name),func_8002D598((signed char)source),"");
    racer_native_centered_text(0x7620,name,x,68,w,9,RACER_UI_GOLD);
    unsigned int columns=0;
    for(unsigned int i=0;i<7;++i)
        if(racer_circuit_course_ids[circuit][i]>=0 && racer_circuit_course_ids[circuit][i]<25)++columns;
    float gap=4,cell=(w-gap*(columns?columns-1:0))/(columns?columns:1);
    int available[7]={0},count=I(racer_course_cursor_state,0x2C);
    if(count>=0 && count<=7)for(int i=0;i<count;++i) {int at=func_8002DB20(racer_hangar,i);if(at>=0 && at<7)available[at]=1;}
    unsigned int column=0;
    for(unsigned int i=0;i<7;++i) {
        if(racer_circuit_course_ids[circuit][i]<0 || racer_circuit_course_ids[circuit][i]>=25)continue;
        unsigned int key=0x7640+i*16;float cx=x+column++*(cell+gap);
        int selected=racer_circuit_course_ids[circuit][i]==(int)source;
        unsigned int color=!available[i]?RACER_UI_DISABLED:selected?RACER_UI_GOLD:RACER_UI_INK;
        racer_native_rect(key,cx,81,cell,35,selected?RACER_UI_HIGHLIGHT:RACER_UI_PANEL);
        racer_native_rect(key+1,cx,81,cell,selected?1.1f:.5f,selected?RACER_UI_GOLD:RACER_UI_BORDER);
        char label[32];racer_format(label,sizeof(label),"RACE %u",i+1);
        racer_native_centered_text(key+2,label,cx+2,94,cell-4,5.5f,color);
        unsigned int place=racer_hangar[0x6C]?(racer_profiles[0].places[circuit]>>(i*2))&3u:0;
        const char *status=!available[i]?"LOCKED":place==3?"1ST":place==2?"2ND":place==1?"3RD":"OPEN";
        racer_native_centered_text(key+3,status,cx+2,108,cell-4,4.5f,color);
    }
    float record_w=w*.47f;
    racer_native_panel(0x7720,x,130,record_w,91,"BEST TIMES");
    racer_native_course_record(0x7730,source,0,x+6,165,record_w-12,0);
    racer_native_course_record(0x7740,source,1,x+6,191,record_w-12,0);
    int planet=(signed char)racer_roster_ref_800A21B8[source*12+9];
    float picture_x=x+w*.51f,picture_w=w*.49f;
    racer_native_panel(0x7750,picture_x,130,picture_w,91,0);
    if(planet>=0 && planet<8) {
        const char *label=plain_label((const char *)racer_course_planet_labels+planet*0x5C+0x1C);
        racer_plain_name(name,sizeof(name),label,"");
        racer_native_centered_text(0x7760,name,picture_x+4,143,picture_w-8,6,RACER_UI_INK);
        racer_native_portrait(0x7770,racer_sprites[69+planet].texture,picture_x+4,150,picture_w-8,67);
    }
    racer_native_footer(0x7780,0,"Track setup","Back",left+width*.02f,236,width*.96f,RACER_NAV_GRID);
}

void racer_native_course_page(unsigned char *hang);
static int course_entering,course_ownership;
RECOMP_PATCH void func_80024954(unsigned char *hang) {
    course_entering=racer_roster_ref_800A4BBC!=0;
    if(course_entering) racer_restore_course_return(hang);
    racer_native_course_page(hang);
}
int racer_course_page_owner(RacerRegisters *h) {
    unsigned char *hang=(unsigned char *)h->r[REG_S1];
    if(racer_online_course(hang,course_entering)) return 1;
    course_ownership=racer_championship_course(hang,course_entering);
    return course_ownership==RACER_COURSE_CHAMPIONSHIP;
}
int racer_course_page_input(RacerRegisters *h) {
    return racer_course_leaving || course_ownership==RACER_COURSE_NATIVE_CONSUMED ||
        racer_track_variants_course((unsigned char *)h->r[REG_S1],course_entering);
}
int racer_course_row(void *hang,int cursor) {
    int row=func_8002DB20(hang,cursor);
    return row<0 ? 0 : row;
}
