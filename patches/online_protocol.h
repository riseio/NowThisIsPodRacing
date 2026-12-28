#pragma once
#include "season.h"
#include "race_type.h"
#include "race_settings.h"

enum {RACER_NET_VERSION=6,RACER_NET_PACKET_LIMIT=16384,RACER_NET_HEADER_BYTES=24,
    RACER_NET_CONFIG_BYTES=1192,RACER_NET_CHECKPOINT_BYTES=2292};
enum RacerNetMessage {RACER_NET_HELLO=1,RACER_NET_CONFIG,RACER_NET_READY,RACER_NET_START,
    RACER_NET_INPUT,RACER_NET_STATE,RACER_NET_RESULTS,RACER_NET_ADVANCE,RACER_NET_LEAVE,RACER_NET_CHECKPOINT,
    RACER_NET_PING,RACER_NET_PONG,RACER_NET_PAUSE,RACER_NET_RESTART,RACER_NET_POD};
enum {RACER_NET_PAUSED=1,RACER_NET_PAUSE_OWNER_SHIFT=8,RACER_NET_PAUSE_RESUME_SHIFT=16};
enum {RACER_NET_ACCEL=1,RACER_NET_BRAKE=2,RACER_NET_REPAIR=4,RACER_NET_LOOK_BACK=8,
    RACER_NET_ROLL_LEFT=16,RACER_NET_ROLL_RIGHT=32,RACER_NET_TILT=64,RACER_NET_TWIN=128,
    RACER_NET_CHARGE_HELD=256,RACER_NET_ACCEL_EDGE=512,RACER_NET_BOOST_EDGE=1024,RACER_NET_TAUNT_EDGE=2048};

typedef struct {
    unsigned int flags,accel_sequence,boost_sequence,taunt_sequence;
    float steering,pitch,thrust,charge_forward;
} RacerNetInput;
typedef struct {
    unsigned int type,epoch,sequence,size;
    const unsigned char *payload;
} RacerNetMessageView;
typedef struct {
    unsigned int slot,key[2],identity[2];
    unsigned char upgrades[7],condition[7];
    char name[49];
} RacerNetEntrant;
typedef struct {
    unsigned int epoch,race_type,entrants,rounds,round,human_mask;
    RacerRaceSettings settings;
    RacerSeasonCourse schedule[32];
    RacerNetEntrant racer[12];
} RacerNetConfiguration;
enum {RACER_NET_POSE_FLOATS=12,RACER_NET_MOTION_FLOATS=32,RACER_NET_POD_BYTES=332};
typedef struct {
    unsigned int slot,input_sequence,flags0,flags1,deaths,place,lap,total_ms,lap_ms[5];
    float pose[12],motion[32],health[6];
    unsigned int engine_status[6];
    RacerNetInput input;
    unsigned int charge_state,score_flags,dnf,physical_time_us;
} RacerNetPodState;
typedef struct {
    unsigned int phase,clock_ms,count,pause;
    RacerNetPodState pod[12];
} RacerNetRaceState;

unsigned int racer_net_write_message(unsigned char *,unsigned int capacity,unsigned int type,
    unsigned int epoch,unsigned int sequence,const unsigned char *payload,unsigned int size);
int racer_net_read_message(RacerNetMessageView *,const unsigned char *,unsigned int size);
unsigned int racer_net_write_input(unsigned char *,unsigned int,const RacerNetInput *);
int racer_net_read_input(RacerNetInput *,const unsigned char *,unsigned int);
unsigned int racer_net_write_config(unsigned char *,unsigned int,const RacerNetConfiguration *);
int racer_net_read_config(RacerNetConfiguration *,const unsigned char *,unsigned int);
int racer_net_read_legacy_config(RacerNetConfiguration *,const unsigned char *,unsigned int);
unsigned int racer_net_grid_mask(const RacerNetConfiguration *);
unsigned int racer_net_human_count(const RacerNetConfiguration *);
unsigned int racer_net_write_entrant(unsigned char *,unsigned int,const RacerNetEntrant *);
int racer_net_read_entrant(RacerNetEntrant *,const unsigned char *,unsigned int);
unsigned int racer_net_checksum(const unsigned char *,unsigned int);
int racer_net_valid_config(const RacerNetConfiguration *);
int racer_net_sequence_newer(unsigned int next,unsigned int previous);
unsigned int racer_net_write_state(unsigned char *,unsigned int,const RacerNetRaceState *);
int racer_net_read_state(RacerNetRaceState *,const unsigned char *,unsigned int);
unsigned int racer_net_write_pod(unsigned char *,unsigned int,const RacerNetPodState *,unsigned int one_way_us);
int racer_net_read_pod(RacerNetPodState *,unsigned int *one_way_us,const unsigned char *,unsigned int);
unsigned int racer_net_word(const unsigned char *);
void racer_net_put_word(unsigned char *,unsigned int);
