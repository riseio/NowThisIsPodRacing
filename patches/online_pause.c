#include "gameplay.h"
#include "online_game.h"
#include "native_ui.h"
#include "online_connection.h"
#include "format.h"
int func_80053220(int);
void *func_8003F714(unsigned int,int);
void func_80007A80(void);
unsigned int racer_online_one_way_us(void);
void racer_online_pause_ended(void);
int recomp_racer_network_command(unsigned int,unsigned int);
extern unsigned char *racer_judge;
static int opened,cursor,confirm;
static unsigned int opened_frame;
enum {RESUME_COUNTDOWN_MS=3000,OWNER_GRACE_MS=2000};
static unsigned int shared_paused,shared_owner,resume_deadline,owner_missing_since,audio_stopped,was_frozen;
int racer_online_pause_open(void){return opened;}
static int pause_host(void){return (racer_online_status.flags&4)!=0;}
static int pause_own_racer(void){
    unsigned int slot=racer_online_status.slot;
    return slot<12 && (racer_online_configuration.human_mask&(1u<<slot))!=0;
}
static unsigned char *pause_live_judge(void){
    if(!racer_hangar || *(unsigned int *)(racer_hangar+8)!=3)return 0;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge || judge!=racer_judge || (*(unsigned short *)(judge+6)&0x1000))return 0;
    return judge;
}
static int pause_allowed(void){
    unsigned char *judge=pause_live_judge();
    return racer_online_active() && racer_online_phase==RACER_ONLINE_RACING && !racer_online_restarting() &&
        judge && (*(unsigned int *)(judge+8)&15)==1;
}
int racer_online_frozen(void){
    if(!shared_paused || !pause_allowed())return 0;
    return !resume_deadline || (int)(racer_online_now-resume_deadline)<0;
}
unsigned int racer_online_paused_by(void){return shared_paused?shared_owner:~0u;}
void racer_online_pause_reset(void){shared_paused=shared_owner=resume_deadline=owner_missing_since=0;}
void racer_online_pause_word(unsigned int *word){
    unsigned int value=0;
    if(shared_paused && pause_allowed()){
        value=RACER_NET_PAUSED|(shared_owner<<RACER_NET_PAUSE_OWNER_SHIFT);
        if(resume_deadline){
            int remaining=(int)(resume_deadline-racer_online_now);
            unsigned int hundredths=remaining>0?((unsigned int)remaining+9)/10:1;
            if(hundredths>0xFFFF)hundredths=0xFFFF;
            value|=hundredths<<RACER_NET_PAUSE_RESUME_SHIFT;
        }
    }
    *word=value;
}
static void pause_open_menu(void){opened=1;cursor=confirm=0;opened_frame=racer_graphics_frame_number;}
void racer_online_pause_received(unsigned int word){
    if(pause_host())return;
    unsigned int paused=(word&RACER_NET_PAUSED)!=0;
    if(paused && !shared_paused)pause_open_menu();
    shared_paused=paused;shared_owner=paused?(word>>RACER_NET_PAUSE_OWNER_SHIFT)&0xFF:0;
    unsigned int hundredths=word>>RACER_NET_PAUSE_RESUME_SHIFT;
    resume_deadline=0;
    if(paused && hundredths){
        unsigned int remaining=hundredths*10,transit=racer_online_one_way_us()/1000u;
        remaining=remaining>transit?remaining-transit:1;
        resume_deadline=racer_online_now+remaining;if(!resume_deadline)resume_deadline=1;
    }
}
static void host_pause(unsigned int slot){
    if(shared_paused || !pause_allowed() || slot>=12 || !(racer_online_configuration.human_mask&(1u<<slot)) ||
       (racer_online_dnf_mask&(1u<<slot)))return;
    shared_paused=1;shared_owner=slot;resume_deadline=owner_missing_since=0;pause_open_menu();
}
static void host_resume(unsigned int slot){
    if(!shared_paused || resume_deadline || (slot!=shared_owner && slot!=0))return;
    resume_deadline=racer_online_now+RESUME_COUNTDOWN_MS;if(!resume_deadline)resume_deadline=1;
}
void racer_online_pause_request(unsigned int sender,const RacerNetMessageView *message){
    if(!pause_host() || message->size!=4)return;
    if(racer_net_word(message->payload))host_pause(sender);else host_resume(sender);
}
static void pause_send_request(unsigned int pause){
    if(pause_host()){if(pause)host_pause(0);else host_resume(0);return;}
    unsigned char word[4];racer_net_put_word(word,pause);
    racer_online_send(RACER_NET_PAUSE,0,word,sizeof(word),1);
}
static int pause_can_resume(void){
    return shared_paused && !resume_deadline && (pause_host() || racer_online_status.slot==shared_owner);
}
static void pause_service(void){
    if(shared_paused && !pause_allowed())racer_online_pause_reset();
    if(pause_host() && shared_paused){
        if(resume_deadline && (int)(racer_online_now-resume_deadline)>=0)racer_online_pause_reset();
        else if(!resume_deadline && shared_owner){
            int present=0;
            for(unsigned int i=0;i<racer_online_status.count && i<28;++i)
                if(racer_online_status.member[i].slot==shared_owner && (racer_online_status.member[i].flags&2))present=1;
            if(present)owner_missing_since=0;
            else if(!owner_missing_since){owner_missing_since=racer_online_now;if(!owner_missing_since)owner_missing_since=1;}
            else if((int)(racer_online_now-owner_missing_since)>=OWNER_GRACE_MS)host_resume(0);
        }
    }
    int frozen=racer_online_frozen();
    static int prior_frozen;
    if(prior_frozen && !frozen) racer_online_pause_ended();
    prior_frozen=frozen;
    if(frozen && !audio_stopped){func_80007A80();audio_stopped=1;}
    if(!frozen)audio_stopped=0;
    if(was_frozen && !shared_paused && !confirm)opened=0;
    was_frozen=shared_paused;
}

