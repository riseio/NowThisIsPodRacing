#include "graphics.h"
#include "gameplay.h"

void *func_8003F714(u32,int);
static float native_far[4];
static unsigned int native_sections[4];
static unsigned int native_fog_flag;
static int active, remove_fog, extended_distance;

#define ALL_SECTIONS 0xFFFFFF00u
static unsigned int *view_sections(int index) {
    return (unsigned int *)((unsigned char *)&racer_viewports[index]+0x15C);
}

void racer_begin_visibility_frame(void *menu,int state) {
    void *judge=func_8003F714(0x4A646765u,0);
    active=menu && state==3 && judge &&
        !(*(unsigned int *)((unsigned char *)judge+4)&0x1000);
    native_fog_flag=racer_game_render_flags&0x40;
    remove_fog=active && recomp_get_racer_option(RACER_OPTION_REMOVE_FOG);
    extended_distance=active && recomp_get_racer_option(RACER_OPTION_EXTENDED_DRAW_DISTANCE);
    for(int i=0;i<4;++i) {
        float *far=(float *)((unsigned char *)&racer_viewports[i]+0x144);
        native_far[i]=*far;
        native_sections[i]=*view_sections(i);
        if(i && active) *view_sections(i)|=ALL_SECTIONS;
        if(i && extended_distance && *far>0 && *far<120000)
            *far=*far<30000 ? *far*4 : 120000;
    }
}

void racer_visibility_set_view(int index) {
    racer_game_render_flags=(racer_game_render_flags&~0x40u)|native_fog_flag;
    if(index>0 && remove_fog) racer_game_render_flags|=0x40;
}

void func_80038DBC(int);
void racer_visibility_view_fog(int enabled) {
    func_80038DBC(enabled);
    if(remove_fog) racer_game_render_flags|=0x40;
}

float racer_native_far_plane(int index) {
    return index>=0 && index<4 ? native_far[index] : 0;
}

int racer_draws_extended_distance(void) {return extended_distance;}

void racer_finish_visibility_frame(void) {
    racer_game_render_flags=(racer_game_render_flags&~0x40u)|native_fog_flag;
    for(int i=1;i<4;++i) {
        if(active) *view_sections(i)=native_sections[i];
        if(extended_distance)
            *(float *)((unsigned char *)&racer_viewports[i]+0x144)=native_far[i];
    }
    active=remove_fog=extended_distance=0;
}
