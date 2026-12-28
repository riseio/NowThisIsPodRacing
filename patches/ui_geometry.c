#include "ui_geometry.h"
#include "fatal.h"
#include "font_rendering.h"
#include "sprites.h"

typedef struct {
    short x, y, z;
    unsigned short flag;
    short s, t;
    unsigned char color[4];
} UiVertex;
_Static_assert(sizeof(UiVertex) == 16, "F3DEX2 vertex");

#define UI_BLOCK_QUADS 256u
#define UI_HISTORY 65536u
typedef union { UiVertex quad[4]; float model[16]; } UiGeometry;
typedef struct UiBlock {
    struct UiBlock *next;
    UiGeometry geometry[UI_BLOCK_QUADS] __attribute__((aligned(8)));
    float projections[UI_BLOCK_QUADS][16] __attribute__((aligned(8)));
} UiBlock;
static UiBlock *blocks[2],*active_block,**next_block;
void *recomp_alloc(unsigned int);
static short viewports[2][8] __attribute__((aligned(8)));
static const float identity[16] __attribute__((aligned(8))) = {
    1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
};
typedef struct { u32 key, signature, frame, id, owner, subkey, source; float x, y; } UiHistory;
static UiHistory *history;
static u32 quad_count, widget_key, widget_signature, widget_quad, history_count, next_id = 0x80000000u;
static u32 widget_tile,tile_pixels;
static int left_origin = G_EX_ORIGIN_NONE, right_origin = G_EX_ORIGIN_NONE, stretch, backdrop;
static int moving_origin;
static float hud_aspect = 1.0f, scene_aspect = 1.0f;
static float backdrop_x,backdrop_y,backdrop_scale;
static int full_canvas;
static int outline_text_scope;
static float text_projection[2][16] __attribute__((aligned(8)));
void racer_ui_full_canvas(int enabled) {full_canvas=enabled;}

static void erase_ui_history(u32 hole) {
    u32 scan=(hole+1)&(UI_HISTORY-1);
    for(u32 n=0;n<UI_HISTORY-1 && history[scan].key;++n,scan=(scan+1)&(UI_HISTORY-1)) {
        u32 key=history[scan].key,home=(key^(key>>16))&(UI_HISTORY-1);
        if(((scan-home)&(UI_HISTORY-1))>=((scan-hole)&(UI_HISTORY-1))) {
            history[hole]=history[scan];hole=scan;
        }
    }
    history[hole].key=history[hole].id=0;--history_count;
}
float recomp_get_target_hud_aspect_ratio(float original);

void racer_reset_ui_matching(void) {
    if(!history) return;
    for (u32 i=0;i<UI_HISTORY;++i) history[i].id=0;
}

void racer_begin_ui_frame(void) {
    if(!history) {
        history=recomp_alloc(UI_HISTORY*sizeof(*history));
        if(!history) racer_fatal("Out of memory while allocating UI interpolation history.");
        for(u32 i=0;i<UI_HISTORY;++i) history[i].key=history[i].id=0;
    }
    hud_aspect = recomp_get_target_hud_aspect_ratio(4.0f / 3.0f) / (4.0f / 3.0f);
    scene_aspect = recomp_get_target_aspect_ratio(4.0f / 3.0f) / (4.0f / 3.0f);
    full_canvas=0;outline_text_scope=0;
    float *text=text_projection[racer_framebuffer_set];
    for(int i=0;i<16;++i) text[i]=0;
    text[0]=.5f/racer_video_dimensions[0];text[5]=-.5f/racer_video_dimensions[1];
    text[10]=text[12]=-1;text[13]=text[15]=1;
    if (history_count > UI_HISTORY * 3 / 4) {
        for(u32 i=0;i<UI_HISTORY;) {
            if(history[i].key && history[i].frame!=racer_graphics_frame_number &&
                history[i].frame+1!=racer_graphics_frame_number) erase_ui_history(i);
            else ++i;
        }
    }
    quad_count = widget_key = widget_signature = widget_quad = widget_tile = tile_pixels = 0;
    next_block=&blocks[racer_framebuffer_set];
    left_origin = right_origin = G_EX_ORIGIN_NONE;
    stretch = backdrop = moving_origin = 0;
}
void racer_ui_widget(u32 key, u32 signature) {
    widget_key = key;
    widget_signature = signature;
    widget_quad = 0;
    widget_tile=tile_pixels=0;
}
void racer_ui_tile(u32 page,u32 pixels) {widget_tile=page;tile_pixels=pixels;}
void racer_ui_save_widget(RacerUiWidgetState *state) {
    *state=(RacerUiWidgetState){widget_key,widget_signature,widget_quad,widget_tile,tile_pixels};
}
void racer_ui_restore_widget(const RacerUiWidgetState *state) {
    widget_key=state->key;widget_signature=state->signature;widget_quad=state->quad;
    widget_tile=state->tile;tile_pixels=state->pixels;
}
void racer_ui_alignment(int left, int right) { left_origin = left; right_origin = right; }
void racer_ui_moving_origin(int enabled) {moving_origin=enabled;}
void racer_ui_stretch(int enabled) { stretch = enabled; }
void racer_ui_backdrop(int enabled,float left,float top,float right,float bottom) {
    backdrop=enabled && scene_aspect>1.0f && right>left && bottom>top;
    if(!backdrop) return;
    float horizontal=racer_video_dimensions[0]*4.0f*scene_aspect/(right-left);
    float vertical=racer_video_dimensions[1]*4.0f/(bottom-top);
    backdrop_scale=horizontal>vertical ? horizontal : vertical;
    backdrop_x=(left+right)*0.5f;backdrop_y=(top+bottom)*0.5f;
}
void racer_retire_ui_references(unsigned int first_free) {
    racer_retire_sprite_references(first_free);
    if(!history) return;
    for(u32 i=0;i<UI_HISTORY;++i) {
        u32 owner=history[i].owner,source=history[i].source;
        if((owner>=first_free && owner<RACER_BASE_RDRAM_END) ||
            (source>=first_free && source<RACER_BASE_RDRAM_END)) history[i].id=0;
    }
}

