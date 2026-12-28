#pragma once
enum {RACER_CONNECT_BROWSE=1,RACER_CONNECT_HOST,RACER_CONNECT_JOIN,
    RACER_CONNECT_WATCH,RACER_CONNECT_COPY,RACER_CONNECT_LEAVE,
    RACER_CONNECT_NEARBY_JOIN,RACER_CONNECT_NEARBY_WATCH,RACER_CONNECT_NAME,
    RACER_CONNECT_HELP,RACER_CONNECT_ADDRESS,RACER_CONNECT_SPECTATORS,
    RACER_CONNECT_JOIN_ADDRESS,RACER_CONNECT_COPY_ADDRESS,
    RACER_CONNECT_QUICK_HOSTS=16};
enum {RACER_CONNECTION_VERSION=5};
typedef struct {unsigned int slot,identity[2];} RacerRoomRacer;
typedef struct {unsigned int count;RacerRoomRacer racer[12];} RacerRoomRoster;
typedef struct {unsigned int flags,racers;char name[64],key[68];} RacerNearbyConnection;
typedef struct {unsigned int flags,racers;char name[52],address[64];} RacerRecentConnection;
typedef struct {
    unsigned int version,flags,count,serial;
    char name[64],room[64],connection[256],error[256],notice[256];
    RacerNearbyConnection nearby[16];
    char address[64];
    unsigned int command_serial[16],command_failed,recent_count,reserved[2];
    RacerRecentConnection recent[8];
} RacerConnectionStatus;
#ifdef __cplusplus
static_assert(sizeof(RacerNearbyConnection)==140 && sizeof(RacerRecentConnection)==124 && sizeof(RacerConnectionStatus)==4288,"Connection-service wire layout");
static_assert(sizeof(RacerRoomRoster)==148,"Room roster bridge layout");
#else
_Static_assert(sizeof(RacerNearbyConnection)==140 && sizeof(RacerRecentConnection)==124 && sizeof(RacerConnectionStatus)==4288,"Connection-service wire layout");
_Static_assert(sizeof(RacerRoomRoster)==148,"Room roster bridge layout");
#endif
int recomp_racer_connection_status(void *,unsigned int);
int recomp_racer_connection_request(unsigned int,unsigned int,const char *,unsigned int);
int racer_multiplayer_main_owns_screen(void);
int racer_multiplayer_connection_owns_screen(void);
void racer_multiplayer_main(unsigned char *);
void racer_render_multiplayer_connection(void);
