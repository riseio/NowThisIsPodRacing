#include "native_ui.h"
#include "fatal.h"
#include "ui_geometry.h"
#include "roster.h"
#include "championship.h"
#include "online_game.h"

typedef struct {short width,height;void *pixels;} PortraitPage;
typedef struct {
    short width,height;unsigned char format,size;short reserved;
    void *palette;short pages,tile_height;PortraitPage *page;
} PortraitTexture;
_Static_assert(sizeof(PortraitTexture)==20 && sizeof(PortraitPage)==8,"Native sprite ABI");
static PortraitTexture *portraits[173];
void *func_80030154(int);
void *recomp_alloc(unsigned int);
void func_8003D4F4(void *,short,short,float,float,float,int,int,unsigned int,int,int,int,int);
static unsigned int align8(unsigned int n) {return (n+7)&~7u;}
static void copy_bytes(void *out,const void *in,unsigned int n) {
    unsigned char *to=out;const unsigned char *from=in;
    for(unsigned int i=0;i<n;++i) to[i]=from[i];
}
void *racer_prepare_portrait(unsigned int asset) {
    if(asset>=173) return 0;
    if(portraits[asset]) return portraits[asset];
    PortraitTexture *source=func_80030154(asset);
    if(!source || source->pages<1 || source->pages>128 || source->size>3 || source->tile_height<1) return 0;
    unsigned int palette=source->format==2 ? (source->size==0 ? 32 : 512) : 0;
    unsigned int total=align8(sizeof(*source))+align8(source->pages*sizeof(PortraitPage))+align8(palette);
    for(int i=0;i<source->pages;++i) {
        unsigned int row=align8((((unsigned int)source->page[i].width<<source->size)+1)/2);
        total+=align8(row*source->tile_height);
    }
    PortraitTexture *out=recomp_alloc(total);if(!out) racer_fatal("Out of memory while loading portrait textures.");
    *out=*source;unsigned char *next=(unsigned char *)out+align8(sizeof(*out));
    out->page=(PortraitPage *)next;next+=align8(source->pages*sizeof(PortraitPage));
    out->palette=palette ? next : 0;
    if(palette) {copy_bytes(next,source->palette,palette);next+=align8(palette);}
    for(int i=0;i<source->pages;++i) {
        PortraitPage *page=&out->page[i];*page=source->page[i];
        unsigned int row=align8((((unsigned int)page->width<<source->size)+1)/2);
        unsigned int height=page->height ? page->height : source->tile_height;
        unsigned int size=align8(row*source->tile_height);
        page->pixels=next;
        for(unsigned int j=0;j<size;++j) next[j]=0;
        copy_bytes(next,source->page[i].pixels,row*height);next+=size;
    }
    portraits[asset]=out;return out;
}
void racer_native_portrait(unsigned int key,void *image,float x,float y,float width,float height) {
    PortraitTexture *texture=image;if(!texture || texture->width<1 || texture->height<1 || width<=0 || height<=0) return;
    float scale=width/texture->width,vertical=height/texture->height;
    if(vertical<scale) scale=vertical;
    x+=(width-scale*texture->width)*.5f;
    y+=(height-scale*texture->height)*.5f;
    float sx=racer_video_dimensions[0]/320.0f,sy=racer_video_dimensions[1]/240.0f;
    extern int racer_sprite_clip_left,racer_sprite_clip_right;
    int old_left=racer_sprite_clip_left,old_right=racer_sprite_clip_right;
    racer_sprite_clip_left=(int)(racer_ui_left()*sx)-1;
    racer_sprite_clip_right=(int)(racer_ui_right()*sx)+1;
    racer_ui_widget(0x42000000u|key,(unsigned int)texture);
    func_8003D4F4(texture,(short)(x*sx),(short)(y*sy),scale*sx,
        scale*sy,0,0,0,1,255,255,255,255);
    racer_sprite_clip_left=old_left;racer_sprite_clip_right=old_right;
    racer_ui_widget(0,0);
}

