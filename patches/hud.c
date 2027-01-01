#include "graphics.h"
#include "fatal.h"
#include "ui_geometry.h"
#include "sprites.h"
#include "text_identity.h"
#include "progress_hud.h"
#include "online_connection.h"
#include "format.h"
void racer_render_game_ui(void);
void racer_render_cinematic_prompt(void);
int racer_selection_ui_owns_screen(void);
int racer_track_ui_owns_screen(void);
int racer_shop_ui_owns_screen(void);
int racer_enhancement_ui_owns_screen(void);
int racer_championship_owns_screen(void);
int racer_online_owns_screen(void);
int racer_results_ui_owns_screen(void);
int racer_garage_ui_owns_screen(void);
int racer_tournament_ui_owns_screen(void);
int racer_profile_heading_owns_text(void);
int racer_profile_ui_hides_text(int,int);
int racer_course_ui_hides_sprite(const void *);
static int replaces_menu_chrome(void) {
    return racer_selection_ui_owns_screen() || racer_results_ui_owns_screen() || racer_shop_ui_owns_screen() || racer_enhancement_ui_owns_screen() || racer_track_ui_owns_screen() || racer_championship_owns_screen() || racer_online_owns_screen() || racer_garage_ui_owns_screen() || racer_tournament_ui_owns_screen();
}

extern volatile int racer_sprites_hidden;
extern volatile int racer_text_count;
extern char racer_text_strings[64][128];
extern short racer_text_positions[64][2];
extern unsigned char racer_text_colors[64][4];
extern volatile int racer_overlay_text_count;
extern char racer_overlay_text_strings[64][128];
extern short racer_overlay_text_positions[64][2];
extern unsigned char racer_overlay_text_colors[64][4];
typedef struct {char *text;unsigned int capacity;int active,anchor_left,world;} TextSpill;
static TextSpill text_spills[2][64];
static int anchor_next_text_left;
void racer_hud_anchor_next_text_left(void) {anchor_next_text_left=1;}
int racer_drawing_world_labels(void);
void *recomp_alloc(unsigned int);
void recomp_free(void *);

void racer_prompt_label(int,unsigned int,char *,unsigned int);
int racer_native_text_advance(unsigned int,const char *);
int func_80051FF4(void);
static const char *boost_prompt(const char *text,short *x,short *y,unsigned char *blue,unsigned char *alpha) {
    static const char native[]="~f4~c~~Boost";
    for(unsigned int i=0;i<sizeof(native);++i) if(text[i]!=native[i]) return text;
    static char label[96],plain[64],replacement[128];
    racer_prompt_label(0,14,label,sizeof(label));
    static const char unbound[]="Unbound";
    int none=!label[0];
    if(!none) {none=1;for(unsigned int i=0;i<sizeof(unbound);++i) if(label[i]!=unbound[i]) {none=0;break;}}
    if(none) racer_prompt_label(0,0,label,sizeof(label));
    if(!label[0]) return text;
    unsigned int n=0;
    for(const char *c=label;*c && n<20;++c) {
        if(c[0]==' ' && c[1]=='/' && c[2]==' ') break;
        unsigned char ch=(unsigned char)*c;
        plain[n++]=(ch<32 || ch>126 || ch=='~' || ch=='#' || ch=='$' || ch=='%') ? '?':(char)ch;
    }
    plain[n]=0;
    if(!n) return text;
    const char *body=replacement+5;
    racer_format(replacement,sizeof(replacement),n<=3 ? "~f4~cPress %s to boost":"~f4~c%s to boost",plain);
    int half=(racer_native_text_advance(4,body)+1)/2;
    if(*x+half>316) *x=(short)(316-half);
    *y=(short)(*y-3);
    unsigned int phase=racer_graphics_frame_number%72u,tri=phase<36u ? phase:72u-phase;
    *blue=(unsigned char)(96u+tri*4u);
    *alpha=255;
    return replacement;
}

void racer_native_queue_text(short x,short y,unsigned char r,unsigned char g,
    unsigned char b,unsigned char a,const char *text,int font,int overlay);
