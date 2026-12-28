#include "native_ui.h"
#include "championship.h"
#include "online_game.h"
#include "race_settings.h"
#include "online_connection.h"
#include "ui_geometry.h"

static unsigned char *hint_owner;
static int hint_state,hint_phase;
static unsigned int hint_frame;
int func_8002F054(void);
int func_8003F7B8(unsigned int);
extern int racer_pause_player;
extern int racer_initials_position;
extern int racer_pod_profile_slot;
int racer_profile_delete_available(void);

RECOMP_PATCH void func_8002B574(unsigned char *hang) {
    hint_owner=hang;hint_state=*(int *)(hang+8);hint_phase=*(int *)(hang+0x10);
    hint_frame=racer_graphics_frame_number;
}

static void paired_binding(int player,unsigned int first,unsigned int second,char *out,unsigned int capacity) {
    static char a[128],b[128];racer_prompt_label(player,first,a,sizeof(a));racer_prompt_label(player,second,b,sizeof(b));
    racer_format(out,capacity,"%s / %s",a,b);
}

void racer_render_cinematic_prompt(void) {
    void *func_8003F714(unsigned int,int);
    extern int racer_roster_ref_800A5998,racer_roster_ref_800A59A0;
    if(!racer_hangar || *(int *)(racer_hangar+8)!=3 || racer_online_active())return;
    if(racer_roster_ref_800A5998 && !racer_roster_ref_800A59A0)return;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge || (*(unsigned int *)(judge+4)&0x1000))return;
    unsigned int phase=*(unsigned int *)(judge+8)&15;
    if(phase!=4 && phase!=5)return;
    if(recomp_get_input_blocked())return;
    Gfx **g=&racer_gfx_cursor;racer_reserve_graphics(*g,24);
    gEXPushScissor((*g)++);gEXPushOtherMode((*g)++);gEXPushPrimColor((*g)++);
    gEXSetScissorAlign((*g)++,G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE,0,0,0,0,-4096,-4096,4095,4095);
    gEXSetScissor((*g)++,0,G_EX_ORIGIN_LEFT,G_EX_ORIGIN_RIGHT,0,0,0,racer_video_dimensions[1]);
    racer_gbi(g,0xE7000000,0);racer_gbi(g,0xE200001C,0x00404240);
    racer_ui_alignment(G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE);racer_ui_stretch(0);
    racer_ui_full_canvas(1);racer_begin_outline_text(g);
    static char accept[272];paired_binding(0,0,3,accept,sizeof(accept));
    RacerMenuPrompt prompt={accept,"Skip intro",RACER_UI_GOLD};
    float left=racer_ui_left(),width=racer_ui_right()-left;
    racer_native_prompt_row(0x6050,&prompt,1,left+width*.02f,236,width*.96f,5.5f);
    racer_end_outline_text(g);racer_ui_widget(0,0);racer_ui_full_canvas(0);
    gEXPopPrimColor((*g)++);gEXPopOtherMode((*g)++);gEXPopScissor((*g)++);
}

void racer_prompt_navigation(int player,RacerMenuNavigation navigation,char *out,unsigned int capacity) {
    if(navigation==RACER_NAV_VERTICAL) paired_binding(player,4,5,out,capacity);
    else if(navigation==RACER_NAV_HORIZONTAL) paired_binding(player,6,7,out,capacity);
    else if(navigation==RACER_NAV_NONE) {if(capacity) out[0]=0;}
    else racer_prompt_label(player,RACER_PROMPT_DIRECTIONS,out,capacity);
}