static void begin_quad_state(Gfx **gfx,float *projection,int outlined) {
    float width=racer_video_dimensions[0],height=racer_video_dimensions[1];
    gEXPushProjectionMatrix((*gfx)++);gEXPushViewport((*gfx)++);
    gEXPushGeometryMode((*gfx)++);gEXPushOtherMode((*gfx)++);
    gEXSetViewMatrixFloat((*gfx)++,identity);
    if(outlined) gEXPushCombineMode((*gfx)++);
    racer_gbi(gfx,0xE3000C00,0x00080000);
    gEXMatrixGroup((*gfx)++,0x70000000u,G_EX_INTERPOLATE_SIMPLE,G_EX_PUSH,4,
        0,0,0,0,0,0,0,G_EX_ORDER_LINEAR,G_EX_EDIT_NONE,
        stretch ? G_EX_ASPECT_STRETCH : G_EX_ASPECT_ADJUST,0,0);
    racer_matrix_float(gfx,projection,6);
    short *viewport=viewports[racer_framebuffer_set];
    viewport[0]=viewport[4]=(short)(width*2);viewport[1]=viewport[5]=(short)(height*2);
    viewport[2]=viewport[6]=511;viewport[3]=viewport[7]=0;
    gEXViewport((*gfx)++,G_EX_ORIGIN_NONE,(u32)viewport);
}
static void outline_state(Gfx **gfx) {
    racer_gbi(gfx,0xD9000000,0x00200004);
    racer_gbi(gfx,0xD7000000,0);racer_gbi(gfx,0xE7000000,0);
    racer_gbi(gfx,0xE3000A01,0);racer_gbi(gfx,0xFC323864u,0xFF73FFFFu);
}
static void end_quad_state(Gfx **gfx,int outlined) {
    gEXPopMatrixGroup((*gfx)++,4);gEXPopGeometryMode((*gfx)++);
    if(outlined) gEXPopCombineMode((*gfx)++);
    gEXPopOtherMode((*gfx)++);gEXPopViewport((*gfx)++);gEXPopProjectionMatrix((*gfx)++);
    gEXSetViewMatrixFloat((*gfx)++,racer_graphics_view_origin());
    racer_gbi(gfx,0xD7000002,0x80008000u);
    racer_restore_loaded_matrix(gfx);
}
void racer_begin_outline_text(Gfx **gfx) {
    if(outline_text_scope) {
        ++outline_text_scope;
        racer_reserve_graphics(*gfx,8);
        gEXSetViewMatrixFloat((*gfx)++,identity);outline_state(gfx);return;
    }
    racer_reserve_graphics(*gfx,32);
    begin_quad_state(gfx,text_projection[racer_framebuffer_set],1);outline_state(gfx);outline_text_scope=1;
}
void racer_end_outline_text(Gfx **gfx) {
    if(!outline_text_scope) racer_fatal("UI text drawn outside its outline text scope.");
    if(--outline_text_scope) return;
    racer_reserve_graphics(*gfx,16);end_quad_state(gfx,1);outline_text_scope=0;
}

