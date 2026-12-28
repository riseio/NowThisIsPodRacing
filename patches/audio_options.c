#include "gameplay.h"

extern unsigned char *racer_judge;
extern unsigned char racer_saved_profile_slots[];
void *func_8003F714(unsigned int,int);
float func_8002F060(void);
void func_80009744(int,unsigned int);
void func_80009278(int);
void racer_native_voice_line(int group,int pilot,int sample);

static unsigned char *music_owner;
static int full_race_was_active;
static int shop_key=-1,entry_comment,purchase_comment,shop_line;
static unsigned int purchases;
static unsigned char shopping_profile[20];

static int update_shopping(void) {
    int key=-1;
    if(racer_hangar) {
        int state=*(int *)(racer_hangar+8);
        if(state==4) key=4;
        else if(state==7) key=7+(*(int *)(racer_hangar+0x10)==1);
    }
    if(key<0) {shop_key=-1;return 0;}
    const unsigned char *profile=(const unsigned char *)&racer_profiles[0]+0x18;
    int changed=0;
    for(int i=0;i<20;++i) if(shopping_profile[i]!=profile[i]) changed=1;
    if(key!=shop_key) {
        shop_key=key;entry_comment=1;purchase_comment=0;purchases=0;
    } else if(changed) {
        ++purchases;
        if(purchases%3==1) purchase_comment=1;
    }
    for(int i=0;i<20;++i) shopping_profile[i]=profile[i];
    return 1;
}

void racer_update_race_audio(void) {
    unsigned int music=recomp_get_racer_option(RACER_OPTION_MUSIC_VOLUME);
    unsigned int effects=recomp_get_racer_option(RACER_OPTION_SFX_VOLUME);
    if((music==RACER_VOLUME_IMPORT_PENDING || effects==RACER_VOLUME_IMPORT_PENDING) &&
       racer_hangar && *(int *)(racer_hangar+8)>=1) {
        void recomp_racer_import_audio_levels(unsigned int,unsigned int);
        recomp_racer_import_audio_levels(racer_saved_profile_slots[6],racer_saved_profile_slots[5]);
    }
    static int written_music=-1,written_effects=-1;static unsigned int hold;
    unsigned char native_music=racer_saved_profile_slots[6],native_effects=racer_saved_profile_slots[5];
    if(written_music>=0 && music<=100 && effects<=100 && (native_music!=written_music || native_effects!=written_effects)) {
        void recomp_racer_import_audio_levels(unsigned int,unsigned int);
        recomp_racer_import_audio_levels(0x100u|native_music,native_effects);hold=30;
    }
    if(hold) {--hold;written_music=native_music;written_effects=native_effects;}
    else {
        if(music<=100)racer_saved_profile_slots[6]=(unsigned char)((music*255+50)/100);
        if(effects<=100)racer_saved_profile_slots[5]=(unsigned char)((effects*255+50)/100);
        written_music=racer_saved_profile_slots[6];written_effects=racer_saved_profile_slots[5];
    }
    update_shopping();
    unsigned char *judge=0;
    if(racer_hangar && *(int *)(racer_hangar+8)==3)
        judge=func_8003F714(0x4A646765u,0);
    if(judge!=racer_judge) judge=0;
    int state=judge ? (*(unsigned int *)(judge+8)&15) : -1;
    int racing=state==1 || state==2;
    int full=recomp_get_racer_option(RACER_OPTION_RACE_MUSIC)!=0;
    if(full && racing && func_8002F060()==0.0f) {
        func_80009744(1,*(unsigned int *)(judge+0x1AC));
    } else if(!full && full_race_was_active && racing && judge==music_owner) {
        extern unsigned char *racer_player_scores[2];
        int laps=*(int *)(judge+0x1C8),final=0;
        for(int i=0;i<2;++i) if(racer_player_scores[i] && laps>1 &&
            *(int *)(racer_player_scores[i]+0x78)+1>=laps) final=1;
        if(!final) func_80009744(2,0);
    }
    music_owner=judge;full_race_was_active=full && racing;
}

RECOMP_PATCH void func_800092EC(int group,int pilot,int sample) {
    unsigned int chatter=recomp_get_racer_option(RACER_OPTION_WATTO_CHATTER);
    shop_line=group==2 && update_shopping();
    if(shop_line && (chatter==2 || (chatter==1 && !entry_comment && !purchase_comment))) return;
    racer_native_voice_line(group,pilot,sample);
}
void racer_voice_started(int id) {
    if(shop_line) entry_comment=purchase_comment=0;
    func_80009278(id);
}
