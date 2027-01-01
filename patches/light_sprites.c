#include "graphics.h"
#include "hooks.h"
#include "rt64_raster_lighting.h"

#define UNUSED_LABEL (-9999)
enum {SUNS=2,LAMPS=40,LABELS=20,POINTS=SUNS+LAMPS+LABELS};
_Static_assert(POINTS<=RT64_RASTER_LIGHT_POINTS,"Light point capacity");
#define SUN_SIZE 4.0f
#define LAMP_SIZE 2.0f
#define FADE_SECONDS .08f
#define DEPTH_HIDDEN 0
#define DEPTH_VISIBLE 0xFFFC

extern int racer_native_sun_sprites[2];
extern float racer_native_sun_positions[2][3];
extern int racer_native_sun_hidden[2];
extern unsigned char racer_native_lamp_enabled[LAMPS];
extern float racer_native_lamp_positions[LAMPS][3];
extern int racer_native_lamp_depths[LAMPS];
extern float racer_native_label_positions[LABELS][3];
extern int racer_native_label_values[LABELS];
extern int racer_native_label_depths[2][LABELS];
extern unsigned char racer_native_streaks_on;
extern int racer_native_streak_sprites[80];
extern unsigned char racer_native_streak_states[80];
extern double racer_frame_delta_seconds;

void func_8000A920(short,int);
void func_800105DC(const RacerViewport *);
void func_80010080(const RacerViewport *,int);
int recomp_racer_light_visibility(unsigned int key,unsigned int count,float *visibility);

static RT64RasterLightPoint points[2][4][POINTS] __attribute__((aligned(8)));
static struct {
    unsigned int frame,epoch;
    int measured;
    float share[POINTS];
} views[4];

static int finite(float value) {return value>=-1.0e7f && value<=1.0e7f;}
static int view_index(const RacerViewport *view) {
    int index=(int)(view-racer_viewports);
    return index>=1 && index<=3 ? index:0;
}
static unsigned int view_key(int index) {return (views[index].epoch<<2|(unsigned int)index)&0xFFFFu;}

void racer_begin_light_sprites(int index) {
    if(index<1 || index>3) return;
    if(views[index].frame+1!=racer_graphics_frame_number || racer_projection_cut) {
        ++views[index].epoch;views[index].measured=0;
    }
    views[index].frame=racer_graphics_frame_number;
    RT64RasterLightPoint *list=points[racer_framebuffer_set][index];
    for(int i=0;i<POINTS;++i) list[i].size=0;
}
static void add_point(int index,int slot,const float position[3],float size) {
    RT64RasterLightPoint *point=&points[racer_framebuffer_set][index][slot];
    for(int a=0;a<3;++a) {
        if(!finite(position[a])) return;
        point->position[a]=position[a];
    }
    point->size=size;
}
unsigned int racer_light_sprite_points(int index,unsigned int *info) {
    const RT64RasterLightPoint *list=points[racer_framebuffer_set][index];
    int used=0;
    for(int i=0;i<POINTS;++i) used|=list[i].size!=0;
    *info=used ? RT64_RASTER_LIGHT_POINT_INFO(POINTS,view_key(index)):0;
    return used ? (unsigned int)list:0;
}
void racer_measure_suns(const RacerViewport *view) {
    int index=view_index(view);
    if(!index) return;
    for(int i=0;i<SUNS;++i)
        if(racer_native_sun_sprites[i]>=0) add_point(index,i,racer_native_sun_positions[i],-SUN_SIZE);
}
void racer_draw_lamps(const RacerViewport *view) {
    int index=view_index(view);
    if(index) for(int i=0;i<LAMPS;++i)
        if(racer_native_lamp_enabled[i]) add_point(index,SUNS+i,racer_native_lamp_positions[i],LAMP_SIZE);
    func_800105DC(view);
}
static int drawing_labels;
int racer_drawing_world_labels(void) {return drawing_labels;}
void racer_draw_world_labels(const RacerViewport *view,int second) {
    int index=view_index(view);
    if(index) for(int i=0;i<LABELS;++i)
        if(racer_native_label_values[i]!=UNUSED_LABEL) add_point(index,SUNS+LAMPS+i,racer_native_label_positions[i],LAMP_SIZE);
    drawing_labels=1;
    func_80010080(view,second);
    drawing_labels=0;
}