unsigned int racer_camera_prompts(int player,RacerMenuPrompt *prompts,char bindings[2][512]) {
    if(!racer_hangar || racer_multiplayer_connection_owns_screen()) return 0;
    int state=*(int *)(racer_hangar+8),phase=*(int *)(racer_hangar+0x10);
    int current=hint_owner==racer_hangar && hint_state==state && hint_phase==phase &&
        racer_graphics_frame_number-hint_frame<=1;
    if(current && state==9 && phase==0 && racer_profile_delete_available()) {
        racer_prompt_label(player,10,bindings[0],512);
        prompts[0]=(RacerMenuPrompt){bindings[0],racer_pod_profile_slot==4 ? "Delete all data":"Delete player",RACER_UI_INK};return 1;
    }
    int available=current && (*(unsigned int *)(racer_hangar+0x14)&4);
    if(!available || (state==3 && func_8003F7B8(0x54657374u)>0)) return 0;
    if(state==3 && phase==0) {
        static char hold[128],directions[320];racer_prompt_label(player,2,hold,sizeof(hold));
        racer_prompt_label(player,RACER_PROMPT_DIRECTIONS,directions,sizeof(directions));
        racer_format(bindings[0],512,"%s + %s",hold,directions);
        prompts[0]=(RacerMenuPrompt){bindings[0],"Look",RACER_UI_INK};return 1;
    }
    if(state==8 && phase==0) {
        paired_binding(player,10,11,bindings[0],512);
        paired_binding(player,12,13,bindings[1],512);
        prompts[0]=(RacerMenuPrompt){bindings[0],"Zoom",RACER_UI_INK};
        prompts[1]=(RacerMenuPrompt){bindings[1],"Subject",RACER_UI_INK};return 2;
    }
    return 0;
}

