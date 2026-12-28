#include "gameplay.h"
#include "native_ui.h"
#include "format.h"
#include "race_gap.h"
#include "progress_hud.h"
#include "online_game.h"

typedef struct {
    unsigned char before_flags[8];
    unsigned int flags;
    unsigned char before_info[12];
    unsigned int *pilot;
    unsigned char before_rank[0x40];
    short rank;
    unsigned short reserved5E;
    float laps[5], total;
    int completed;
    unsigned int reserved7C;
    float damage;
    unsigned char *pod;
} RacerScore;
_Static_assert(sizeof(RacerScore)==0x88,"N64 race score");
_Static_assert(__builtin_offsetof(RacerScore,pilot)==0x18,"N64 pilot info");
_Static_assert(__builtin_offsetof(RacerScore,total)==0x74,"Precise race clock");
extern unsigned char *racer_judge;
extern RacerScore *racer_scores,*racer_player_scores[2];
float func_80052134(RacerScore *score);
int func_80051FF4(void);
int func_8002F054(void);
void *func_8003F714(unsigned int,int);

#define RACERS 12
#define SPLITS_PER_LAP RACER_SPLITS_PER_LAP
#define SPLITS 1024
typedef struct {
    unsigned char *pod;
    float progress, time, furthest, furthest_time;
    float passage[SPLITS];
    int last_split;
} RaceHistory;
static RaceHistory history[RACERS];
static RacerScore *previous_scores;
static unsigned char *previous_judge;
static float previous_clock;
static int initialized, previous_state=-1;
static int current_count,current_players;
static void reset_history(void) {
    for(int i=0;i<RACERS;++i) {
        history[i].pod=0;
        history[i].progress=history[i].time=history[i].furthest=history[i].furthest_time=0;history[i].last_split=-1;
        for(int j=0;j<SPLITS;++j) history[i].passage[j]=-1;
    }
    previous_clock=0;
}

static void update_history(int count,float clock,int lap_target) {
    for(int i=0;i<count;++i) {
        RacerScore *score=&racer_scores[i];
        unsigned char *pod=score->pod;
        if(!pod) continue;
        RaceHistory *h=&history[i];
        if(h->pod!=pod) {
            h->pod=pod;h->progress=h->time=h->furthest=h->furthest_time=0;h->last_split=-1;
            for(int j=0;j<SPLITS;++j) h->passage[j]=-1;
        }
        float progress=(score->flags&2) ? (float)lap_target : func_80052134(score);
        float time=(score->flags&2) ? score->total : clock;
        if(!(progress>=0) || !(time>=0)) continue;
        if(h->last_split<0 || (progress*SPLITS_PER_LAP<.01f && h->passage[1]<0)) h->passage[0]=time;
        int end=(int)(progress*SPLITS_PER_LAP);
        if(end>=SPLITS) end=SPLITS-1;
        if(progress>h->progress && time>=h->time) {
            int first=(int)(h->progress*SPLITS_PER_LAP)+1;
            for(int split=first;split<=end;++split) {
                if(h->passage[split]<0) {
                    float fraction=((float)split/SPLITS_PER_LAP-h->progress)/(progress-h->progress);
                    h->passage[split]=h->time+(time-h->time)*fraction;
                }
            }
        }
        if(end>h->last_split) h->last_split=end;
        if(progress>h->furthest) {h->furthest=progress;h->furthest_time=time;}
        h->progress=progress;h->time=time;
    }
}

static int gap_at_progress(int leader,int racer,float *gap) {
    if(leader<0) return 0;
    if(leader==racer) { *gap=0;return 1; }
    if((racer_scores[leader].flags&2) && (racer_scores[racer].flags&2)) {
        *gap=racer_scores[racer].total-racer_scores[leader].total;return 1;
    }
    const RaceHistory *front=&history[leader],*back=&history[racer];
    return racer_live_gap(front->passage,SPLITS,front->furthest,front->furthest_time,
        back->progress,back->time,gap);
}

static void right_text(unsigned int key,const char *text,float right,float y,float width,float size,unsigned int color) {
    float measured=racer_measure_text(text,size,0);
    if(measured>width) {size*=width/measured;measured=width;}
    racer_native_text(key,text,right-measured,y,width,size,color);
}

void racer_update_leaderboard(void) {
    if(!racer_hangar || *(int *)(racer_hangar+8)!=3) {current_count=0;initialized=0;return;}
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(judge!=racer_judge) judge=0;
    int state=judge ? (*(unsigned int *)(judge+8)&15) : -1;
    int count=judge ? *(int *)(judge+0x1BC) : 0;
    int laps=judge ? *(int *)(judge+0x1C8) : 0;
    current_count=0;
    if(!judge || !racer_scores || count<1 || count>RACERS || laps<1 || laps>7 || state<0 || state>2) {
        initialized=0;previous_state=state;return;
    }
    float clock=0;
    for(int i=0;i<count;++i) if(racer_scores[i].total>clock) clock=racer_scores[i].total;
    if(!initialized || judge!=previous_judge || racer_scores!=previous_scores ||
        (state==0 && previous_state!=0) || clock+0.1f<previous_clock) reset_history();
    initialized=1;previous_judge=judge;previous_scores=racer_scores;previous_state=state;previous_clock=clock;
    if(state==1) update_history(count,clock,laps);
    current_count=count;
    current_players=func_80051FF4();
    if(current_players<1 || current_players>2) current_count=0;
}