void racer_apply_light_visibility(void) {
    float step=(float)racer_frame_delta_seconds/FADE_SECONDS;
    if(!(step>0)) step=0;
    if(step>1) step=1;
    for(int index=1;index<4;++index) {
        if(views[index].frame!=racer_graphics_frame_number) continue;
        static float latest[POINTS];
        if(!recomp_racer_light_visibility(view_key(index),POINTS,latest)) continue;
        for(int i=0;i<POINTS;++i) {
            float target=latest[i]>0 ? latest[i]:0,change=target-views[index].share[i];
            if(views[index].measured) change=change>step ? step:change<-step ? -step:change;
            views[index].share[i]+=change;
        }
        views[index].measured=1;
        const float *share=views[index].share;
        if(index==1) {
            for(int i=0;i<SUNS;++i) racer_native_sun_hidden[i]=(int)((1-share[i])*64.0f+.5f);
            for(int i=0;i<LAMPS;++i)
                if(racer_native_lamp_enabled[i]) racer_native_lamp_depths[i]=share[SUNS+i]>.02f ? DEPTH_VISIBLE:DEPTH_HIDDEN;
        }
        if(index<=2) for(int i=0;i<LABELS;++i)
            racer_native_label_depths[index-1][i]=share[SUNS+LAMPS+i]>=.5f ? DEPTH_VISIBLE:DEPTH_HIDDEN;
    }
}

static float side_margin;
void racer_light_view_area(RacerRegisters *h) {
    static RacerViewport area;
    const RacerViewport *view=(const RacerViewport *)h->r[REG_A0];
    side_margin=racer_displayed_viewport(view,area.viewport);
    h->r[REG_A0]=(int)&area;
}
void racer_light_view_limits(RacerRegisters *h) {
    HOOK_FLOAT(h,14)-=side_margin;
    HOOK_STACK(h,float,0x24)+=2*side_margin;
}
static int in_display(float x) {
    float margin=side_margin+24.0f;
    return x>-margin && x<racer_video_dimensions[0]+margin;
}
void racer_lamp_limits(RacerRegisters *h) {
    HOOK_FLOAT(h,2)=in_display(HOOK_FLOAT(h,2)) ? racer_video_dimensions[0]*.5f:-1000.0f;
}
void racer_lamp_strength(RacerRegisters *h) {
    int lamp=h->r[REG_S2];
    if(views[1].measured && lamp>=0 && lamp<LAMPS) HOOK_FLOAT(h,24)*=views[1].share[SUNS+lamp];
}
void racer_streak_place(RacerRegisters *h) {
    float x=HOOK_STACK(h,float,0xD4),width=racer_video_dimensions[0];
    if(x>-side_margin && x<width+side_margin) x=x<1 ? 1:x>width-1 ? width-1:x;
    HOOK_FLOAT(h,10)=x;
    HOOK_FLOAT(h,4)=HOOK_STACK(h,float,0xD0);
}
void racer_label_left_limit(RacerRegisters *h) {*(float *)&h->r[REG_AT]-=side_margin;}
void racer_label_right_limit(RacerRegisters *h) {*(int *)&HOOK_FLOAT(h,4)+=(int)side_margin;}

void racer_hide_native_streaks(void) {
    if(!racer_native_streaks_on) return;
    for(int i=0;i<80;++i) {
        if(racer_native_streak_sprites[i]!=-1) func_8000A920((short)racer_native_streak_sprites[i],0);
        racer_native_streak_states[i]=0;
    }
}
