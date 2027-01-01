#pragma once
#include "racer.h"
#define F3DEX_GBI_2
#include "rt64_extended_gbi.h"

typedef GfxCommand Gfx;
typedef struct {
    unsigned int flags;
    unsigned char reserved04[12];
    short viewport[8];
    int left, top, right, bottom;
    unsigned char reserved30[0x40];
    float camera_transform[16];
    unsigned char reservedB0[0xC0];
} RacerViewport;
_Static_assert(sizeof(RacerViewport) == 0x170, "Racer viewport stride");
_Static_assert(__builtin_offsetof(RacerViewport, camera_transform) == 0x70, "Racer camera matrix offset");

extern Gfx *racer_gfx_cursor;
extern Gfx *racer_gfx_start;
extern volatile int racer_full_zbuffer_mode;
extern short racer_video_dimensions[12];
extern void *racer_render_framebuffer;
extern RacerViewport racer_viewports[];
extern float racer_view_projection[16];
extern volatile u32 racer_game_render_flags;
void *racer_alloc_matrix(void);
void racer_emit_projection(Gfx **gfx);
void racer_begin_transform_frame(void);
void racer_finish_transform_frame(void);
void racer_begin_visibility_frame(void *menu, int state);
void racer_visibility_set_view(int index);
void racer_visibility_view_fog(int enabled);
void racer_finish_visibility_frame(void);
void racer_set_transform_view(int index);
void racer_cut_camera_interpolation(unsigned int view);
void racer_tag_model(Gfx **gfx, u32 id);
void racer_check_graphics_capacity(void);
void racer_reserve_graphics(Gfx *cursor, unsigned int count);
extern unsigned int racer_graphics_frame_number;
extern int racer_projection_cut;
extern float racer_culling_matrix[16];
float recomp_get_target_aspect_ratio(float original);
float recomp_get_target_hud_aspect_ratio(float original);
extern float racer_culling_aspect_scale;
const float *racer_graphics_view_origin(void);
void racer_restore_loaded_matrix(Gfx **gfx);
typedef struct {void *model,*mvp;u32 owner;} RacerLoadedMatrix;
void racer_capture_loaded_matrix(RacerLoadedMatrix *state);
void racer_restore_matrix_scope(Gfx **gfx,const RacerLoadedMatrix *state);

static inline void racer_expanded_viewport(short output[8],const RacerViewport *view,
        int width,int height,int *top,int *bottom) {
    for(int i=0;i<8;++i) output[i]=view->viewport[i];
    output[0]=output[4]=width*2;
    if(view->top<=8 || view->bottom>=232) {
        if(view->top<=8) *top=0;
        if(view->bottom>=232) *bottom=height;
        output[1]=(*bottom-*top)*2;
        output[5]=(*bottom+*top)*2;
    }
}

float racer_displayed_viewport(const RacerViewport *view,short output[8]);

static inline void racer_gbi(Gfx **gfx, u32 word0, u32 word1) {
    (*gfx)->values.word0 = word0;
    (*gfx)->values.word1 = word1;
    ++*gfx;
}

static inline void racer_matrix_float(Gfx **gfx,const float *matrix,unsigned int parameters) {
    gEXMatrixFloat((*gfx)++,(u32)matrix,parameters^1u);
}

static inline void racer_rect_align_pixels(Gfx **gfx, int left_origin, int right_origin,
        int left_offset, int right_offset) {
    gEXSetRectAlign((*gfx)++, left_origin, right_origin,
        left_offset * 4, 0, right_offset * 4, 0);
}

static inline void racer_fill_rectangle(Gfx **gfx, int left_origin, int right_origin,
        int left, int top, int right, int bottom, int left_offset, int right_offset) {
    gEXSetRectAlign((*gfx)++, left_origin, right_origin,
        left_offset*4, 0, right_offset*4+1, 1);
    racer_gbi(gfx, 0xF6000000u | ((u32)right << 14) | ((u32)bottom << 2),
        ((u32)left << 14) | ((u32)top << 2));
}
extern int racer_drawing_mirror_image;