static int shown_in_multiplayer(int racer) {
    if(racer_online_active()) return racer_online_human_index((unsigned int)racer);
    return &racer_scores[racer]==racer_player_scores[0] || &racer_scores[racer]==racer_player_scores[1];
}

void racer_render_leaderboard(void) {
    if(racer_online_pause_open())return;
    unsigned int mode=recomp_get_racer_option(RACER_OPTION_LEADERBOARD);
    int count=current_count;
    if(!mode || !count || !racer_scores || !racer_hangar || *(int *)(racer_hangar+8)!=3 ||
       !racer_judge || func_8003F714(0x4A646765u,0)!=racer_judge ||
       (*(unsigned int *)(racer_judge+8)&15)!=1 || func_8002F054()) return;
    int order[RACERS],leader=-1;
    for(int i=0;i<count;++i) {order[i]=i;if(racer_scores[i].rank==1) leader=i;}
    for(int i=1;i<count;++i) {
        int item=order[i],j=i,rank=racer_scores[item].rank>0 ? racer_scores[item].rank : count+1;
        while(j>0) {
            int before=racer_scores[order[j-1]].rank>0 ? racer_scores[order[j-1]].rank : count+1;
            if(before<=rank) break;
            order[j]=order[j-1];--j;
        }
        order[j]=item;
    }
    int multiplayer=racer_online_active() || current_players==2;
    int listed=count,reference=leader;
    if(multiplayer) {
        listed=0;
        for(int i=0;i<count;++i) if(shown_in_multiplayer(order[i])) order[listed++]=order[i];
        if(!listed) return;
        reference=order[0];
    }
    float hud_left=160-120*recomp_get_target_hud_aspect_ratio(4.0f/3.0f);
    float w=86;
    int perimeter=current_players==1 && *(int *)(racer_judge+0x124)==1;
    for(int view=0;view<current_players;++view) {
        if(current_players==2 && racer_player_scores[view] && (racer_player_scores[view]->flags&2)) continue;
        float x=current_players==2 ? 160-w*.5f : hud_left+6;
        if(perimeter) x=hud_left+(320-2*hud_left)*.0625f+18;
        int rows=mode==2 ? (current_players==1 ? listed : (listed<4 ? listed : 4)) : (listed<3 ? listed : 3),start=0;
        if(listed>rows) {
            int focus=0;
            for(int row=0;row<listed;++row) if(&racer_scores[order[row]]==racer_player_scores[view]) focus=row;
            start=focus-rows/2;if(start<0) start=0;if(start>listed-rows) start=listed-rows;
        }
        float step=current_players==2 ? 5.5f : 5.8f;
        float height=8+rows*step;
        float top=current_players==2 ? view*120.0f+8 : perimeter ? 174-height : 232-height;
        if(current_players==2 && view && top<racer_progress_hud_bottom()+3)
            top=racer_progress_hud_bottom()+3;
        unsigned int panel=0x1700+view*16;
        racer_native_rect(panel,x,top,w,height,0x06253678u);
        racer_native_rect(panel+1,x,top,w,.45f,0x45BCD9C0u);
        racer_native_rect(panel+2,x,top,.65f,3,0x45BCD9C0u);
        racer_native_rect(panel+3,x+w-.65f,top,.65f,3,0x45BCD9C0u);
        racer_native_text(0x710+view,multiplayer?"PLAYERS":"STANDINGS",x+2,top+4.8f,50,3.4f,0xA7E5EBFFu);
        right_text(0x730+view,"GAP",x+w-2,top+4.8f,23,3.0f,0xA7E5EBFFu);
        for(int row=0;row<rows;++row) {
            int racer=order[start+row];RacerScore *score=&racer_scores[racer];
            char name[256],line[320],gap[32];
            extern const char *racer_online_name(unsigned int);
            const char *online_name=racer_online_name((unsigned int)racer);
            racer_plain_name(name,sizeof(name),online_name?online_name:score->pilot ? (char *)score->pilot[5] : "Racer",online_name?"":score->pilot ? (char *)score->pilot[6] : "");
            float seconds;
            int slot=racer_online_native_slot((unsigned int)racer);
            int dnf=slot>=0 && (racer_online_dnf_mask&(1u<<slot));
            if(dnf)racer_format(gap,sizeof(gap),"DNF");
            else if(racer==leader) racer_format(gap,sizeof(gap),"LEADER");
            else if(racer==reference) gap[0]=0;
            else if(gap_at_progress(reference,racer,&seconds)) racer_format(gap,sizeof(gap),"%+.3f",(double)seconds);
            else racer_format(gap,sizeof(gap),"--");
            unsigned int color=score==racer_player_scores[view] ? RACER_UI_GOLD : RACER_UI_INK;
            float y=top+11+row*step;
            unsigned int key=0x1500+view*256+row*8;
            if(score==racer_player_scores[view]) racer_native_rect(key,x+1,y-4.5f,w-2,step-.3f,0x38687B68u);
            if(score->rank>0 && !dnf) racer_format(line,sizeof(line),"%d. %s",(int)score->rank,name);
            else racer_format(line,sizeof(line),"-- %s",name);
            racer_native_name(key+1,line,x+2,y,w-30,4.0f,color);
            if(gap[0]) right_text(key+2,gap,x+w-2,y,24,3.8f,0xB8EDF0FFu);
        }
    }
}