void racer_render_binding_prompts(void) {
    if(!racer_hangar || recomp_get_input_blocked() || racer_multiplayer_connection_owns_screen()) return;
    extern int racer_selection_ui_owns_screen(void),racer_shop_ui_owns_screen(void),racer_enhancement_ui_owns_screen(void),racer_track_ui_owns_screen(void);
    int state=*(int *)(racer_hangar+8);
    float left=racer_ui_left(),width=racer_ui_right()-left;
    if(state==3 && racer_online_active() && racer_online_status.slot>=12) {
        static char line[160];const char *name=racer_online_name(0);
        racer_format(line,sizeof(line),"SPECTATING  %s",name?name:"");
        racer_native_centered_text(0x6041,line,left+width*.29f,59,width*.42f,4.4f,RACER_UI_MUTED);
    }
    if(state==1 && !racer_multiplayer_main_owns_screen()) return;
    if(state==3 && func_8002F054()) {
        int player=(unsigned int)racer_pause_player<2 ? racer_pause_player:0;
        static char accept[128],settings[128],browse[272];
        racer_prompt_label(player,0,accept,sizeof(accept));racer_prompt_label(player,17,settings,sizeof(settings));
        paired_binding(player,4,5,browse,sizeof(browse));
        RacerMenuPrompt prompts[]={{accept,"Select",RACER_UI_GOLD},{settings,"Settings",RACER_UI_INK},{browse,"Browse",RACER_UI_INK}};
        racer_native_prompt_row(0x6020,prompts,3,left+width*.02f,236,width*.96f,5.5f);return;
    }
    if(state==3 && func_8003F7B8(0x54657374u)>0) {
        extern unsigned char *racer_judge;
        void *func_8003F714(unsigned int,int);
        int remaining=racer_online_finish_remaining(racer_judge);
        if(remaining>=0 && !racer_online_pause_open()) {
            static char line[64];racer_format(line,sizeof(line),"Race ends in %u:%02u",(unsigned int)remaining/60,(unsigned int)remaining%60);
            racer_native_centered_text(0x6042,line,left+width*.29f,69,width*.42f,5,RACER_UI_GOLD);
        }
        if(racer_judge && func_8003F714(0x4A646765u,0)==racer_judge && (*(unsigned int *)(racer_judge+8)&15)==2) {
            static char accept[272];paired_binding(0,0,3,accept,sizeof(accept));
            RacerMenuPrompt prompt={accept,"Results",RACER_UI_GOLD};
            racer_native_prompt_row(0x6030,&prompt,1,left+width*.02f,23,width*.96f,5.5f);
        }
        return;
    }
    int owns=racer_selection_ui_owns_screen() || racer_results_ui_owns_screen() || racer_shop_ui_owns_screen() || racer_enhancement_ui_owns_screen() ||
        racer_track_ui_owns_screen() || racer_championship_owns_screen() || racer_online_owns_screen() || racer_race_options_owns_screen();
    extern int racer_tournament_ui_owns_screen(void);
    owns|=racer_tournament_ui_owns_screen();
    if(owns || state<1 || state>18) return;
    int player=(state==2 || state==9) && racer_hangar[0x6F]==1 ? 1:0;
    if(state==3 && *(int *)(racer_hangar+0x10)==1) {
        extern int racer_native_options_cursor;
        static char accept[272],browse[272],adjust[272];
        paired_binding(player,0,1,accept,sizeof(accept));
        paired_binding(player,4,5,browse,sizeof(browse));
        paired_binding(player,6,7,adjust,sizeof(adjust));
        RacerMenuPrompt prompts[3]={{accept,"Return",RACER_UI_GOLD},{browse,"Browse",RACER_UI_INK}};
        unsigned int count=2;
        if((unsigned int)racer_native_options_cursor<5) prompts[count++]=(RacerMenuPrompt){adjust,"Adjust",RACER_UI_INK};
        racer_native_prompt_row(0x6000,prompts,count,left+width*.02f,236,width*.96f,5.5f);
        return;
    }
    if(state==3 && !(hint_owner==racer_hangar && hint_state==state &&
        racer_graphics_frame_number-hint_frame<=1 && (*(unsigned int *)(racer_hangar+0x14)&4))) return;
    if(state==5 || state==15 || state==16 || state==17) {
        static char accept[128],browse[272];racer_prompt_label(player,0,accept,sizeof(accept));
        RacerMenuPrompt prompts[2];unsigned int count=1;
        prompts[0]=(RacerMenuPrompt){accept,"Continue",RACER_UI_GOLD};
        if(state==5 && racer_hangar[0x71]>=5) {
            paired_binding(player,4,5,browse,sizeof(browse));
            prompts[count++]=(RacerMenuPrompt){browse,"Scroll",RACER_UI_INK};
        }
        racer_native_prompt_row(0x6000,prompts,count,left+width*.02f,236,width*.96f,5.5f);
    } else if(state==1) {
        extern int racer_multiplayer_quit_confirm_open(void);
        if(racer_multiplayer_quit_confirm_open())
            racer_native_footer(0x6000,player,"Quit game","Cancel",left+width*.02f,236,width*.96f,RACER_NAV_NONE);
        else racer_native_footer(0x6000,player,racer_multiplayer_main_can_accept() ? "Select":0,0,
            left+width*.02f,236,width*.96f,RACER_NAV_VERTICAL);
    } else if(state==2) {
        static char a[272],b[128],start[128],browse[512];
        racer_prompt_label(player,1,b,sizeof(b));
        racer_prompt_navigation(player,RACER_NAV_HORIZONTAL,browse,sizeof(browse));
        RacerMenuPrompt prompts[4];unsigned int count=0;
        if(racer_initials_position>=15) paired_binding(player,0,3,a,sizeof(a));
        else racer_prompt_label(player,0,a,sizeof(a));
        prompts[count++]=(RacerMenuPrompt){a,racer_initials_position>=15?"Done":"Enter",RACER_UI_GOLD};
        if(racer_initials_position>=0 && racer_initials_position<15) {
            racer_prompt_label(player,3,start,sizeof(start));
            prompts[count++]=(RacerMenuPrompt){start,"Done",RACER_UI_GOLD};
        }
        if(racer_initials_position>=0 || *(int *)(racer_hangar+0xC)==9)
            prompts[count++]=(RacerMenuPrompt){b,racer_initials_position>=0?"Delete letter":"Back",RACER_UI_INK};
        prompts[count++]=(RacerMenuPrompt){browse,"Browse",RACER_UI_INK};
        racer_native_prompt_row(0x6000,prompts,count,left+width*.02f,236,width*.96f,5.5f);
    } else if(state==9) {
        int phase=*(int *)(racer_hangar+0x10);
        if(phase==0 || phase==3) racer_native_footer(0x6000,player,"Select",phase==3 ? "Cancel":"Back",
            left+width*.02f,236,width*.96f,RACER_NAV_VERTICAL);
    } else if(state==3 || state==12 || state==13) {
        racer_native_footer(0x6000,player,"Select","Back",left+width*.02f,236,width*.96f,
            state==3 ? RACER_NAV_VERTICAL:RACER_NAV_GRID);
    }
}
