#include "font_rendering.h"
#include "gameplay.h"
#include "vector_font.h"

typedef struct {
    int type,count;
    unsigned char *pages[16];
    unsigned short *palette;
    unsigned char reserved4C[14],first,last;
    struct NativeGlyph *glyphs,*special;
} NativeFont;
_Static_assert(__builtin_offsetof(NativeFont,palette)==0x48,"N64 font palette");
extern NativeFont *racer_current_font;
extern NativeFont *racer_fonts[7];
extern unsigned short racer_font_palette[128];
typedef struct NativeGlyph {
    unsigned char page,palette;
    short advance,oy,ox,s,t,width,height;
} NativeGlyph;
_Static_assert(sizeof(NativeGlyph)==16,"Original glyph metric stride");
_Static_assert(__builtin_offsetof(NativeFont,glyphs)==0x5C,"Original character table");
static NativeFont *loaded_font;
int racer_native_digit_advance(unsigned int index) {
    if(index>=7) return 0;
    NativeFont *font=racer_fonts[index];
    if(!font || !font->glyphs || font->first>'0' || font->last<'0') return 0;
    return font->glyphs['0'-font->first].advance;
}
int racer_native_text_advance(unsigned int index,const char *text) {
    if(index>=7) return 0;
    NativeFont *font=racer_fonts[index];
    if(!font || !font->glyphs) return 0;
    int width=0;
    for(const unsigned char *c=(const unsigned char *)text;*c;++c)
        if(*c>=font->first && *c<=font->last) width+=font->glyphs[*c-font->first].advance;
    return width;
}
static int loaded_page;
static u32 current_signature;
unsigned int racer_glyph_signature(void) { return current_signature; }

#define GLYPH_CACHE 128u
static struct {
    unsigned int epoch,signature;
    int s,t,width,height,tile,ox,oy,enabled;
    unsigned short palette[16];
    const RacerFontGlyph *outline;
    float ink[5];
} glyph_cache[GLYPH_CACHE];
static unsigned int glyph_epoch=1,glyph_frame=0xFFFFFFFFu;
static void invalidate_glyph_cache(void) {
    if(++glyph_epoch==0) {
        for(unsigned int i=0;i<GLYPH_CACHE;++i) glyph_cache[i].epoch=0;
        glyph_epoch=1;
    }
}

void racer_native_load_font_page(NativeFont *font,int page);
RECOMP_PATCH void func_800125E4(NativeFont *font,int page) {
    if(page<0 || page>=font->count) return;
    loaded_font=font;loaded_page=page;
    invalidate_glyph_cache();
    racer_native_load_font_page(font,page);
}

static u32 pixel(NativeFont *font,int page,int x,int y,int tile) {
    int height=(font->type==1 || font->type==3) ? 128 : 64;
    if(x<0 || x>=64 || y<0 || y>=height) return 0;
    unsigned int packed=font->pages[page][y*32+x/2];
    unsigned int value=(x&1) ? packed&15 : packed>>4;
    if(font->type==1 || font->type==3) {
        value*=17;return value*0x01010101u;
    }
    unsigned int palette=font->type==0 ? racer_font_palette[(tile&3)*16+value] : font->palette[value];
    if(font->type==0) return (palette>>8)*0x01010100u | (palette&255);
    unsigned int red=(palette>>11)&31,green=(palette>>6)&31,blue=(palette>>1)&31;
    return (((red<<3)|(red>>2))<<24)|(((green<<3)|(green>>2))<<16)|
        (((blue<<3)|(blue>>2))<<8)|((palette&1) ? 255 : 0);
}

typedef struct { NativeFont *font;float height,baseline; } FontMetrics;
static FontMetrics metrics[16];
static unsigned int metric_frame=0xFFFFFFFFu,metric_count;
static FontMetrics line_metrics(NativeFont *font) {
    if(metric_frame!=racer_graphics_frame_number) { metric_frame=racer_graphics_frame_number;metric_count=0; }
    for(unsigned int i=0;i<metric_count;++i) if(metrics[i].font==font) return metrics[i];
    FontMetrics result={font,0,0};
    unsigned int code=font->first<='H' && font->last>='H' ? 'H' : '0';
    if(code>=font->first && code<=font->last) {
        const NativeGlyph *ref=&font->glyphs[code-font->first];
        if(ref->page<font->count && ref->s>=0 && ref->t>=0 &&
           ref->width>0 && ref->width<=64 && ref->height>0 && ref->height<=128) {
            unsigned int peak=0;
            for(int y=0;y<ref->height;++y) for(int x=0;x<ref->width;++x) {
                unsigned int alpha=pixel(font,ref->page,ref->s+x,ref->t+y,ref->palette)&255;
                if(alpha>peak) peak=alpha;
            }
            int top=ref->height,bottom=0;
            for(int y=0;y<ref->height;++y) for(int x=0;x<ref->width;++x)
                if((pixel(font,ref->page,ref->s+x,ref->t+y,ref->palette)&255)>peak/2) {
                    if(y<top) top=y;if(y+1>bottom) bottom=y+1;
                }
            if(bottom>top) { result.height=bottom-top;result.baseline=bottom-ref->oy; }
        }
    }
    if(metric_count<16) metrics[metric_count++]=result;
    return result;
}