static void emit_quad(Gfx **gfx, const float x[4], const float y[4],
        int s0, int s1, int t0, int t1, int tile, int font,const RacerFontGlyph *glyph,float slant) {
    racer_reserve_graphics(*gfx, 64);
    u32 index = quad_count++ & (UI_BLOCK_QUADS-1);
    if(!index) {
        if(!*next_block) {
            *next_block=recomp_alloc(sizeof(UiBlock));
            if(!*next_block) racer_fatal("Out of memory while growing UI geometry storage.");
            (*next_block)->next=0;
        }
        active_block=*next_block;next_block=&active_block->next;
    }
    UiVertex *v = active_block->geometry[index].quad;
    float *projection = active_block->projections[index];
    float width = racer_video_dimensions[0], height = racer_video_dimensions[1];
    float aspect = hud_aspect;
    float canvas_offset=0;
    if (stretch) aspect = 1.0f;
    for (int i = 0; i < 16; ++i) projection[i] = 0.0f;
    projection[0] = 2.0f / (width * 4.0f);
    projection[5] = -2.0f / (height * 4.0f);
    projection[10] = -1.0f;
    projection[12] = -1.0f;
    projection[13] = projection[15] = 1.0f;
    for (int i = 0; i < 4; ++i) {
        int origin = i == 0 || i == 3 ? left_origin : right_origin;
        float offset = origin == G_EX_ORIGIN_NONE ? 0.0f :
            (aspect - 1.0f) * width * 4.0f * ((float)origin / G_EX_ORIGIN_RIGHT - 0.5f);
        float px=x[i],py=y[i];
        if(backdrop) {
            px=(px-backdrop_x)*backdrop_scale+width*2.0f;
            py=(py-backdrop_y)*backdrop_scale+height*2.0f;
        }
        v[i].x = (short)(int)(px + offset + canvas_offset);
        v[i].y = (short)(int)py;
        v[i].z = font==3 ? -1:0;
        v[i].flag = 0;
        v[i].s = i == 0 || i == 3 ? s0 : s1;
        v[i].t = i < 2 ? t0 : t1;
        for (int c = 0; c < 4; ++c) v[i].color[c] = 255;
    }
    u32 subkey=widget_tile ? widget_tile : ++widget_quad;
    u32 key = widget_key ? widget_key * 16777619u ^ subkey : 0xF0000000u + index;
    if (!key) key = 1;
    u32 uv_signature=font ? (u32)s0^((u32)t0<<16)^((u32)(s1-s0)*33u)^((u32)(t1-t0)*65599u) :
        (s1<s0 ? 0x400u : 0)^(t1<t0 ? 0x800u : 0);
    u32 signature = widget_signature ^ uv_signature ^ tile_pixels ^ (u32)tile ^
        (moving_origin ? 0x4D415000u : ((u32)left_origin << 8) ^ ((u32)right_origin << 20)) ^
        ((u32)(hud_aspect * 4096.0f) << 4) ^ (u32)stretch ^
        (backdrop ? 0xB0000000u ^ (u32)(scene_aspect*65536.0f) : 0) ^
        (font==1 ? (glyph ? (u32)glyph^0x56454354u : racer_glyph_signature()) : 0) ^
        (u32)(slant*65536.0f);
    u32 bucket = (key ^ (key >> 16)) & (UI_HISTORY - 1);
    for (u32 probes = 0; history[bucket].key && (history[bucket].key != key ||
            history[bucket].owner!=widget_key || history[bucket].subkey!=subkey); ++probes) {
        if (probes == UI_HISTORY - 1) racer_fatal("UI interpolation history table is full.");
        bucket = (bucket + 1) & (UI_HISTORY - 1);
    }
    float dx = x[0] - history[bucket].x, dy = y[0] - history[bucket].y;
    if (!history[bucket].key) ++history_count;
    int continuous = history[bucket].key == key && history[bucket].signature == signature &&
        history[bucket].frame + 1 == racer_graphics_frame_number && dx*dx+dy*dy < 128.0f*128.0f;
    if (!history[bucket].id || !continuous) {
        if (next_id == G_EX_ID_AUTO) racer_fatal("UI interpolation IDs exhausted.");
        history[bucket].id = next_id++;
    }
    history[bucket].key = key;
    history[bucket].signature = signature;
    history[bucket].owner = widget_key;
    history[bucket].subkey = subkey;
    history[bucket].source = widget_key&0x80000000u ? widget_signature : 0;
    history[bucket].frame = racer_graphics_frame_number;
    history[bucket].x = x[0]; history[bucket].y = y[0];
    unsigned component = continuous ? G_EX_COMPONENT_INTERPOLATE : G_EX_COMPONENT_SKIP;
    int batched=(glyph || font==2) && outline_text_scope;
    if(!batched) begin_quad_state(gfx,projection,glyph || font==2 || font==3);
    else if(font==2) {
        gEXSetViewMatrixFloat((*gfx)++,identity);outline_state(gfx);
    }
    gEXMatrixGroup((*gfx)++, history[bucket].id, G_EX_INTERPOLATE_SIMPLE, G_EX_PUSH, 0,
        glyph ? component : 0,0,glyph ? component : 0,0,0,glyph ? 0 : component,0,
        G_EX_ORDER_LINEAR, G_EX_EDIT_NONE, G_EX_ASPECT_AUTO,font==0 ? component : 0,0);
    if(glyph) {
        float *model=active_block->geometry[index].model;
        for(int i=0;i<16;++i) model[i]=0;
        model[0]=(x[1]-x[0])/(glyph->right-glyph->left+slant*(glyph->bottom-glyph->top));
        model[5]=(y[3]-y[0])/(glyph->bottom-glyph->top);
        model[4]=-slant*model[0];
        float offset=left_origin==G_EX_ORIGIN_NONE ? 0 :
            (aspect-1)*width*4*((float)left_origin/G_EX_ORIGIN_RIGHT-0.5f);
        model[10]=model[15]=1;
        model[12]=x[0]+offset+canvas_offset+(-glyph->left+slant*glyph->bottom)*model[0];
        model[13]=y[0]-glyph->top*model[5];
        racer_matrix_float(gfx,model,3);
        if(!batched) outline_state(gfx);
        float resolution=racer_font_resolution_scale();
        const Gfx *mesh=racer_vector_geometry(glyph,(x[1]-x[0])*80.0f/width*resolution,
            (y[3]-y[0])*60.0f/height*resolution);
        racer_gbi(gfx,0xDE000000u,(u32)mesh);
    } else {
        racer_matrix_float(gfx,identity,3);
        if(!batched) racer_gbi(gfx, 0xD9000000, 0x00000004);
        if((font==2 || font==3) && !batched) {
            racer_gbi(gfx,0xD7000000,0);
            racer_gbi(gfx,0xE7000000,0);
            racer_gbi(gfx,0xE3000A01,0);
            racer_gbi(gfx,0xFC323864u,0xFF73FFFFu);
            if(font==3) {
                racer_gbi(gfx,0xD9000000,0x00000005);
                racer_gbi(gfx,0xFCFFFFFFu,0xFFFFFFFFu);
                racer_gbi(gfx,0xE200001C,0xAF506220u);
                racer_gbi(gfx,0xE2001D00,0);
            }
        } else if(font!=2) racer_gbi(gfx, 0xD7000002u | ((u32)tile << 8), font ? 0xFFFFFFFFu : 0x80008000u);
        racer_gbi(gfx, 0x01004008, (u32)v);
        racer_gbi(gfx, 0x06000402, 0x00000604);
    }
    racer_gbi(gfx, 0xD8380002, 64);
    gEXPopMatrixGroup((*gfx)++, 0);
    if(!batched) end_quad_state(gfx,glyph || font==2 || font==3);
}

