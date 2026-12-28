#include "native_ui.h"
#include "profile_names.h"
#include "hooks.h"

extern RacerProfile racer_saved_profiles[4];
extern int racer_pod_profile_slot,racer_initials_position;
extern int racer_profile_delete_choice;
extern unsigned char racer_profile_delete_confirmation;
extern int racer_roster_ref_800D73A4;
extern unsigned char racer_roster_ref_8011A240[];
int func_8002DCF4(void);
extern int racer_roster_ref_800A4BDC;
void racer_enter_menu_state(void *hang,int state);
void racer_droid_scene_leaving(RacerRegisters *h) {
    (void)h;
    if(racer_roster_ref_800A4BDC==-1) for(int i=0;i<4;++i) racer_menu_buttons_pressed[i]&=~1u;
}
void racer_droid_scene_finished(void *hang,int state) {
    if(racer_roster_ref_800A4BDC!=-1) racer_enter_menu_state(hang,state);
}
static int delete_offered;
void racer_begin_profile_page(void) {delete_offered=0;}
void racer_offer_profile_delete(RacerRegisters *h) {(void)h;delete_offered=1;}
int racer_profile_delete_available(void) {
    return delete_offered && racer_hangar && *(int *)(racer_hangar+8)==9 &&
        *(int *)(racer_hangar+0x10)==0 && racer_hangar[0x70]==1;
}
int racer_profile_ui_hides_text(int x,int y) {
    if(!racer_hangar)return 0;
    int state=*(int *)(racer_hangar+8),phase=*(int *)(racer_hangar+0x10);
    if(state==9 && (phase==0 || phase==3))return
        (x==240 && y>=150 && y<=190) || (x==155 && y==130) ||
        (x==160 && (y==25 || y==42 || y==55 || y==56 || y==75 || y==160 || y==185));
    return state==2 && ((x==155 && y==130) || (x==160 && (y==25 || y==55)));
}
void racer_render_profile_names(void) {
    if(!racer_hangar)return;
    int state=*(int *)(racer_hangar+8),phase=*(int *)(racer_hangar+0x10);
    float left=racer_ui_left(),width=racer_ui_right()-left;
    if(state==9 && phase==0) {
        char title[40];
        if(racer_hangar[0x70]>=2)racer_format(title,sizeof(title),"PLAYER %d  SELECT PROFILE",racer_hangar[0x6F]+1);
        else racer_format(title,sizeof(title),"SELECT PLAYER");
        racer_native_title(0x7400,title,left+width*.02f,17,width*.96f,10);
        racer_native_preview_frame(0x7410);
        float x=left+width*.52f,w=width*.46f;
        RacerUiRows rows=racer_ui_rows(56,226,5,6);
        for(unsigned int i=0;i<5;++i) {
            unsigned int key=0x7420+i*16;float y=rows.top+i*rows.step;
            int selected=(int)i==racer_pod_profile_slot;
            racer_native_rect(key,x,y,w,rows.height,selected?RACER_UI_HIGHLIGHT:RACER_UI_PANEL);
            racer_native_rect(key+1,x,y,selected?1.5f:.5f,rows.height,selected?RACER_UI_GOLD:RACER_UI_BORDER);
            const char *name=i==4?"PRACTICE":racer_saved_profile_name(i);
            racer_native_text(key+2,name[0]?name:"EMPTY",x+6,y+rows.height*.5f+3,w-12,7,selected?RACER_UI_GOLD:RACER_UI_INK);
        }
    } else if(state==9 && phase==3) {
        char question[80];
        if((unsigned int)racer_pod_profile_slot<4)
            racer_format(question,sizeof(question),"DELETE PLAYER %s?",racer_saved_profile_name(racer_pod_profile_slot));
        else racer_format(question,sizeof(question),"DELETE ALL SAVED DATA?");
        float x=left+width*.10f,w=width*.80f;
        racer_native_dialog(0x74A0,x,43,w,127,0);
        racer_native_centered_text(0x74B0,question,x+7,65,w-14,6.5f,RACER_UI_GOLD);
        racer_native_centered_text(0x74B1,racer_profile_delete_confirmation ?
            "FINAL CONFIRMATION - SAVED PROGRESS WILL BE LOST":"Choose Delete to continue, or Cancel to keep it.",
            x+7,80,w-14,4.5f,RACER_UI_MUTED);
        for(unsigned int choice=0;choice<2;++choice) {
            unsigned int key=0x74C0+choice*16;float y=91+(1-choice)*34;
            int selected=racer_profile_delete_choice==(int)choice;
            const char *action=choice ? (racer_profile_delete_confirmation ? "Delete permanently":"Delete player"):"Cancel";
            if(choice && racer_pod_profile_slot==4 && !racer_profile_delete_confirmation) action="Delete all saved data";
            racer_native_rect(key,x+8,y,w-16,26,selected?RACER_UI_HIGHLIGHT:RACER_UI_PANEL);
            racer_native_rect(key+1,x+8,y,1.5f,26,selected?RACER_UI_GOLD:RACER_UI_BORDER);
            racer_native_centered_text(key+2,action,x+12,y+17,w-24,6,selected?RACER_UI_GOLD:RACER_UI_INK);
        }
    } else if(state==2) {
        char title[40];
        if(racer_hangar[0x70]>=2)racer_format(title,sizeof(title),"ENTER PLAYER %d NAME",racer_hangar[0x6F]+1);
        else racer_format(title,sizeof(title),"ENTER PROFILE NAME");
        racer_native_title(0x7500,title,left+width*.02f,21,width*.96f,10);
        float x=left+width*.10f,w=width*.80f;
        racer_native_rect(0x7510,x,119,w,31,RACER_UI_PANEL);
        unsigned int player=racer_hangar[0x6F]==1?1:0;
        const char *name=racer_initials_position<0?racer_live_profile_name(player):racer_profile_name_input;
        racer_native_centered_text(0x7520,name[0]?name:"_",x+5,138,w-10,9,RACER_UI_GOLD);
        char count[32];int entered=racer_initials_position+1;if(entered<0)entered=0;if(entered>16)entered=16;
        racer_format(count,sizeof(count),"%d / 16",entered);
        racer_native_centered_text(0x7530,count,x,163,w,4.8f,RACER_UI_MUTED);
    }
}
