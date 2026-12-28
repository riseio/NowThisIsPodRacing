#include "racer.h"
#include "format.h"
#include "online_game.h"

void func_8003EC40(short x, short y, unsigned char red, unsigned char green,
    int blue, int alpha, const char *text);
extern const char racer_finish_lap_time_prefix[],racer_finish_total_time_prefix[];
int racer_native_digit_advance(unsigned int font);
extern unsigned char *racer_scores;
void racer_native_finish_summary(void *judge,void *score,void *pod);
void racer_hud_anchor_next_text_left(void);
static unsigned int summary_dnf,summary_completed,summary_clock;

void racer_finish_place_number(short x,short y,unsigned char red,unsigned char green,
        int blue,int alpha,const char *text) {
    if(summary_dnf)func_8003EC40(160,y,255,180,70,alpha,"~f0~c~sDNF");
    else func_8003EC40(x,y,red,green,blue,alpha,text);
}
void racer_finish_place_suffix(short x,short y,unsigned char red,unsigned char green,
        int blue,int alpha,const char *text) {
    if(!summary_dnf)func_8003EC40(x,y,red,green,blue,alpha,text);
}

RECOMP_PATCH void func_80059E54(void *judge,unsigned char *score,void *pod) {
    unsigned int old_dnf=summary_dnf,old_completed=summary_completed,old_clock=summary_clock;
    summary_dnf=summary_completed=summary_clock=0;
    if(racer_online_active() && racer_scores && score) {
        unsigned int offset=(unsigned int)score-(unsigned int)racer_scores;
        if(offset%0x88u==0 && offset/0x88u<racer_online_racers()) {
            int slot=racer_online_native_slot(offset/0x88u);
            if(slot>=0 && slot<12 && (racer_online_dnf_mask&(1u<<slot)) &&
               !(*(unsigned int *)(score+8)&2u)) {
                summary_dnf=1;summary_completed=*(unsigned int *)(score+0x78);
            }
        }
    }
    racer_native_finish_summary(judge,score,pod);
    summary_dnf=old_dnf;summary_completed=old_completed;summary_clock=old_clock;
}

static void draw_time(short x, short y, float seconds, unsigned char red,
        unsigned char green, unsigned char blue, unsigned char alpha, const char *prefix) {
    char text[128];
    const char *status=0;
    if(summary_dnf && prefix==racer_finish_total_time_prefix) {
        status="DNF";red=255;green=180;blue=70;
    } else if(summary_dnf && prefix==racer_finish_lap_time_prefix && summary_clock++>=summary_completed) {
        status="--";red=green=blue=144;
    }
    if(status) {
        racer_format(text,sizeof(text),"~f0~r~s%s",status);
    } else {
    if (!(seconds >= 0.0f)) seconds = 0.0f;
    if (seconds > 4294967.0f) seconds = 4294967.0f;
    unsigned int millis = (unsigned int)((double)seconds * 1000.0 + 0.5);
    unsigned int minutes = millis / 60000;
    unsigned int remainder = millis % 60000;
    if (minutes) racer_format(text, sizeof(text), "%s%u:%02u.%03u", prefix, minutes, remainder / 1000, remainder % 1000);
    else racer_format(text, sizeof(text), "%s%02u.%03u", prefix, remainder / 1000, remainder % 1000);
    }
    if(prefix==racer_finish_lap_time_prefix || prefix==racer_finish_total_time_prefix) {
        x+=racer_native_digit_advance(1);
        racer_hud_anchor_next_text_left();
    }
    func_8003EC40(x, y, red, green, blue, alpha, text);
}

RECOMP_PATCH void func_8003F084(short x, short y, float seconds, unsigned char red,
        unsigned char green, unsigned char blue, unsigned char alpha, const char *prefix) {
    draw_time(x, y, seconds, red, green, blue, alpha, prefix);
}

RECOMP_PATCH void func_8003F1C0(short x, short y, float seconds, unsigned char red,
        unsigned char green, unsigned char blue, unsigned char alpha, const char *prefix) {
    draw_time(x, y, seconds, red, green, blue, alpha, prefix);
}
