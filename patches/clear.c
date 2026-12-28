#include "graphics.h"
#include "lighting.h"

extern void *racer_depth_framebuffer;
extern int racer_clear_depth_enabled;
extern short racer_background_rgb[3];
void racer_clear_borders(void);
int racer_selection_ui_owns_screen(void);

typedef struct {int left, top, right, bottom;} Area;

static int wide_clear;

static void fill_area(Gfx **gfx, Area area, u32 color) {
    int right = area.right - 1, bottom = area.bottom - 1;
    racer_gbi(gfx, 0xF7000000, color);
    if (wide_clear) {
        racer_fill_rectangle(gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT,
            area.left, area.top, right, bottom, 0, -racer_video_dimensions[0]);
    } else {
        racer_gbi(gfx, 0xF6000000u | ((right & 1023) << 14) | ((bottom & 1023) << 2),
            ((area.left & 1023) << 14) | ((area.top & 1023) << 2));
    }
}

static u32 fill_color(const short rgb[3]) {
    u32 pixel = 0;
    if (racer_video_dimensions[2] != 16) return 0xFF;
    for (int i = 0; i < 3; ++i) {
        int level = rgb[i] + 4;
        pixel = (pixel << 5) | ((level < 256 ? level : 255) >> 3);
    }
    pixel = (pixel << 1) | 1;
    return racer_lighting_background((pixel << 16) | pixel);
}

static short view_background[3][3];
static unsigned int view_background_frame;
const short *racer_view_background(int view) {
    if (view_background_frame == racer_graphics_frame_number && (view == 1 || view == 2)) return view_background[view];
    return racer_background_rgb;
}

static Area clear_area(int width, int height) {
    const RacerViewport *view = &racer_viewports[0];
    Area area = {view->left * width / 320, view->top * height / 240, view->right * width / 320, view->bottom * height / 240};
    wide_clear = view->left <= 8 && view->right >= 312 &&
        recomp_get_target_aspect_ratio(4.0f/3.0f) > 4.0f/3.0f;
    if (wide_clear) {
        area.left = 0; area.right = width;
        if (view->top <= 8 && view->bottom >= 232) { area.top = 0; area.bottom = height; }
    }
    return area;
}

static void clear_frame(int skip, int skip_upper, int skip_lower, const short upper[3], const short lower[3], int split) {
    int width = racer_video_dimensions[0], height = racer_video_dimensions[1];
    Area area = clear_area(width, height);
    view_background_frame = racer_graphics_frame_number;
    for (int i = 0; i < 3; ++i) {
        view_background[1][i] = upper[i];
        view_background[2][i] = lower[i];
    }
    Gfx *gfx = racer_gfx_cursor;
    gEXPushScissor(gfx++);
    gEXSetScissorAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE,
        0, 0, 0, 0, -4096, -4096, 4095, 4095);
    gEXSetScissor(gfx++, 0, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, 0, height);
    gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    if (wide_clear) gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
    racer_gbi(&gfx, 0xE7000000, 0);
    racer_gbi(&gfx, 0xE3000A01, 0x300000);
    if (racer_clear_depth_enabled) {
        racer_gbi(&gfx, 0xFF100000u | (width - 1), (u32)racer_depth_framebuffer);
        if (!wide_clear && recomp_get_target_aspect_ratio(4.0f/3.0f) > 4.0f/3.0f) {
            racer_gbi(&gfx, 0xF7000000, 0xFFFCFFFC);
            gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
            racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, width - 1, height - 1, 0, -width);
            gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
            gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
        } else {
            fill_area(&gfx, area, 0xFFFCFFFC);
        }
    }
    racer_gbi(&gfx, 0xE7000000, 0);
    racer_gbi(&gfx, 0xFF000000u | ((racer_video_dimensions[2] == 32 ? 3u : 2u) << 19) | (width - 1),
        (u32)racer_render_framebuffer);
    if (!skip) {
        Area pane = area;
        if (split) pane.bottom = (area.top + area.bottom) / 2;
        if (!skip_upper) fill_area(&gfx, pane, fill_color(upper));
        pane.top = pane.bottom; pane.bottom = area.bottom;
        if (split && !skip_lower) fill_area(&gfx, pane, fill_color(lower));
        racer_gbi(&gfx, 0xE7000000, 0);
    }
    if ((skip || !wide_clear) && recomp_get_target_aspect_ratio(4.0f/3.0f) > 4.0f/3.0f) {
        gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
        racer_gbi(&gfx, 0xF7000000, racer_video_dimensions[2] == 32 ? 0xFF : 0x00010001);
        gEXSetScissor(gfx++, 0, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_NONE, 0, 0, 0, height);
        racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, width - 1, height - 1, 0, -width);
        gEXSetScissor(gfx++, 0, G_EX_ORIGIN_NONE, G_EX_ORIGIN_RIGHT, width, 0, 0, height);
        racer_fill_rectangle(&gfx, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, width - 1, height - 1, 0, -width);
        racer_gbi(&gfx, 0xE7000000, 0);
        gEXSetScissor(gfx++, 0, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT, 0, 0, 0, height);
        if (!wide_clear) {
            gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
            gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
        }
    }
    racer_gbi(&gfx, 0xE3000A01, 0);
    if (wide_clear) {
        gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
        gEXSetRectAlign(gfx++, G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE, 0, 0, 0, 0);
    }
    gEXPopScissor(gfx++);
    racer_gfx_cursor = gfx;
    racer_clear_borders();
}

RECOMP_PATCH void func_80084EB8(int skip) {
    clear_frame(skip, 0, 0, racer_background_rgb, racer_background_rgb, 0);
}

RECOMP_PATCH void func_8008528C(int skip, int skip_top, int skip_bottom,
        short r1, short g1, short b1, short r2, short g2, short b2) {
    const short upper[3] = {r1, g1, b1}, lower[3] = {r2, g2, b2};
    clear_frame(skip, skip_top, skip_bottom, upper, lower, 1);
}
