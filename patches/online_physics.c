#include "gameplay.h"
#include "online_game.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))

static int full_remote(const unsigned char *pod) {
    return (I(pod,0x60)&0x40) && racer_online_human(pod);
}
float racer_native_engine_contacts(void *,float *,float,float,float *);
float racer_online_native_engine_contacts(void *,float *,float,float,float *);
RECOMP_PATCH float func_80066144(unsigned char *pod,float *position,float height,float clearance,float *normal) {
    return full_remote(pod)?racer_online_native_engine_contacts(pod,position,height,clearance,normal):
        racer_native_engine_contacts(pod,position,height,clearance,normal);
}
void racer_native_surface_state(void *);void racer_online_native_surface_state(void *);
RECOMP_PATCH void func_80066A80(unsigned char *pod) {
    if(full_remote(pod)) racer_online_native_surface_state(pod);else racer_native_surface_state(pod);
}
void racer_native_body_alignment(void *,float *,void *);void racer_online_native_body_alignment(void *,float *,void *);
RECOMP_PATCH void func_80067C70(unsigned char *pod,float *position,void *normal) {
    if(full_remote(pod)) racer_online_native_body_alignment(pod,position,normal);else racer_native_body_alignment(pod,position,normal);
}
void racer_native_body_motion(void *,float *,float *,void *);void racer_online_native_body_motion(void *,float *,float *,void *);
RECOMP_PATCH void func_8006907C(unsigned char *pod,float *position,float *result,void *direction) {
    if(full_remote(pod)) racer_online_native_body_motion(pod,position,result,direction);else racer_native_body_motion(pod,position,result,direction);
}
float racer_native_ground_contacts(void *,float *,void *,float *,void *);
float racer_online_native_ground_contacts(void *,float *,void *,float *,void *);
RECOMP_PATCH float func_8006A49C(unsigned char *pod,float *position,void *previous,float *normal,void *response) {
    return full_remote(pod)?racer_online_native_ground_contacts(pod,position,previous,normal,response):
        racer_native_ground_contacts(pod,position,previous,normal,response);
}
float racer_native_flight_contacts(void *,float *,void *,float *,void *);
float racer_online_native_flight_contacts(void *,float *,void *,float *,void *);
RECOMP_PATCH float func_8006A9D4(unsigned char *pod,float *position,void *previous,float *normal,void *response) {
    return full_remote(pod)?racer_online_native_flight_contacts(pod,position,previous,normal,response):
        racer_native_flight_contacts(pod,position,previous,normal,response);
}

void racer_online_native_pod_update(unsigned char *);
void racer_online_remote_update(unsigned char *pod) {
    racer_online_native_pod_update(pod);
}