const char *racer_stat_name(unsigned int field) {
    static const char *names[15]={"Traction","Turn response","Max turn rate","Acceleration time","Maximum speed","Air brake time","Coast deceleration","Boost thrust","Heat rate","Cooling rate","Hover height","Repair rate","Collision mass","Damage multiplier","Pod size"};
    return field<15 ? names[field] : "";
}
void racer_stat_value(char *out,unsigned int capacity,unsigned int field,float value) {
    if(value>=-2147483648.0f && value<2147483648.0f) {
        int whole=(int)value;
        if(value==(float)whole) {racer_format(out,capacity,"%d",whole);return;}
    }
    if(!(value>-16777216.0f && value<16777216.0f)) {
        racer_format(out,capacity,"%.0f",(double)value);return;
    }
    int rounded=(int)((double)value*100.0+(value<0 ? -.5 : .5));
    unsigned int magnitude=rounded<0 ? (unsigned int)-rounded : (unsigned int)rounded;
    unsigned int whole=magnitude/100,fraction=magnitude%100;
    const char *sign=rounded<0 ? "-" : "";
    if(!fraction) racer_format(out,capacity,"%s%u",sign,whole);
    else if(fraction%10==0) racer_format(out,capacity,"%s%u.%u",sign,whole,fraction/10);
    else racer_format(out,capacity,"%s%u.%02u",sign,whole,fraction);
    (void)field;
}
static float stat_low[15],stat_high[15];
static float stat_fraction(unsigned int field,float value) {
    extern void func_80032F2C(float *,const float *,const unsigned char *,const unsigned char *);
    static int initialized;
    if(!initialized) {
        unsigned char levels[7],condition[7]={255,255,255,255,255,255,255};
        for(int f=0;f<15;++f) {stat_low[f]=1.0e30f;stat_high[f]=-1.0e30f;}
        int count=racer_catalog_size>=25 ? racer_catalog_size : 25;
        for(int index=0;index<count;++index) for(int end=0;end<2;++end) {
            int pilot=racer_catalog_size>=25 ? racer_catalog_ids[index] : index;
            float stats[15];for(int j=0;j<7;++j) levels[j]=end ? 5 : 0;
            func_80032F2C(stats,racer_catalog_stats[pilot],levels,condition);
            for(int f=0;f<15;++f) {if(stats[f]<stat_low[f]) stat_low[f]=stats[f];if(stats[f]>stat_high[f]) stat_high[f]=stats[f];}
        }
        initialized=1;
    }
    float fraction=stat_high[field]>stat_low[field] ? (value-stat_low[field])/(stat_high[field]-stat_low[field]) : .5f;
    int lower=field==3 || field==5 || field==8 || field==13;
    if(lower) fraction=1-fraction;
    if(fraction<0) fraction=0;if(fraction>1) fraction=1;
    return fraction;
}
unsigned int racer_stat_comparison_color(unsigned int field,float value,float installed) {
    float delta=value-installed;
    if(__builtin_fabsf(delta)<=.00001f*(1+__builtin_fabsf(installed))) return RACER_UI_GOLD;
    if(field==10 || field==12 || field==14) return RACER_UI_CHANGED;
    int lower=field==3 || field==5 || field==8 || field==13;
    return (lower ? delta<0 : delta>0) ? RACER_UI_BETTER : RACER_UI_WORSE;
}
static void stat_bar(unsigned int key,unsigned int field,float value,float installed,int compare,float x,float y,float width,float size) {
    float fraction=stat_fraction(field,value);
    unsigned int color=compare ? racer_stat_comparison_color(field,value,installed) : RACER_UI_GOLD;
    float number_x=x,number_width=width;
    racer_native_rect(key,number_x,y-size*1.02f,number_width,size*1.55f,0x06192390u);
    racer_native_rect(key+1,number_x,y+1.1f,number_width*fraction,1.8f,RACER_UI_ACCENT);
    if(compare && color!=RACER_UI_GOLD) {
        float old=stat_fraction(field,installed),first=fraction<old ? fraction : old,last=fraction>old ? fraction : old;
        racer_native_rect(key+7,x+width*first,y+1.1f,width*(last-first),1.8f,color);
        racer_native_rect(key+2,x+(width-1.2f)*old,y+0.4f,1.2f,3,RACER_UI_INK);
    }
    char current[32],maximum[32],number[112];
    racer_stat_value(current,sizeof(current),field,value);
    int lower=field==3 || field==5 || field==8 || field==13;
    racer_stat_value(maximum,sizeof(maximum),field,lower ? stat_low[field]:stat_high[field]);
    if(compare && color!=RACER_UI_GOLD) {
        char delta[32];float difference=value-installed;
        if(__builtin_fabsf(difference)<.005f)
            racer_format(number,sizeof(number),"%s / %s (%s<0.01)",current,maximum,difference<0 ? "-":"+");
        else {
            racer_stat_value(delta,sizeof(delta),field,difference);
            racer_format(number,sizeof(number),"%s / %s (%s%s)",current,maximum,difference<0 ? "":"+",delta);
        }
    } else racer_format(number,sizeof(number),"%s / %s",current,maximum);
    float number_size=size,measure=racer_measure_text(number,size,1);
    if(measure>number_width-4) number_size*=(number_width-4)/measure;
    racer_native_value(key+3,number,number_x+(number_width-racer_measure_text(number,number_size,1))*.5f,y,
        number_width-2,number_size,compare && color!=RACER_UI_GOLD ? color:RACER_UI_INK);
}
void racer_native_stat_bar(unsigned int key,unsigned int field,float value,float x,float y,float width,float size) {
    stat_bar(key,field,value,0,0,x,y,width,size);
}
void racer_native_compare_bar(unsigned int key,unsigned int field,float value,float installed,float x,float y,float width,float size) {
    stat_bar(key,field,value,installed,1,x,y,width,size);
}
void racer_native_stat(unsigned int key,unsigned int field,float value,float x,float y,float width,float size) {
    racer_native_text(key+2,racer_stat_name(field),x,y,width*.55f,size,RACER_UI_INK);
    racer_native_stat_bar(key,field,value,x+width*.57f,y,width*.43f,size);
}

