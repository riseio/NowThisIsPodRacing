#include "graphics.h"
#include "fatal.h"
#include "mod_api.h"
#include "ui_geometry.h"
#include "projection_math.h"
#include "camera_history.h"
#include "lighting.h"
#include "gameplay.h"
#include "model_detail.h"
#include "rt64_raster_lighting.h"

static unsigned int projection_id;
static unsigned int projection_aspect;
static const float identity_view[16] __attribute__((aligned(8)))={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
static const float *current_view_origin=identity_view;
const float *racer_graphics_view_origin(void) {return current_view_origin;}
void racer_begin_matrix_ownership(void);
void racer_compose_menu_scene(int index);
extern int racer_menu_composition_cut;
int racer_menu_composition_projection(float matrix[16],float adjustment[3]);
unsigned int racer_graphics_frame_number;
int racer_projection_cut;
float racer_culling_aspect_scale = 1.0f;

#define MATRIX_SNAPSHOT_CAPACITY 256
static float matrix_snapshots[2][MATRIX_SNAPSHOT_CAPACITY][16] __attribute__((aligned(8)));
static unsigned int matrix_snapshot_count;
static short viewport_snapshots[2][MATRIX_SNAPSHOT_CAPACITY][8] __attribute__((aligned(8)));
static unsigned int viewport_snapshot_count;
static unsigned int menu_subject_depth_frame=~0u;
static void *previous_menu;
static int previous_menu_state=-1;
static int previous_menu_phase=-1;
static int previous_video_width,previous_video_height,previous_video_format;
void *func_8003F714(u32, int);
int func_8003F7B8(u32);
#define GFX_CAPACITY 131072
static Gfx display_lists[2][GFX_CAPACITY];
static Gfx *active_display_list;
static RacerCameraHistory camera_history[4];
static RacerCameraIdentity camera_owners[4];
void racer_cut_camera_interpolation(unsigned int view) {
    if(view<4) camera_history[view].frame=0;
}
static struct {void *pod,*root;u32 destroyed;} pod_history[12];

static void capture_pod_boundaries(void *menu,int state) {
    int count=menu && state==3 ? func_8003F7B8(0x54657374u) : 0;
    if(count>12) count=12;
    for(int i=0;i<12;++i) {
        unsigned char *pod=i<count ? func_8003F714(0x54657374u,i) : 0;
        void **models=pod ? *(void ***)(pod+0x344) : 0;
        void *root=models ? models[0] : 0;
        u32 destroyed=pod ? (*(u32 *)(pod+0x60)|*(u32 *)(pod+0x64))&0x4000u : 0;
        if(root && (pod_history[i].pod!=pod || pod_history[i].root!=root || pod_history[i].destroyed!=destroyed)) {
            racer_reset_node_interpolation(root);
            for(int view=0;view<4;++view) if(camera_owners[view].target==(u32)pod)
                racer_cut_camera_interpolation(view);
        }
        pod_history[i].pod=pod;pod_history[i].root=root;pod_history[i].destroyed=destroyed;
    }
}

static void capture_camera_owners(void) {
    for (int i=0; i<4; ++i) camera_owners[i]=(RacerCameraIdentity){0};
    int count=func_8003F7B8(0x634D616Eu);
    for (int i=0; i<count; ++i) {
        unsigned char *camera=func_8003F714(0x634D616Eu,i);
        if (!camera) continue;
        int view=*(int *)(camera+0x74), mode=*(int *)(camera+0x7C);
        if ((unsigned int)view<4 && mode) camera_owners[view]=(RacerCameraIdentity){
            (u32)camera, *(u32 *)(camera+0xF4), mode, *(float *)(camera+0x70)};
    }
}

extern double racer_frame_delta_seconds;
static RT64RasterPostEffectV1 post_effects[2][4] __attribute__((aligned(8)));
static int post_pending_view=-1;
void racer_begin_light_sprites(int index);
unsigned int racer_light_sprite_points(int index,unsigned int *info);
static void queue_post_effect(int index) {
    post_pending_view=-1;
    if(index<1 || index>3 || !racer_lighting_race_view_active()) return;
    racer_begin_light_sprites(index);
    unsigned int motion=recomp_get_racer_option(RACER_OPTION_MOTION_BLUR);
    unsigned int focus=recomp_get_racer_option(RACER_OPTION_DEPTH_OF_FIELD);
    int racer_weather_view_active(void);
    int weather=racer_weather_view_active();
    RT64RasterPostEffectV1 *effect=&post_effects[racer_framebuffer_set][index];
    unsigned char *bytes=(unsigned char *)effect;
    for(unsigned int i=0;i<sizeof(*effect);++i) bytes[i]=0;
    effect->version=RT64_RASTER_POST_EFFECT_VERSION;
    effect->byteSize=sizeof(*effect);
    const float *camera=racer_viewports[index].camera_transform;
    float distance=0;
    unsigned int target=camera_owners[index].target;
    if(target>=0x80000000u && target<0x80800000u) {
        const float *position=(const float *)(target+0x50);
        for(int a=0;a<3;++a) {float d=position[a]-camera[12+a];distance+=d*d;}
        distance=distance>0?__builtin_sqrtf(distance):0;
        if(!(distance<20000.0f)) distance=0;
    }
    if(motion) {
        double seconds=racer_frame_delta_seconds;
        float shutter=motion>=2?(1.0f/120.0f):(1.0f/240.0f);
        float scale=seconds>0.001?(float)(shutter/seconds):.25f;
        effect->flags|=RT64_RASTER_POST_MOTION_BLUR;
        effect->motionSamples=motion>=2?12:6;
        effect->motionScale=racer_projection_cut?0:(scale>1?1:scale);
        effect->motionLimit=motion>=2?.08f:.045f;
    }
    if(focus && distance>0) {
        effect->flags|=RT64_RASTER_POST_DEPTH_OF_FIELD;
        effect->focusDistance=distance;
        effect->blurStart=1200.0f;
        effect->focusRange=3000.0f;
        effect->blurRadius=focus==2?.0025f:.005f;
    }
    effect->focusDistance=distance;
    if(weather) effect->flags|=RT64_RASTER_POST_WEATHER;
    if(racer_lighting_glow_active()) effect->flags|=RT64_RASTER_POST_GLOW;
    post_pending_view=index;
}
static void emit_post_effect(Gfx **gfx) {
    int view=post_pending_view;
    post_pending_view=-1;
    if(view<1 || view>3) return;
    RT64RasterPostEffectV1 *effect=&post_effects[racer_framebuffer_set][view];
    effect->lightPointAddress=racer_light_sprite_points(view,&effect->lightPointInfo);
    if(effect->lightPointAddress) effect->flags|=RT64_RASTER_POST_LIGHT_VISIBILITY;
    if(!effect->flags) return;
    racer_reserve_graphics(*gfx,1);
    gEXSetRasterPostEffect((*gfx)++,&post_effects[racer_framebuffer_set][view]);
}

static float *matrix_snapshot(void) {
    if (matrix_snapshot_count >= MATRIX_SNAPSHOT_CAPACITY) racer_fatal("Graphics matrix snapshot capacity exceeded.");
    return matrix_snapshots[racer_framebuffer_set][matrix_snapshot_count++];
}

void racer_begin_menu_icon_projection(int index) {
    extern Gfx *racer_draw_cursor;
    Gfx **gfx=&racer_draw_cursor;
    void racer_native_upgrade_card(int,float *);
    float card[4];racer_native_upgrade_card(index,card);
    racer_emit_ui_depth_quad(gfx,(unsigned int)index,card);
    float *view=matrix_snapshot(),*projection=matrix_snapshot();
    if(!racer_factor_view_projection(racer_view_projection,view,projection)) racer_fatal("A race camera produced a projection that cannot be factored.");
    gEXPushProjectionMatrix((*gfx)++);
    gEXSetViewMatrixFloat((*gfx)++,identity_view);
    extern int racer_menu_composition_cut;
    unsigned component=(racer_projection_cut || racer_menu_composition_cut) ? G_EX_COMPONENT_SKIP : G_EX_COMPONENT_INTERPOLATE;
    gEXMatrixGroup((*gfx)++,0x79000000u+(unsigned int)index,G_EX_INTERPOLATE_SIMPLE,G_EX_PUSH,4,
        component,component,component,component,component,G_EX_COMPONENT_SKIP,
        component,G_EX_ORDER_LINEAR,G_EX_EDIT_NONE,G_EX_ASPECT_AUTO,
        G_EX_COMPONENT_SKIP,G_EX_COMPONENT_AUTO);
    racer_matrix_float(gfx,projection,6);racer_matrix_float(gfx,view,4);
}
void racer_end_menu_icon_projection(void) {
    extern Gfx *racer_draw_cursor;
    Gfx **gfx=&racer_draw_cursor;
    gEXPopMatrixGroup((*gfx)++,4);gEXPopProjectionMatrix((*gfx)++);
    gEXSetViewMatrixFloat((*gfx)++,current_view_origin);
}

void racer_begin_menu_subject_projection(void) {
    extern Gfx *racer_draw_cursor;
    Gfx **gfx=&racer_draw_cursor;
    if(menu_subject_depth_frame!=racer_graphics_frame_number) {
        int racer_menu_preview(float *);float rect[4];
        if(racer_menu_preview(rect))racer_emit_ui_depth_quad(gfx,0x100,rect);
        menu_subject_depth_frame=racer_graphics_frame_number;
    }
    float combined[16],adjustment[3];
    if(!racer_menu_composition_projection(combined,adjustment))racer_fatal("A menu camera produced an invalid composition projection.");
    if(racer_game_render_flags&0x4000) {
        for(int i=0;i<4;++i)combined[i*4]=-combined[i*4];
        adjustment[1]=-adjustment[1];
    }
    float *view=matrix_snapshot(),*projection=matrix_snapshot();
    int factored=racer_factor_view_projection(combined,view,projection);
    if(factored)for(int i=0;i<4;++i) {
        projection[i*4]=projection[i*4]*adjustment[0]+projection[i*4+3]*adjustment[1];
        projection[i*4+1]=projection[i*4+1]*adjustment[0]+projection[i*4+3]*adjustment[2];
    }
    else for(int i=0;i<16;++i)projection[i]=racer_view_projection[i];
    if(!factored && (racer_game_render_flags&0x4000))
        for(int i=0;i<4;++i)projection[i*4]=-projection[i*4];
    unsigned component=racer_projection_cut || racer_menu_composition_cut ? G_EX_COMPONENT_SKIP:G_EX_COMPONENT_INTERPOLATE;
    gEXPushProjectionMatrix((*gfx)++);
    gEXSetViewMatrixFloat((*gfx)++,current_view_origin);
    gEXMatrixGroup((*gfx)++,0x7A000001u,G_EX_INTERPOLATE_SIMPLE,G_EX_PUSH,4,
        component,component,component,component,component,G_EX_COMPONENT_SKIP,
        component,G_EX_ORDER_LINEAR,G_EX_EDIT_NONE,G_EX_ASPECT_ADJUST,
        G_EX_COMPONENT_SKIP,G_EX_COMPONENT_AUTO);
    racer_matrix_float(gfx,projection,6);
    if(factored)racer_matrix_float(gfx,view,4);
}

void racer_check_graphics_capacity(void) {
    Gfx *begin = active_display_list;
    if (racer_gfx_start != begin || racer_gfx_cursor < begin ||
        racer_gfx_cursor > begin + GFX_CAPACITY) racer_fatal("The frame's display-list buffer overflowed.");
}

void racer_reserve_graphics(Gfx *cursor, unsigned int count) {
    if (count > GFX_CAPACITY || cursor < active_display_list ||
        cursor > active_display_list + GFX_CAPACITY - count) racer_fatal("The frame's display-list buffer overflowed.");
}

extern double racer_frame_delta_seconds;
extern int racer_pacing_on_schedule;
float racer_native_far_plane(int index);
int racer_draws_extended_distance(void);
static unsigned int source_refresh_rate(void) {
    static float intervals[8] = {1.0f/60,1.0f/60,1.0f/60,1.0f/60,1.0f/60,1.0f/60,1.0f/60,1.0f/60};
    static unsigned int cursor, reported = 60, pending, pending_frames;
    double seconds = racer_frame_delta_seconds;
    if (seconds > 0 && seconds < 1.0) {intervals[cursor] = (float)seconds; cursor = (cursor + 1) & 7;}
    unsigned int measured = 60;
    if (!racer_pacing_on_schedule) {
        float sorted[8];
        for (int i = 0; i < 8; ++i) sorted[i] = intervals[i];
        for (int i = 1; i < 8; ++i) {
            float value = sorted[i]; int j = i - 1;
            while (j >= 0 && sorted[j] > value) {sorted[j + 1] = sorted[j]; --j;}
            sorted[j + 1] = value;
        }
        float median = (sorted[3] + sorted[4]) * .5f;
        float rate = median > 0 ? 1.0f / median : 60.0f;
        measured = rate >= 60.0f ? 60u : rate <= 15.0f ? 15u : (unsigned int)(rate + .5f);
    }
    unsigned int difference = measured > reported ? measured - reported : reported - measured;
    if (difference < 2) pending_frames = 0;
    else if (measured == pending && ++pending_frames >= 8) {reported = measured; pending_frames = 0;}
    else if (measured != pending) {pending = measured; pending_frames = 1;}
    return reported;
}

RECOMP_PATCH void racer_begin_graphics(int full_zbuffer) {
    racer_full_zbuffer_mode = full_zbuffer == 1;
    ++racer_graphics_frame_number;
    void *menu=func_8003F714(0x48616E67u,0);
    int menu_state=menu ? *(int *)((unsigned char *)menu+8) : -1;
    int menu_phase=menu ? *(int *)((unsigned char *)menu+0x10) : -1;
    racer_begin_visibility_frame(menu,menu_state);
    if(menu!=previous_menu || menu_state!=previous_menu_state || menu_phase!=previous_menu_phase ||
       previous_video_width!=racer_video_dimensions[0] || previous_video_height!=racer_video_dimensions[1] ||
       previous_video_format!=racer_video_dimensions[2]) {
        for(int i=0;i<4;++i) camera_history[i].frame=0;
        racer_reset_ui_matching();
        previous_menu=menu;previous_menu_state=menu_state;
        previous_menu_phase=menu_phase;
        previous_video_width=racer_video_dimensions[0];previous_video_height=racer_video_dimensions[1];
        previous_video_format=racer_video_dimensions[2];
    }
    matrix_snapshot_count = 0;
    viewport_snapshot_count = 0;
    post_pending_view = -1;
    capture_camera_owners();
    current_view_origin=identity_view;
    {
        void racer_culling_begin_view(int,int,unsigned int,const float *,const float *);
        racer_culling_begin_view(-1,1,racer_graphics_frame_number,0,0);
    }
    racer_update_lighting();
    racer_begin_lighting_frame();
    racer_compose_menu_scene(-1);
    racer_show_smooth_models(recomp_get_racer_option(RACER_OPTION_SMOOTH_MODELS)!=0);
    racer_begin_transform_frame();
    capture_pod_boundaries(menu,menu_state);
    racer_begin_matrix_ownership();
    racer_begin_ui_frame();
    Gfx *original = racer_gfx_start;
    int header_count = racer_gfx_cursor - original;
    if (header_count != 2) racer_fatal("Unexpected graphics task header layout.");
    Gfx *extended = display_lists[racer_framebuffer_set];
    active_display_list = extended;
    for (int i = 0; i < header_count; ++i) extended[i] = original[i];
    racer_gfx_start = extended;
    racer_gfx_cursor = extended + header_count;
    Gfx *gfx = racer_gfx_cursor;
    gEXEnable(gfx++);
    gEXSetRDRAMExtended(gfx++, 1);
    gEXSetRefreshRate(gfx++, source_refresh_rate());
    gEXSetForcedMatrixWorld(gfx++, (racer_game_render_flags & 0x4000) ?
        G_EX_FORCED_WORLD_LOADED_FLIP_X : G_EX_FORCED_WORLD_LOADED);
    gEXSetNearClipping(gfx++, 0);
    gEXSetFarClipping(gfx++, !racer_draws_extended_distance());
    gEXSetTexcoordWrapPoint(gfx++, 256 * 4, 256 * 4);
    gEXSetRasterLighting(gfx++,0);
    gEXSetRasterCasterOnly(gfx++,0);
    gEXSetRasterEmissionFixed(gfx++,0);
    gEXSetRasterMaterial(gfx++,G_EX_RASTER_MATERIAL_AUTO);
    gEXMatrixGroup(gfx++, G_EX_ID_AUTO, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, 0,
        G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_INTERPOLATE,
        G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_INTERPOLATE,
        G_EX_COMPONENT_INTERPOLATE, G_EX_COMPONENT_INTERPOLATE,
        G_EX_COMPONENT_INTERPOLATE, G_EX_ORDER_AUTO, G_EX_EDIT_NONE,
        G_EX_ASPECT_AUTO, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);

    racer_gfx_cursor = gfx;
    racer_on_graphics_begin(racer_graphics_frame_number);
}

void racer_native_set_viewport(int index);
static int selected_view;
float racer_displayed_viewport(const RacerViewport *view,short output[8]) {
    int width=racer_video_dimensions[0],height=racer_video_dimensions[1];
    int top=view->top*height/240,bottom=view->bottom*height/240;
    float aspect=recomp_get_target_aspect_ratio(4.0f/3.0f)/(4.0f/3.0f);
    if(view->left<=8 && view->right>=312 && aspect>1.0f) {
        racer_expanded_viewport(output,view,width,height,&top,&bottom);
        return (aspect-1.0f)*width*.5f;
    }
    for(int i=0;i<8;++i) output[i]=view->viewport[i];
    return 0;
}
void racer_load_view_projection(Gfx **cursor) {
    int index=selected_view;
    RacerViewport *view = &racer_viewports[index];
    Gfx *native=*cursor-3,viewport=native[0],scissor=native[1],scale=native[2];
    if(viewport.values.word0!=0xDC080008u || scissor.values.word0>>24!=0xED || scale.values.word0!=0xDB0E0000u)
        racer_fatal("Unexpected camera view commands.");
    int width = racer_video_dimensions[0], height = racer_video_dimensions[1];
    int left=(scissor.values.word0>>14)&0x3FF,top=(scissor.values.word0>>2)&0x3FF;
    int right=(scissor.values.word1>>14)&0x3FF,bottom=(scissor.values.word1>>2)&0x3FF;
    int full_width = view->left <= 8 && view->right >= 312;
    float target_aspect = recomp_get_target_aspect_ratio(4.0f / 3.0f);
    if (full_width && target_aspect > 4.0f / 3.0f) {
        if (viewport_snapshot_count == MATRIX_SNAPSHOT_CAPACITY) racer_fatal("Graphics viewport snapshot capacity exceeded.");
        short *expanded = viewport_snapshots[racer_framebuffer_set][viewport_snapshot_count++];
        left = 0;
        right = width;
        racer_expanded_viewport(expanded,view,width,height,&top,&bottom);
        viewport.values.word1=(u32)expanded;
    }
    racer_culling_aspect_scale = full_width ? target_aspect / (4.0f / 3.0f) : 1.0f;
    Gfx *gfx=native;
    *gfx++=viewport;
    gEXSetScissorAlign(gfx++,
        full_width ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_NONE,
        full_width ? G_EX_ORIGIN_RIGHT : G_EX_ORIGIN_NONE,
        0, 0, full_width ? -width : 0, 0, -4096, -4096, 4095, 4095);
    gEXSetScissor(gfx++, 0,
        full_width ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_NONE,
        full_width ? G_EX_ORIGIN_RIGHT : G_EX_ORIGIN_NONE,
        left, top, full_width ? right - width : right, bottom);
    *gfx++=scale;
    float *origin = matrix_snapshot();
    for (int i = 0; i < 16; ++i) origin[i] = i % 5 == 0 ? 1.0f : 0.0f;
    for (int i = 0; i < 3; ++i) origin[12 + i] = view->camera_transform[12 + i];
    current_view_origin=origin;
    gEXSetViewMatrixFloat(gfx++, origin);
    racer_projection_cut=racer_update_camera_history(&camera_history[index],
        camera_owners[index],view->camera_transform,
        *(float *)((unsigned char *)view+0x134),
        racer_native_far_plane(index),racer_graphics_frame_number,
        racer_game_render_flags&0x4000);
    projection_id = 0x10000000u + index;
    projection_aspect = full_width ? G_EX_ASPECT_ADJUST : G_EX_ASPECT_AUTO;
    racer_emit_projection(&gfx);
    {
        void racer_culling_begin_view(int,int,unsigned int,const float *,const float *);
        racer_culling_begin_view(index,racer_projection_cut || racer_menu_composition_cut,racer_graphics_frame_number,
            racer_view_projection,view->camera_transform+12);
    }
    racer_tag_model(&gfx, G_EX_ID_AUTO);
    racer_lighting_set_view(&gfx,index);
    queue_post_effect(index);
    *cursor = gfx;
}
RECOMP_PATCH void racer_set_viewport(int index) {
    if ((unsigned int)index >= 4) racer_fatal("Invalid camera view index.");
    emit_post_effect(&racer_gfx_cursor);
    racer_visibility_set_view(index);
    racer_set_transform_view(index);
    racer_compose_menu_scene(index);
    selected_view=index;
    racer_native_set_viewport(index);
}

RECOMP_PATCH void racer_clear_borders(void) {
    Gfx *gfx = racer_gfx_cursor;
    RacerViewport *view = &racer_viewports[0];
    int width = racer_video_dimensions[0], height = racer_video_dimensions[1];
    int left = view->left * width / 320;
    int top = view->top * height / 240;
    int right = view->right * width / 320;
    int bottom = view->bottom * height / 240;
    if (view->left <= 8 && view->right >= 312 &&
            recomp_get_target_aspect_ratio(4.0f / 3.0f) > 4.0f / 3.0f) {
        left = 0;
        right = width;
        if (view->top <= 8 && view->bottom >= 232) {
            top = 0;
            bottom = height;
        }
    }
    gEXPushScissor(gfx++);
    gEXPushOtherMode(gfx++);
    gEXPushFillColor(gfx++);
    gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
    gEXSetScissor(gfx++, 0, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, 0, height);
    racer_gbi(&gfx, 0xE7000000, 0);
    racer_gbi(&gfx, 0xE3000A01, 0x00300000);
    racer_gbi(&gfx, 0xF7000000, racer_video_dimensions[2] == 32 ? 0xFF : 0x00010001);
    if (top > 0) racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, width - 1, top - 1, 0, -width);
    if (bottom < height) racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, bottom, width - 1, height - 1, 0, -width);
    if (left > 0) racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_LEFT, 0, top, left - 1, bottom - 1, 0, 0);
    if (right < width) racer_fill_rectangle(&gfx, G_EX_ORIGIN_RIGHT, G_EX_ORIGIN_RIGHT, right, top, width - 1, bottom - 1, -width, -width);
    gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
    racer_gbi(&gfx, 0xE7000000, 0);
    gEXPopFillColor(gfx++);
    gEXPopOtherMode(gfx++);
    gEXPopScissor(gfx++);
    racer_gfx_cursor = gfx;
}