int racer_native_pause_pressed(void);
RECOMP_PATCH int func_8005B764(void) {
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge){opened=0;return 0;}
    int pressed=racer_native_pause_pressed();
    if(!racer_online_active()) return pressed;
    if(pressed && !recomp_get_input_blocked() && !racer_online_restarting()) {
        if(!shared_paused && pause_own_racer() && pause_allowed()){pause_send_request(1);pause_open_menu();}
        else if(opened){opened=0;cursor=confirm=0;}
        else pause_open_menu();
    }
    return 0;
}
static int pause_item_count(void){return confirm?2:pause_host()?5:2;}
static int pause_restart_available(void){
    return pause_host() && !racer_online_restarting() && racer_online_racers_present() &&
        (racer_online_phase==RACER_ONLINE_COUNTDOWN || racer_online_phase==RACER_ONLINE_RACING) && pause_live_judge();
}
void racer_update_online_pause(void) {
    pause_service();
    if(!opened)return;
    if(!racer_online_active() || racer_online_phase>=RACER_ONLINE_FINISHED || racer_online_restarting()){opened=confirm=0;return;}
    if(recomp_get_input_blocked() || opened_frame==racer_graphics_frame_number)return;
    int is_host=pause_host();
    unsigned int pressed=racer_menu_buttons_pressed[0] | (unsigned int)func_80053220(0x3C003);
    int count=pause_item_count();
    if((pressed&RACER_MENU_UP) && cursor>0)--cursor;
    if((pressed&RACER_MENU_DOWN) && cursor+1<count)++cursor;
    if((pressed&3)==2) {
        if(confirm){confirm=0;cursor=0;}
        else {
            if(shared_paused && pause_can_resume())pause_send_request(0);
            opened=0;
        }
        return;
    }
    if((pressed&3)!=1)return;
    if(confirm) {
        if(!cursor){confirm=cursor=0;return;}
        int action=confirm;opened=confirm=0;
        if(action==1) {
            racer_online_pause_reset();
            racer_online_send(RACER_NET_LEAVE,-1,0,0,1);
            racer_online_phase=RACER_ONLINE_SETUP;recomp_racer_network_command(2,0);
        } else if(action==3) racer_online_request_restart();
        else racer_online_leave_game();
        return;
    }
    if(!cursor){
        if(pause_can_resume())pause_send_request(0);
        opened=0;return;
    }
    if(is_host){
        if(cursor==1){if(pause_restart_available()){confirm=3;cursor=0;}return;}
        if(cursor==2){racer_online_copy_invite();return;}
        confirm=cursor==3?1:2;cursor=0;return;
    }
    confirm=2;cursor=0;
}
static const char *pause_owner_name(void){
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i)
        if(racer_online_configuration.racer[i].slot==shared_owner)return racer_online_configuration.racer[i].name;
    return "A racer";
}
static void pause_status_line(char *line,unsigned int capacity){
    if(!shared_paused){line[0]=0;return;}
    if(resume_deadline){
        int remaining=(int)(resume_deadline-racer_online_now);
        racer_format(line,capacity,"Resuming in %u",remaining>0?((unsigned int)remaining+999)/1000:0u);
    } else if(racer_online_status.slot==shared_owner)racer_format(line,capacity,"You paused the race");
    else racer_format(line,capacity,"Paused by %s",pause_owner_name());
}
void racer_render_online_pause(void) {
    if(recomp_get_input_blocked() || !racer_online_active() || racer_online_restarting())return;
    float left=racer_ui_left(),full=racer_ui_right()-left;
    char line[96];pause_status_line(line,sizeof(line));
    if(!opened) {
        if(!shared_paused || !pause_allowed())return;
        float w=full*.6f;if(w>220)w=220;float x=left+(full-w)*.5f;
        racer_native_dialog(0xE060,x,92,w,resume_deadline?40:52,resume_deadline?"GET READY":"RACE PAUSED");
        racer_native_centered_text(0xE068,line,x,resume_deadline?120:116,w,5.5f,resume_deadline?RACER_UI_GOLD:RACER_UI_INK);
        if(!resume_deadline)racer_native_centered_text(0xE069,"Press Start for options",x,132,w,4.5f,RACER_UI_MUTED);
        return;
    }
    int is_host=pause_host();
    float w=full*.65f;
    if(w>240)w=240;float x=left+(full-w)*.5f;
    int count=pause_item_count();
    const char *title=confirm==1?"RETURN TO LOBBY?":confirm==2?is_host?"CLOSE LOBBY?":"LEAVE GAME?":
        confirm==3?"RESTART RACE?":shared_paused?"RACE PAUSED":"ONLINE RACE";
    racer_native_dialog(0xE000,x,57,w,confirm?116:is_host?130:82,title);
    if(confirm) {
        const char *text=confirm==1?"The current round will not be scored.":confirm==3?
            "Everyone restarts from the grid. This attempt is not scored.":is_host?"All players will be disconnected.":
            racer_online_status.slot>=12?"Stop watching this race.":"An unfinished race counts as DNF.";
        racer_native_wrap(0xE010,text,x+8,88,w-16,5.3f,3,RACER_UI_MUTED);
    } else if(shared_paused)
        racer_native_centered_text(0xE010,line,x+8,86,w-16,5.3f,resume_deadline?RACER_UI_GOLD:RACER_UI_INK);
    else racer_native_text(0xE010,"The race continues while this menu is open.",x+8,86,w-16,4.8f,RACER_UI_MUTED);
    for(int i=0;i<count;++i) {
        const char *label;int enabled=1;
        if(confirm)label=i?confirm==1?"Return to lobby":confirm==3?"Restart race":is_host?"Close lobby":"Leave game":"Cancel";
        else if(!i)label=racer_online_status.slot>=12?"Resume watching":shared_paused && !pause_can_resume()?"Close menu":"Resume race";
        else if(is_host){
            label=i==1?"Restart race":i==2?"Copy join link":i==3?"Return to lobby":"Close lobby";
            if(i==1)enabled=pause_restart_available();
        } else label="Leave game";
        float y=confirm?133+i*23:104+i*17;
        if(i==cursor)racer_native_rect(0xE020+i*4,x+4,y-9,w-8,16,RACER_UI_HIGHLIGHT);
        racer_native_text(0xE021+i*4,label,x+9,y+2,w-18,6,!enabled?RACER_UI_DISABLED:i==cursor?RACER_UI_GOLD:RACER_UI_INK);
    }
    int select_enabled=confirm || !is_host || cursor!=1 || pause_restart_available();
    racer_native_footer_state(0xE040,0,"Select",confirm?"Cancel":shared_paused && !pause_can_resume()?"Close":"Resume",
        left+full*.02f,236,full*.96f,select_enabled,RACER_NAV_VERTICAL);
    int remaining=racer_online_finish_remaining(racer_judge);
    if(remaining>=0) {
        char countdown[64];racer_format(countdown,sizeof(countdown),"Race ends in %u:%02u",(unsigned int)remaining/60,(unsigned int)remaining%60);
        racer_native_centered_text(0xE052,countdown,x,201,w,5,RACER_UI_GOLD);
    }
    if(racer_online_invite_copied())racer_native_centered_text(0xE050,"Join link copied",x,212,w,5,RACER_UI_ACCENT);
    else if(racer_online_error[0])racer_native_wrap(0xE051,racer_online_error,x,212,w,4.7f,2,RACER_UI_WORSE);
}