static void panel(unsigned int key,float x,float y,float w,float h,const char *title,int dialog) {
    racer_native_rect(key,x,y,w,h,dialog ? RACER_UI_PANEL|255u:RACER_UI_PANEL);
    racer_native_rect(key+1,x,y,w,.8f,RACER_UI_ACCENT);
    racer_native_rect(key+2,x,y+1,.6f,h-1,RACER_UI_BORDER);
    racer_native_rect(key+3,x+w-.6f,y+1,.6f,h-1,RACER_UI_BORDER);
    racer_native_rect(key+4,x,y+h-.6f,w,.6f,RACER_UI_BORDER);
    if(title) {
        racer_native_rect(key+5,x+1,y+1,w-2,14,dialog ? RACER_UI_HEADER|255u:RACER_UI_HEADER);
        racer_native_title(key+6,title,x+5,y+11,w-10,7);
    }
}
void racer_native_panel(unsigned int key,float x,float y,float w,float h,const char *title) {
    panel(key,x,y,w,h,title,0);
}
void racer_native_dialog(unsigned int key,float x,float y,float w,float h,const char *title) {
    panel(key,x,y,w,h,title,1);
}

int racer_menu_preview(float rect[4]) {
    if(!racer_hangar) return 0;
    int state=*(int *)(racer_hangar+8),phase=*(int *)(racer_hangar+0x10);
    float left=racer_ui_left(),width=racer_ui_right()-left;
    if(state==9 && phase==1) {
        rect[0]=left+width*.53f;rect[1]=56;rect[2]=width*.45f;rect[3]=37;return 1;
    }
    if(state==9 && (phase==0 || phase==3)) {
        rect[0]=left+width*.02f;rect[1]=56;rect[2]=width*.48f;rect[3]=170;return 1;
    }
    if(state==4 || (state==7 && phase==0)) {
        rect[0]=left+width*.29f;rect[1]=30;
        rect[2]=width*(width<400 ? .24f:.30f);
        rect[3]=state==4 && recomp_get_racer_option(RACER_OPTION_JUNKYARD_DETAILS) ? 104:135;return 1;
    }
    if(state==7 && phase==1) {
        extern int racer_crew_native_choices(void);
        rect[0]=left+width*.02f;rect[1]=30;rect[2]=width*.48f;rect[3]=racer_crew_native_choices() ? 145:195;return 1;
    }
    if(state==8) {
        rect[0]=left+width*.02f;rect[1]=30;rect[2]=width*(phase==1?.46f:.47f);rect[3]=phase==1 ? 73 : 195;return 1;
    }
    return 0;
}