void racer_emit_solid_quad(Gfx **gfx,float left,float top,float right,float bottom) {
    float sx=racer_video_dimensions[0]/80.0f,sy=racer_video_dimensions[1]/60.0f;
    float x[4]={left*sx,right*sx,right*sx,left*sx};
    float y[4]={top*sy,top*sy,bottom*sy,bottom*sy};
    emit_quad(gfx,x,y,0,0,0,0,0,2,0,0);
}
void racer_emit_ui_depth_quad(Gfx **gfx,unsigned int key,const float rect[4]) {
    RacerUiWidgetState previous;racer_ui_save_widget(&previous);
    int canvas=full_canvas,old_left=left_origin,old_right=right_origin,old_stretch=stretch,old_backdrop=backdrop;
    full_canvas=1;left_origin=right_origin=G_EX_ORIGIN_NONE;stretch=backdrop=0;
    racer_ui_widget(0x43000000u|key,0x44455054u);
    float sx=racer_video_dimensions[0]/80.0f,sy=racer_video_dimensions[1]/60.0f;
    float x[4]={rect[0]*sx,(rect[0]+rect[2])*sx,(rect[0]+rect[2])*sx,rect[0]*sx};
    float y[4]={rect[1]*sy,rect[1]*sy,(rect[1]+rect[3])*sy,(rect[1]+rect[3])*sy};
    emit_quad(gfx,x,y,0,0,0,0,0,3,0,0);
    full_canvas=canvas;left_origin=old_left;right_origin=old_right;stretch=old_stretch;backdrop=old_backdrop;
    racer_ui_restore_widget(&previous);
    extern int racer_mesh_ref_80112E18;
    racer_mesh_ref_80112E18=-1;
}

