#include "ui_geometry.h"
#include "hooks.h"
#include "fatal.h"

typedef struct { short width, height; void *pixels; } SpritePage;
typedef struct {
    short width, height;
    unsigned char fmt, siz;
    short zero;
    void *palette;
    short pages, tile_height;
    SpritePage *page;
} SpriteTexture;
_Static_assert(sizeof(SpriteTexture) == 20, "Original sprite texture ABI");
_Static_assert(sizeof(SpritePage) == 8, "Original sprite page ABI");

typedef void SpritePageFunction(Gfx **output, SpriteTexture *texture, SpritePage *page,
    float left, float top, float right, float bottom, int corner_x, int corner_y, int s, int t,
    int dsdx, int dtdy, short flip_x, short flip_y, float sine, float cosine, int flags);
SpritePageFunction racer_native_sprite_page;

RECOMP_PATCH void func_8003BAB0(Gfx **output, SpriteTexture *texture, SpritePage *page,
        float left, float top, float right, float bottom, int corner_x, int corner_y, int s, int t,
        int dsdx, int dtdy, short flip_x, short flip_y, float sine, float cosine, int flags) {
    racer_reserve_graphics(*output, 128);
    if(texture->siz>3) racer_fatal("Unsupported sprite page format.");
    if(page->width<1 || page->height<1 || page->height>texture->tile_height) racer_fatal("Invalid sprite page dimensions.");
    racer_ui_tile((u32)page,(u32)page->pixels);
    racer_native_sprite_page(output,texture,page,left,top,right,bottom,corner_x,corner_y,s,t,
        dsdx,dtdy,flip_x,flip_y,sine,cosine,flags);
    racer_ui_tile(0,0);
}

enum {SP_CURSOR=0x1B4,SP_CLIP_BOTTOM=0x1C0,SP_CLIP_RIGHT=0x1C4,SP_CLIP_TOP=0x1C8,SP_CLIP_LEFT=0x1CC,
    SP_T=0x1D8,SP_S=0x1DC,SP_TEXTURE=0x1E4,SP_PAGE=0x1E8};

int racer_sprite_page_loaded(RacerRegisters *h) {
    Gfx *last=HOOK_STACK(h,Gfx *,SP_CURSOR)-1;
    const SpritePage *page=HOOK_STACK(h,SpritePage *,SP_PAGE);
    if(last->values.word0==0xF2000000)
        last->values.word1=((((page->width-1)*4)&0xFFF)<<12)|(((page->height-1)*4)&0xFFF);
    return 0;
}
int racer_sprite_page_rectangle(RacerRegisters *h) {
    Gfx **cursor=&HOOK_STACK(h,Gfx *,SP_CURSOR);
    if(!racer_emit_sprite_canvas_rectangle(cursor,HOOK_STACK(h,SpriteTexture *,SP_TEXTURE),
            HOOK_STACK(h,SpritePage *,SP_PAGE),h->r[REG_A1],h->r[REG_A2]))
        racer_emit_sprite_rectangle(cursor,HOOK_STACK(h,int,SP_CLIP_LEFT),HOOK_STACK(h,int,SP_CLIP_RIGHT),
            HOOK_STACK(h,int,SP_CLIP_TOP),HOOK_STACK(h,int,SP_CLIP_BOTTOM),
            HOOK_STACK(h,int,SP_S),HOOK_STACK(h,int,SP_T),h->r[REG_A1],h->r[REG_A2]);
    racer_gbi(cursor,0xE7000000,0);
    return 0;
}
