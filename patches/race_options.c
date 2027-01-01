#include "native_ui.h"
#include "race_settings.h"
#include "hooks.h"

#define I(p,o) (*(int *)((p)+(o)))
extern int racer_roster_ref_800A4BBC,racer_options_accepted,racer_course_dialog_active;
extern unsigned char racer_roster_ref_800A2578,racer_roster_ref_800A257C;
extern unsigned int racer_menu_buttons_held[4];
extern double racer_frame_delta_seconds;
void racer_native_race_options(unsigned char *);
void racer_prepare_tournament_options(void);
static int cursor,editor,settings_cursor;
static unsigned int track_time=RACER_TRACK_TIME_RANDOM;
static int track_time_changed;
static unsigned int held;
static float repeat;
static RacerRaceSettings settings;
static int option_enabled(int index) {
    return (!racer_hangar[0x6D] || (index!=1 && index!=2 && index!=4)) && (index!=2 || racer_hangar[0x70]>=2 || settings.difficulty!=3);
}

int racer_race_options_owns_screen(void) {
    return racer_hangar && I(racer_hangar,8)==13 && !racer_hangar[0x6C];
}
static unsigned int buttons(void) {
    unsigned int pressed=racer_menu_buttons_pressed[0];
    unsigned int direction=racer_menu_buttons_held[0]&(RACER_MENU_UP|RACER_MENU_DOWN|RACER_MENU_LEFT|RACER_MENU_RIGHT);
    if(direction!=held) {held=direction;repeat=.35f;}
    else if(direction) {repeat-=(float)racer_frame_delta_seconds;if(repeat<=0) {pressed|=direction;repeat=.08f;}}
    return pressed;
}
static void begin_setup(unsigned char *hang) {
    cursor=editor=settings_cursor=0;held=0;repeat=0;
    racer_get_local_race_settings(&settings);
    track_time=racer_track_time_for_settings(&settings);track_time_changed=0;
    settings.day_seconds=0;racer_set_local_race_settings(&settings);
    hang[0x8F]=(unsigned char)(settings.native_speed+1);
}
static unsigned int cycle(unsigned int value,int step,unsigned int low,unsigned int high) {
    if(step<0) return value<=low ? high:value-1;
    return value>=high ? low:value+1;
}
static void apply_track_time(void) {
    racer_apply_track_time(&settings,track_time,recomp_get_racer_option(RACER_OPTION_LOCAL_MINUTE));
}
static void change_row(unsigned char *hang,int step) {
    int split=hang[0x70]>=2;
    if(!option_enabled(cursor)) return;
    if(cursor==0) hang[0x8E]=(unsigned char)cycle(hang[0x8E],step,1,5);
    else if(cursor==1) {
        unsigned char *count=split?&racer_roster_ref_800A257C:&racer_roster_ref_800A2578;
        *count=(unsigned char)cycle(*count,step,split?2:1,12);
    } else if(cursor==2) {
        hang[0x8F]=(unsigned char)cycle(hang[0x8F],step,1,3);settings.native_speed=hang[0x8F]-1;
    } else if(cursor==3) hang[0x6E]=!hang[0x6E];
    else if(cursor==4 && !split) {editor=1;settings_cursor=0;held=0;}
    else if(cursor==5) {
        track_time=racer_next_track_time(track_time,step);track_time_changed=1;
        apply_track_time();racer_set_local_race_settings(&settings);
    }
}
int racer_race_options_extended(RacerRegisters *h) {
    return !((unsigned char *)h->r[REG_S5])[0x6C];
}
int racer_race_options_input(RacerRegisters *h) {
    unsigned char *hang=(unsigned char *)h->r[REG_S5];
    if(hang[0x6C]) return 0;
    if(racer_course_dialog_active || recomp_get_input_blocked()) return 1;
    if(hang[0x8E]<1 || hang[0x8E]>5) hang[0x8E]=3;
    if(hang[0x8F]<1 || hang[0x8F]>3) hang[0x8F]=2;
    unsigned int pressed=buttons();
    if(editor) {
        if(racer_update_race_settings_menu(&settings,&settings_cursor,pressed,0,editor-1)) {
            cursor=editor==2?5:4;editor=0;held=0;hang[0x8F]=(unsigned char)(settings.native_speed+1);
        }
        return 1;
    }
    int up=(pressed&RACER_MENU_UP)!=0;
    if(up) {if(cursor>0) --cursor;}
    else if((pressed&RACER_MENU_DOWN) && cursor<6) ++cursor;
    if(hang[0x70]>=2 && cursor==4) cursor=up?3:5;
    if((pressed&3)==2) return 0;
    int accept=(pressed&3)==1;
    if(accept && cursor==6) {
        if(track_time_changed || track_time==RACER_TRACK_TIME_REAL) apply_track_time();
        racer_set_local_race_settings(&settings);
        return 0;
    }
    if(pressed&RACER_MENU_LEFT) change_row(hang,-1);
    else if(accept || (pressed&RACER_MENU_RIGHT)) change_row(hang,1);
    return 1;
}
RECOMP_PATCH void func_80025148(unsigned char *hang) {
    int tournament=hang[0x6C];
    if(tournament) editor=0;
    else if(racer_roster_ref_800A4BBC) begin_setup(hang);
    racer_native_race_options(hang);
    if(tournament) racer_prepare_tournament_options();
}
void racer_render_race_options(void) {
    if(!racer_race_options_owns_screen() || racer_options_accepted) return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.04f,w=width*.92f;
    racer_native_title(0x720000,editor==1?"OPPONENT DIFFICULTY":editor==2?"TIME OF DAY":"TRACK SETUP",x,20,w,9);
    if(editor) racer_render_race_settings_menu(&settings,settings_cursor,0,editor-1,0x720100+(unsigned int)editor*0x1000,x,36,w);
    else {
        static const char *const labels[]={"Laps","Racers","AI speed","Mirror","Opponent setup","Time of day","Start race"};
        racer_native_panel(0x720010,x,36,w,170,0);
        for(int i=0;i<7;++i) {
            int split=racer_hangar[0x70]>=2;if(split && i==4)continue;
            int row=split && i>4?i-1:i;float top=44+row*(split?27:22);char value[64];value[0]=0;
            if(i==0) racer_format(value,sizeof(value),"%u",racer_hangar[0x8E]);
            else if(i==1) racer_format(value,sizeof(value),"%u",racer_hangar[0x6D]?1:racer_hangar[0x70]>=2?racer_roster_ref_800A257C:racer_roster_ref_800A2578);
            else if(i==2) racer_format(value,sizeof(value),"%s",racer_hangar[0x70]>=2?racer_speed_class_name(settings.native_speed):settings.difficulty==3?"Custom Level":racer_hangar[0x8F]==1?"Slow":racer_hangar[0x8F]==3?"Fast":"Average");
            else if(i==3) racer_format(value,sizeof(value),"%s",racer_hangar[0x6E]?"Mirror":"Normal");
            else if(i==4) racer_format(value,sizeof(value),"%s",racer_difficulty_name(settings.difficulty));
            else if(i==5) {
                unsigned int minute=settings.start_minute%1440;
                if(!track_time_changed && track_time!=RACER_TRACK_TIME_REAL && minute!=0 && minute!=540 && minute!=720 && minute!=1020)
                    racer_format(value,sizeof(value),"%02u:%02u",minute/60,minute%60);
                else racer_format(value,sizeof(value),"%s",racer_track_time_name(track_time));
            }
            int enabled=option_enabled(i);
            unsigned int color=!enabled?RACER_UI_DISABLED:cursor==i?RACER_UI_GOLD:RACER_UI_INK;
            if(cursor==i) racer_native_rect(0x720020+i*4,x+3,top,w-6,20,RACER_UI_HIGHLIGHT);
            racer_native_text(0x720021+i*4,i==2 && split?"Speed class":labels[i],x+8,top+13,w*.61f-12,7,color);
            racer_native_value(0x720022+i*4,value,x+w*.64f,top+13,w*.32f,6.5f,color);
        }
    }
    int enabled=editor ? racer_race_settings_editable(&settings,settings_cursor,0,editor-1):option_enabled(cursor);
    int adjustable=editor ? racer_race_settings_adjustable(&settings,settings_cursor,0,editor-1):enabled && cursor<6;
    const char *action=!enabled ? 0:editor ? racer_race_settings_action(settings_cursor,0,editor-1):cursor==6?"Start race":cursor==4?"Open":"Change";
    racer_native_footer(0x720080,0,action,editor?"Done":"Courses",x,236,w,adjustable ? RACER_NAV_GRID:RACER_NAV_VERTICAL);
}