float racer_ui_left(void) {return 160-120*recomp_get_target_aspect_ratio(4.0f/3.0f);}
RacerUiRows racer_ui_rows(float top,float bottom,unsigned int count,float gap) {
    RacerUiRows rows={top,0,0};
    if(!count || bottom<=top || gap<0)return rows;
    rows.step=(bottom-top+gap)/count;rows.height=rows.step-gap;
    if(rows.height<0)rows.height=0;
    return rows;
}
void racer_native_preview_frame(unsigned int key) {
    float r[4];if(!racer_menu_preview(r)) return;
    racer_native_rect(key,r[0],r[1],r[2],.7f,RACER_UI_ACCENT);
    racer_native_rect(key+1,r[0],r[1],.7f,r[3],RACER_UI_BORDER);
    racer_native_rect(key+2,r[0]+r[2]-.7f,r[1],.7f,r[3],RACER_UI_BORDER);
    racer_native_rect(key+3,r[0],r[1]+r[3]-.7f,r[2],.7f,RACER_UI_BORDER);
}
void racer_native_upgrade_card_bounds(int index,float rect[4]) {
    float left=racer_ui_left(),width=racer_ui_right()-left;
    float x=left+width*.02f,w=width*.46f,cell=(w-10)*.5f;
    rect[0]=x+3+(index%2)*(cell+4);rect[1]=124+(index/2)*25.5f;
    rect[2]=cell;rect[3]=21.5f;
}
void racer_native_upgrade_card(int index,float rect[4]) {
    racer_native_upgrade_card_bounds(index,rect);
    rect[0]+=1;rect[1]+=1;rect[2]=rect[3]=19.5f;
}
float racer_ui_right(void) {return 320-racer_ui_left();}
void recomp_get_racer_binding(int,unsigned int,char *,unsigned int);
void racer_prompt_label(int player,unsigned int action,char *out,unsigned int size) {
    recomp_get_racer_binding(player,action,out,size);
}
void racer_native_footer(unsigned int key,int player,const char *accept,const char *back,float x,float y,float w,RacerMenuNavigation navigation) {
    racer_native_footer_state(key,player,accept,back,x,y,w,1,navigation);
}
void racer_native_footer_state(unsigned int key,int player,const char *accept,const char *back,float x,float y,float w,int available,RacerMenuNavigation navigation) {
    if(recomp_get_input_blocked()) return;
    static char a[128],b[128],extra[128],directions[512],bindings[2][512];
    RacerMenuPrompt prompts[6];unsigned int count=0;
    racer_prompt_label(player,0,a,sizeof(a));racer_prompt_label(player,1,b,sizeof(b));
    if(accept && *accept) prompts[count++]=(RacerMenuPrompt){a,accept,available ? RACER_UI_GOLD:RACER_UI_DISABLED};
    if(back && *back) prompts[count++]=(RacerMenuPrompt){b,back,RACER_UI_INK};
    if(navigation!=RACER_NAV_NONE) {
        racer_prompt_navigation(player,navigation,directions,sizeof(directions));
        prompts[count++]=(RacerMenuPrompt){directions,navigation==RACER_NAV_ORBIT ? "Orbit":"Browse",RACER_UI_INK};
    }
    count+=racer_camera_prompts(player,prompts+count,bindings);
    const char *action=racer_track_variant_action();
    if(!action && racer_online_course_can_copy_invite()) action="Copy join link";
    if(action) {
        racer_prompt_label(player,2,extra,sizeof(extra));
        prompts[count++]=(RacerMenuPrompt){extra,action,RACER_UI_INK};
    }
    racer_native_prompt_row(key,prompts,count,x,y,w,5.5f);
}