void racer_emit_sprite_rectangle(Gfx **gfx, int left, int right, int top, int bottom,
        int s, int t, int dsdx, int dtdy) {
    float x[4] = {left, right, right, left};
    float y[4] = {top, top, bottom, bottom};
    int s0 = (short)s * 2, t0 = (short)t * 2;
    int s1 = s0 + (right - left) * (short)dsdx / 64;
    int t1 = t0 + (bottom - top) * (short)dtdy / 64;
    emit_quad(gfx, x, y, s0, s1, t0, t1, 0, 0,0,0);
}

typedef struct {short width,height;void *pixels;} CanvasPage;
typedef struct {
    short width,height;unsigned char fmt,siz;short zero;void *palette;
    short count,tile_height;CanvasPage *pages;
} CanvasTexture;
_Static_assert(sizeof(CanvasTexture)==20 && sizeof(CanvasPage)==8,"Native sprite canvas ABI");
static CanvasTexture *sprite_canvas;
static float canvas_left,canvas_top,canvas_sx,canvas_sy;
static unsigned short canvas_page_xy[256][2];
void racer_begin_sprite_canvas(void *owner,float left,float top,float sx,float sy) {
    CanvasTexture *texture=owner;sprite_canvas=0;
    if(!texture || texture->width<1 || texture->height<1 || !texture->pages || texture->count<1 || texture->count>256 || sx<=0 || sy<=0)return;
    unsigned int x=0,y=0,row_height=0;
    for(int i=0;i<texture->count;++i) {
        CanvasPage *p=&texture->pages[i];
        if(p->width<1 || p->height<1)return;
        if(x+(unsigned int)p->width>(unsigned int)texture->width){x=0;y+=row_height;row_height=0;}
        if(x+(unsigned int)p->width>(unsigned int)texture->width || y+(unsigned int)p->height>(unsigned int)texture->height)return;
        canvas_page_xy[i][0]=x;canvas_page_xy[i][1]=y;
        x+=p->width;if((unsigned int)p->height>row_height)row_height=p->height;
        if(x==(unsigned int)texture->width){x=0;y+=row_height;row_height=0;}
    }
    if(y+row_height!=(unsigned int)texture->height)return;
    canvas_left=left;canvas_top=top;canvas_sx=sx;canvas_sy=sy;sprite_canvas=texture;
}
void racer_end_sprite_canvas(void) {sprite_canvas=0;}
int racer_emit_sprite_canvas_rectangle(Gfx **gfx,void *owner,void *part,int dsdx,int dtdy) {
    if(owner!=sprite_canvas || !sprite_canvas)return 0;
    CanvasPage *page=part;int index=page-sprite_canvas->pages;
    if(index<0 || index>=sprite_canvas->count)racer_fatal("Sprite canvas page index out of range.");
    float pl=canvas_left+canvas_page_xy[index][0]*canvas_sx;
    float pt=canvas_top+canvas_page_xy[index][1]*canvas_sy;
    float pr=canvas_left+(canvas_page_xy[index][0]+page->width)*canvas_sx;
    float pb=canvas_top+(canvas_page_xy[index][1]+page->height)*canvas_sy;
    extern int racer_sprite_clip_left,racer_sprite_clip_right,racer_sprite_clip_top,racer_sprite_clip_bottom;
    float l=pl<racer_sprite_clip_left?racer_sprite_clip_left:pl;
    float r=pr>racer_sprite_clip_right?racer_sprite_clip_right:pr;
    float u=pt<racer_sprite_clip_top?racer_sprite_clip_top:pt;
    float b=pb>racer_sprite_clip_bottom?racer_sprite_clip_bottom:pb;
    if(l>=r || u>=b)return 1;
    float s0=(l-pl)/canvas_sx-.5f,s1=(r-pl)/canvas_sx-.5f;
    float t0=(u-pt)/canvas_sy-.5f,t1=(b-pt)/canvas_sy-.5f;
    if(dsdx<0){s0=page->width-1-s0;s1=page->width-1-s1;}
    if(dtdy<0){t0=page->height-1-t0;t1=page->height-1-t1;}
    float x[4]={l*4,r*4,r*4,l*4},y[4]={u*4,u*4,b*4,b*4};
    emit_quad(gfx,x,y,(int)(s0*64),(int)(s1*64),(int)(t0*64),(int)(t1*64),0,0,0,0);
    return 1;
}

