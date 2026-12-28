#include "progress_hud.h"
#include "native_ui.h"
#include "format.h"
#include "map_clusters.h"
#include "ui_geometry.h"

extern unsigned char *racer_scores,*racer_player_scores[2];
void *func_8003F714(unsigned int,int);
int func_80051FF4(void);
void func_80013DC0(char *);
static struct {RacerSprite *sprite;int rank;float x;} entries[12];
static unsigned int prepared=0xFFFFFFFFu,count;
static int map_mode=-1;
static float map_ratio;
static RacerMapMarker map_bounds[12],map_display_bounds[12];
static unsigned char map_representative[12],map_members[12];

void racer_prepare_progress_hud(void) {
    if(prepared==racer_graphics_frame_number) return;
    prepared=racer_graphics_frame_number;count=0;map_mode=-1;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge || !racer_hangar || *(int *)(racer_hangar+8)!=3 || !racer_scores ||
        (*(unsigned int *)(judge+4)&0x1000) || (*(unsigned int *)(judge+8)&15)!=1) return;
    int players=func_80051FF4();
    if(players==1) {
        map_mode=*(int *)(judge+0x124);
        if(map_mode!=0 && map_mode!=1) {map_mode=-1;return;}
        map_ratio=recomp_get_target_hud_aspect_ratio(4.0f/3.0f)/(4.0f/3.0f);
    } else if(players!=2)return;
    int racers=*(int *)(judge+0x1BC);
    if(racers<2 || racers>12) return;
    for(int i=0;i<racers;++i) {
        unsigned char *score=racer_scores+i*0x88;
        if(!(*(unsigned int *)(score+8)&1) || (*(unsigned int *)(score+8)&2)) continue;
        unsigned int *pilot=*(unsigned int **)(score+0x18);
        int slot=score==racer_player_scores[0]?66:players==2 && score==racer_player_scores[1]?67:
            pilot && *pilot<40?200+(int)*pilot:-1;
        if(slot<0) continue;
        RacerSprite *sprite=&racer_sprites[slot];
        if(!(sprite->flags&0x20) || !sprite->texture) continue;
        unsigned int at=count++;
        while(map_mode<0 && at && entries[at-1].sprite->x>sprite->x) {entries[at]=entries[at-1];--at;}
        entries[at].sprite=sprite;entries[at].rank=*(short *)(score+0x5C);entries[at].x=sprite->x;
        if(map_mode>=0) {
            float width=((const short *)sprite->texture)[0]*sprite->width;
            float height=((const short *)sprite->texture)[1]*sprite->height;
            float left=sprite->x-((sprite->flags&0x1000)?width*.5f:sprite->pivot_x);
            float top=sprite->y-((sprite->flags&0x1000)?height*.5f:sprite->pivot_y);
            map_bounds[at]=(RacerMapMarker){left,top,left+width,top+height,entries[at].rank,slot==66};
            map_display_bounds[at]=map_bounds[at];
            if(map_mode==1) {
                float offset=racer_map_offset(map_mode,sprite->x,map_ratio);
                map_display_bounds[at].left+=offset;map_display_bounds[at].right+=offset;
            }
            RacerMapBadge badge=racer_map_badge(map_bounds+at,map_mode,sprite->x,map_ratio,16,32);
            if(map_mode==0) {
                float offset=racer_map_offset(map_mode,sprite->x,map_ratio);
                map_display_bounds[at].left+=offset;map_display_bounds[at].right+=offset;
            }
            if(badge.left<map_display_bounds[at].left)map_display_bounds[at].left=badge.left;
            if(badge.right>map_display_bounds[at].right)map_display_bounds[at].right=badge.right;
            if(badge.top<map_display_bounds[at].top)map_display_bounds[at].top=badge.top;
            if(badge.bottom>map_display_bounds[at].bottom)map_display_bounds[at].bottom=badge.bottom;
        }
    }
    if(map_mode>=0) {racer_group_map_markers(map_display_bounds,count,map_representative,map_members);return;}
    for(unsigned int i=0;i<count;++i) {
        float minimum=i?entries[i-1].x+18:20;
        if(entries[i].x<minimum) entries[i].x=minimum;
    }
    for(unsigned int i=count;i--;) {
        float maximum=i+1<count?entries[i+1].x-18:300;
        if(entries[i].x>maximum) entries[i].x=maximum;
    }
}
int racer_progress_hud_x(const RacerSprite *sprite,float *x) {
    racer_prepare_progress_hud();
    if(map_mode>=0)return 0;
    for(unsigned int i=0;i<count;++i) if(entries[i].sprite==sprite) {*x=entries[i].x;return 1;}
    return 0;
}
int racer_progress_map_hidden(const RacerSprite *sprite) {
    racer_prepare_progress_hud();
    if(map_mode>=0)for(unsigned int i=0;i<count;++i)
        if(entries[i].sprite==sprite)return map_representative[i]!=i;
    return 0;
}
void racer_draw_progress_map_group(const RacerSprite *sprite) {
    racer_prepare_progress_hud();if(map_mode<0)return;
    for(unsigned int i=0;i<count;++i) {
        if(entries[i].sprite!=sprite || map_representative[i]!=i || map_members[i]<2)continue;
        char number[4],line[16];racer_format(number,sizeof(number),"%u",(unsigned int)map_members[i]);
        racer_format(line,sizeof(line),"%u pods",(unsigned int)map_members[i]);
        float number_width=racer_measure_text(number,5,1),word_width=racer_measure_text("pods",5,1);
        float two_width=number_width>word_width?number_width:word_width;
        float one_width=racer_measure_text(line,4.5f,1);
        RacerMapBadge badge=racer_map_badge(map_bounds+i,map_mode,sprite->x,map_ratio,two_width,one_width);
        float centre=(badge.left+badge.right)*.5f,y=badge.baseline;
        unsigned int key=0x48000000u^(unsigned int)sprite;
        unsigned int color=map_bounds[i].local?RACER_UI_GOLD:RACER_UI_INK;
        racer_ui_alignment(G_EX_ORIGIN_NONE,G_EX_ORIGIN_NONE);
        if(badge.single_line) {
            racer_native_value(key+1,line,badge.left+.5f,y+.5f,32,4.5f,0x000000FFu);
            racer_native_value(key,line,badge.left,y,32,4.5f,color);
        } else {
            racer_native_value(key+1,number,centre-number_width*.5f+.5f,y+.5f,16,5,0x000000FFu);
            racer_native_value(key,number,centre-number_width*.5f,y,16,5,color);
            racer_native_value(key+3,"pods",centre-word_width*.5f+.5f,y+7.5f,16,5,0x000000FFu);
            racer_native_value(key+2,"pods",centre-word_width*.5f,y+7,16,5,color);
        }
        int origin=map_mode==1?(int)(sprite->x*(G_EX_ORIGIN_RIGHT/320.0f)):G_EX_ORIGIN_RIGHT;
        racer_ui_alignment(origin,origin);
        return;
    }
}
float racer_progress_hud_bottom(void) {
    racer_prepare_progress_hud();float bottom=120;
    for(unsigned int i=0;i<count;++i) {
        const RacerSprite *sprite=entries[i].sprite;
        float height=((const short *)sprite->texture)[1]*sprite->height;
        float top=sprite->y-((sprite->flags&0x1000)?height*.5f:sprite->pivot_y);
        if(top+height>bottom) bottom=top+height;
    }
    return bottom;
}
int racer_progress_hud_text(unsigned int key,const char *text,short x,short y,const unsigned char color[4]) {
    if(text[0]!='~' || text[1]!='f' || (text[2]!='3' && text[2]!='4') ||
       text[3]!='~' || (text[4]!='o' && text[4]!='s'))return 0;
    char prefix[6]={'~','f',text[2],'~',text[4],0};
    const char *number=text+5;unsigned int rank=0,length=0;
    while(number[length]>='0' && number[length]<='9' && length<2) {rank=rank*10+number[length]-'0';++length;}
    if(!length || number[length] || rank<1 || rank>12) return 0;
    racer_prepare_progress_hud();
    for(unsigned int i=0;i<count;++i) {
        RacerSprite *sprite=entries[i].sprite;
        int human=sprite==&racer_sprites[66] || sprite==&racer_sprites[67];
        if(map_mode>=0) {
            int caption=map_mode==1 ? x==sprite->x-human && y==sprite->y-(human?3:0):
                x==284 && y==sprite->y+(human?1:0);
            if(map_members[i]>1 && entries[i].rank==(int)rank && caption) {
                func_80013DC0(prefix);return 1;
            }
            continue;
        }
        if(text[2]!='3' || text[4]!='o')continue;
        if(entries[i].rank!=(int)rank || x!=sprite->x-human || y!=sprite->y-(human?2:1)) continue;
        func_80013DC0((char *)prefix);
        unsigned int rgba=(unsigned int)color[0]<<24|(unsigned int)color[1]<<16|(unsigned int)color[2]<<8|color[3];
        float label_x=entries[i].x+(16-racer_measure_text(number,5,1))*.5f;
        racer_native_value(key+0x100000,number,label_x+.5f,sprite->y-.5f,16,5,color[3]);
        racer_native_value(key,number,label_x,sprite->y-1,16,5,rgba);
        return 1;
    }
    return 0;
}
