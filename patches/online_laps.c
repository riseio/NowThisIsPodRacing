#include "gameplay.h"
#include "online_game.h"
#include "online_connection.h"
#include "format.h"
#include "hooks.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
extern unsigned char *racer_scores;
void func_8003B02C(void *,void *);
int func_80080BEC(void *,float *);
void func_80053C08(void *);
void racer_native_judge_physics(unsigned char *judge);
void racer_online_native_judge_physics(unsigned char *judge);
void racer_native_lap_effect(unsigned char *judge,const void *score);
void racer_native_finish_voice(unsigned char *judge,const void *score);

static unsigned int racing;

int racer_announce_begin(RacerRegisters *h) {
    unsigned char *score=(unsigned char *)h->r[REG_A1];
    h->r[REG_S0]=h->r[REG_A1];h->r[REG_S1]=h->r[REG_A0];h->r[REG_S4]=1;h->r[REG_V0]=(int)I(score,0x84);
    return 1;
}
int racer_announce_end(RacerRegisters *h) {(void)h;return 1;}

static void lap_effect(unsigned char *judge,unsigned int lap) {
    unsigned int score[0x88/4];
    for(unsigned int i=0;i<0x88/4;++i) score[i]=0;
    score[0x78/4]=lap;
    racer_native_lap_effect(judge,score);
}
void racer_online_notify_score(unsigned char *judge,unsigned char *score,unsigned int old_lap,unsigned int old_flags,int seen) {
    unsigned int lap=I(score,0x78);if(!I(score,0x84)) return;
    if(!seen) {if(lap) lap_effect(judge,lap-1);return;}
    for(unsigned int completed=old_lap;completed<lap && completed<5;++completed) {
        lap_effect(judge,completed);
        if(score==racer_scores && F(score,0x60+completed*4)<F(judge,0x1D0)) F(judge,0x1D0)=F(score,0x60+completed*4);
    }
    if(!(old_flags&2) && (I(score,8)&2) && score==racer_scores) racer_native_finish_voice(judge,score);
}

static void retire(unsigned char *score,unsigned char *pod) {
    I(score,8)&=~1u;
    if(pod) {I(pod,0x60)=(I(pod,0x60)&~0xE0u)|0x80;I(pod,0x64)|=0x02000000;}
}
int racer_online_race_row(RacerRegisters *h) {
    unsigned int index=(unsigned int)h->r[REG_S3];
    if(index>=racer_online_racers()) return 1;
    unsigned int bit=1u<<racer_online_native_slot(index);
    unsigned char *score=racer_scores+index*0x88,*pod=*(unsigned char **)(score+0x84);
    if(!pod) return 1;
    if(I(score,8)&2) return 0;
    if(racer_online_dnf_mask&bit) {retire(score,pod);return 1;}
    if(I(score,8)&1) racing|=bit;
    return 0;
}
void racer_online_race_result(RacerRegisters *h) {
    unsigned char *judge=(unsigned char *)h->r[REG_S1];
    unsigned int pending=0,humans=racer_online_configuration.human_mask;
    for(unsigned int i=0;i<racer_online_racers();++i) {
        unsigned int bit=1u<<racer_online_native_slot(i);
        unsigned char *score=racer_scores+i*0x88,*pod=*(unsigned char **)(score+0x84);
        if(pod && (racing&bit) && (I(score,8)&2)) I(pod,0x60)&=~0x40u;
        if((humans&bit) && (!pod || (I(score,8)&3)==1)) ++pending;
    }
    I(judge,8)=(I(judge,8)&~15u)|(pending?1:2);
    if(pending && racer_online_finish_remaining(judge)) return;
    for(unsigned int i=0;i<racer_online_racers();++i) {
        unsigned char *score=racer_scores+i*0x88;
        if(I(score,8)&2) continue;
        racer_online_dnf_mask|=1u<<racer_online_native_slot(i);
        retire(score,*(unsigned char **)(score+0x84));
    }
    I(judge,8)=(I(judge,8)&~15u)|2;
}
int racer_online_race_over(RacerRegisters *h) {
    F((unsigned char *)h->r[REG_S1],0xC)=0;
    return 1;
}

static int race_is_valid(void) {
    for(unsigned int i=0;i<racer_online_racers();++i) {
        const unsigned char *score=racer_scores+i*0x88;
        int slot=racer_online_native_slot(i);
        if(slot<0 || slot>=12) {
            racer_online_phase=RACER_ONLINE_ERROR;
            racer_format(racer_online_error,128,"The online race grid is unavailable. This round has not been scored.");
            racer_online_host_cancel_round();racer_online_abort_room();return 0;
        }
        if(I(score,0x84) && (I(score,8)&3)==1 && I(score,0x78)>=5) {
            racer_online_host_cancel_round();racer_online_phase=RACER_ONLINE_ERROR;return 0;
        }
    }
    return 1;
}
void racer_online_judge_physics(unsigned char *judge) {
    unsigned int state=I(judge,8)&15;
    if(!(racer_online_status.flags&4)) {
        if(state==1) func_8003B02C(judge+0x34,judge+0x64);
        for(unsigned int i=0;i<racer_online_racers();++i) {
            unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);float fraction;
            if(pod) func_80080BEC(pod,&fraction);
        }
        racer_online_apply_scores(judge);if(state==1) func_80053C08(judge);return;
    }
    if(state!=1) {racer_native_judge_physics(judge);return;}
    if(!race_is_valid()) return;
    racing=0;
    racer_online_native_judge_physics(judge);
    if((I(judge,8)&15)==2) racer_online_finish_round(judge);
}