void racer_native_rotated_rectangle(Gfx **gfx,int left,int right,int top,int bottom,
    int s0,int s1,int t0,int t1,float sine,float cosine);
void racer_native_corner_rectangle(Gfx **gfx,int left,int right,int top,int bottom,
    int corner_x,int corner_y,int s0,int s1,int t0,int t1);
static Gfx corner_commands[32];
static void emit_corners(Gfx **gfx,const Gfx *end,int s0,int s1,int t0,int t1) {
    float x[4]={0},y[4]={0};
    for(const Gfx *command=corner_commands;command<end;++command) {
        if(command->values.word0>>16!=0x0218) continue;
        u32 vertex=(command->values.word0&0xFFFF)/2;
        if(vertex>=4) racer_fatal("Unexpected sprite corner.");
        x[vertex]=(short)(command->values.word1>>16);y[vertex]=(short)command->values.word1;
    }
    emit_quad(gfx,x,y,s0,s1,t0,t1,0,0,0,0);
}
RECOMP_PATCH void func_8003B324(Gfx **gfx, int left, int right, int top, int bottom,
        int s0, int s1, int t0, int t1, float sine, float cosine) {
    Gfx *end=corner_commands;
    racer_native_rotated_rectangle(&end,left,right,top,bottom,s0,s1,t0,t1,sine,cosine);
    emit_corners(gfx,end,s0,s1,t0,t1);
}
RECOMP_PATCH void func_8003B860(Gfx **gfx, int left, int right, int top, int bottom,
        int corner_x, int corner_y, int s0, int s1, int t0, int t1) {
    Gfx *end=corner_commands;
    racer_native_corner_rectangle(&end,left,right,top,bottom,corner_x,corner_y,s0,s1,t0,t1);
    emit_corners(gfx,end,s0,s1,t0,t1);
}

void racer_native_draw_glyph(short px,short py,short ox,short oy,short width,short height,short s,short t,short tile);
RECOMP_PATCH void func_80011F38(short px, short py, short ox, short oy, short width,
        short height, short s, short t, short tile) {
    Gfx *start = racer_gfx_cursor;
    racer_native_draw_glyph(px, py, ox, oy, width, height, s, t, tile);
    racer_gfx_cursor = start;
    float sx = racer_video_dimensions[0] / 320.0f, sy = racer_video_dimensions[1] / 240.0f;
    if (sx < 1.0f) sx = 1.0f;
    if (sy < 1.0f) sy = 1.0f;
    float l = (px-ox)*sx, r = l+width*sx, u = (py-oy)*sy, b = u+height*sy;
    float x[4] = {l*4, r*4, r*4, l*4}, y[4] = {u*4, u*4, b*4, b*4};
    float ink[5];
    const RacerFontGlyph *glyph=racer_prepare_vector_glyph(s,t,width,height,tile,ox,oy,ink);
    if(glyph) racer_emit_vector_glyph(&racer_gfx_cursor,glyph,l+ink[0]*sx,u+ink[1]*sy,
        l+ink[2]*sx,u+ink[3]*sy,ink[4]);
    else emit_quad(&racer_gfx_cursor, x, y, s*32, (s+width)*32, t*32, (t+height)*32, tile & 7, 1,0,0);
}

void racer_emit_vector_glyph(Gfx **gfx,const RacerFontGlyph *glyph,
        float left,float top,float right,float bottom,float slant) {
    float x[4]={left*4,right*4,right*4,left*4},y[4]={top*4,top*4,bottom*4,bottom*4};
    emit_quad(gfx,x,y,0,0,0,0,0,1,glyph,slant);
}
