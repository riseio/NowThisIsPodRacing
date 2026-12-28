#include "native_ui.h"

extern unsigned char racer_hub_ref_800A251C,racer_hub_ref_800D70B8[12];
extern unsigned char racer_saved_profile_slots[];
extern int racer_native_options_cursor;
int func_8003F7B8(unsigned int);

int racer_garage_ui_owns_screen(void) {
    if(!racer_hangar || *(int *)(racer_hangar+8)!=3)return 0;
    int phase=*(int *)(racer_hangar+0x10);
    if(phase!=0 && phase!=1)return 0;
    static unsigned int frame;static unsigned char *owner;static int owner_phase,available;
    if(frame!=racer_graphics_frame_number || owner!=racer_hangar || owner_phase!=phase) {
        frame=racer_graphics_frame_number;owner=racer_hangar;owner_phase=phase;
        available=func_8003F7B8(0x54657374u)<=0;
    }
    return available && (phase==1 || (racer_hub_ref_800A251C>=1 && racer_hub_ref_800A251C<=8));
}

void racer_render_garage_ui(void) {
    if(!racer_garage_ui_owns_screen())return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.04f;
    int options=*(int *)(racer_hangar+0x10)==1;
    unsigned int base=options ? 0x810000u:0x800000u;
    racer_native_title(base,options ? "OPTIONS":"GARAGE",x,21,width*.64f,10);
    if(!options) {
        static const char *const labels[]={"Start race","Inspect vehicle","Vehicle upgrades","Buy parts","Junkyard","Pit droids","Change vehicle","Settings"};
        unsigned int count=racer_hub_ref_800A251C;
        float w=width*.52f,height=count>6 ? 16:22,bottom=46+count*(height+4)-4;
        racer_native_panel(base+0x10,x,36,w,bottom-28,0);
        racer_native_wallet(base+0x20,racer_profiles[0].truguts,left+width*.70f,19,width*.28f);
        for(unsigned int i=0;i<count;++i) {
            unsigned int destination=racer_hub_ref_800D70B8[i];if(destination>=8)continue;
            float y=46+i*(height+4);unsigned int key=base+0x100+i*8;
            int selected=i==racer_hangar[0x5F];
            racer_native_rect(key,x+4,y,w-8,height,selected ? RACER_UI_HIGHLIGHT:0x06192390u);
            if(selected)racer_native_rect(key+1,x+4,y,1.5f,height,RACER_UI_GOLD);
            racer_native_text(key+2,labels[destination],x+10,y+height*.5f+3,w-20,6.2f,selected ? RACER_UI_GOLD:RACER_UI_INK);
        }
    } else {
        static const char *const labels[]={"Music","Sound","Audio","Lens flares","Resolution","Return"};
        float w=width*.92f;RacerUiRows rows=racer_ui_rows(45,209,6,6);
        racer_native_panel(base+0x10,x,36,w,182,0);
        unsigned int flags=*(unsigned int *)(racer_saved_profile_slots+8);
        for(unsigned int i=0;i<6;++i) {
            float y=rows.top+i*rows.step;unsigned int key=base+0x100+i*8;
            int selected=(int)i==racer_native_options_cursor;char value[32];value[0]=0;
            if(i<2) {
                unsigned int volume=racer_saved_profile_slots[i==0 ? 6:5];
                if(volume)racer_format(value,sizeof(value),"%u%%",(volume*100+127)/255);
                else racer_format(value,sizeof(value),"Off");
            } else if(i==2)racer_format(value,sizeof(value),"%s",flags&1 ? "Stereo":"Mono");
            else if(i==3)racer_format(value,sizeof(value),"%s",flags&2 ? "On":"Off");
            else if(i==4)racer_format(value,sizeof(value),"%s",flags&0x10 ? "Hi-res":"Lo-res");
            unsigned int color=selected ? RACER_UI_GOLD:RACER_UI_INK;
            if(selected)racer_native_rect(key,x+4,y,w-8,rows.height,RACER_UI_HIGHLIGHT);
            racer_native_text(key+1,labels[i],x+9,y+14,w*.60f-12,7,color);
            racer_native_value(key+2,value,x+w*.64f,y+14,w*.32f,6.5f,color);
        }
    }
}