static const RacerFontGlyph *prepare_vector_glyph(int s,int t,int width,int height,
        int tile,int ox,int oy,float ink[5]) {
    NativeFont *font=loaded_font;current_signature=0;
    if(!font || font!=racer_current_font || font->type<0 || font->type>3 ||
       width<1 || height<1 || width>64 || height>128) return 0;
    u32 signature=2166136261u^(u32)width^((u32)height<<8)^((u32)font->type<<24);
    unsigned int peak=0;
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
        u32 value=pixel(font,loaded_page,s+x,t+y,tile);
        signature=(signature^value)*16777619u;
        if((value&255)>peak) peak=value&255;
    }
    current_signature=signature ? signature : 1;
    if(!recomp_get_racer_option(RACER_OPTION_CLEAR_FONTS) || font->type==2 ||
       !font->glyphs || !peak) return 0;
    const RacerFontGlyph *outline=0;
    const NativeGlyph *native=0;
    unsigned int character=0;
    unsigned int face=(font==racer_fonts[1] || font==racer_fonts[2] || font==racer_fonts[6]) ? 1 : 0;
    for(unsigned int c=font->first;c<=font->last;++c) {
        const NativeGlyph *g=&font->glyphs[c-font->first];
        if(g->page==loaded_page && g->s==s && g->t==t && g->width==width &&
           g->height==height && g->ox==ox && g->oy==oy &&
           (font->type!=0 || g->palette==(tile&3))) {
            character=c;native=g;
            if(font==racer_fonts[4]) {
                if(c=='#') character=0x2122;
                if(c=='$') character=0xA9;
                if(c=='%') character=0xAE;
            }
            if((font==racer_fonts[1] || font==racer_fonts[2]) && c==',') character='/';
            outline=racer_vector_glyph(character,face);break;
        }
    }
    if(!outline || !outline->count) return 0;
    int left=width,top=height,right=0,bottom=0;
    for(int y=0;y<height;++y) for(int x=0;x<width;++x)
        if((pixel(font,loaded_page,s+x,t+y,tile)&255)>peak/2) {
            if(x<left) left=x;if(x+1>right) right=x+1;
            if(y<top) top=y;if(y+1>bottom) bottom=y+1;
        }
    if(right<=left || bottom<=top) return 0;
    ink[0]=left;ink[1]=top;ink[2]=right;ink[3]=bottom;
    ink[4]=(font==racer_fonts[1] || font==racer_fonts[2] || font==racer_fonts[6]) ? 0.17f : 0.0f;
    FontMetrics line=line_metrics(font);
    const RacerFontGlyph *cap=racer_vector_glyph('H',face);
    if(character>=32 && character<127 && line.height>0 && cap) {
        float scale=line.height/(cap->bottom-cap->top);
        ink[1]=line.baseline+oy+outline->top*scale;
        ink[3]=line.baseline+oy+outline->bottom*scale;
        float w=(outline->right-outline->left)*scale;
        if(native) {
            if(w>native->advance && native->advance>0) w=native->advance;
            ink[0]=ox+(native->advance-w)*0.5f;
            ink[2]=ink[0]+w;
        }
    }
    current_signature^=(u32)outline^0x56454354u;
    return outline;
}

const RacerFontGlyph *racer_prepare_vector_glyph(int s,int t,int width,int height,
        int tile,int ox,int oy,float ink[5]) {
    NativeFont *font=loaded_font;
    if(!font || font!=racer_current_font || font->type<0 || font->type>3 ||
       width<1 || height<1 || width>64 || height>128)
        return prepare_vector_glyph(s,t,width,height,tile,ox,oy,ink);
    if(glyph_frame!=racer_graphics_frame_number) {
        glyph_frame=racer_graphics_frame_number;invalidate_glyph_cache();
    }
    int enabled=recomp_get_racer_option(RACER_OPTION_CLEAR_FONTS)!=0;
    unsigned short palette[16];
    for(int i=0;i<16;++i) palette[i]=font->type==0 ? racer_font_palette[(tile&3)*16+i] :
        font->type==2 ? font->palette[i] : 0;
    unsigned int hash=(unsigned int)s*16777619u^(unsigned int)t*65599u^
        (unsigned int)width*101u^(unsigned int)height*37u^(unsigned int)ox*7u^
        (unsigned int)oy*3u^(unsigned int)tile;
    unsigned int bucket=(hash^(hash>>16))&(GLYPH_CACHE-1);
    int same=glyph_cache[bucket].epoch==glyph_epoch && glyph_cache[bucket].s==s &&
        glyph_cache[bucket].t==t && glyph_cache[bucket].width==width && glyph_cache[bucket].height==height &&
        glyph_cache[bucket].tile==tile && glyph_cache[bucket].ox==ox && glyph_cache[bucket].oy==oy &&
        glyph_cache[bucket].enabled==enabled;
    for(int i=0;i<16 && same;++i) if(glyph_cache[bucket].palette[i]!=palette[i]) same=0;
    if(same) {
        current_signature=glyph_cache[bucket].signature;
        if(glyph_cache[bucket].outline) for(int i=0;i<5;++i) ink[i]=glyph_cache[bucket].ink[i];
        return glyph_cache[bucket].outline;
    }
    const RacerFontGlyph *outline=prepare_vector_glyph(s,t,width,height,tile,ox,oy,ink);
    glyph_cache[bucket].epoch=glyph_epoch;glyph_cache[bucket].signature=current_signature;
    glyph_cache[bucket].s=s;glyph_cache[bucket].t=t;
    glyph_cache[bucket].width=width;glyph_cache[bucket].height=height;
    glyph_cache[bucket].tile=tile;glyph_cache[bucket].ox=ox;glyph_cache[bucket].oy=oy;
    glyph_cache[bucket].enabled=enabled;glyph_cache[bucket].outline=outline;
    for(int i=0;i<16;++i) glyph_cache[bucket].palette[i]=palette[i];
    if(outline) for(int i=0;i<5;++i) glyph_cache[bucket].ink[i]=ink[i];
    return outline;
}
