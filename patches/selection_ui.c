#include "native_ui.h"
#include "roster.h"
#include "profile_names.h"
#include "online_game.h"

extern int racer_pilot_cursor,racer_visible_pilot_count,racer_pod_selection_leaving;
void func_800519C0(int,int,int,int);
void func_8002D4C4(int);
extern unsigned char racer_roster_ref_8011A240[];
extern int racer_roster_ref_800A23A4;
extern unsigned int racer_menu_buttons_held[4];
void func_80032F2C(float *,const float *,const unsigned char *,const unsigned char *);
static int first_row;
enum {VISIBLE_ROWS=9};
static unsigned int held_direction;
static float hold_seconds,repeat_seconds;
extern double racer_frame_delta_seconds;
static int pending_preview,preview_wait;
static void *portraits[RACER_CATALOG_CAPACITY];
static void prepare_visible_portraits(void);
int racer_selection_ui_owns_screen(void);
void racer_native_select_menu(unsigned char *);
void racer_begin_profile_page(void);
extern int racer_roster_ref_800A4BBC;
extern int racer_pod_selection_destination;
extern int racer_pod_profile_slot,racer_roster_ref_800D73A4;
static int profile_heading_slot=-1,profile_heading_pilot=-1;
static char profile_heading[256];
void racer_update_selection_ui(void);
RECOMP_PATCH void func_8001ADD4(unsigned char *hang) {
    racer_profile_names_prepare();
    profile_heading_slot=profile_heading_pilot=-1;
    int phase=*(int *)(hang+0x10);
    if(!racer_roster_ref_800A4BBC && phase==1 && !racer_pod_selection_leaving &&
       (racer_online_menu_recovery_pending() || ((racer_online_status.flags&2) &&
        !recomp_get_input_blocked() && (racer_menu_buttons_pressed[0]&3)==2))) {
        racer_pod_selection_destination=12;racer_pod_selection_leaving=1;
        racer_menu_buttons_pressed[0]&=~2u;func_8002D4C4(0x55);
    }
    if(phase==0 || phase==3) {
        profile_heading_slot=racer_pod_profile_slot;
        profile_heading_pilot=racer_get_saved_catalog_pilot((unsigned int)profile_heading_slot);
        if(profile_heading_pilot>=0)
            racer_plain_name(profile_heading,sizeof(profile_heading),
                (const char *)racer_catalog_info[profile_heading_pilot][5],
                (const char *)racer_catalog_info[profile_heading_pilot][6]);
    }
    if(!racer_roster_ref_800A4BBC) racer_update_selection_ui();
    if(racer_selection_ui_owns_screen() && !racer_pod_selection_leaving) prepare_visible_portraits();
    racer_begin_profile_page();
    racer_native_select_menu(hang);
}

int racer_profile_heading_owns_text(void) {
    if(!racer_hangar || *(int *)(racer_hangar+8)!=9 || profile_heading_pilot<0 ||
       profile_heading_slot!=racer_pod_profile_slot || racer_roster_ref_800D73A4<0) return 0;
    int phase=*(int *)(racer_hangar+0x10);
    return phase==0 || phase==3;
}
void racer_render_profile_heading(void) {
    if(!racer_profile_heading_owns_text()) return;
    float left=racer_ui_left(),width=racer_ui_right()-left;
    float x=left+width*.02f,w=width*.96f;
    int deleting=*(int *)(racer_hangar+0x10)==3;
    float top=deleting ? 176:22;
    unsigned int key=deleting ? 0x3C20:0x3C00;
    racer_native_rect(key+8,x,top,w,deleting ? 30:28,RACER_UI_HEADER);
    float size=7.3f,measure=racer_measure_text(profile_heading,size,0);
    if(measure<=w-8) racer_native_centered_text(key,profile_heading,x+4,top+15,w-8,size,RACER_UI_GOLD);
    else {
        size=5.5f;measure=racer_measure_text(profile_heading,size,0);
        if(measure>(w-8)*2.8f) size*=(w-8)*2.8f/measure;
        racer_native_wrap(key,profile_heading,x+4,top+7,w-8,size,3,RACER_UI_GOLD);
    }
}