void racer_native_prompt_row(unsigned int key,const RacerMenuPrompt *prompts,unsigned int count,float x,float y,float width,float size) {
    if(!count || count>8 || width<=0 || size<=0 || recomp_get_input_blocked()) return;
    if(size>4.5f) size=4.5f;
    static char line[768];float measured[8],total=0,gap=12;
    for(unsigned int i=0;i<count;++i) {
        if(prompts[i].binding) racer_format(line,sizeof(line),"[%s] %s",prompts[i].binding,prompts[i].label);
        else racer_format(line,sizeof(line),"%s",prompts[i].label);
        measured[i]=racer_measure_text(line,size,0);total+=measured[i];
    }
    float available=width-gap*(count-1);
    float scale=total>available ? available/total:1;
    x+=(width-total*scale-gap*(count-1))*.5f;
    for(unsigned int i=0;i<count;++i) {
        if(prompts[i].binding) racer_format(line,sizeof(line),"[%s] %s",prompts[i].binding,prompts[i].label);
        else racer_format(line,sizeof(line),"%s",prompts[i].label);
        racer_native_color(0x000000E0u);
        racer_draw_text(&racer_gfx_cursor,line,x+.45f,y+.55f,size*scale,0,(key+i)|0x01000000u);
        racer_native_color(prompts[i].color);
        racer_draw_text(&racer_gfx_cursor,line,x,y,size*scale,0,key+i);
        x+=measured[i]*scale+gap;
    }
}
void racer_native_color(unsigned int rgba) {racer_gbi(&racer_gfx_cursor,0xFA000000,rgba);}
void racer_native_rect(unsigned int key,float x,float y,float w,float h,unsigned int rgba) {
    if(w<=0 || h<=0) return;
    racer_ui_widget(0x41000000u|key,0x534F4C49u);racer_native_color(rgba);
    racer_emit_solid_quad(&racer_gfx_cursor,x,y,x+w,y+h);
}
void racer_native_text(unsigned int key,const char *text,float x,float y,float width,float size,unsigned int rgba) {
    if(!text || width<=0 || size<=0) return;
    float measured=racer_measure_text(text,size,0);
    if(measured>width) size*=width/measured;
    racer_native_color(rgba);
    racer_draw_text(&racer_gfx_cursor,text,x,y,size,0,key);
}
void racer_name_summary(char *out,unsigned int capacity,const char *text,float width,float size) {
    if(!capacity) return;
    if(!text || width<=0 || size<=0) {out[0]=0;return;}
    unsigned int length=0;
    while(text[length] && length+1<capacity) {out[length]=text[length];++length;}
    int truncated=text[length]!=0;
    if(truncated) while(length && ((unsigned char)text[length]&0xC0)==0x80) --length;
    out[length]=0;
    if(!truncated && racer_measure_text(out,size,0)<=width*1.4f) return;
    if(capacity<4) {out[0]=0;return;}
    if(length>capacity-4) length=capacity-4;
    while(length && ((unsigned char)text[length]&0xC0)==0x80) --length;
    for(;;) {
        out[length]=out[length+1]=out[length+2]='.';out[length+3]=0;
        if(!length || racer_measure_text(out,size,0)<=width) return;
        do {--length;} while(length && ((unsigned char)out[length]&0xC0)==0x80);
    }
}
void racer_native_name(unsigned int key,const char *text,float x,float y,float width,float size,unsigned int rgba) {
    char label[256];racer_name_summary(label,sizeof(label),text,width,size);
    racer_native_text(key,label,x,y,width,size,rgba);
}
void racer_native_value(unsigned int key,const char *text,float x,float y,float width,float size,unsigned int rgba) {
    if(!text || width<=0 || size<=0) return;
    float measured=racer_measure_text(text,size,1);if(measured>width) size*=width/measured;
    racer_native_color(rgba);racer_draw_text(&racer_gfx_cursor,text,x,y,size,1,key);
}
void racer_native_shadow_text(unsigned int key,const char *text,float x,float y,float width,float size,unsigned int rgba) {
    if(!text || width<=0 || size<=0) return;
    float measured=racer_measure_text(text,size,0);if(measured>width) size*=width/measured;
    racer_native_color(0x000000E0u);
    racer_draw_text(&racer_gfx_cursor,text,x+.45f,y+.55f,size,0,key|0x01000000u);
    racer_native_color(rgba);racer_draw_text(&racer_gfx_cursor,text,x,y,size,0,key);
}
void racer_native_title(unsigned int key,const char *text,float x,float y,float width,float size) {
    if(!text || width<=0 || size<=0) return;
    float measured=racer_measure_text(text,size,3);if(measured>width-2) size*=(width-2)/measured;
    racer_native_color(0x000000FFu);racer_draw_text(&racer_gfx_cursor,text,x+.5f,y+.7f,size,3,key+0x100000);
    racer_native_color(RACER_UI_GOLD);racer_draw_text(&racer_gfx_cursor,text,x,y,size,3,key);
}
void racer_native_wallet(unsigned int key,unsigned int balance,float x,float y,float width) {
    char line[48];racer_format(line,sizeof(line),"%u",balance);
    racer_native_shadow_text(key+1,"TRUGUTS",x+4,y-2,width*.28f,4.3f,RACER_UI_MUTED);
    racer_native_value((key+2)|0x01000000u,line,x+width*.48f+.45f,y+1.55f,width*.49f,7,0x000000E0u);
    racer_native_value(key+2,line,x+width*.48f,y+1,width*.49f,7,RACER_UI_GOLD);
}
void racer_native_centered_text(unsigned int key,const char *text,float x,float y,float width,float size,unsigned int rgba) {
    if(!text || width<=0 || size<=0) return;
    float measured=racer_measure_text(text,size,0);
    if(measured>width) {size*=width/measured;measured=width;}
    racer_native_text(key,text,x+(width-measured)*.5f,y,width,size,rgba);
}
void racer_native_wrap(unsigned int key,const char *text,float x,float y,float width,float size,int lines,unsigned int rgba) {
    if(!text || lines<1) return;
    if(lines==2) {
        char line[256];unsigned int length=0,split=0;
        while(text[length] && length<255) {line[length]=text[length];++length;}
        if(!text[length]) {
            line[length]=0;
            float largest=racer_measure_text(text,size,0);
            if(largest<=width) {racer_native_text(key,text,x,y,width,size,rgba);return;}
            for(unsigned int i=1;i+1<length;++i) if(text[i]==' ' && text[i-1]!=' ') {
                line[i]=0;
                float first=racer_measure_text(line,size,0),second=racer_measure_text(text+i+1,size,0);
                float maximum=first>second ? first:second;
                if(maximum<largest) {largest=maximum;split=i;}
                line[i]=' ';
            }
            if(largest>width) size*=width/largest;
            if(split) line[split]=0;
            racer_native_text(key,line,x,y,width,size,rgba);
            if(split) racer_native_text(key+1,text+split+1,x,y+size*1.45f,width,size,rgba);
            return;
        }
    }
    enum {ROWS=8};
    const char *p=text;int start[ROWS],length[ROWS],count=0;float widest=0;
    char line[256];
    for(int row=0;row<lines && row<ROWS && *p;++row) {
        int n=0,space=-1;
        while(*p==' ') ++p;
        while(p[n] && n<255) {
            line[n]=p[n];line[n+1]=0;
            if(p[n]==' ') space=n;
            if(row+1<lines && racer_measure_text(line,size,0)>width && n>0) {
                if(space>0) n=space;
                else while(n && ((unsigned char)p[n]&0xC0)==0x80) --n;
                break;
            }
            ++n;
        }
        if(p[n]) while(n && ((unsigned char)p[n]&0xC0)==0x80) --n;
        line[n]=0;
        float measured=racer_measure_text(line,size,0);if(measured>widest) widest=measured;
        start[count]=(int)(p-text);length[count]=n;++count;
        p+=n;
    }
    float fitted=widest>width && widest>0 ? size*width/widest:size;
    for(int row=0;row<count;++row) {
        for(int i=0;i<length[row];++i) line[i]=text[start[row]+i];
        line[length[row]]=0;
        racer_native_text(key+row,line,x,y+row*size*1.45f,width,fitted,rgba);
    }
}

