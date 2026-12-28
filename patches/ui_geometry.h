#pragma once
void racer_ui_full_canvas(int enabled);
void racer_reset_ui_matching(void);
#include "graphics.h"
void racer_begin_ui_frame(void);
void racer_ui_widget(u32 key, u32 signature);
void racer_ui_tile(u32 page,u32 pixels);
typedef struct {u32 key,signature,quad,tile,pixels;} RacerUiWidgetState;
void racer_ui_save_widget(RacerUiWidgetState *state);
void racer_ui_restore_widget(const RacerUiWidgetState *state);
void racer_ui_alignment(int left, int right);
void racer_ui_moving_origin(int enabled);
void racer_ui_stretch(int enabled);
void racer_emit_solid_quad(Gfx **gfx,float left,float top,float right,float bottom);
void racer_emit_ui_depth_quad(Gfx **gfx,unsigned int key,const float rect[4]);
void racer_begin_outline_text(Gfx **gfx);
void racer_end_outline_text(Gfx **gfx);
void racer_ui_backdrop(int enabled,float left,float top,float right,float bottom);
void racer_retire_ui_references(unsigned int first_free);
void racer_emit_sprite_rectangle(Gfx **gfx, int left, int right, int top, int bottom,
    int s, int t, int dsdx, int dtdy);
void racer_begin_sprite_canvas(void *texture,float left,float top,float sx,float sy);
void racer_end_sprite_canvas(void);
int racer_emit_sprite_canvas_rectangle(Gfx **gfx,void *texture,void *page,int dsdx,int dtdy);