RECOMP_PATCH void func_8003EA84(short x,short y,unsigned char r,unsigned char g,
        unsigned char b,unsigned char a,const char *text,int font,int overlay) {
    int kind=overlay!=0,anchor_left=anchor_next_text_left;
    anchor_next_text_left=0;
    if(font<0 && !kind) text=boost_prompt(text,&x,&y,&b,&a);
    int index=kind ? racer_overlay_text_count:racer_text_count;
    if(index<(kind ? 32:64)) {
        TextSpill *spill=&text_spills[kind][index];
        unsigned int needed=1;
        while(text[needed-1]) ++needed;
        spill->active=needed>116;
        spill->anchor_left=anchor_left;
        spill->world=racer_drawing_world_labels();
        if(spill->active) {
            needed+=12;
            if(needed>spill->capacity) {
                char *replacement=recomp_alloc(needed);
                if(!replacement) racer_fatal("Out of memory while preparing HUD text.");
                if(spill->text) recomp_free(spill->text);
                spill->text=replacement;spill->capacity=needed;
            }
            if(font>=0) racer_format(spill->text,needed,"~f%d%s",font,text);
            else racer_format(spill->text,needed,"%s",text);
            text="";
        }
    }
    racer_native_queue_text(x,y,r,g,b,a,text,font,overlay);
}
extern char racer_message_text[256];
extern volatile int racer_minimap_point_count;
extern unsigned char racer_minimap_point_types[190];
extern int racer_sprite_clip_left,racer_sprite_clip_right;
extern int racer_sprite_clip_top,racer_sprite_clip_bottom;
extern unsigned char racer_fade_before[4], racer_fade_after[4];
void *func_8003F714(u32, int);
int func_80051FF4(void);
void func_8003D4F4(void *, short, short, float, float, float, int, int,
    u32, int, int, int, int);
void func_80011F04(int, int, int, int);
void func_80011ECC(short, short);
void func_80013DC0(char *);
int func_8002F054(void);
void func_80014568(short, short, int);
void func_8003D370(void);
void func_8000A330(int);
void racer_draw_sprite(RacerSprite *, u32, float, float);
int racer_selection_ui_owns_screen(void);

static int race_phase(void) {
    void *judge = func_8003F714(0x4A646765, 0);
    if(!judge || (*(u32 *)((unsigned char *)judge+4)&0x1000) || func_80051FF4() < 1) return -1;
    return (int)(*(u32 *)((unsigned char *)judge + 8) & 15);
}
static int race_hud(void) {return race_phase() == 1;}
static int race_scene_hud(void) {int phase = race_phase();return phase == 0 || phase == 1 || phase == 2 || phase == 6;}
static int race_scene_view(void) {
    void *judge = func_8003F714(0x4A646765, 0);
    return judge && !(*(u32 *)((unsigned char *)judge+4)&0x1000);
}

static int single_map_mode(void) {
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    return judge && func_80051FF4()==1 ? *(int *)(judge+0x124):-1;
}
static int map_marker(int slot) {return slot==66 || (slot>=200 && slot<240);}
static int header_lift(void) {return func_80051FF4()==1 ? 21:10;}
#define DAMAGE_DISPLAY_Y0 175
#define DAMAGE_DISPLAY_TARGET_Y0 58
static int damage_display_moved(int map) {return func_80051FF4()==1 && map!=1;}
static int damage_display_slot(int slot) {return slot>=27 && slot<=34;}
extern const char racer_damage_warnings[0x5C];
static int damage_display_text(const char *text) {
    while(text[0]=='~' && text[1]=='f' && text[2]>='0' && text[2]<='9') {text+=3;while(*text>='0' && *text<='9')++text;}
    for(const char *at=racer_damage_warnings,*end=at+sizeof(racer_damage_warnings);at<end;) {
        const char *a=text;
        while(*a && *a==*at) {++a;++at;}
        if(!*a && !*at) return 1;
        while(at<end && *at) ++at;
        while(at<end && !*at) ++at;
    }
    return 0;
}
static int map_origin(float x) {return (int)(x*(G_EX_ORIGIN_RIGHT/320.0f));}
static int map_caption_origin(const char *text,int x,int y,int *origin) {
    if(text[0]!='~' || text[1]!='f' || (text[2]!='3' && text[2]!='4') ||
       text[3]!='~' || text[4]!='o' || text[5]<'1' || text[5]>'9')return 0;
    unsigned int at=6;if(text[at]>='0' && text[at]<='9')++at;
    if(text[at])return 0;
    for(int slot=66;slot<240;++slot) {
        if(!map_marker(slot))continue;
        const RacerSprite *sprite=&racer_sprites[slot];
        int human=slot==66;
        if((sprite->flags&0x20) && x==sprite->x-human && y==sprite->y-(human?3:0)) {
            *origin=map_origin(sprite->x);return 1;
        }
    }
    return 0;
}

