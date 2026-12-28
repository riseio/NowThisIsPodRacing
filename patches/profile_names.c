#include "profile_names.h"

extern RacerProfile racer_saved_profiles[4];
extern unsigned char racer_saved_profile_slots[];
extern int racer_save_io_disabled;
int func_8003931C(void *);
void func_800399F0(void);
void func_8003E1EC(const char *,float);
int recomp_load_racer_names(void *,unsigned int);
int recomp_save_racer_names(const void *,unsigned int);
int recomp_flush_racer_save(void);

enum { NAME_FILE_SIZE=528,NAME_RECORD_SIZE=64,NAMES_READY=1,NAMES_UNAVAILABLE=2 };
static char saved_names[4][17],live_names[12][17];
static RacerProfile committed_profiles[4];
static char committed_names[4][17];
static unsigned char scratch[NAME_FILE_SIZE];
static unsigned char previous_file[NAME_FILE_SIZE];
static int prepared,previous_file_valid,save_warning,pending_native;
char racer_profile_name_input[17];
__asm__(".globl racer_profile_name_limit\n.set racer_profile_name_limit, racer_profile_name_input+17");

static unsigned int hash(const void *pointer,unsigned int count) {
    const unsigned char *p=pointer;unsigned int value=2166136261u;
    for(unsigned int i=0;i<count;++i)value=(value^p[i])*16777619u;
    return value;
}
static unsigned int read_word(unsigned int at) {
    return ((unsigned int)scratch[at]<<24)|((unsigned int)scratch[at+1]<<16)|
        ((unsigned int)scratch[at+2]<<8)|scratch[at+3];
}
static void write_word(unsigned int at,unsigned int value) {
    for(unsigned int i=0;i<4;++i)scratch[at+i]=(unsigned char)(value>>(24-i*8));
}
static void copy_name(char out[17],const char *in,unsigned int capacity) {
    unsigned int n=0;
    while(n<16 && n<capacity && in[n]) {unsigned char c=in[n];out[n++]=c<32 || c==127?' ':c;}
    for(;n<17;++n)out[n]=0;
}
static int valid_name(const unsigned char *name) {
    unsigned int n=0;for(;n<17 && name[n];++n)if(name[n]<32 || name[n]>126)return 0;
    return n>0 && n<=16;
}
static int prefix_matches(const char *name,const RacerProfile *profile) {
    for(unsigned int i=0;i<3;++i)if(name[i]!=profile->name[i])return 0;
    return 1;
}
static int equal(const void *left,const void *right,unsigned int size) {
    const unsigned char *a=left,*b=right;
    for(unsigned int i=0;i<size;++i)if(a[i]!=b[i])return 0;
    return 1;
}
static int equal_name(const char *a,const char *b) {
    for(unsigned int i=0;i<17;++i) {if(a[i]!=b[i])return 0;if(!a[i])return 1;}
    return 0;
}
static void copy_bytes(void *out,const void *in,unsigned int size) {
    unsigned char *a=out;const unsigned char *b=in;
    for(unsigned int i=0;i<size;++i)a[i]=b[i];
}
static void warning(void) {
    if(!save_warning)func_8003E1EC("PROFILE SAVE FAILED - RETRY",4);
    save_warning=1;
}
static int names_read_failed;
static RacerProfile proposed_profiles[4];
static char proposed_names[4][17];
static int is_fallback_of(const char *name,const char *full) {
    unsigned int n=0;for(;n<17 && name[n];++n)if(n>=3 || name[n]!=full[n])return 0;
    return 1;
}
static void read_names(void) {
    int bytes=recomp_load_racer_names(scratch,sizeof(scratch));
    if(bytes<0) {
        if(!names_read_failed)func_8003E1EC("PROFILE NAME LOAD FAILED",4);
        prepared=NAMES_UNAVAILABLE;names_read_failed=1;return;
    }
    names_read_failed=0;prepared=NAMES_READY;
    if(!bytes)return;
    int legacy=bytes==112 && read_word(0)==0x52504E31u && read_word(4)==1;
    if((!legacy && (bytes!=sizeof(scratch) || read_word(0)!=0x52504E32u || read_word(4)!=2)) ||
        read_word(12)!=hash(scratch+16,(unsigned int)bytes-16)) {
        prepared=NAMES_UNAVAILABLE;func_8003E1EC("PROFILE NAME DATA INVALID",4);return;
    }
    if(!legacy) {copy_bytes(previous_file,scratch,sizeof(scratch));previous_file_valid=1;}
    for(unsigned int i=0;i<4;++i) {
        const RacerProfile *identity=&committed_profiles[i];
        char recovered[17];recovered[0]=0;
        if(identity->kind!=1)continue;
        if(legacy) {
            unsigned int at=16+i*24;
            if(read_word(at)!=hash(identity,sizeof(RacerProfile)) ||
                !valid_name(scratch+at+4) || !prefix_matches((const char *)scratch+at+4,identity))continue;
            copy_name(recovered,(const char *)scratch+at+4,17);
        } else for(unsigned int generation=0;generation<2;++generation) {
            unsigned int at=16+(i*2+generation)*NAME_RECORD_SIZE;
            if(!equal(scratch+at,identity,sizeof(RacerProfile)) ||
                !valid_name(scratch+at+44) || !prefix_matches((const char *)scratch+at+44,identity))continue;
            copy_name(recovered,(const char *)scratch+at+44,17);
        }
        if(!recovered[0])continue;
        copy_name(committed_names[i],recovered,17);
        if(racer_saved_profiles[i].kind==1 && prefix_matches(recovered,&racer_saved_profiles[i]) &&
            (!saved_names[i][0] || is_fallback_of(saved_names[i],recovered)))copy_name(saved_names[i],recovered,17);
        for(unsigned int player=0;player<12;++player)
            if(racer_profiles[player].kind==1 && racer_profiles[player].slot==i &&
                prefix_matches(recovered,&racer_profiles[player]) &&
                (!live_names[player][0] || is_fallback_of(live_names[player],recovered)))
                copy_name(live_names[player],recovered,17);
    }
}
void racer_profile_names_prepare(void) {
    if(prepared || racer_save_io_disabled)return;
    pending_native=0;
    for(unsigned int i=0;i<4;++i) {
        committed_profiles[i]=racer_saved_profiles[i];
        copy_name(committed_names[i],racer_saved_profiles[i].kind==1?racer_saved_profiles[i].name:"",3);
    }
    read_names();
}
const char *racer_saved_profile_name(unsigned int slot) {
    if(slot>=4)return "";
    if(racer_saved_profiles[slot].kind!=1) {saved_names[slot][0]=0;return "";}
    if(!saved_names[slot][0] || !prefix_matches(saved_names[slot],&racer_saved_profiles[slot]))
        copy_name(saved_names[slot],racer_saved_profiles[slot].name,3);
    return saved_names[slot];
}
const char *racer_live_profile_name(unsigned int player) {
    if(player>=12)return "";
    if(!live_names[player][0] || !prefix_matches(live_names[player],&racer_profiles[player]))
        copy_name(live_names[player],racer_profiles[player].name,3);
    return live_names[player];
}
void racer_profile_names_store(unsigned int slot,unsigned int player) {
    if(slot>=4 || player>=12)return;
    racer_profile_names_prepare();
    copy_name(saved_names[slot],racer_live_profile_name(player),17);
}
void racer_profile_names_load(unsigned int player,unsigned int slot) {
    if(player>=12 || slot>=4)return;
    racer_profile_names_prepare();
    copy_name(live_names[player],racer_saved_profile_name(slot),17);
}
static void propose(void) {
    for(unsigned int i=0;i<4;++i) {
        proposed_profiles[i]=racer_saved_profiles[i];
        copy_name(proposed_names[i],racer_saved_profile_name(i),17);
    }
}
static void advance_commit(void) {
    for(unsigned int i=0;i<4;++i) {
        committed_profiles[i]=proposed_profiles[i];
        copy_name(committed_names[i],proposed_names[i],17);
    }
    pending_native=0;save_warning=0;
}
int racer_profile_names_begin(int native_dirty) {
    if(racer_save_io_disabled)return 0;
    if(prepared==NAMES_UNAVAILABLE && names_read_failed)read_names();
    else racer_profile_names_prepare();
    if(prepared!=NAMES_READY) {warning();return 1;}
    if(pending_native) {
        if(recomp_flush_racer_save()!=1) {warning();propose();pending_native=1;return 1;}
        advance_commit();
    }
    propose();
    if(previous_file_valid) {
        unsigned int i=0;
        for(;i<4;++i) {
            unsigned int at=16+(i*2+1)*NAME_RECORD_SIZE;
            if(!equal(previous_file+at,&proposed_profiles[i],sizeof(RacerProfile)) ||
                !equal_name((const char *)previous_file+at+44,proposed_names[i]))break;
        }
        if(i==4) {pending_native=native_dirty;return 1;}
    }
    for(unsigned int i=0;i<sizeof(scratch);++i)scratch[i]=0;
    write_word(0,0x52504E32u);write_word(4,2);
    for(unsigned int i=0;i<4;++i) {
        unsigned int at=16+i*2*NAME_RECORD_SIZE;
        copy_bytes(scratch+at,&committed_profiles[i],sizeof(RacerProfile));
        copy_name((char *)scratch+at+44,committed_names[i],17);
        at+=NAME_RECORD_SIZE;
        copy_bytes(scratch+at,&proposed_profiles[i],sizeof(RacerProfile));
        copy_name((char *)scratch+at+44,proposed_names[i],17);
    }
    write_word(12,hash(scratch+16,sizeof(scratch)-16));
    if(!previous_file_valid || !equal(previous_file,scratch,sizeof(scratch))) {
        if(recomp_save_racer_names(scratch,sizeof(scratch))!=1) warning();
        else {copy_bytes(previous_file,scratch,sizeof(scratch));previous_file_valid=1;}
    }
    pending_native=native_dirty;
    return 1;
}
void racer_profile_names_commit(void) {
    if(prepared!=NAMES_READY || racer_save_io_disabled)return;
    if(pending_native && recomp_flush_racer_save()!=1) {warning();return;}
    advance_commit();
}
void racer_finish_profile_name(void) {
    racer_profile_names_prepare();
    unsigned int player=racer_hangar && racer_hangar[0x6F]==1?1:0;
    copy_name(live_names[player],racer_profile_name_input,17);
    if(racer_profiles[player].kind==1 && racer_profiles[player].slot<4)
        copy_name(saved_names[racer_profiles[player].slot],live_names[player],17);
    func_800399F0();
}