int racer_selection_ui_owns_screen(void) {
    return racer_hangar && *(int *)(racer_hangar+8)==9 && *(int *)(racer_hangar+0x10)==1;
}
static int columns(void) {
    return 3;
}
static int visible_first_row(void) {
    int rows=(racer_catalog_size+2)/3,selected=racer_catalog_cursor/3;
    if(first_row>selected) first_row=selected;
    if(first_row+VISIBLE_ROWS<=selected) first_row=selected-VISIBLE_ROWS+1;
    if(first_row>rows-VISIBLE_ROWS) first_row=rows-VISIBLE_ROWS;
    if(first_row<0) first_row=0;
    return first_row;
}
static void prepare_visible_portraits(void) {
    int start=visible_first_row()*3;
    for(int i=start;i<racer_catalog_size && i<start+VISIBLE_ROWS*3;++i) {
        unsigned int pilot=racer_catalog_ids[i];
        if(!portraits[pilot]) portraits[pilot]=racer_prepare_portrait(racer_catalog_info[pilot][10]);
    }
}
static int card_name(char out[256],const char *name,float width,int original) {
    unsigned int length=0;
    while(name[length] && length<255) {out[length]=name[length];++length;}
    out[length]=0;
    float largest=racer_measure_text(name,4.8f,0);
    for(unsigned int i=1;i+1<length;++i) if(name[i]==' ') {
        out[i]=0;
        float a=racer_measure_text(out,4.8f,0),b=racer_measure_text(name+i+1,4.8f,0);
        float maximum=a>b?a:b;if(maximum<largest) largest=maximum;
        out[i]=' ';
    }
    if(largest<=width*1.4f) return 2;
    if(original) return 3;
    const char *p=name;unsigned int written=0;
    for(int row=0;row<2 && *p;++row) {
        while(*p==' ') ++p;
        char line[256];unsigned int n=0,fit=0,space=0;line[0]=0;
        while(p[n] && n<250) {
            line[n]=p[n];line[++n]=0;
            if(((unsigned char)p[n]&0xC0)==0x80) continue;
            if(racer_measure_text(line,4.8f,0)>width) break;
            fit=n;if(p[n-1]==' ') space=n-1;
        }
        if(!p[n] && racer_measure_text(line,4.8f,0)<=width) fit=n;
        int more=p[fit]!=0;
        if(more && space) fit=space;
        if(row==1 && fit>252-written) {
            fit=252-written;
            while(fit && ((unsigned char)p[fit]&0xC0)==0x80) --fit;
            more=1;
        }
        if(row==1 && more) {
            for(;;) {
                for(unsigned int i=0;i<fit;++i) line[i]=p[i];
                line[fit]='.';line[fit+1]='.';line[fit+2]='.';line[fit+3]=0;
                if(!fit || racer_measure_text(line,4.8f,0)<=width) break;
                do {--fit;} while(fit && ((unsigned char)p[fit]&0xC0)==0x80);
            }
            for(unsigned int i=0;line[i];++i) out[written++]=line[i];
            break;
        }
        for(unsigned int i=0;i<fit;++i) out[written++]=p[i];
        p+=fit;while(*p==' ') ++p;
        if(row==0 && *p) out[written++]='\n';
    }
    out[written]=0;
    return 2;
}
void racer_update_selection_ui(void) {
    if(!racer_selection_ui_owns_screen() || racer_pod_selection_leaving) {
        held_direction=0;hold_seconds=repeat_seconds=0;pending_preview=preview_wait=0;return;
    }
    if(recomp_get_input_blocked()) {held_direction=0;hold_seconds=repeat_seconds=0;preview_wait=0;return;}
    int player=racer_hangar[0x6F]==1 ? 1 : 0;
    unsigned int pressed=racer_menu_buttons_pressed[player];
    unsigned int direction=racer_menu_buttons_held[player]&(RACER_MENU_UP|RACER_MENU_DOWN|RACER_MENU_LEFT|RACER_MENU_RIGHT);
    if(direction!=held_direction) {held_direction=direction;hold_seconds=0;repeat_seconds=.40f;}
    else if(direction) {
        float elapsed=(float)racer_frame_delta_seconds;
        if(elapsed<0) elapsed=0;if(elapsed>.15f) elapsed=.15f;
        hold_seconds+=elapsed;repeat_seconds-=elapsed;
        if(repeat_seconds<=0) {pressed|=direction;repeat_seconds=.10f;}
    }
    int stride=hold_seconds>=1.5f ? 3 : 1;
    int target=racer_catalog_cursor,step=columns()*stride;
    if(pressed&RACER_MENU_UP) {while(step>0 && target-step<0) step-=columns();target-=step;}
    else if(pressed&RACER_MENU_DOWN) {while(step>0 && target+step>=racer_catalog_size) step-=columns();target+=step;}
    else if(pressed&RACER_MENU_LEFT) --target;
    else if(pressed&RACER_MENU_RIGHT) ++target;
    if(target<0) target=0;
    if(target>=racer_catalog_size) target=racer_catalog_size-1;
    if(target>=0 && target!=racer_catalog_cursor) {
        racer_catalog_cursor=target;pending_preview=1;preview_wait=0;
        func_8002D4C4(0x57);
    }
    if(pending_preview && ((pressed&1) || (!direction && ++preview_wait>=3))) {
        int resident=racer_select_catalog_pilot(racer_catalog_cursor,player);
        if(resident<0) return;
        pending_preview=preview_wait=0;
        racer_pilot_cursor=0;
        *(int *)(racer_roster_ref_8011A240+0x34)=0;
        *(int *)(racer_roster_ref_8011A240+0x3C)=0;
        racer_roster_ref_800A23A4=-1;
        func_800519C0(resident,-1,0,255);
    }
}
void racer_render_selection_ui(void) {
    if(!racer_selection_ui_owns_screen()) return;
    int count=racer_catalog_size;if(count<1 || count>RACER_CATALOG_CAPACITY) return;
    float left=racer_ui_left(),width=racer_ui_right()-left;
    float x=left+width*0.02f,w=width*0.49f;
    char line[256],name[256];
    int player=racer_hangar[0x6F]==1 ? 1 : 0;
    if(racer_hangar[0x70]==2)
        racer_format(line,sizeof(line),"PLAYER %d  SELECT RACER   %d / %d",player+1,racer_catalog_cursor+1,count);
    else racer_format(line,sizeof(line),"SELECT YOUR RACER   %d / %d",racer_catalog_cursor+1,count);
    racer_native_title(0x101,line,x,17,width*.96f,10);
    int selected=racer_catalog_cursor;if(selected<0 || selected>=count) return;
    int pilot=racer_catalog_ids[selected];
    racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[pilot][5],(char *)racer_catalog_info[pilot][6]);
    racer_native_rect(0x3A8,x,22,width*.96f,28,RACER_UI_HEADER);
    float heading_width=width*.96f,heading_size=7.3f;
    float heading_measure=racer_measure_text(name,heading_size,0);
    if(heading_measure<=heading_width) racer_native_centered_text(0x3A0,name,x,37,heading_width,heading_size,RACER_UI_GOLD);
    else {
        heading_size=5.5f;
        heading_measure=racer_measure_text(name,heading_size,0);
        if(heading_measure>heading_width*2.8f) heading_size*=heading_width*2.8f/heading_measure;
        racer_native_wrap(0x3A0,name,x,29,heading_width,heading_size,3,RACER_UI_GOLD);
    }
    racer_native_preview_frame(0x390);
    int cols=columns(),rows=(count+cols-1)/cols,visible_rows=VISIBLE_ROWS;
    visible_first_row();float gap=4,cell=(w-gap*(cols-1))/cols;
    RacerUiRows grid=racer_ui_rows(56,226,VISIBLE_ROWS,4);
    for(int i=first_row*cols;i<count && i<(first_row+visible_rows)*cols;++i) {
        int pilot=racer_catalog_ids[i];
        float cx=x+(i%cols)*(cell+gap),cy=grid.top+(i/cols-first_row)*grid.step;
        int selected=i==racer_catalog_cursor;
        racer_native_rect(0x10000+i*8,cx,cy,cell,grid.height,selected ? RACER_UI_HIGHLIGHT : RACER_UI_PANEL);
        racer_native_rect(0x10001+i*8,cx,cy,selected ? 1.5f : .5f,grid.height,selected ? RACER_UI_GOLD : RACER_UI_BORDER);
        racer_native_portrait(0x20000+i,portraits[pilot],cx+4,cy+(grid.height-13.5f)*.5f,13.5f,13.5f);
        racer_plain_name(name,sizeof(name),(char *)racer_catalog_info[pilot][5],(char *)racer_catalog_info[pilot][6]);
        int lines=card_name(line,name,cell-22,pilot<25);
        racer_native_wrap(0x10002+i*8,line,cx+20,cy+(lines==3 ? 4.5f:6.5f),cell-22,
            lines==3 ? 3.5f:4.8f,lines,selected ? RACER_UI_GOLD : RACER_UI_INK);
    }
    if(rows>visible_rows) {
        float track=170,thumb=track*visible_rows/rows;if(thumb<8) thumb=8;
        racer_native_rect(0x108,x+w+1,56,1.5f,track,0x343D2CFFu);
        racer_native_rect(0x109,x+w+1,56+(track-thumb)*first_row/(rows-visible_rows),1.5f,thumb,RACER_UI_GOLD);
    }
    if(rows>visible_rows) {
        racer_format(line,sizeof(line),"%d-%d / %d",first_row*cols+1,
            (first_row+visible_rows)*cols<count ? (first_row+visible_rows)*cols:count,count);
        racer_native_shadow_text(0x103,line,x,53,w,3.5f,RACER_UI_MUTED);
    }
    float installed[15];
    func_80032F2C(installed,racer_catalog_stats[pilot],racer_profiles[player].upgrades,racer_profiles[player].condition);
    int speed_class=racer_multiplayer_class();
    if(speed_class>=0)racer_class_specifications((unsigned int)speed_class,installed);
    x=left+width*.53f;w=width*.45f;
    racer_native_panel(0x300,x,99,w,127,0);
    static const unsigned char fields[7]={0,1,3,4,5,9,11};
    int advanced=recomp_get_racer_option(RACER_OPTION_ADVANCED_SPECS)!=0;
    int n=advanced ? 15 : 7;
    for(int i=0;i<n;++i) {
        int field=advanced ? i : fields[i];
        if(advanced) {
            float cell=(w-16)*.5f,cx=x+4+(i/8)*(cell+8),y=106+(i%8)*15.5f;
            unsigned int key=0x3100+i*16;
            racer_native_text(key+8,racer_stat_name(field),cx,y,cell,4.3f,RACER_UI_INK);
            racer_native_stat_bar(key,field,installed[field],cx,y+6,cell,4.1f);
        } else {
            RacerUiRows stats=racer_ui_rows(105,222,7,4);
            racer_native_stat(0x3100+i*16,field,installed[field],x+4,stats.top+i*stats.step+8,w-8,5.5f);
        }
    }
    racer_native_footer(0x380,player,"Select","Back",left+width*.02f,236,width*.96f,RACER_NAV_GRID);
}
