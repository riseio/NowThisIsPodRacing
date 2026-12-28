#include "native_ui.h"
#include "roster.h"

void func_800399F0(void);
void func_80032F2C(float *,const float *,const unsigned char *,const unsigned char *);
static int confirm_purchase,insufficient;
const char racer_crew_menu_label[]="~f4~sPit Droids";
extern int racer_upgrades_cursor;
extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC;
void racer_update_crew_preview(void);
typedef struct {unsigned char model,level,reserved,category;int price;unsigned int flags;const char *name;} UpgradePart;
extern UpgradePart racer_parts[42];
extern unsigned char racer_equipped_items[7][56];
extern int racer_crew_purchase_open;
extern short racer_shop_purchase_choice;

static int extra_crew_menu(void) {
    return racer_hangar && *(int *)(racer_hangar+8)==7 && *(int *)(racer_hangar+0x10)==1 &&
        racer_profiles[0].pit_droids==4;
}
static int crew_menu(void) {return racer_hangar && *(int *)(racer_hangar+8)==7 && *(int *)(racer_hangar+0x10)==1;}
int racer_crew_native_choices(void) {
    return crew_menu() && racer_profiles[0].pit_droids<4 && racer_crew_purchase_open;
}
int racer_enhancement_ui_owns_screen(void) {
    return crew_menu() || (racer_hangar && *(int *)(racer_hangar+8)==8);
}
void racer_update_enhancement_panels(void) {
    racer_update_crew_preview();
    if(recomp_get_input_blocked()) return;
    if(racer_roster_ref_800A4BBC || racer_roster_ref_800A4BDC) {confirm_purchase=insufficient=0;return;}
    if(!extra_crew_menu()) {confirm_purchase=insufficient=0;return;}
    if(recomp_get_input_blocked()) return;
    unsigned int pressed=racer_menu_buttons_pressed[0];
    RacerProfile *profile=&racer_profiles[0];unsigned int extra=racer_extra_droids(profile),price=racer_extra_droid_price(extra);
    if(!recomp_get_racer_option(RACER_OPTION_EXTRA_DROIDS)) {confirm_purchase=insufficient=0;price=0;}
    if(pressed&2) {confirm_purchase=insufficient=0;return;}
    if((pressed&1) && price) {
        if(!confirm_purchase && profile->truguts<price) {insufficient=1;return;}
        if(!confirm_purchase) {confirm_purchase=1;insufficient=0;}
        else if(profile->truguts<price) insufficient=1;
        else {
            profile->truguts-=price;profile->reserved2B=0xB0u|(extra+1);
            func_800399F0();confirm_purchase=insufficient=0;
        }
    }
}
void racer_render_enhancements(void) {
    if(!racer_hangar) return;
    int state=*(int *)(racer_hangar+8);
    float left=racer_ui_left(),width=racer_ui_right()-left;
    char line[192];
    if(crew_menu()) {
        RacerProfile *profile=&racer_profiles[0];unsigned int extra=racer_extra_droids(profile),price=racer_extra_droid_price(extra);
        int extended=recomp_get_racer_option(RACER_OPTION_EXTRA_DROIDS),capacity=extended ? 7 : 4;
        unsigned int owned=racer_droid_capacity(profile);
        int custom=extra_crew_menu();
        int confirming=custom ? confirm_purchase:racer_crew_purchase_open;
        int native_choices=racer_crew_native_choices();
        float x=left+width*.52f,w=width*.46f;
        racer_native_title(0x501,"PIT DROIDS",left+width*.02f,21,width*.6f,10);
        racer_native_wallet(0x5700,profile->truguts,left+width*.70f,19,width*.28f);
        racer_native_preview_frame(0x5050);
        racer_native_panel(0x5000,x,30,w,195,"REPAIR CREW");
        if(custom && insufficient)racer_format(line,sizeof(line),"INSUFFICIENT TRUGUTS");
        else racer_format(line,sizeof(line),"%u / %u HIRED",owned,capacity);
        racer_native_text(0x502,line,x+6,59,w-12,custom && insufficient ? 5.7f:7,
            custom && insufficient ? RACER_UI_WORSE:RACER_UI_INK);
        racer_native_text(0x50C,"DROID",x+6,76,w*.30f,4.6f,RACER_UI_MUTED);
        racer_native_text(0x50D,"STATUS",x+w*.32f,76,w*.24f,4.6f,RACER_UI_MUTED);
        racer_native_centered_text(0x50E,"COST",x+w*.59f,76,w*.36f,4.6f,RACER_UI_MUTED);
        RacerUiRows crew_rows=racer_ui_rows(81,217,(unsigned int)capacity,4);
        for(unsigned int i=0;i<(unsigned int)capacity;++i) {
            unsigned int key=0x5400+i*8;float top=crew_rows.top+i*crew_rows.step,y=top+crew_rows.height*.5f+3;
            unsigned int cost=i<4 ? 1000u:racer_extra_droid_price(i-4);
            int affordable=cost<=profile->truguts;
            unsigned int row_color=i<owned ? RACER_UI_INK:i==owned && affordable ? RACER_UI_GOLD:RACER_UI_DISABLED;
            racer_native_rect(key,x+4,top,w-8,crew_rows.height,i==owned ? RACER_UI_HIGHLIGHT:0x06192370u);
            racer_format(line,sizeof(line),"Droid %u",i+1);
            racer_native_text(key+1,line,x+6,y,w*.20f,6,row_color);
            racer_native_text(key+2,i<owned ? "HIRED" : i==owned ? custom && confirming ? "CONFIRM":"NEXT" : "LOCKED",x+w*.32f,y,w*.24f,4.5f,row_color);
            if(!i) racer_format(line,sizeof(line),"Included");
            else racer_format(line,sizeof(line),"%u",i<4 ? 1000u : racer_extra_droid_price(i-4));
            racer_native_centered_text(key+3,line,x+w*.59f,y,w*.36f,5.7f,row_color);
        }
        unsigned int next_price=custom ? price:1000u;
        if(native_choices) {
            float choice_x=left+width*.02f,choice_w=width*.48f;
            for(int choice=0;choice<2;++choice) {
                float by=181+choice*25;unsigned int key=0x5500+choice*4;
                int selected=racer_shop_purchase_choice==choice;
                unsigned int color=!choice && next_price>profile->truguts ? RACER_UI_DISABLED:selected ? RACER_UI_GOLD:RACER_UI_INK;
                racer_native_rect(key,choice_x,by,choice_w,19,
                    (selected ? RACER_UI_HIGHLIGHT:RACER_UI_PANEL)|255u);
                if(selected) racer_native_rect(key+1,choice_x,by,1.5f,19,color);
                racer_native_centered_text(key+2,choice ? "RETURN":"HIRE",choice_x+5,by+12,choice_w-10,6,color);
            }
        }
        char action[80];
        if(owned>=(unsigned int)capacity) action[0]=0;
        else if(!custom && racer_crew_purchase_open && racer_shop_purchase_choice) racer_format(action,sizeof(action),"Return");
        else racer_format(action,sizeof(action),confirming ? "Confirm %u":"Hire %u",next_price);
        int can_act=owned>=(unsigned int)capacity || (!custom && racer_crew_purchase_open && racer_shop_purchase_choice) || next_price<=profile->truguts;
        racer_native_footer_state(0x518,0,action,"Back",left+width*.02f,236,width*.96f,can_act,
            native_choices && next_price<=profile->truguts ? RACER_NAV_VERTICAL:RACER_NAV_NONE);
    }
    if(state!=8) return;
    int pilot=(signed char)racer_hangar[0x72];if(pilot<0 || pilot>=RACER_PILOTS) return;
    float current[15],repaired[15];unsigned char full[7]={255,255,255,255,255,255,255};
    func_80032F2C(current,racer_roster_stats[pilot],racer_profiles[0].upgrades,racer_profiles[0].condition);
    func_80032F2C(repaired,racer_roster_stats[pilot],racer_profiles[0].upgrades,full);
    int damaged=0;
    for(int i=0;i<15;++i)if(__builtin_fabsf(current[i]-repaired[i])>.00001f*(1+__builtin_fabsf(repaired[i])))damaged=1;
    int advanced=recomp_get_racer_option(RACER_OPTION_ADVANCED_SPECS);
    int upgrades=*(int *)(racer_hangar+0x10)==1;
    float x=left+width*(upgrades?.50f:.51f),w=width*(upgrades?.48f:.47f);
    racer_native_title(0x521,upgrades ? "VEHICLE UPGRADES" : "INSPECT VEHICLE",left+width*.02f,21,width*.65f,10);
    racer_native_wallet(0x5800,racer_profiles[0].truguts,left+width*.70f,19,width*.28f);
    racer_native_preview_frame(0x5010);
    if(upgrades) {
        float gx=left+width*.02f,gw=width*.46f;
        racer_native_panel(0x5300,gx,106,gw,16,"INSTALLED PARTS");
        for(int i=0;i<8;++i) {
            float card[4];racer_native_upgrade_card_bounds(i,card);
            float cx=card[0],cy=card[1],cell=card[2],height=card[3];
            unsigned int key=0x5310+i*16;
            int selected=i==racer_upgrades_cursor;
            racer_native_rect(key,cx+23,cy,cell-23,height,selected ? RACER_UI_HIGHLIGHT:RACER_UI_PANEL);
            racer_native_rect(key+1,cx,cy,cell,.6f,selected ? RACER_UI_GOLD:RACER_UI_BORDER);
            racer_native_rect(key+2,cx,cy+height-.6f,cell,.6f,RACER_UI_BORDER);
            racer_native_rect(key+3,cx,cy,.6f,height,selected ? RACER_UI_GOLD:RACER_UI_BORDER);
            char name[256];
            if(i<7) {
                unsigned int id=racer_equipped_items[i][0];
                racer_plain_name(name,sizeof(name),id<42 ? racer_parts[id].name:"Component","");
                char condition[24];racer_stat_value(condition,sizeof(condition),0,100.0f*racer_profiles[0].condition[i]/255.0f);
                racer_format(line,sizeof(line),"%s%%",condition);
            } else {
                racer_format(name,sizeof(name),"Pit droids");
                racer_format(line,sizeof(line),"%u / %u",racer_droid_capacity(&racer_profiles[0]),recomp_get_racer_option(RACER_OPTION_EXTRA_DROIDS) ? 7u:4u);
            }
            racer_native_wrap(key+4,name,cx+25,cy+6.5f,cell-28,4.8f,2,selected ? RACER_UI_GOLD:RACER_UI_INK);
            racer_native_value(key+6,line,cx+25,cy+20,cell-28,4.2f,RACER_UI_MUTED);
        }
    }
    racer_native_panel(0x5020,x,30,w,195,advanced ? "VEHICLE SPECIFICATIONS" : "PERFORMANCE");
    racer_native_centered_text(0x522,"Base",x+w*.33f,damaged ? 50:56,w*.20f,4.8f,RACER_UI_MUTED);
    if(damaged)racer_native_centered_text(0x524,"(repaired)",x+w*.33f,57,w*.20f,4,RACER_UI_MUTED);
    racer_native_centered_text(0x523,"Stats",x+w*.55f,56,w*.43f,4.8f,RACER_UI_GOLD);
    static const unsigned char fields[7]={0,1,3,4,5,9,11};
    int rows=advanced ? 15 : 7;float step=advanced ? 10.8f : 22;
    for(int i=0;i<rows;++i) {
        int f=advanced ? i : fields[i];float y=67+i*step;unsigned int key=0x5100+i*16;
        racer_native_text(key+4,racer_stat_name(f),x+4,y,w*.29f-4,5,RACER_UI_INK);
        char base[32],full[32];racer_stat_value(base,sizeof(base),f,racer_roster_stats[pilot][f]);
        racer_stat_value(full,sizeof(full),f,repaired[f]);
        if(__builtin_fabsf(current[f]-repaired[f])>.00001f*(1+__builtin_fabsf(repaired[f])))
            racer_format(line,sizeof(line),"%s (%s)",base,full);
        else racer_format(line,sizeof(line),"%s",base);
        racer_native_centered_text(key+5,line,x+w*.33f,y,w*.20f,4.7f,RACER_UI_MUTED);
        racer_native_stat_bar(key,f,current[f],x+w*.55f,y,w*.43f,5);
    }

    racer_native_footer(0x526,0,upgrades ? racer_upgrades_cursor==7 ? "Pit droids":"Buy parts":0,"Back",left+width*.02f,236,width*.96f,
        upgrades ? RACER_NAV_GRID:RACER_NAV_ORBIT);
}
