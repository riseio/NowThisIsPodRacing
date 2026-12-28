#include "native_ui.h"
#include "profile_names.h"
#include "roster.h"
#include "online_game.h"

extern unsigned char *racer_scores;
extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC;
extern unsigned int racer_menu_buttons_held[4];
extern double racer_frame_delta_seconds;
void racer_native_result_menu(unsigned char *);
extern unsigned char racer_saved_profile_slots[];
void func_800398B8(void);
void racer_online_native_result_menu(unsigned char *);
static int cursor;
static unsigned int held;
static float repeat;
static void *portraits[12];
static int result_count(void) {
    int count=racer_hangar?racer_hangar[0x71]:0;
    return count>=1 && count<=12?count:0;
}
int racer_results_ui_owns_screen(void) {
    return racer_hangar && *(int *)(racer_hangar+8)==5 && racer_scores &&
        result_count() && !racer_online_active() && !racer_online_owns_screen();
}
static unsigned char *score(int index) {return racer_scores+index*0x88;}
static int rank(int index) {int place=*(short *)(score(index)+0x5C);return place>0?place:13;}
static void ordered(int order[12],int count) {
    for(int i=0;i<count;++i) {
        int j=i;while(j && rank(order[j-1])>rank(i)) {order[j]=order[j-1];--j;}
        order[j]=i;
    }
}
static void name_at(int index,char name[256]) {
    unsigned int *info=*(unsigned int **)(score(index)+0x18);
    racer_plain_name(name,256,info?(const char *)info[5]:"Racer",info?(const char *)info[6]:"");
}

RECOMP_PATCH void func_800228C0(unsigned char *hang) {
    if(racer_online_recover_hub(hang))return;
    int entering=racer_roster_ref_800A4BBC!=0;
    if(racer_online_active())racer_online_native_result_menu(hang);
    else {
        unsigned char records[100];
        for(int i=0;i<100;++i) records[i]=racer_saved_profile_slots[0x380+i];
        racer_native_result_menu(hang);
        int translated=0;
        for(int i=0;i<100;++i) {
            unsigned int value=racer_saved_profile_slots[0x380+i];
            if(value!=records[i] && value>=25 && value<RACER_PILOTS) {
                racer_saved_profile_slots[0x380+i]=(unsigned char)racer_resident_base_pilot(value);translated=1;
            }
        }
        if(translated) func_800398B8();
    }
    if(!racer_results_ui_owns_screen()) {held=0;repeat=0;return;}
    int count=result_count(),order[12];ordered(order,count);
    if(entering) {
        cursor=0;held=0;repeat=0;
        for(int row=0;row<count;++row) if(order[row]==0) cursor=row;
    }
    if(cursor>=count) cursor=count-1;
    for(int i=0;i<count;++i) {
        unsigned int *info=*(unsigned int **)(score(i)+0x18);
        portraits[i]=info?racer_prepare_portrait(info[10]):0;
    }
    if(entering || racer_roster_ref_800A4BDC || recomp_get_input_blocked()) return;
    unsigned int direction=0,pressed=0;
    for(int player=0;player<hang[0x70] && player<2;++player) {
        pressed|=racer_menu_buttons_pressed[player];
        direction|=racer_menu_buttons_held[player]&(RACER_MENU_UP|RACER_MENU_DOWN);
    }
    if(direction!=held) {held=direction;repeat=.35f;}
    else if(direction) {
        float delta=(float)racer_frame_delta_seconds;if(delta<0) delta=0;if(delta>.15f) delta=.15f;
        repeat-=delta;if(repeat<=0) {pressed|=direction;repeat=.10f;}
    }
    if((pressed&RACER_MENU_UP) && cursor>0) --cursor;
    else if((pressed&RACER_MENU_DOWN) && cursor+1<count) ++cursor;
}
void racer_render_results_ui(void) {
    if(!racer_results_ui_owns_screen()) return;
    int count=result_count(),order[12];ordered(order,count);
    if(cursor<0 || cursor>=count) return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.02f,w=width*.96f;
    char name[256],line[320];
    racer_native_title(0xB000,"RACE RESULTS",x,17,w,10);
    name_at(order[cursor],name);
    const char *heading=name;
    if(order[cursor]<racer_hangar[0x70] && order[cursor]<2) {
        racer_format(line,sizeof(line),"%s / P%d %s",name,order[cursor]+1,racer_live_profile_name(order[cursor]));heading=line;
    }
    racer_native_rect(0xB008,x,22,w,28,RACER_UI_HEADER);
    float size=7.3f,measure=racer_measure_text(heading,size,0);
    if(measure<=w-8) racer_native_centered_text(0xB010,heading,x+4,37,w-8,size,RACER_UI_GOLD);
    else {
        size=5.5f;measure=racer_measure_text(heading,size,0);
        if(measure>(w-8)*2.8f) size*=(w-8)*2.8f/measure;
        racer_native_wrap(0xB010,heading,x+4,29,w-8,size,3,RACER_UI_GOLD);
    }
    racer_native_panel(0xB020,x,55,w,11+count*11.0f,0);
    racer_native_text(0xB028,"RACER",x+20,62,w*.6f,4.2f,RACER_UI_MUTED);
    racer_native_text(0xB029,"PLAYER",x+w*.64f,62,w*.13f,4.2f,RACER_UI_MUTED);
    racer_native_text(0xB02A,"RACE TIME",x+w*.79f,62,w*.20f-3,4.2f,RACER_UI_MUTED);
    for(int row=0;row<count;++row) {
        int index=order[row],place=rank(index);float y=73+row*11.0f;
        unsigned int key=0xB100+row*16,color=row==cursor?RACER_UI_GOLD:RACER_UI_INK;
        racer_native_rect(key,x+2,y-7.5f,w-4,9,row==cursor ? RACER_UI_HIGHLIGHT:0x06192370u);
        if(row==cursor)racer_native_rect(key+1,x+2,y-7.5f,1,9,RACER_UI_GOLD);
        if(place==13) racer_format(line,sizeof(line),"--");else racer_format(line,sizeof(line),"%d",place);
        racer_native_value(key+2,line,x+4,y,12,5.5f,color);
        racer_native_portrait(key+3,portraits[index],x+19,y-7,8,8);
        name_at(index,name);
        racer_native_name(key+4,name,x+33,y,w*.64f-35,5.7f,color);
        if(index<racer_hangar[0x70] && index<2) {
            racer_format(line,sizeof(line),"P%d %s",index+1,racer_live_profile_name(index));
            racer_native_name(key+5,line,x+w*.64f,y,w*.13f-3,4.8f,color);
        }
        float seconds=*(float *)(score(index)+0x74);
        if(place==13 || !(seconds>=0 && seconds<=4294967)) racer_format(line,sizeof(line),"DNF");
        else {
            unsigned int ms=(unsigned int)((double)seconds*1000+.5);
            racer_format(line,sizeof(line),"%u:%02u.%03u",ms/60000,(ms/1000)%60,ms%1000);
        }
        racer_native_value(key+6,line,x+w*.79f,y,w*.20f-3,5.7f,color);
    }
    racer_native_footer(0xB200,0,"Continue",0,x,236,w,count>1?RACER_NAV_VERTICAL:RACER_NAV_NONE);
}
