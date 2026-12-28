#include "native_ui.h"
#include "sprites.h"
#include "race_settings.h"
extern unsigned char racer_roster_ref_800A21B8[],racer_course_planet_labels[];
extern int racer_circuit_course_ids[4][7];
int racer_track_ui_owns_screen(void);
const char *func_8002D598(signed char);

int racer_course_ui_hides_sprite(const void *sprite) {
    if(!racer_track_ui_owns_screen())return 0;
    unsigned int source=racer_hangar[0x5D];if(source>=25)return 0;
    int planet=(signed char)racer_roster_ref_800A21B8[source*12+9];
    return planet>=0 && planet<8 && sprite==&racer_sprites[69+planet];
}
void racer_native_track_details(unsigned int key,float x,float top,float width,float bottom,
        unsigned int source,unsigned int laps,unsigned int mirror,unsigned int time_of_day) {
    racer_native_panel(key,x,top,width,bottom-top,"TRACK DETAILS");
    if(source>=25)return;
    char name[256],value[64];
    racer_plain_name(name,sizeof(name),func_8002D598((signed char)source),"");
    racer_native_wrap(key+0x10,name,x+6,top+29,width-12,6.5f,3,RACER_UI_GOLD);
    int planet=(signed char)racer_roster_ref_800A21B8[source*12+9];
    if(planet>=0 && planet<8) {
        racer_native_portrait(key+0x30,racer_sprites[69+planet].texture,x+6,top+48,width-12,48);
        const char *label=(const char *)racer_course_planet_labels+planet*0x5C+0x1C;
        while(label[0]=='~' && label[1]){label+=2;while(*label>='0' && *label<='9')++label;}
        racer_plain_name(name,sizeof(name),label,"");
        racer_native_text(key+0x50,"Planet",x+6,top+112,width*.38f-6,5.3f,RACER_UI_MUTED);
        racer_native_value(key+0x51,name,x+width*.41f,top+112,width*.59f-6,5.3f,RACER_UI_INK);
    }
    static const char *circuits[]={"Amateur","Semi-Pro","Galactic","Invitational"};
    int circuit=-1;
    for(int c=0;c<4 && circuit<0;++c)for(int i=0;i<7;++i)if(racer_circuit_course_ids[c][i]==(int)source){circuit=c;break;}
    racer_native_text(key+0x54,"Circuit",x+6,top+126,width*.38f-6,5.3f,RACER_UI_MUTED);
    racer_native_value(key+0x55,circuit>=0?circuits[circuit]:"--",x+width*.41f,top+126,width*.59f-6,5.3f,RACER_UI_INK);
    racer_format(value,sizeof(value),"%u",laps);
    racer_native_text(key+0x58,"Laps",x+6,top+140,width*.38f-6,5.3f,RACER_UI_MUTED);
    racer_native_value(key+0x59,value,x+width*.41f,top+140,width*.59f-6,5.3f,RACER_UI_INK);
    racer_native_text(key+0x5C,"Mirror",x+6,top+154,width*.38f-6,5.3f,RACER_UI_MUTED);
    racer_native_value(key+0x5D,mirror?"On":"Off",x+width*.41f,top+154,width*.59f-6,5.3f,RACER_UI_INK);
    racer_native_text(key+0x60,"Time",x+6,top+168,width*.38f-6,5.3f,RACER_UI_MUTED);
    racer_native_value(key+0x61,racer_track_time_name(time_of_day),x+width*.41f,top+168,width*.59f-6,5.3f,RACER_UI_INK);
}
void racer_native_track_picker(unsigned int key,float x,float top,float width,float bottom,
        int selected,unsigned int laps,unsigned int mirror,unsigned int time_of_day) {
    if(selected<0)selected=0;if(selected>24)selected=24;
    float list_width=width*.56f,detail_x=x+width*.59f,detail_width=width*.41f;
    racer_native_panel(key,x,top,list_width,bottom-top,"TRACKS");
    char count[32];racer_format(count,sizeof(count),"%d / 25",selected+1);
    racer_native_value(key+0x90,count,x+list_width-36,top+13,30,4.8f,RACER_UI_MUTED);
    int first=selected-4;if(first<0)first=0;if(first>16)first=16;
    float start=top+24,step=(bottom-start-4)/9;
    for(int i=first;i<first+9;++i) {
        float y=start+(i-first)*step;
        if(i==selected){racer_native_rect(key+0x10,x+3,y,list_width-6,step-3,RACER_UI_HIGHLIGHT);
            racer_native_rect(key+0x11,x+3,y,1.2f,step-3,RACER_UI_GOLD);}
        char name[256];racer_plain_name(name,sizeof(name),func_8002D598((signed char)i),"");
        racer_native_name(key+0x20+i*4,name,x+7,y+9,list_width-14,6,i==selected?RACER_UI_GOLD:RACER_UI_INK);
    }
    racer_native_track_details(key+0x100,detail_x,top,detail_width,bottom,selected,laps,mirror,time_of_day);
}
