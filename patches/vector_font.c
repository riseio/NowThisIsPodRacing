#include "vector_font.h"
#include "fatal.h"
#include "ui_geometry.h"
#include "text_identity.h"

typedef struct { short x,y,nx,ny; unsigned char alpha; } RacerFontSourcePoint;
#include "font_mesh.inc"

typedef struct {
    short x,y,z; unsigned short flag; short s,t; unsigned char color[4];
} FontVertex;
_Static_assert(sizeof(FontVertex)==16,"F3DEX2 font vertex");

#define FONT_BUCKETS 1024u
#define FONT_BYTES (8u*1024u*1024u)
typedef struct FontCacheEntry {
    const RacerFontGlyph *glyph;
    int width,height;
    unsigned int bytes,used;
    struct FontCacheEntry *next;
    const Gfx *commands;
} __attribute__((aligned(8))) FontCacheEntry;
static FontCacheEntry *buckets[FONT_BUCKETS];
static unsigned int allocated_bytes,frame=0xFFFFFFFFu;
static unsigned int all_live_frame=0xFFFFFFFFu;
static float resolution_scale=1.0f;
void *recomp_alloc(unsigned int size);
void recomp_free(void *pointer);
float recomp_get_framebuffer_scale(unsigned int height);

static void begin_font_frame(void) {
    if(frame==racer_graphics_frame_number) return;
    frame=racer_graphics_frame_number;
    resolution_scale=recomp_get_framebuffer_scale(racer_video_dimensions[1])*racer_video_dimensions[1]/240.0f;
    if(!(resolution_scale>=1.0f)) resolution_scale=1.0f;
}

float racer_font_resolution_scale(void) { begin_font_frame();return resolution_scale; }

const RacerFontGlyph *racer_vector_glyph(unsigned int character,unsigned int face) {
    if(face>1) return 0;
    unsigned int index;
    if(character>=RACER_FONT_FIRST && character<=RACER_FONT_LAST) index=character-RACER_FONT_FIRST;
    else {
        for(index=RACER_FONT_LAST-RACER_FONT_FIRST+1;index<RACER_FONT_CHARACTERS;++index)
            if(font_characters[index]==character) break;
        if(index==RACER_FONT_CHARACTERS) return 0;
    }
    const RacerFontGlyph *glyph=&font_glyphs[face*RACER_FONT_CHARACTERS+index];
    return glyph->advance ? glyph : 0;
}

const Gfx *racer_vector_geometry(const RacerFontGlyph *glyph,float width,float height) {
    begin_font_frame();
    int qw=(int)(width*64.0f+0.5f),qh=(int)(height*64.0f+0.5f);
    if(qw<=0 || qh<=0) racer_fatal("Invalid outline font glyph size.");
    width=qw/64.0f;height=qh/64.0f;
    unsigned int bucket=(((u32)glyph>>2)^(unsigned int)qw*16777619u^(unsigned int)qh*65599u)&(FONT_BUCKETS-1);
    for(FontCacheEntry *entry=buckets[bucket];entry;entry=entry->next) {
        if(entry->glyph==glyph && entry->width==qw && entry->height==qh) {
            entry->used=frame;return entry->commands;
        }
    }
    unsigned int count=glyph->count;
    unsigned int bytes=sizeof(FontCacheEntry)+count*sizeof(FontVertex)+(glyph->command_count+1)*sizeof(Gfx);
    while(allocated_bytes+bytes>FONT_BYTES) {
        if(all_live_frame==frame) break;
        FontCacheEntry **oldest=0;unsigned int age=0;
        for(unsigned int b=0;b<FONT_BUCKETS;++b) for(FontCacheEntry **link=&buckets[b];*link;link=&(*link)->next) {
            FontCacheEntry *entry=*link;
            if(entry->used!=frame && (!oldest || frame-entry->used>age)) {oldest=link;age=frame-entry->used;}
        }
        if(!oldest) {all_live_frame=frame;break;}
        FontCacheEntry *entry=*oldest;*oldest=entry->next;
        allocated_bytes-=entry->bytes;recomp_free(entry);
    }
    FontCacheEntry *entry=recomp_alloc(bytes);if(!entry) racer_fatal("Out of memory while caching outline font glyphs.");
    FontVertex *vertices=(FontVertex *)(entry+1);
    float fringe_x=0.75f*(glyph->right-glyph->left)/width/8192.0f;
    float fringe_y=0.75f*(glyph->bottom-glyph->top)/height/8192.0f;
    for(unsigned int i=0;i<count;++i) {
        const RacerFontSourcePoint *source=&font_points[glyph->first+i];
        float x=source->x+source->nx*fringe_x,y=source->y+source->ny*fringe_y;
        FontVertex *v=&vertices[i];
        v->x=(short)(int)(x+(x<0 ? -0.5f : 0.5f));
        v->y=(short)(int)(y+(y<0 ? -0.5f : 0.5f));
        v->z=v->flag=v->s=v->t=0;
        v->color[0]=v->color[1]=v->color[2]=255;v->color[3]=source->alpha;
    }
    Gfx *start=(Gfx *)(vertices+count),*gfx=start;
    for(unsigned int i=0;i<glyph->command_count;++i) {
        const unsigned int *command=font_mesh_commands[glyph->command_first+i];
        racer_gbi(&gfx,command[0],command[0]>>24==1 ? (u32)&vertices[command[1]] : command[1]);
    }
    racer_gbi(&gfx,0xDF000000u,0);
    entry->glyph=glyph;entry->width=qw;entry->height=qh;entry->commands=start;
    entry->bytes=bytes;entry->used=frame;
    entry->next=buckets[bucket];buckets[bucket]=entry;allocated_bytes+=bytes;
    return start;
}

