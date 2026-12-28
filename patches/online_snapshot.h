#pragma once

enum {RACER_NET_LOCAL_POD_FLAGS0=0x30000000u};
static inline unsigned int racer_online_pod_flags0(unsigned int local,unsigned int shared) {
    return (shared&~RACER_NET_LOCAL_POD_FLAGS0)|(local&RACER_NET_LOCAL_POD_FLAGS0);
}

enum {RACER_NET_LOCAL_POD_FLAGS1=0x05000000u,RACER_NET_IMPACT_FLAGS1=0x1C000u};
enum {RACER_NET_PREDICTED_POD_FLAGS1=0x200u};
static inline unsigned int racer_online_pod_flags1(unsigned int local,unsigned int shared) {
    return (shared&~RACER_NET_LOCAL_POD_FLAGS1)|(local&RACER_NET_LOCAL_POD_FLAGS1);
}

static inline unsigned int racer_online_engine_snapshot(unsigned int local,
        unsigned int shared,float damage,float previous_damage,float local_damage,
        int previously_seen) {
    unsigned int result=(shared&~3u)|(local&3u);
    if(previously_seen && damage>previous_damage && damage>local_damage)result|=1u;
    return result;
}