static void rect_alignment(int left, int right) {
    racer_ui_alignment(left, right);
    Gfx *gfx = racer_gfx_cursor;
    int width = racer_video_dimensions[0];
    racer_rect_align_pixels(&gfx, left, right,
        left < G_EX_ORIGIN_NONE ? -width * left / G_EX_ORIGIN_RIGHT : 0,
        right < G_EX_ORIGIN_NONE ? -width * right / G_EX_ORIGIN_RIGHT : 0);
    racer_gfx_cursor = gfx;
}

static void push_hud_scissor(void) {
    Gfx *gfx = racer_gfx_cursor;
    gEXPushScissor(gfx++);
    gEXSetScissor(gfx++, 0, G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT,
        0, 0, 0, racer_video_dimensions[1]);
    racer_gfx_cursor = gfx;
}

static void pop_hud_scissor(void) {
    Gfx *gfx = racer_gfx_cursor;
    gEXPopScissor(gfx++);
    racer_gfx_cursor = gfx;
}

static int overlay_clip[4][4],overlay_clip_depth;
static void begin_full_width_overlay(void) {
    if(overlay_clip_depth==4) racer_fatal("HUD clip scopes nested too deeply.");
    int *clip=overlay_clip[overlay_clip_depth++];
    clip[0]=racer_sprite_clip_left;clip[1]=racer_sprite_clip_right;
    clip[2]=racer_sprite_clip_top;clip[3]=racer_sprite_clip_bottom;
    racer_sprite_clip_left=racer_sprite_clip_top=0;
    racer_sprite_clip_right=racer_video_dimensions[0];
    racer_sprite_clip_bottom=racer_video_dimensions[1];
    push_hud_scissor();
    rect_alignment(G_EX_ORIGIN_LEFT, G_EX_ORIGIN_RIGHT);
    Gfx *gfx = racer_gfx_cursor;
    gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
    racer_ui_stretch(1);
    racer_gfx_cursor = gfx;
}

static void end_full_width_overlay(void) {
    if(!overlay_clip_depth) racer_fatal("Unbalanced HUD clip scope.");
    const int *clip=overlay_clip[--overlay_clip_depth];
    racer_sprite_clip_left=clip[0];racer_sprite_clip_right=clip[1];
    racer_sprite_clip_top=clip[2];racer_sprite_clip_bottom=clip[3];
    Gfx *gfx = racer_gfx_cursor;
    gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
    racer_ui_stretch(0);
    racer_gfx_cursor = gfx;
    rect_alignment(G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE);
    pop_hud_scissor();
}

typedef void SpriteImage(void *texture,short x,short y,float width,float height,float angle,
    int pivot_x,int pivot_y,int mode,int red,int green,int blue,int alpha);
static void draw_full_width(u32 identity,u32 kind,short y,float width,float height,int mode,int red,int green,int blue,int alpha) {
    racer_ui_widget(identity,kind);
    begin_full_width_overlay();
    func_8003D4F4((void *)0,0,y,width,height,0.0f,0,0,mode,red,green,blue,alpha);
    end_full_width_overlay();
}
#define FULL_WIDTH(name,identity,kind) \
    void name(void *texture,short x,short y,float width,float height,float angle, \
        int pivot_x,int pivot_y,int mode,int red,int green,int blue,int alpha) { \
        (void)texture;(void)x;(void)angle;(void)pivot_x;(void)pivot_y; \
        draw_full_width(identity,kind,y,width,height,mode,red,green,blue,alpha); \
    }