static unsigned int next_character(const unsigned char **cursor) {
    const unsigned char *p=*cursor;unsigned int c=*p++;
    if(c>=0x80) {
        unsigned int length=c>=0xF0 && c<=0xF4 ? 3 : c>=0xE0 && c<=0xEF ? 2 : c>=0xC2 && c<=0xDF ? 1 : 0;
        unsigned int value=c&((1u<<(6-length))-1);
        int valid=length!=0;
        for(unsigned int i=0;i<length;++i) {
            if((p[0]&0xC0)!=0x80) { valid=0;break; }
            value=(value<<6)|(*p++&63);
        }
        if(value<(length==1 ? 0x80u : length==2 ? 0x800u : 0x10000u) ||
           value>0x10FFFF || (value>=0xD800 && value<=0xDFFF)) valid=0;
        c=valid ? value : '?';
    }
    *cursor=p;return c;
}

RECOMP_EXPORT float racer_measure_text(const char *text,float cap_height,unsigned int face) {
    if(!text || cap_height<=0 || face>3) return 0;
    face&=1;
    const unsigned char *p=(const unsigned char *)text;float width=0,maximum=0;
    while(*p) {
        unsigned int c=next_character(&p);
        if(c=='\n') { if(width>maximum) maximum=width;width=0;continue; }
        const RacerFontGlyph *glyph=racer_vector_glyph(c,face);
        if(!glyph) glyph=racer_vector_glyph('?',face);
        if(glyph) width+=glyph->advance*cap_height/RACER_FONT_CAP_HEIGHT;
    }
    return width>maximum ? width : maximum;
}

RECOMP_EXPORT void racer_draw_text(Gfx **gfx,const char *text,float x,float baseline,
        float cap_height,unsigned int face,unsigned int widget_id) {
    if(!text || !gfx || cap_height<=0 || face>3 || !widget_id) return;
    RacerUiWidgetState saved;
    racer_ui_save_widget(&saved);
    racer_ui_widget(0x08000000u|((widget_id*16777619u)&0x07FFFFFFu),racer_text_topic(text,4096));
    racer_begin_outline_text(gfx);
    float slant=(face&2) ? 0.17f : 0;face&=1;
    const unsigned char *p=(const unsigned char *)text;float initial=x;
    float scale=cap_height/RACER_FONT_CAP_HEIGHT;
    float sx=racer_video_dimensions[0]/320.0f,sy=racer_video_dimensions[1]/240.0f;
    while(*p) {
        unsigned int c=next_character(&p);
        if(c=='\n') { x=initial;baseline+=cap_height*1.4f;continue; }
        const RacerFontGlyph *glyph=racer_vector_glyph(c,face);
        if(!glyph) glyph=racer_vector_glyph('?',face);
        if(!glyph) continue;
        if(glyph->count) racer_emit_vector_glyph(gfx,glyph,
            (x+glyph->left*scale)*sx,(baseline+glyph->top*scale)*sy,
            (x+glyph->right*scale)*sx,(baseline+glyph->bottom*scale)*sy,slant);
        x+=glyph->advance*scale;
    }
    racer_end_outline_text(gfx);
    racer_ui_restore_widget(&saved);
}