void racer_native_emit_projection(Gfx **gfx);
RECOMP_PATCH void racer_emit_projection(Gfx **gfx) {
    Gfx *start = *gfx;
    racer_native_emit_projection(gfx);
    *gfx = start;
    float *snapshot = matrix_snapshot();
    float combined[16];
    for (int i = 0; i < 16; ++i) combined[i] = racer_view_projection[i];
    if (racer_game_render_flags & 0x4000) {
        for (int i = 0; i < 4; ++i) combined[i * 4] = -combined[i * 4];
    }
    unsigned component = racer_projection_cut ? G_EX_COMPONENT_SKIP : G_EX_COMPONENT_INTERPOLATE;
    gEXMatrixGroup((*gfx)++, projection_id, G_EX_INTERPOLATE_SIMPLE, G_EX_NOPUSH, 4,
        component, component, component, component, component,
        G_EX_COMPONENT_SKIP, G_EX_COMPONENT_INTERPOLATE, G_EX_ORDER_LINEAR,
        G_EX_EDIT_NONE, projection_aspect, G_EX_COMPONENT_SKIP, G_EX_COMPONENT_AUTO);
    float *view = matrix_snapshot();
    if (racer_factor_view_projection(combined, view, snapshot)) {
        racer_matrix_float(gfx,snapshot,6);
        racer_matrix_float(gfx,view,4);
    } else {
        for (int i = 0; i < 16; ++i) snapshot[i] = combined[i];
        racer_matrix_float(gfx,snapshot,6);
    }
}