FULL_WIDTH(racer_draw_fade_before,0x40030001u,0x46414445u)
FULL_WIDTH(racer_draw_fade_after,0x40030002u,0x46414445u)
FULL_WIDTH(racer_draw_letterbox_top,0x40030003u,0x42415253u)
FULL_WIDTH(racer_draw_letterbox_bottom,0x40030004u,0x42415253u)
static int drawing_layer;
void racer_draw_linked_sprites(int layer) {
    func_8000A330(layer);
    drawing_layer=layer;
    if(layer==3) racer_render_game_ui();
}
void racer_finish_sprite_layer(void) {
    if(drawing_layer==3 && !racer_fade_before[3] && !racer_fade_after[3]) racer_render_cinematic_prompt();
    func_8003D370();
}

static struct {
    RacerSprite *sprite;
    float sx,sy,x,y,cover;
    int canvas,backdrop,solid;
} image;
void racer_draw_sprite_image(void *texture,short x,short y,float width,float height,float angle,
        int pivot_x,int pivot_y,int mode,int red,int green,int blue,int alpha) {
    RacerSprite *sprite=image.sprite;
    if(image.x!=sprite->x) x=(short)(int)(image.x*image.sx);
    if(image.y!=sprite->y) y=(short)(int)(image.y*image.sy);
    if(image.solid) {
        const short *size=texture;
        func_8003D4F4((void *)0,x,y,size[0]*width*.0625f,size[1]*height,0.0f,pivot_x,pivot_y,
            (alpha<254 ? 2:0x10000000)|(mode&0x20000),red,green,blue,alpha>=254 ? 255:alpha);
        return;
    }
    if(image.backdrop) {
        x=(short)(int)((x-racer_video_dimensions[0]*.5f)*image.cover+racer_video_dimensions[0]*.5f);
        y=(short)(int)((y-racer_video_dimensions[1]*.5f)*image.cover+racer_video_dimensions[1]*.5f);
        width*=image.cover;height*=image.cover;
        pivot_x=(int)(sprite->pivot_x*image.sx*image.cover);
        pivot_y=(int)(sprite->pivot_y*image.sy*image.cover);
    }
    if(image.canvas) {
        const short *size=texture;
        int centred=mode&0x20000;
        racer_begin_sprite_canvas(texture,x-(centred ? size[0]*width*.5f:sprite->pivot_x*image.sx*image.cover),
            y-(centred ? size[1]*height*.5f:sprite->pivot_y*image.sy*image.cover),width,height);
    }
    func_8003D4F4(texture,x,y,width,height,angle,pivot_x,pivot_y,mode,red,green,blue,alpha);
    if(image.canvas) racer_end_sprite_canvas();
}

enum {FIRST_LIGHT_SPRITE=68,LAST_LIGHT_SPRITE=165};
static int drawing_light_sprites;
static int light_sprite(const RacerSprite *sprite) {
    return sprite>=racer_sprites+FIRST_LIGHT_SPRITE && sprite<=racer_sprites+LAST_LIGHT_SPRITE;
}