void racer_render_game_ui(void) {
    extern void racer_render_multiplayer_connection(void);
    extern void racer_render_race_options(void);
    extern int racer_selection_ui_owns_screen(void),racer_shop_ui_owns_screen(void),racer_enhancement_ui_owns_screen(void);
    int state=racer_hangar ? *(int *)(racer_hangar+8) : -1;
    if(!racer_selection_ui_owns_screen() && !racer_shop_ui_owns_screen() && !racer_enhancement_ui_owns_screen() &&
        (state<1 || state>18)) return;
    Gfx **g=&racer_gfx_cursor;
    racer_reserve_graphics(*g,24);
    gEXPushScissor((*g)++);gEXPushOtherMode((*g)++);gEXPushPrimColor((*g)++);
    gEXSetScissorAlign((*g)++,G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE,0,0,0,0,-4096,-4096,4095,4095);
    gEXSetScissor((*g)++,0,G_EX_ORIGIN_LEFT,G_EX_ORIGIN_RIGHT,0,0,0,racer_video_dimensions[1]);
    racer_gbi(g,0xE7000000,0);
    racer_gbi(g,0xE200001C,0x00404240);
    racer_ui_alignment(G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE);racer_ui_stretch(0);
    racer_ui_full_canvas(1);
    racer_begin_outline_text(g);
    extern void racer_render_profile_names(void);
    racer_render_profile_names();
    extern void racer_render_garage_ui(void);
    racer_render_garage_ui();
    extern void racer_render_course_menu(void);
    racer_render_course_menu();
    extern void racer_render_tournament_options(void);
    racer_render_tournament_options();
    racer_render_profile_heading();
    racer_render_selection_ui();racer_render_shop_ui();racer_render_enhancements();
    racer_render_results_ui();
    racer_render_track_variants();racer_render_leaderboard();racer_render_binding_prompts();
    racer_render_championship();racer_render_online();racer_render_race_options();
    racer_render_multiplayer_connection();
    racer_render_online_pause();
    racer_end_outline_text(g);
    racer_ui_widget(0,0);
    racer_ui_full_canvas(0);
    gEXPopPrimColor((*g)++);gEXPopOtherMode((*g)++);gEXPopScissor((*g)++);
}
