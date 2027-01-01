#include "online_game.h"
#include "gameplay.h"
#include "roster.h"
#include "format.h"
#include "online_snapshot.h"

#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
RacerNetConfiguration racer_online_configuration;
RacerSeason racer_online_season;
RacerOnlineStatus racer_online_status;
unsigned int racer_online_phase,racer_online_ready_mask,racer_online_loaded_mask;
unsigned int racer_online_start_clock,racer_online_now,racer_online_dnf_mask;
char racer_online_error[128];
static RacerNetInput inputs[12];
static unsigned int input_sequence[12],used_accel[12],used_boost[12],used_taunt[12],last_seen[28];
static unsigned int simulated_input[12];
static RacerNetInput simulated_controls[12];
static unsigned int boost_pending[12],boost_deadline[12];
static unsigned int charge_initialized;
extern const float racer_boost_start_threshold,racer_boost_charge_threshold,racer_boost_release_threshold;
static unsigned int last_input_seen[12];
static int native_slot[12],slot_native[12],pilots[12],installed;
static RacerNetRaceState received_state;
static RacerNetRaceState received_candidate;
static unsigned int state_sequence,applied_state[12],control_sequence;
static unsigned int clock_applied_state;
static unsigned int applied_deaths[12];
static unsigned int applied_wreck[12];
static unsigned int applied_impact[12];
static float applied_damage[12][6];
static unsigned int crashes[12],wrecked[12];
static unsigned int score_seen_mask;
static unsigned int counter_last,counter_remainder,clock_initialized;
static unsigned int source_receive_remaining,source_receive_early;
static unsigned int prior_members,prior_flags;
static char prior_room_code[8];
static unsigned int prior_identity[28][2],peer_retry[28];
static unsigned int last_control_epoch[28],last_control_sequence[28];
static unsigned char incoming[16384+12] __attribute__((aligned(8)));
static unsigned char payload[8192],outgoing[16384];
enum {QUEUE_COUNT=64,QUEUE_BYTES=8192};
typedef struct {unsigned int size,order;int destination;unsigned char bytes[QUEUE_BYTES];} ReliableMessage;
static ReliableMessage queue[QUEUE_COUNT];
static double own_sim_seconds;
enum {EXTRAPOLATION_LIMIT_US=250000};
static float remote_previous[12][3],remote_velocity[12][3];
static unsigned int remote_previous_us[12],remote_previous_valid,remote_velocity_valid;
static RacerNetPodState pod_report[12];
static unsigned int pod_report_sequence[12],pod_report_one_way[12],pod_report_ms[12],pod_report_fresh;
static unsigned int state_received_ms;
static unsigned int arrival_offset_ms[12],arrival_offset_at[12],arrival_offset_valid;
static unsigned int arrival_jitter_us(unsigned int slot,unsigned int sender_us,unsigned int local_ms) {
    if(slot>=12) return 0;
    const unsigned int bit=1u<<slot,d=local_ms-sender_us/1000u;
    if(!(arrival_offset_valid&bit)) {
        arrival_offset_valid|=bit;arrival_offset_ms[slot]=d;arrival_offset_at[slot]=local_ms;return 0;
    }
    int late=(int)(d-arrival_offset_ms[slot]);
    if(late<0 || late>100) {arrival_offset_ms[slot]=d;arrival_offset_at[slot]=local_ms;return 0;}
    if(local_ms-arrival_offset_at[slot]>=1000u) {
        ++arrival_offset_ms[slot];arrival_offset_at[slot]=local_ms;if(late>0) --late;
    }
    return (unsigned int)late*1000u;
}
void racer_online_pause_ended(void) {pod_report_fresh=0;arrival_offset_valid=0;}
static unsigned int own_deaths,own_wrecked;
unsigned int racer_online_one_way_us(void);
static unsigned int restarting;
static unsigned int pod_restart_floor[12],pod_restart_mask;
static int own_placed;
enum {AUTHORITATIVE_FIRE_BITS=0x18u};
static unsigned int authoritative_fire[12][6],authoritative_fire_valid;
extern unsigned char *racer_judge,*racer_scores;
extern double racer_frame_delta_seconds;
extern unsigned int racer_graphics_frame_number;
unsigned int osGetCount_recomp(void);
int recomp_racer_network_status(void *,unsigned int);
int recomp_racer_network_send(int,unsigned int,const void *,unsigned int);
int recomp_racer_network_receive(void *,unsigned int);
int recomp_racer_network_command(unsigned int,unsigned int);
void *func_8003F714(unsigned int,int);
int func_8003F7B8(unsigned int);
struct RacerNode;
int racer_reset_node_interpolation(struct RacerNode *);
void racer_native_death_request(unsigned char *);

static void clear(void *out,unsigned int size) {volatile unsigned char *p=out;while(size--) *p++=0;}
static void copy(void *out,const void *in,unsigned int size) {volatile unsigned char *to=out;const unsigned char *from=in;while(size--) *to++=*from++;}
static unsigned int millis(float seconds) {return seconds>=0 && seconds<=3600 ? (unsigned int)((double)seconds*1000+.5):0;}
static unsigned int micros(double seconds) {return seconds>=0 && seconds<=3600?(unsigned int)(seconds*1000000+.5):0;}

static const unsigned short motion_offsets[32]={
    0x1A0,0x1A4,0x1A8,0x1AC,0x1B0,0x1B4,0x1B8,0x1BC,0x1C0,0x1C4,0x1C8,0x1CC,
    0x1D0,0x1D4,0x1D8,0x1DC,0x1E0,0x1E4,0x1E8,0x1EC,0x1F0,0x1F4,0x1F8,0x1FC,
    0x200,0x204,0x208,0x214,0x218,0x264,0x30C,0x310};