void racer_native_draw_sprite(RacerSprite *sprite,u32 mask,float sx,float sy);
RECOMP_PATCH void racer_draw_sprite(RacerSprite *sprite, u32 mask, float sx, float sy) {
    u32 flags = sprite->flags;
    if(sprite==racer_sprites && mask==0x800 && race_scene_view()) {
        drawing_light_sprites=1;
        for(int slot=FIRST_LIGHT_SPRITE;slot<=LAST_LIGHT_SPRITE;++slot)
            racer_draw_sprite(&racer_sprites[slot],mask,sx,sy);
        drawing_light_sprites=0;
    }
    if (racer_sprites_hidden || !(flags & 0x20) || !(flags & mask)) return;
    if(racer_course_ui_hides_sprite(sprite))return;
    if(sprite==&racer_sprites[14] && race_hud())return;
    int curtain=!sprite->texture && sprite->width>=320.0f && sprite->height>=240.0f;
    if(!curtain && (replaces_menu_chrome() || racer_multiplayer_connection_owns_screen()) && !(mask&2)) return;
    int hud=race_scene_hud(),map=hud?single_map_mode():-1;
    int light=mask==0x800 && light_sprite(sprite) && race_scene_view();
    if(light && !drawing_light_sprites) return;
    if(hud && (map==0 || map==1) && racer_progress_map_hidden(sprite))return;
    racer_ui_widget((u32)sprite, (u32)sprite->texture ^
        (hud && ((sprite>=racer_sprites+5 && sprite<=racer_sprites+9) ||
            (sprite>=racer_sprites && sprite<racer_sprites+RACER_SPRITE_CAPACITY && map_marker(sprite-racer_sprites))) ? (u32)(map+1)<<24:0));
    int divider = sprite == &racer_sprites[23] && !sprite->texture &&
        sprite->x == 0 && sprite->width == 320.0f && sprite->angle == 0.0f &&
        func_80051FF4() == 2;
    if (curtain) divider = 1;
    if (divider) begin_full_width_overlay();
    int aligned = 0, stretch = 0, backdrop = 0,canvas = 0;
    if(light) push_hud_scissor();
    float progress_x=sprite->x;
    int progress=racer_progress_hud_x(sprite,&progress_x);
    float cover=1.0f;
    if (hud && !light && sprite >= racer_sprites && sprite < racer_sprites + RACER_SPRITE_CAPACITY) {
        int slot = sprite - racer_sprites;
        int left = G_EX_ORIGIN_NONE, right = G_EX_ORIGIN_NONE;
        if (slot == 0 || (slot >= 27 && slot <= 34)) left = right = G_EX_ORIGIN_LEFT;
        if ((slot >= 1 && slot <= 3) || (slot >= 7 && slot <= 10) || (slot >= 15 && slot <= 20) || slot == 25)
            left = right = G_EX_ORIGIN_RIGHT;
        if (slot == 11) { left = G_EX_ORIGIN_LEFT; right = G_EX_ORIGIN_CENTER; }
        if (slot == 12) { left = G_EX_ORIGIN_CENTER; right = G_EX_ORIGIN_RIGHT; }
        if (func_80051FF4() == 2) {
            left = right = sprite->x <= 80 ? G_EX_ORIGIN_LEFT :
                sprite->x >= 240 ? G_EX_ORIGIN_RIGHT : G_EX_ORIGIN_NONE;
        }
        if(map==0 && map_marker(slot))left=right=G_EX_ORIGIN_RIGHT;
        if(map==1 && ((slot>=5 && slot<=9) || map_marker(slot))) {
            left=right=(slot==5 || slot==6)?G_EX_ORIGIN_NONE:map_origin(sprite->x);
            racer_ui_moving_origin(1);
        }
        if(progress) left=right=G_EX_ORIGIN_NONE;
        if (left != G_EX_ORIGIN_NONE || right != G_EX_ORIGIN_NONE) {
            push_hud_scissor();
            rect_alignment(left, right);
            aligned = 1;
        }
        if (slot == 5 || slot == 13 || (map==1 && slot==6)) {
            Gfx *gfx = racer_gfx_cursor;
            gEXSetRectAspect(gfx++, G_EX_ASPECT_STRETCH);
            racer_ui_stretch(1);
            racer_gfx_cursor = gfx;
            stretch = 1;
        }
    } else if (!hud && !light && sprite->texture) {
        float width = ((short *)sprite->texture)[0] * sprite->width;
        float height = ((short *)sprite->texture)[1] * sprite->height;
        float left = sprite->x - ((flags&0x1000) ? width*0.5f : sprite->pivot_x);
        float top = sprite->y - ((flags&0x1000) ? height*0.5f : sprite->pivot_y);
        float right = left + width;
        if(mask==2 && sprite->angle==0.0f && !(flags&12) && width>=304 && height>=224 &&
            left<=8 && right>=312 && top<=8 && top+height>=232) {
            canvas=1;
        }
        if(canvas && recomp_get_target_aspect_ratio(4.0f/3.0f)>4.0f/3.0f) {
            push_hud_scissor();
            float horizontal=racer_video_dimensions[0]*recomp_get_target_aspect_ratio(4.0f/3.0f)/(4.0f/3.0f)/(width*sx);
            float vertical=racer_video_dimensions[1]/(height*sy);
            cover=horizontal>vertical ? horizontal : vertical;
            if(cover<1.0f) cover=1.0f;
            backdrop=1;
        }
        int origin = width > 0 && width <= 96 && left <= 16 ? G_EX_ORIGIN_LEFT :
            width > 0 && width <= 96 && right >= 304 ? G_EX_ORIGIN_RIGHT : G_EX_ORIGIN_NONE;
        if (origin != G_EX_ORIGIN_NONE) {
            push_hud_scissor(); rect_alignment(origin, origin); aligned = 1;
        }
    }
    float display_y=sprite->y;
    if(hud && sprite>=racer_sprites && sprite<racer_sprites+RACER_SPRITE_CAPACITY) {
        int slot=sprite-racer_sprites;
        int band=slot==0 || slot==1 || slot==4 || (slot>=11 && slot<=13) || (slot==5 && func_80051FF4()==1);
        if(map!=1 && band && display_y<55 && display_y>=10)display_y-=header_lift();
        if(damage_display_slot(slot) && damage_display_moved(map))display_y+=DAMAGE_DISPLAY_TARGET_Y0-DAMAGE_DISPLAY_Y0;
    }
    int old_clip[4]={racer_sprite_clip_left,racer_sprite_clip_right,racer_sprite_clip_top,racer_sprite_clip_bottom};
    if(canvas || light) {
        float aspect=recomp_get_target_aspect_ratio(4.0f/3.0f)/(4.0f/3.0f);
        if(aspect<1) aspect=1;
        racer_sprite_clip_left=(int)(racer_video_dimensions[0]*(1-aspect)*.5f)-1;
        racer_sprite_clip_right=(int)(racer_video_dimensions[0]*(1+aspect)*.5f)+1;
        racer_sprite_clip_top=0;racer_sprite_clip_bottom=racer_video_dimensions[1];
    }
    image.sprite=sprite;
    image.sx=sx;image.sy=sy;
    image.x=progress_x;image.y=display_y;
    image.cover=cover;image.canvas=canvas;image.backdrop=backdrop;
    image.solid=sprite==&racer_sprites[26] && sprite->texture && sprite->angle==0.0f && func_8002F054() && hud;
    racer_native_draw_sprite(sprite,mask,sx,sy);
    if(hud && (map==0 || map==1))racer_draw_progress_map_group(sprite);
    if (aligned) {
        rect_alignment(G_EX_ORIGIN_NONE, G_EX_ORIGIN_NONE);
        pop_hud_scissor();
    }
    if (stretch) {
        Gfx *gfx = racer_gfx_cursor;
        gEXSetRectAspect(gfx++, G_EX_ASPECT_AUTO);
        racer_ui_stretch(0);
        racer_gfx_cursor = gfx;
    }
    if (divider) end_full_width_overlay();
    if (canvas || light) {
        racer_sprite_clip_left=old_clip[0];racer_sprite_clip_right=old_clip[1];
        racer_sprite_clip_top=old_clip[2];racer_sprite_clip_bottom=old_clip[3];
    }
    if (backdrop || light) pop_hud_scissor();
    racer_ui_widget(0, 0);
    racer_ui_moving_origin(0);
}

void racer_native_draw_text_queue(void);
void racer_native_draw_overlay_text(void);
static u32 text_pattern(const char *text) {
    return racer_text_topic(text,0xFFFFFFFFu);
}
static void draw_queued_text(int overlay,unsigned int i,char *stored) {
    int results=!overlay && racer_results_ui_owns_screen();
    if(!overlay && !results && (replaces_menu_chrome() || racer_multiplayer_main_owns_screen())) return;
    const short *position=overlay ? racer_overlay_text_positions[i]:racer_text_positions[i];
    const unsigned char *color=overlay ? racer_overlay_text_colors[i]:racer_text_colors[i];
    TextSpill *spill=&text_spills[overlay][i];
    char *text=spill->active ? spill->text:stored;
    int hud=race_scene_hud(),map=hud?single_map_mode():-1;
    int x=position[0],y=position[1];
    int map_alignment=G_EX_ORIGIN_NONE;
    int map_caption=map==1 && map_caption_origin(text,x,y,&map_alignment);
    if(!overlay && racer_profile_ui_hides_text(x,y)) return;
    if(results && (y<200 || x==88 || x==92 || x==265 || x==46)) return;
    int lift=0;
    if(spill->world) lift=0;
    else if(hud && damage_display_moved(map) && damage_display_text(text)) lift=DAMAGE_DISPLAY_Y0-DAMAGE_DISPLAY_TARGET_Y0;
    else if(hud && map!=1 && y>=10 && y<55) lift=header_lift();
    if(lift) func_80011ECC(x,y-=lift);
    unsigned int key=(overlay ? 0x03000000u:0x01000000u)+i;
    racer_ui_widget(key,text_pattern(text)^(hud?(u32)(map+1)<<24:0));
    if(spill->world) {
        push_hud_scissor();
        func_80013DC0(text);
        pop_hud_scissor();
    } else if(!hud || !racer_progress_hud_text(key,text,x,y,color)) {
        int origin=G_EX_ORIGIN_NONE;
        if(x<=(hud ? 80:16) || (hud && spill->anchor_left)) origin=G_EX_ORIGIN_LEFT;
        if(x>=(hud ? 240:304)) origin=G_EX_ORIGIN_RIGHT;
        if(map_caption) {origin=map_alignment;racer_ui_moving_origin(1);}
        if(origin!=G_EX_ORIGIN_NONE) {push_hud_scissor();rect_alignment(origin,origin);}
        func_80013DC0(text);
        if(map_caption) racer_ui_moving_origin(0);
        if(origin!=G_EX_ORIGIN_NONE) {rect_alignment(G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE);pop_hud_scissor();}
    }
    racer_ui_widget(0,0);
}
void racer_draw_queued_text(char *text) {
    draw_queued_text(0,(unsigned int)(text-racer_text_strings[0])/sizeof(racer_text_strings[0]),text);
}
void racer_draw_overlay_text(char *text) {
    draw_queued_text(1,(unsigned int)(text-racer_overlay_text_strings[0])/sizeof(racer_overlay_text_strings[0]),text);
}
static void release_spills(int overlay) {
    for(int i=0;i<64;++i) text_spills[overlay][i].active=text_spills[overlay][i].anchor_left=text_spills[overlay][i].world=0;
}
RECOMP_PATCH void racer_draw_text_queue(void) {
    racer_native_draw_text_queue();
    release_spills(0);
}
RECOMP_PATCH void func_8003E920(void) {
    racer_native_draw_overlay_text();
    release_spills(1);
}

void racer_draw_message_text(char *text) {
    racer_ui_widget(0x04000000u,text_pattern(text));
    func_80013DC0(text);
    racer_ui_widget(0,0);
}
void racer_draw_message_cursor(char *text) {
    racer_ui_widget(0x04000001u,text_pattern(racer_message_text));
    func_80013DC0(text);
    racer_ui_widget(0,0);
}

void racer_native_draw_minimap_points(void);
static int minimap_point;
void racer_draw_minimap_point(short x,short y,int glyph) {
    racer_ui_widget(0x02000000u+minimap_point,racer_minimap_point_types[minimap_point]);
    ++minimap_point;
    func_80014568(x,y,glyph);
}
RECOMP_PATCH void racer_draw_minimap_points(void) {
    int hud=racer_minimap_point_count && race_scene_hud();
    minimap_point=0;
    if(hud) {
        push_hud_scissor();
        rect_alignment(G_EX_ORIGIN_RIGHT,G_EX_ORIGIN_RIGHT);
    }
    racer_native_draw_minimap_points();
    racer_ui_widget(0,0);
    if(hud) {
        rect_alignment(G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE);
        pop_hud_scissor();
    }
}