static const unsigned char affine_indices[12]={0,1,2,4,5,6,8,9,10,12,13,14};
static void clock_update(void) {
    unsigned int counter=osGetCount_recomp();
    if(clock_initialized) {
        unsigned int delta=counter-counter_last;
        if(delta>468750000u) delta=468750000u;
        counter_remainder+=delta;racer_online_now+=counter_remainder/46875u;counter_remainder%=46875u;
    }
    clock_initialized=1;counter_last=counter;
}
int racer_online_active(void) {return installed && racer_online_phase>=RACER_ONLINE_PREPARING && racer_online_phase<RACER_ONLINE_ERROR;}
unsigned int racer_online_race_seed(void) {
    if(!racer_online_active()) return 0;
    const RacerNetConfiguration *config=&racer_online_configuration;
    unsigned int seed=(config->epoch*31u+config->round)*1440u+config->settings.start_minute;
    for(unsigned int i=0;i<config->entrants;++i)
        seed=(seed^config->racer[i].key[0]^config->racer[i].key[1]*31u)*16777619u;
    return seed|1u;
}
int racer_online_restarting(void) {return restarting && racer_online_active();}
void racer_online_state_floor(unsigned int sequence) {
    if(racer_net_sequence_newer(sequence,state_sequence))state_sequence=sequence;
}
int racer_online_finish_remaining(const unsigned char *judge) {
    if(!racer_online_active() || racer_online_phase!=RACER_ONLINE_RACING || !judge || !racer_scores || (I(judge,8)&15)!=1)return -1;
    unsigned int first=~0u,pending=0;
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) {
        unsigned int slot=(unsigned int)native_slot[i];
        if(!(racer_online_configuration.human_mask&(1u<<slot)))continue;
        const unsigned char *score=racer_scores+i*0x88;
        if(I(score,8)&2) {unsigned int time=millis(F(score,0x74));if(time && time<first)first=time;}
        else if(!(racer_online_dnf_mask&(1u<<slot)))++pending;
    }
    if(first==~0u || !pending)return -1;
    unsigned int now=millis(F(judge,0xC)),deadline=first+60000;
    return now>=deadline?0:(int)((deadline-now+999)/1000);
}
unsigned int racer_online_racers(void) {return racer_online_active()?racer_online_configuration.entrants:0;}
unsigned int racer_complete_pods;
int racer_online_detail_offset=-1;
unsigned int racer_online_detail_local_level;
void racer_online_select_detail(void) {
    racer_online_detail_offset=-1;racer_online_detail_local_level=0;
    racer_complete_pods=recomp_get_racer_option(RACER_OPTION_SMOOTH_MODELS) ? 0x100000u:0;
    if(!racer_online_active())return;
    for(unsigned int native=1;native<racer_online_configuration.entrants;++native)
        if(racer_online_configuration.human_mask&(1u<<native_slot[native])) {
            racer_online_detail_offset=(int)(native*0x88u);return;
        }
}
int racer_online_native_slot(unsigned int index) {return index<racer_online_racers()?native_slot[index]:-1;}
int racer_online_native_index(unsigned int slot) {return racer_online_active() && slot<12?slot_native[slot]:-1;}
int racer_online_pilot(unsigned int index) {return index<racer_online_racers()?pilots[index]:-1;}
unsigned int racer_online_score_kind(unsigned int index) {
    if(index==0) return 0x4C6F636Cu;
    int slot=racer_online_native_slot(index);
    return (racer_online_status.flags&4) && slot>=0 &&
        !(racer_online_configuration.human_mask&(1u<<slot)) ? 0x41414949u:0x52656D6Fu;
}
unsigned int racer_online_grid_index(unsigned int index) {
    int slot=racer_online_native_slot(index);
    for(unsigned int i=0;i<racer_online_configuration.entrants;++i) if((int)racer_online_configuration.racer[i].slot==slot) return i;
    return 0;
}
void racer_online_profile(unsigned int index,void *output) {
    RacerProfile *profile=output;unsigned int global=racer_online_grid_index(index);
    const RacerNetEntrant *entry=&racer_online_configuration.racer[global];
    for(unsigned int j=0;j<7;++j) {profile->upgrades[j]=entry->upgrades[j];profile->condition[j]=entry->condition[j];}
    if(index) profile->controls=0;
}
const char *racer_online_name(unsigned int index) {
    return index<racer_online_racers()?racer_online_configuration.racer[racer_online_grid_index(index)].name:0;
}
unsigned int racer_online_crashes(unsigned int index) {
    int slot=racer_online_native_slot(index);
    return slot>=0?crashes[slot]:0;
}
static int pod_slot(const unsigned char *pod) {
    if(!racer_online_active() || !pod) return -1;
    unsigned char *score=*(unsigned char *const *)(pod+0x1E70);
    if(!score || !racer_scores || score<racer_scores || score>=racer_scores+0x88*racer_online_racers()) return -1;
    unsigned int index=(unsigned int)(score-racer_scores)/0x88;
    return native_slot[index];
}
int racer_online_remote(const unsigned char *pod) {
    int slot=pod_slot(pod);
    if(slot<0) return 0;
    if(!(racer_online_configuration.human_mask&(1u<<slot))) return !(racer_online_status.flags&4);
    return (unsigned int)slot!=racer_online_status.slot || racer_online_status.slot>=12;
}
int racer_online_human_index(unsigned int index) {
    int slot=racer_online_native_slot(index);
    return slot>=0 && (racer_online_configuration.human_mask&(1u<<slot))!=0;
}
int racer_online_human(const unsigned char *pod) {
    int slot=pod_slot(pod);
    return slot>=0 && (racer_online_configuration.human_mask&(1u<<slot))!=0;
}
void racer_online_rejoin(unsigned int slot) {
    if(slot>=28) return;
    last_control_epoch[slot]=last_control_sequence[slot]=0;
    for(unsigned int i=0;i<QUEUE_COUNT;++i) if(queue[i].destination==(int)slot) queue[i].size=0;
    last_seen[slot]=racer_online_now;
    if(slot>=12)return;
    input_sequence[slot]=used_accel[slot]=used_boost[slot]=used_taunt[slot]=0;
    simulated_input[slot]=0;
    if(slot==racer_online_status.slot) {own_sim_seconds=0;own_placed=0;}
    clear(&simulated_controls[slot],sizeof(simulated_controls[slot]));
    applied_impact[slot]=0;applied_state[slot]=0;pod_report_sequence[slot]=0;pod_report_fresh&=~(1u<<slot);
    pod_restart_mask&=~(1u<<slot);
    remote_previous_valid&=~(1u<<slot);remote_velocity_valid&=~(1u<<slot);arrival_offset_valid&=~(1u<<slot);
    boost_pending[slot]=boost_deadline[slot]=0;
    charge_initialized&=~(1u<<slot);
    clear(&inputs[slot],sizeof(RacerNetInput));last_seen[slot]=last_input_seen[slot]=racer_online_now;
}
static int local_controls_blocked(unsigned int slot) {
    return slot==racer_online_status.slot && (racer_online_pause_open() || recomp_get_input_blocked());
}
int racer_online_input(unsigned char *pod,RacerNetInput *input,int capture) {
    int slot=pod_slot(pod);if(slot<0 || !input || !racer_online_human(pod)) return 0;
    if(!capture && local_controls_blocked((unsigned int)slot)) {
        clear(input,sizeof(*input));input->accel_sequence=inputs[slot].accel_sequence;
        input->taunt_sequence=inputs[slot].taunt_sequence;input->boost_sequence=inputs[slot].boost_sequence;
        copy(&inputs[slot],input,sizeof(*input));++input_sequence[slot];simulated_input[slot]=input_sequence[slot];
        copy(&simulated_controls[slot],input,sizeof(*input));
        last_seen[slot]=last_input_seen[slot]=racer_online_now;return 1;
    }
    if(capture) {
        if((unsigned int)slot!=racer_online_status.slot) return 0;
        unsigned int flags=inputs[slot].flags&(RACER_NET_CHARGE_HELD|RACER_NET_BOOST_EDGE);
        input->flags|=flags;
        input->accel_sequence=inputs[slot].accel_sequence+((input->flags&RACER_NET_ACCEL_EDGE)!=0);
        input->taunt_sequence=inputs[slot].taunt_sequence+((input->flags&RACER_NET_TAUNT_EDGE)!=0);
        input->boost_sequence=inputs[slot].boost_sequence;input->charge_forward=inputs[slot].charge_forward;
        copy(&inputs[slot],input,sizeof(*input));++input_sequence[slot];simulated_input[slot]=input_sequence[slot];
        copy(&simulated_controls[slot],input,sizeof(*input));
        last_seen[slot]=last_input_seen[slot]=racer_online_now;return 0;
    }
    if(!racer_online_remote(pod)) return 0;
    copy(input,&inputs[slot],sizeof(*input));
    input->flags&=~(RACER_NET_ACCEL_EDGE|RACER_NET_BOOST_EDGE|RACER_NET_TAUNT_EDGE);
    if(inputs[slot].accel_sequence!=used_accel[slot]) input->flags|=RACER_NET_ACCEL_EDGE;
    if(inputs[slot].taunt_sequence!=used_taunt[slot]) input->flags|=RACER_NET_TAUNT_EDGE;
    used_accel[slot]=inputs[slot].accel_sequence;used_taunt[slot]=inputs[slot].taunt_sequence;
    if(racer_online_now-last_input_seen[slot]>500) {input->flags=0;input->steering=input->pitch=input->thrust=input->charge_forward=0;}
    simulated_input[slot]=input_sequence[slot];
    copy(&simulated_controls[slot],input,sizeof(*input));
    return 1;
}
void racer_online_boost(unsigned char *pod,int *held,int *activate,float *forward) {
    int slot=pod_slot(pod);if(slot<0) return;
    charge_initialized|=1u<<slot;
    RacerNetInput *input=&inputs[slot];
    if(local_controls_blocked((unsigned int)slot)) {
        *held=*activate=0;*forward=0;input->flags&=~(RACER_NET_CHARGE_HELD|RACER_NET_BOOST_EDGE);input->charge_forward=0;return;
    }
    if(racer_online_remote(pod)) {
        *held=(input->flags&RACER_NET_CHARGE_HELD)!=0;
        *forward=input->charge_forward;
        if(boost_pending[slot]!=input->boost_sequence) {
            boost_pending[slot]=input->boost_sequence;boost_deadline[slot]=racer_online_now+500;
        }
        int pending=input->boost_sequence!=used_boost[slot];
        if(!*held || (int)(racer_online_now-boost_deadline[slot])>=0) {
            used_boost[slot]=input->boost_sequence;pending=0;
        }
        *activate=pending && I(pod,0x210)==2 && (I(pod,0x60)&0xA00000u)==0x200000u;
        if(*activate)used_boost[slot]=input->boost_sequence;
        if(racer_online_now-last_input_seen[slot]>500) {*held=*activate=0;*forward=0;}
    } else {
        input->flags&=~(RACER_NET_CHARGE_HELD|RACER_NET_BOOST_EDGE);
        if(*held) input->flags|=RACER_NET_CHARGE_HELD;
        if(*activate && I(pod,0x210)==2 && (I(pod,0x60)&0xA00000u)==0x200000u) {
            input->flags|=RACER_NET_BOOST_EDGE;++input->boost_sequence;
        }
        input->charge_forward=*forward;
    }
}
int racer_online_install_config(const RacerNetConfiguration *config) {
    if(!racer_net_valid_config(config)) return 0;
    int global_pilots[12];int own=-1;
    for(unsigned int i=0;i<config->entrants;++i) {
        global_pilots[i]=racer_find_pilot_key(config->racer[i].key);
        if(global_pilots[i]<0) {racer_format(racer_online_error,128,"A required racer mod is unavailable.");return 0;}
        if(config->racer[i].slot==racer_online_status.slot || (racer_online_status.slot>=12 && config->racer[i].slot==0)) own=(int)i;
    }
    if(own<0) return 0;
    clear(slot_native,sizeof(slot_native));for(int i=0;i<12;++i) slot_native[i]=-1;
    for(unsigned int native=0;native<config->entrants;++native) {
        unsigned int global=native==0?(unsigned int)own:native<=(unsigned int)own?native-1:native;
        native_slot[native]=config->racer[global].slot;slot_native[native_slot[native]]=native;pilots[native]=global_pilots[global];
    }
    copy(&racer_online_configuration,config,sizeof(*config));
    racer_set_online_race_settings(&config->settings);
    clear(inputs,sizeof(inputs));clear(input_sequence,sizeof(input_sequence));own_sim_seconds=0;
    clear(simulated_input,sizeof(simulated_input));clear(simulated_controls,sizeof(simulated_controls));
    clear(boost_pending,sizeof(boost_pending));clear(boost_deadline,sizeof(boost_deadline));
    clear(pod_report_sequence,sizeof(pod_report_sequence));pod_report_fresh=0;pod_restart_mask=0;own_placed=0;
    remote_previous_valid=remote_velocity_valid=0;arrival_offset_valid=0;own_deaths=own_wrecked=0;
    clear(used_accel,sizeof(used_accel));clear(used_boost,sizeof(used_boost));clear(used_taunt,sizeof(used_taunt));
    clear(applied_state,sizeof(applied_state));clear(applied_deaths,sizeof(applied_deaths));clear(applied_wreck,sizeof(applied_wreck));clear(applied_impact,sizeof(applied_impact));
    clear(applied_damage,sizeof(applied_damage));clear(&received_state,sizeof(received_state));
    clear(crashes,sizeof(crashes));clear(wrecked,sizeof(wrecked));
    score_seen_mask=0;
    for(unsigned int i=0;i<28;++i) last_seen[i]=racer_online_now;
    for(unsigned int i=0;i<12;++i) last_input_seen[i]=racer_online_now;
    racer_online_phase=RACER_ONLINE_PREPARING;racer_online_ready_mask=racer_online_loaded_mask=racer_online_dnf_mask=0;
    state_sequence=clock_applied_state=charge_initialized=0;installed=1;racer_online_error[0]=0;
    restarting=0;authoritative_fire_valid=0;racer_online_pause_reset();return 1;
}
void racer_online_reset_round(void) {
    pod_restart_mask=0;
    for(unsigned int slot=0;slot<12;++slot) if(pod_report_sequence[slot] && pod_report[slot].physical_time_us) {
        pod_restart_floor[slot]=pod_report[slot].physical_time_us;pod_restart_mask|=1u<<slot;
    }
    own_sim_seconds=0;own_deaths=own_wrecked=0;pod_report_fresh=0;remote_previous_valid=remote_velocity_valid=0;arrival_offset_valid=0;own_placed=0;
    clear(simulated_input,sizeof(simulated_input));clear(simulated_controls,sizeof(simulated_controls));
    clear(boost_pending,sizeof(boost_pending));clear(boost_deadline,sizeof(boost_deadline));
    charge_initialized=0;
    clear(applied_state,sizeof(applied_state));clear(applied_deaths,sizeof(applied_deaths));
    clear(applied_wreck,sizeof(applied_wreck));clear(applied_impact,sizeof(applied_impact));
    clear(applied_damage,sizeof(applied_damage));clear(&received_state,sizeof(received_state));
    clear(crashes,sizeof(crashes));clear(wrecked,sizeof(wrecked));
    score_seen_mask=clock_applied_state=0;racer_online_dnf_mask=0;
    for(unsigned int i=0;i<28;++i) last_seen[i]=racer_online_now;
    for(unsigned int i=0;i<12;++i) last_input_seen[i]=racer_online_now;
    authoritative_fire_valid=0;racer_online_pause_reset();restarting=1;
}
void racer_online_reset_control_history(void) {
    clear(last_control_epoch,sizeof(last_control_epoch));
    clear(last_control_sequence,sizeof(last_control_sequence));control_sequence=0;
    for(unsigned int i=0;i<QUEUE_COUNT;++i)queue[i].size=0;
}
int racer_online_can_broadcast(unsigned int messages) {
    if(!(racer_online_status.flags&2) || !racer_online_status.count || racer_online_status.count>28 ||
       !messages || messages>QUEUE_COUNT)return 0;
    unsigned int free=0;for(unsigned int i=0;i<QUEUE_COUNT;++i)if(!queue[i].size)++free;
    if(free<messages*(racer_online_status.count-1)) {
        racer_format(racer_online_error,128,"Online control queue is full. Check peer connections.");return 0;
    }
    return 1;
}
int racer_online_send(unsigned int type,int destination,const unsigned char *bytes,unsigned int size,int reliable) {
    if(!(racer_online_status.flags&2) || !racer_online_status.count) return 0;
    unsigned int epoch=racer_online_configuration.epoch;if(!epoch) epoch=1;
    unsigned int count=racer_net_write_message(outgoing,sizeof(outgoing),type,epoch,++control_sequence,bytes,size);
    if(!count) return 0;
    if(!reliable) return recomp_racer_network_send(destination,0,outgoing,count)==1;
    if(count>QUEUE_BYTES) return 0;
    unsigned int needed=destination<0?racer_online_status.count-1:1,free=0;
    for(unsigned int i=0;i<QUEUE_COUNT;++i) if(!queue[i].size) ++free;
    if(free<needed) {racer_format(racer_online_error,128,"Online control queue is full. Check peer connections.");return 0;}
    for(unsigned int member=0;member<(destination<0?racer_online_status.count:1);++member) {
        int to=destination<0?(int)racer_online_status.member[member].slot:destination;
        if(to==(int)racer_online_status.slot) continue;
        for(unsigned int i=0;i<QUEUE_COUNT;++i) if(!queue[i].size) {
            queue[i].destination=to;queue[i].size=count;queue[i].order=control_sequence;copy(queue[i].bytes,outgoing,count);break;
        }
    }
    return 1;
}
static void receive_limited(unsigned int *remaining) {
    while(*remaining) {
        --*remaining;
        int size=recomp_racer_network_receive(incoming,sizeof(incoming));if(size<=0) break;
        unsigned int sender=I(incoming,0),length=I(incoming,8);RacerNetMessageView message;
        if(sender>=28 || length!=(unsigned int)size-12 || !racer_net_read_message(&message,incoming+12,length)) continue;
        if(sender<12) last_seen[sender]=racer_online_now;
        if(message.type==RACER_NET_INPUT) {
            if(!(racer_online_status.flags&4) || sender>=12 || !racer_online_active() ||
               !(racer_online_configuration.human_mask&(1u<<sender)) || message.epoch!=racer_online_configuration.epoch ||
               !racer_net_sequence_newer(message.sequence,input_sequence[sender])) continue;
            RacerNetInput next;if(!racer_net_read_input(&next,message.payload,message.size)) continue;
            copy(&inputs[sender],&next,sizeof(next));input_sequence[sender]=message.sequence;last_input_seen[sender]=racer_online_now;
        } else if(message.type==RACER_NET_POD) {
            if(!(racer_online_status.flags&4) || sender>=12 || !racer_online_active() ||
               !(racer_online_configuration.human_mask&(1u<<sender)) || message.epoch!=racer_online_configuration.epoch ||
               (pod_report_sequence[sender] && !racer_net_sequence_newer(message.sequence,pod_report_sequence[sender])) ||
               restarting) continue;
            static RacerNetPodState candidate;unsigned int one_way=0;
            if(!racer_net_read_pod(&candidate,&one_way,message.payload,message.size) || candidate.slot!=sender) continue;
            if(pod_restart_mask&(1u<<sender)) {
                if(candidate.physical_time_us>=pod_restart_floor[sender]) {pod_report_sequence[sender]=message.sequence;continue;}
                pod_restart_mask&=~(1u<<sender);
            }
            copy(&pod_report[sender],&candidate,sizeof(candidate));
            pod_report_one_way[sender]=one_way;pod_report_ms[sender]=racer_online_now;
            pod_report_sequence[sender]=message.sequence;pod_report_fresh|=1u<<sender;
        } else if(message.type==RACER_NET_STATE) {
            if((racer_online_status.flags&4) || sender!=0 || !racer_online_active() ||
               message.epoch!=racer_online_configuration.epoch || !racer_net_sequence_newer(message.sequence,state_sequence)) continue;
            RacerNetRaceState *next=&received_candidate;
            if(!racer_net_read_state(next,message.payload,message.size) || next->count!=racer_online_configuration.entrants) continue;
            unsigned int mask=0;for(unsigned int i=0;i<next->count;++i) mask|=1u<<next->pod[i].slot;
            if(mask!=racer_net_grid_mask(&racer_online_configuration)) continue;
            copy(&received_state,next,sizeof(*next));state_sequence=message.sequence;state_received_ms=racer_online_now;
            racer_online_pause_received(next->pause);
            for(unsigned int i=0;i<next->count;++i) {
                unsigned int slot=next->pod[i].slot;
                if(slot!=racer_online_status.slot) {copy(&inputs[slot],&next->pod[i].input,sizeof(RacerNetInput));input_sequence[slot]=next->pod[i].input_sequence;last_seen[slot]=last_input_seen[slot]=racer_online_now;}
            }
        } else {
            if(I(incoming,4) && message.type!=RACER_NET_HELLO) {
                if(last_control_epoch[sender]==message.epoch && !racer_net_sequence_newer(message.sequence,last_control_sequence[sender])) continue;
                last_control_epoch[sender]=message.epoch;last_control_sequence[sender]=message.sequence;
            }
            racer_online_control_message(sender,&message);
        }
    }
}
static void receive(void) {
    unsigned int remaining=64;receive_limited(&remaining);
}
static void correct_follow_cameras(unsigned char *pod,const float before[12],const float *step,int discontinuity) {
    float delta[3],rotation[3][3];
    int rotate=step!=0 || discontinuity;
    for(unsigned int j=0;j<3;++j) delta[j]=F(pod,0x50+j*4)-before[9+j];
    if(!rotate && delta[0]==0 && delta[1]==0 && delta[2]==0) return;
    if(step) for(unsigned int r=0;r<3;++r) for(unsigned int c=0;c<3;++c)rotation[r][c]=step[r*3+c];
    else if(discontinuity) for(unsigned int r=0;r<3;++r) for(unsigned int c=0;c<3;++c) {
        rotation[r][c]=0;
        for(unsigned int k=0;k<3;++k) rotation[r][c]+=F(pod,0x20+affine_indices[k*3+r]*4)*before[k*3+c];
    }
    int count=func_8003F7B8(0x634D616Eu);
    for(int i=0;i<count;++i) {
        unsigned char *camera=func_8003F714(0x634D616Eu,i);if(!camera || *(void **)(camera+0xF4)!=pod) continue;
        if(discontinuity) {
            void racer_cut_camera_interpolation(unsigned int view);
            racer_cut_camera_interpolation(I(camera,0x74));
        }
        unsigned int mode=I(camera,0x7C);if(mode!=1 && mode!=2 && mode!=4 && mode!=5) continue;
        static const unsigned short matrices[4]={0x20,0x108,0x224,0x264};
        for(unsigned int m=0;m<4;++m) {
            unsigned char *matrix=camera+matrices[m];
            if(rotate) {
                float original[12];for(unsigned int j=0;j<12;++j) original[j]=F(matrix,affine_indices[j]*4);
                for(unsigned int axis=0;axis<3;++axis) for(unsigned int r=0;r<3;++r) {
                    float value=0;for(unsigned int c=0;c<3;++c) value+=rotation[r][c]*original[axis*3+c];
                    F(matrix,affine_indices[axis*3+r]*4)=value;
                }
                for(unsigned int r=0;r<3;++r) {
                    float value=F(pod,0x50+r*4);
                    for(unsigned int c=0;c<3;++c) value+=rotation[r][c]*(original[9+c]-before[9+c]);
                    F(matrix,0x30+r*4)=value;
                }
            } else for(unsigned int j=0;j<3;++j) F(matrix,0x30+j*4)+=delta[j];
        }
    }
}
static __attribute__((noinline)) void correct_model_history(unsigned char *pod,const float before[12],const float *step,int discontinuity) {
    float delta[3];
    for(unsigned int j=0;j<3;++j)delta[j]=F(pod,0x50+j*4)-before[9+j];
    if(!discontinuity && !step && delta[0]==0 && delta[1]==0 && delta[2]==0)return;
    float cut_rotation[9];const float *rebase=step;
    if(discontinuity && !rebase) {
        for(unsigned int r=0;r<3;++r)for(unsigned int c=0;c<3;++c) {
            float value=0;
            for(unsigned int k=0;k<3;++k)value+=F(pod,0x20+affine_indices[k*3+r]*4)*before[k*3+c];
            cut_rotation[r*3+c]=value;
        }
        rebase=cut_rotation;
    }
    if(rebase)for(unsigned int n=0;n<2;++n) {
        unsigned int offset=0x1E48+n*12;float original[3];
        for(unsigned int j=0;j<3;++j)original[j]=F(pod,offset+j*4);
        for(unsigned int r=0;r<3;++r) {
            float value=0;for(unsigned int c=0;c<3;++c)value+=rebase[r*3+c]*original[c];
            F(pod,offset+r*4)=value;
        }
    }
    for(unsigned int n=0;n<18;++n) {
        unsigned char *matrix=pod+0x19BC+n*64;
        if(discontinuity)copy(matrix,pod+0x20,64);
        else if(step) {
            float original[12];for(unsigned int j=0;j<12;++j)original[j]=F(matrix,affine_indices[j]*4);
            for(unsigned int axis=0;axis<3;++axis)for(unsigned int r=0;r<3;++r) {
                float value=0;for(unsigned int c=0;c<3;++c)value+=step[r*3+c]*original[axis*3+c];
                F(matrix,affine_indices[axis*3+r]*4)=value;
            }
            for(unsigned int r=0;r<3;++r) {
                float value=F(pod,0x50+r*4);
                for(unsigned int c=0;c<3;++c)value+=step[r*3+c]*(original[9+c]-before[9+c]);
                F(matrix,0x30+r*4)=value;
            }
        } else for(unsigned int j=0;j<3;++j)F(matrix,0x30+j*4)+=delta[j];
    }
}
static void remote_position(unsigned int slot,const RacerNetPodState *state,int discontinuity,unsigned int age_us,float out[3]) {
    unsigned int bit=1u<<slot;
    for(unsigned int j=0;j<3;++j) out[j]=state->pose[9+j];
    if(discontinuity) {remote_previous_valid&=~bit;remote_velocity_valid&=~bit;arrival_offset_valid&=~bit;}
    if(remote_previous_valid&bit) {
        unsigned int dt=state->physical_time_us-remote_previous_us[slot];
        if(state->physical_time_us>remote_previous_us[slot] && dt<=EXTRAPOLATION_LIMIT_US) {
            float speed=0;
            for(unsigned int j=0;j<3;++j) {
                remote_velocity[slot][j]=(out[j]-remote_previous[slot][j])/((float)dt*1e-6f);
                speed+=remote_velocity[slot][j]*remote_velocity[slot][j];
            }
            if(speed<=4000.0f*4000.0f) remote_velocity_valid|=bit;else remote_velocity_valid&=~bit;
        } else if(state->physical_time_us!=remote_previous_us[slot]) remote_velocity_valid&=~bit;
        else {
            for(unsigned int j=0;j<3;++j) if(out[j]!=remote_previous[slot][j]) remote_velocity_valid&=~bit;
        }
    }
    for(unsigned int j=0;j<3;++j) remote_previous[slot][j]=out[j];
    remote_previous_us[slot]=state->physical_time_us;remote_previous_valid|=bit;
    if(!(remote_velocity_valid&bit) || !age_us || (state->flags0&0x5000u)) return;
    if(age_us>EXTRAPOLATION_LIMIT_US) age_us=EXTRAPOLATION_LIMIT_US;
    float seconds=(float)age_us*1e-6f;
    for(unsigned int j=0;j<3;++j) out[j]+=remote_velocity[slot][j]*seconds;
}
static void apply_remote_state(unsigned char *pod,int slot,const RacerNetPodState *state,unsigned int age_us,unsigned int tag) {
    int seen=applied_state[slot]!=0;
    unsigned int impact_start=(state->flags1&0x4000u) && !applied_impact[slot];
    applied_impact[slot]=state->flags1&0x4000u;
    int discontinuity=!seen || (applied_wreck[slot]!=((state->flags0&0x4000)!=0)) || applied_deaths[slot]!=state->deaths;
    unsigned int ownership=slot_native[slot]==0?0x20:0x40;
    int host_finished=(racer_online_status.flags&4) && (I(pod,0x64)&0x02000000u);
    if((state->flags1&0x02000000u) || host_finished) ownership=0x80;
    unsigned int wreck=(state->flags0&0x4000)!=0;
    int commit_wreck=wreck && (!seen || !applied_wreck[slot] || applied_deaths[slot]!=state->deaths);
    applied_wreck[slot]=wreck;applied_deaths[slot]=state->deaths;applied_state[slot]=tag;
    for(unsigned int j=0;j<3;++j) {
        float error=state->pose[9+j]-F(pod,0x50+j*4);
        if(error>1000 || error<-1000) discontinuity=1;
    }
    float position[3],before[12];
    remote_position((unsigned int)slot,state,discontinuity,age_us,position);
    for(unsigned int j=0;j<12;++j) before[j]=F(pod,0x20+affine_indices[j]*4);
    for(unsigned int j=0;j<9;++j) F(pod,0x20+affine_indices[j]*4)=state->pose[j];
    for(unsigned int j=0;j<3;++j) F(pod,0x50+j*4)=position[j];
    if(discontinuity) correct_follow_cameras(pod,before,0,1);
    if(commit_wreck) {
        I(pod,0x60)=(I(pod,0x60)&~0x40EFu)|ownership|(state->flags0&15u)|0x1000u;
        racer_native_death_request(pod);
        for(unsigned int j=0;j<12;++j)F(pod,0x20+affine_indices[j]*4)=state->pose[j];
    }
    for(unsigned int j=0;j<3;++j) F(pod,0x16C+j*4)=F(pod,0x2CC+j*4)=F(pod,0x50+j*4);
    for(unsigned int j=0;j<32;++j) F(pod,motion_offsets[j])=state->motion[j];
    int seen_damage=seen && !discontinuity;
    for(unsigned int j=0;j<6;++j) {
        unsigned int status=racer_online_engine_snapshot(I(pod,0x2A0+j*4),state->engine_status[j],
            state->health[j],applied_damage[slot][j],F(pod,0x288+j*4),seen_damage);
        F(pod,0x288+j*4)=applied_damage[slot][j]=state->health[j];
        I(pod,0x2A0+j*4)=status;
        authoritative_fire[slot][j]=state->engine_status[j]&AUTHORITATIVE_FIRE_BITS;
    }
    authoritative_fire_valid|=1u<<slot;
    I(pod,0x60)=(racer_online_pod_flags0(I(pod,0x60),state->flags0)&~0x10E0u)|ownership;
    unsigned int flags1=(racer_online_pod_flags1(I(pod,0x64),state->flags1)&~RACER_NET_IMPACT_FLAGS1)|(state->flags1&RACER_NET_IMPACT_FLAGS1);
    if(host_finished) flags1|=0x02000000u;
    I(pod,0x64)=flags1;
    I(pod,0x210)=state->charge_state;
    if(impact_start && (racer_online_configuration.human_mask&(1u<<slot)) &&
       !(state->flags0&0x7000u) && !(flags1&0x02000000u) && !(state->score_flags&2u) && !state->dnf) {
        int side=((state->flags1&0x8000u)?2:0)|((state->flags1&0x10000u)?1:0);
        racer_online_commit_engine_hit(pod,side);
    }
    if(discontinuity) {
        correct_model_history(pod,before,0,1);
        struct RacerNode **parts=*(struct RacerNode ***)(pod+0x344);
        struct RacerNode *root=parts?parts[0]:*(struct RacerNode **)(pod+0x348);
        if(root) racer_reset_node_interpolation(root);
    }
}
void racer_online_before_pod(unsigned char *pod) {
    if(!racer_online_active() || restarting) return;
    int slot=pod_slot(pod);if(slot<0) return;
    if(racer_online_status.flags&4) {
        unsigned int bit=1u<<slot;
        if(!(pod_report_fresh&bit) || !racer_online_remote(pod) || !racer_online_human(pod)) return;
        pod_report_fresh&=~bit;
        unsigned int waited=racer_online_now-pod_report_ms[slot];
        unsigned int jitter=arrival_jitter_us((unsigned int)slot,pod_report[slot].physical_time_us,pod_report_ms[slot]);
        apply_remote_state(pod,slot,&pod_report[slot],pod_report_one_way[slot]+jitter+(waited<1000?waited*1000u:1000000u),
            pod_report_sequence[slot]|1u);
        return;
    }
    if(!state_sequence || applied_state[slot]==state_sequence) return;
    const RacerNetPodState *state=0;
    for(unsigned int i=0;i<received_state.count;++i) if(received_state.pod[i].slot==(unsigned int)slot) state=&received_state.pod[i];
    if(!state) return;
    if(!racer_online_remote(pod)) {
        if(!own_placed) {
            own_placed=1;
            if(racer_online_start_is_mid_race() && !state->dnf && !(state->score_flags&2u) &&
               !(state->flags1&0x02000000u) && state->physical_time_us) {
                applied_state[slot]=0;
                apply_remote_state(pod,slot,state,racer_online_one_way_us(),state_sequence);
                return;
            }
        }
        applied_state[slot]=state_sequence;
        if(((state->flags1&0x02000000u) || state->dnf || (state->score_flags&2u)) && !(I(pod,0x64)&0x02000000u)) {
            I(pod,0x60)=(I(pod,0x60)&~0xE0u)|0x80;I(pod,0x64)|=0x02000000u;
        }
        return;
    }
    {
        unsigned int waited=racer_online_now-state_received_ms;
        unsigned int age=racer_online_one_way_us()+arrival_jitter_us((unsigned int)slot,state->physical_time_us,state_received_ms)+
            (waited<1000?waited*1000u:1000000u);
        apply_remote_state(pod,slot,state,age,state_sequence);
    }
}
void racer_online_apply_scores(unsigned char *judge) {
    if((racer_online_status.flags&4) || !received_state.count || !racer_scores) return;
    racer_online_dnf_mask=0;
    for(unsigned int i=0;i<received_state.count;++i) {
        RacerNetPodState *state=&received_state.pod[i];int index=slot_native[state->slot];if(index<0) continue;
        unsigned char *score=racer_scores+index*0x88;
        if(state->dnf)racer_online_dnf_mask|=1u<<state->slot;
        unsigned int old_lap=I(score,0x78),old_flags=I(score,8);
        *(short *)(score+0x5C)=state->place?(short)state->place:-1;I(score,0x78)=state->lap;
        crashes[state->slot]=state->deaths;
        F(score,0x74)=(float)state->total_ms*.001f;
        for(unsigned int j=0;j<5;++j) F(score,0x60+j*4)=(float)state->lap_ms[j]*.001f;
        I(score,8)=(I(score,8)&~3u)|(state->score_flags&3u);
        if(judge) racer_online_notify_score(judge,score,old_lap,old_flags,(score_seen_mask&(1u<<state->slot))!=0);
        score_seen_mask|=1u<<state->slot;
    }
    if(judge) {
        if(received_state.phase==1 && (I(judge,8)&15)==0 && racer_online_phase>=RACER_ONLINE_RACING)
            racer_online_begin_race(judge);
        unsigned int phase=I(judge,8)&15;
        if(received_state.phase==2 && racer_online_phase==RACER_ONLINE_FINISHED &&
           (phase==0 || phase==1 || phase==4 || phase==5)) {
            I(judge,8)=(I(judge,8)&~15u)|2;F(judge,0xC)=0;
        }
        if(received_state.phase==1 && (I(judge,8)&15)==1 && clock_applied_state!=state_sequence) {
            F(judge,0xC)=(float)received_state.clock_ms*.001f;clock_applied_state=state_sequence;
        }
    }
}
static void record_own_sim_clock(void) {
    if(racer_online_phase==RACER_ONLINE_RACING && racer_judge && (I(racer_judge,8)&15u)==1 &&
       racer_frame_delta_seconds>=0 && racer_frame_delta_seconds<=3600)own_sim_seconds+=racer_frame_delta_seconds;
}
static void fill_pod_state(RacerNetPodState *out,unsigned int index,unsigned char *score,unsigned char *pod) {
    unsigned int slot=(unsigned int)native_slot[index];out->slot=slot;
    out->input_sequence=simulated_input[slot];out->flags0=I(pod,0x60)&~RACER_NET_LOCAL_POD_FLAGS0;out->flags1=I(pod,0x64)&~RACER_NET_LOCAL_POD_FLAGS1;
    int place=*(short *)(score+0x5C);
    out->place=place>0?(unsigned int)place:0;out->lap=I(score,0x78);out->total_ms=millis(F(score,0x74));
    for(unsigned int j=0;j<5;++j) out->lap_ms[j]=millis(F(score,0x60+j*4));
    for(unsigned int j=0;j<12;++j) out->pose[j]=F(pod,0x20+affine_indices[j]*4);
    for(unsigned int j=0;j<32;++j) out->motion[j]=F(pod,motion_offsets[j]);
    int human=(racer_online_configuration.human_mask&(1u<<slot))!=0;
    out->charge_state=human && (charge_initialized&(1u<<slot)) && (out->flags0&15u)==2?(unsigned int)I(pod,0x210):0;
    if(!out->charge_state) out->motion[27]=0;
    for(unsigned int j=0;j<6;++j) {out->health[j]=F(pod,0x288+j*4);out->engine_status[j]=I(pod,0x2A0+j*4)&~3u;}
    copy(&out->input,&simulated_controls[slot],sizeof(RacerNetInput));
    out->score_flags=I(score,8);out->dnf=(racer_online_dnf_mask>>slot)&1;
}
int racer_online_publish_state(unsigned char *judge,int reliable) {
    if(!racer_scores || !judge) return 0;
    static RacerNetRaceState state;clear(&state,sizeof(state));state.phase=I(judge,8)&15;
    racer_online_pause_word(&state.pause);
    state.clock_ms=millis(F(judge,0xC));state.count=racer_online_racers();
    for(unsigned int i=0;i<state.count;++i) {
        unsigned char *score=racer_scores+i*0x88,*pod=*(unsigned char **)(score+0x84);if(!pod) return 0;
        RacerNetPodState *out=&state.pod[i];fill_pod_state(out,i,score,pod);
        unsigned int slot=out->slot,dead=(I(pod,0x60)&0x4000)!=0;
        if(slot<12 && racer_online_remote(pod) && racer_online_human(pod) && applied_state[slot]) crashes[slot]=applied_deaths[slot];
        else if(dead && !wrecked[slot]) ++crashes[slot];
        wrecked[slot]=dead;
        out->deaths=crashes[slot];
        out->physical_time_us=micros((double)F(judge,0xC));
    }
    if(reliable && !racer_online_can_broadcast(1))return 0;
    unsigned int size=racer_net_write_state(payload,sizeof(payload),&state);if(!size) return 0;
    for(unsigned int member=0;member<racer_online_status.count && member<28;++member) {
        unsigned int slot=racer_online_status.member[member].slot;
        if(slot==racer_online_status.slot)continue;
        if(!racer_online_send(RACER_NET_STATE,(int)slot,payload,size,reliable) && reliable)return 0;
    }
    return 1;
}
static void send_own_pod(unsigned int slot,unsigned char *pod) {
    int index=slot_native[slot];if(index<0 || !racer_scores) return;
    unsigned int dead=(I(pod,0x60)&0x4000)!=0;
    if(dead && !own_wrecked) ++own_deaths;own_wrecked=dead;
    static RacerNetPodState own;clear(&own,sizeof(own));
    fill_pod_state(&own,(unsigned int)index,racer_scores+index*0x88,pod);
    own.deaths=own_deaths;own.physical_time_us=micros(own_sim_seconds);own.dnf=0;
    unsigned int size=racer_net_write_pod(payload,sizeof(payload),&own,racer_online_one_way_us());
    if(!size) return;
    unsigned int bytes=racer_net_write_message(outgoing,sizeof(outgoing),RACER_NET_POD,
        racer_online_configuration.epoch,input_sequence[slot],payload,size);
    if(bytes) recomp_racer_network_send(0,0,outgoing,bytes);
}
static int service_status(void) {
    clock_update();
    if(recomp_racer_network_status(&racer_online_status,sizeof(racer_online_status))!=(int)sizeof(racer_online_status) || racer_online_status.magic!=0x524E5331) return 0;
    unsigned int members=0;for(unsigned int i=0;i<racer_online_status.count && i<28;++i) members|=1u<<racer_online_status.member[i].slot;
    int changed=members!=prior_members || (racer_online_status.flags&6)!=(prior_flags&6);
    for(unsigned int i=0;i<sizeof(prior_room_code);++i) {
        if(prior_room_code[i]!=racer_online_status.code[i])changed=1;
        prior_room_code[i]=racer_online_status.code[i];
    }
    for(unsigned int i=0;i<racer_online_status.count && i<28;++i) {
        RacerOnlineMember *m=&racer_online_status.member[i];unsigned int slot=m->slot;
        if(prior_identity[slot][0]!=m->identity[0] || prior_identity[slot][1]!=m->identity[1]) {
            changed=1;prior_identity[slot][0]=m->identity[0];prior_identity[slot][1]=m->identity[1];
            peer_retry[slot]=racer_online_now+((racer_online_status.flags&4)?12000:20000);
            last_control_epoch[slot]=last_control_sequence[slot]=0;
        }
        int host=(racer_online_status.flags&4)!=0;
        if((racer_online_status.flags&1) && slot!=racer_online_status.slot && (host || slot==0) && !(m->flags&2) &&
            (int)(racer_online_now-peer_retry[slot])>=0) {
            recomp_racer_network_command(3,slot);peer_retry[slot]=racer_online_now+(host?15000:20000);
        }
    }
    if(changed) {
        for(unsigned int i=0;i<QUEUE_COUNT;++i) if(queue[i].size && !(members&(1u<<queue[i].destination))) queue[i].size=0;
        prior_members=members;prior_flags=racer_online_status.flags;racer_online_members_changed();
    }
    return 1;
}
void racer_online_receive_before_update(void) {
    source_receive_early=0;
    if(!racer_online_active() || racer_online_phase<RACER_ONLINE_COUNTDOWN ||
       racer_online_phase>RACER_ONLINE_FINISHED || !(racer_online_status.flags&2) ||
       !racer_hangar || I(racer_hangar,8)!=3)return;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge || judge!=racer_judge || (*(unsigned short *)(judge+6)&0x1000))return;
    source_receive_remaining=64;source_receive_early=1;
    if(service_status())receive_limited(&source_receive_remaining);
}
void racer_update_online(void) {
    unsigned int early=source_receive_early,remaining=source_receive_remaining;
    source_receive_early=0;
    if(!service_status())return;
    if(early)receive_limited(&remaining);else receive();
    for(unsigned int i=0;i<QUEUE_COUNT;++i) if(queue[i].size) {
        int earlier=0;
        for(unsigned int j=0;j<QUEUE_COUNT;++j) if(queue[j].size && queue[j].destination==queue[i].destination &&
            racer_net_sequence_newer(queue[i].order,queue[j].order)) earlier=1;
        if(!earlier && recomp_racer_network_send(queue[i].destination,1,queue[i].bytes,queue[i].size)==1) queue[i].size=0;
    }
    racer_online_service_clock();
    if(!racer_online_active()) {restarting=0;return;}
    unsigned char *judge=racer_hangar && I(racer_hangar,8)==3?func_8003F714(0x4A646765u,0):0;
    if(restarting) {
        if(!judge || judge!=racer_judge || (*(unsigned short *)(judge+6)&0x1000) || (I(judge,8)&15)==6) return;
        restarting=0;pod_report_fresh=0;
    }
    if(!judge || judge!=racer_judge) return;
    if(racer_scores) {
        for(unsigned int i=0;i<racer_online_racers();++i) {
            unsigned int slot=(unsigned int)native_slot[i];
            unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);
            if(slot>=12 || !pod || !(authoritative_fire_valid&(1u<<slot)) || !racer_online_remote(pod)) continue;
            if((racer_online_status.flags&4) && !racer_online_human(pod)) continue;
            for(unsigned int j=0;j<6;++j)
                I(pod,0x2A0+j*4)=(I(pod,0x2A0+j*4)&~AUTHORITATIVE_FIRE_BITS)|authoritative_fire[slot][j];
        }
    }
    if(racer_online_status.flags&4) racer_online_publish_state(judge,0);
    else if(racer_online_status.slot<12 && racer_online_phase>=RACER_ONLINE_COUNTDOWN) {
        unsigned int slot=racer_online_status.slot,size=racer_net_write_input(payload,sizeof(payload),&inputs[slot]);
        unsigned int bytes=racer_net_write_message(outgoing,sizeof(outgoing),RACER_NET_INPUT,
            racer_online_configuration.epoch,input_sequence[slot],payload,size);
        if(bytes) recomp_racer_network_send(0,0,outgoing,bytes);
        int index=slot_native[slot];unsigned char *pod=index>=0?*(unsigned char **)(racer_scores+index*0x88+0x84):0;
        if(pod && !racer_online_frozen()) {
            record_own_sim_clock();
            send_own_pod(slot,pod);
        }
    }
    for(unsigned int slot=0;slot<12;++slot) if(racer_online_phase==RACER_ONLINE_RACING &&
        (racer_online_configuration.human_mask&(1u<<slot)) && slot!=racer_online_status.slot) {
        if(racer_online_now-last_seen[slot]>30000) {
            if(racer_online_status.flags&4) {
                int index=slot_native[slot];
                if(index>=0 && !(I(racer_scores+index*0x88,8)&2)) racer_online_dnf_mask|=1u<<slot;
            }
            else if(slot==0) {racer_online_phase=RACER_ONLINE_ERROR;racer_format(racer_online_error,128,"The host disconnected. This round has not been scored.");}
        }
    }
}
