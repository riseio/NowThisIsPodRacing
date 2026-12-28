#include "native_ui.h"
#include "roster.h"

typedef struct {unsigned char model,level,reserved,category;int price;unsigned int flags;const char *name;} Part;
extern Part racer_parts[42];
extern unsigned char racer_shop_items[35][56],racer_equipped_items[7][56];
extern int racer_pilot_cursor,racer_visible_pilot_count;
extern int racer_shop_purchase_open;
extern short racer_shop_purchase_choice;
extern int racer_junkyard_trade_value,racer_junkyard_price;
extern unsigned char racer_roster_ref_800A4C00[];
extern signed char racer_shop_camera_offers[20][3];
extern short racer_roster_ref_800A4BC0,racer_shop_dialog;
extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC;
extern int racer_shop_moving,racer_shop_refresh;
extern unsigned int racer_menu_buttons_held[4];
extern double racer_frame_delta_seconds;
void func_80050290(unsigned char *,short,int);
void func_800519C0(int,int,int,int);
void func_80029C24(void);
void func_8002D4C4(int);
void func_80032F2C(float *,const float *,const unsigned char *,const unsigned char *);

static int listed_offers(int offers[35]) {
    if(*(int *)(racer_hangar+8)!=4) {
        int n=racer_visible_pilot_count;if(n<0 || n>35) return 0;
        for(int i=0;i<n;++i) offers[i]=i;return n;
    }
    int preset=*(int *)(racer_hangar+0x34),n=0;
    if(preset<0 || preset>=30) return 0;
    int group=*(int *)(racer_roster_ref_800A4C00+preset*32+24);
    for(int i=0;i<20;++i) if(*(int *)(racer_roster_ref_800A4C00+i*32+24)==group) {
        int offer=racer_shop_camera_offers[i][0],duplicate=0;
        if(offer<0 || offer>=racer_visible_pilot_count || offer>=35) continue;
        for(int j=0;j<n;++j) if(offers[j]==offer) duplicate=1;
        if(!duplicate) offers[n++]=offer;
    }
    return n;
}

int racer_shop_ui_owns_screen(void) {
    int state=racer_hangar ? *(int *)(racer_hangar+8) : -1;
    return state==4 || (state==7 && *(int *)(racer_hangar+0x10)==0);
}
void racer_update_shop_ui(void) {
    static unsigned int held;static float repeat;
    if(!racer_shop_ui_owns_screen() || recomp_get_input_blocked() ||
       racer_roster_ref_800A4BBC || racer_roster_ref_800A4BDC || racer_shop_purchase_open ||
       racer_shop_dialog || racer_shop_moving || (racer_roster_ref_800A4BC0!=0 && racer_roster_ref_800A4BC0!=5)) {
        held=0;repeat=0;return;
    }
    unsigned int pressed=racer_menu_buttons_pressed[0],direction=racer_menu_buttons_held[0]&(RACER_MENU_UP|RACER_MENU_DOWN);
    if(pressed&3) return;
    if(direction!=held) {held=direction;repeat=.35f;}
    else if(direction) {repeat-=(float)racer_frame_delta_seconds;if(repeat<=0) {pressed|=direction;repeat=.12f;}}
    int step=pressed&RACER_MENU_UP ? -1 : pressed&RACER_MENU_DOWN ? 1 : 0;
    if(!step) return;
    int count=racer_visible_pilot_count,target=racer_pilot_cursor+step;
    if(*(int *)(racer_hangar+8)==4) {
        int offers[35],n=listed_offers(offers);if(!n) return;
        int current=0;for(int i=0;i<n;++i) if(offers[i]==racer_pilot_cursor) current=i;
        int row=current+step;if(row<0 || row>=n) return;target=offers[row];
        for(int attempts=0;attempts<40;++attempts) {
            func_80050290(racer_hangar,(short)step,1);
            int preset=*(int *)(racer_hangar+0x34);
            if(preset>=0 && preset<20 && racer_shop_camera_offers[preset][0]==target) break;
        }
    }
    if(target<0 || target>=count || target>=35 || target==racer_pilot_cursor) return;
    unsigned int id=racer_shop_items[target][0];if(id>=42) return;
    racer_pilot_cursor=target;racer_shop_refresh=1;
    func_800519C0((signed char)racer_hangar[0x72],racer_parts[id].category,racer_parts[id].level,racer_shop_items[target][1]);
    func_80029C24();func_8002D4C4(0x57);
}
static int offer_price(int cursor,int condition,int *trade) {
    unsigned char *item=racer_shop_items[cursor];
    *trade=0;
    if(item[0]>=42 || racer_parts[item[0]].category>=7 ||
       racer_equipped_items[racer_parts[item[0]].category][0]>=42) return 0;
    int previous=racer_pilot_cursor,previous_trade=racer_junkyard_trade_value,previous_price=racer_junkyard_price;
    short choice=racer_shop_purchase_choice;unsigned char worn=item[1];
    racer_pilot_cursor=cursor;item[1]=(unsigned char)condition;
    func_80029C24();
    int price=racer_junkyard_price;*trade=racer_junkyard_trade_value;
    racer_pilot_cursor=previous;item[1]=worn;racer_shop_purchase_choice=choice;
    racer_junkyard_trade_value=previous_trade;racer_junkyard_price=previous_price;
    return price;
}
void racer_render_shop_ui(void) {
    if(!racer_shop_ui_owns_screen()) return;
    int state=*(int *)(racer_hangar+8),cursor=racer_pilot_cursor;
    float left=racer_ui_left(),width=racer_ui_right()-left;
    float preview[4];if(!racer_menu_preview(preview)) return;
    float scene_x=preview[0],scene_w=preview[2];
    float lx=left+width*.02f,lw=width*.25f,x=scene_x+scene_w+width*.02f,w=left+width*.98f-x;
    char line[320],name[256];RacerProfile *profile=&racer_profiles[0];
    racer_native_title(0x401,state==4 ? "JUNKYARD":"WATTO'S PARTS",lx,21,width*.63f,10);
    racer_native_wallet(0x4500,profile->truguts,left+width*.70f,19,width*.28f);
    racer_native_panel(0x4000,lx,30,lw,195,"AVAILABLE PARTS");
    racer_native_preview_frame(0x4010);
    if(cursor<0 || cursor>=35) return;
    int offers[35],count=listed_offers(offers),selected=0;
    for(int i=0;i<count;++i) if(offers[i]==cursor) selected=i;
    enum {VISIBLE_OFFERS=6};
    int start=selected-2;if(start<0) start=0;if(start+VISIBLE_OFFERS>count) start=count>VISIBLE_OFFERS ? count-VISIBLE_OFFERS:0;
    RacerUiRows offer_rows=racer_ui_rows(49,213,VISIBLE_OFFERS,4);
    for(int i=start;i<count && i<start+VISIBLE_OFFERS;++i) {
        unsigned int id=racer_shop_items[offers[i]][0];if(id>=42) continue;
        int trade,price=offer_price(offers[i],racer_shop_items[offers[i]][1],&trade),net=price-trade;
        int affordable=net<=0 || profile->truguts>=(unsigned int)net;
        float y=offer_rows.top+(i-start)*offer_rows.step;
        unsigned int color=affordable ? i==selected ? RACER_UI_GOLD:RACER_UI_INK:RACER_UI_DISABLED;
        racer_native_rect(0x4100+i*2,lx+3,y,lw-6,offer_rows.height,i==selected ? RACER_UI_HIGHLIGHT:0x06192390u);
        racer_native_rect(0x4101+i*2,lx+3,y,i==selected ? 1.5f:.5f,offer_rows.height,
            i==selected ? affordable ? RACER_UI_GOLD:RACER_UI_DISABLED:RACER_UI_BORDER);
        racer_plain_name(name,sizeof(name),racer_parts[id].name,"");
        racer_native_wrap(0x4200+i*4,name,lx+6,y+7,lw-12,5.7f,2,color);
        racer_format(line,sizeof(line),net>=0 ? "%d":"+%d",net>=0 ? net:-net);
        racer_native_value(0x4202+i*4,line,lx+6,y+22,lw-12,4.2f,affordable ? RACER_UI_MUTED:RACER_UI_DISABLED);
    }
    racer_format(line,sizeof(line),"%d / %d",count ? selected+1:0,count);
    racer_native_text(0x404,line,lx+5,220,lw-10,5,RACER_UI_MUTED);
    unsigned int id=racer_shop_items[cursor][0];if(id>=42 || racer_parts[id].category>=7) return;
    Part *part=&racer_parts[id];racer_plain_name(name,sizeof(name),part->name,"");
    int trade,price=offer_price(cursor,racer_shop_items[cursor][1],&trade),net=price-trade;
    int affordable=net<=0 || profile->truguts>=(unsigned int)net;
    racer_native_wrap(0x405,name,scene_x+4,40,scene_w-8,6.7f,2,RACER_UI_GOLD);
    int details=state==4 && recomp_get_racer_option(RACER_OPTION_JUNKYARD_DETAILS);
    int advanced=details || recomp_get_racer_option(RACER_OPTION_ADVANCED_SPECS);
    racer_native_panel(0x4020,x,30,w,195,"PERFORMANCE");
    float info_top=details ? 139:170;
    racer_native_panel(0x4030,scene_x,info_top,scene_w,225-info_top,0);
    racer_format(line,sizeof(line),net>=0 ? "PAY %d":"RECEIVE %d",net>=0 ? net:-net);
    racer_native_value(0x40A,line,scene_x+4,details ? 152:182,scene_w-8,7.8f,affordable ? RACER_UI_GOLD:RACER_UI_DISABLED);
    racer_format(line,sizeof(line),"Price %d   Trade-in %d",price,trade);
    racer_native_text(0x40C,line,scene_x+4,details ? 164:191,scene_w-8,4.9f,RACER_UI_MUTED);
    int pilot=(signed char)racer_hangar[0x72];if(pilot<0 || pilot>=RACER_PILOTS) return;
    unsigned char levels[7],conditions[7];float current[15],offer[15],repaired[15];
    for(int i=0;i<7;++i) {levels[i]=profile->upgrades[i];conditions[i]=profile->condition[i];}
    func_80032F2C(current,racer_roster_stats[pilot],levels,conditions);
    levels[part->category]=part->level;conditions[part->category]=racer_shop_items[cursor][1];
    func_80032F2C(offer,racer_roster_stats[pilot],levels,conditions);
    conditions[part->category]=255;func_80032F2C(repaired,racer_roster_stats[pilot],levels,conditions);
    static const unsigned char fields[7]={0,1,3,4,5,9,11};
    if(details) {
        char condition[24],installed_condition[24];
        racer_stat_value(condition,sizeof(condition),0,100.0f*racer_shop_items[cursor][1]/255.0f);
        racer_stat_value(installed_condition,sizeof(installed_condition),0,100.0f*profile->condition[part->category]/255.0f);
        racer_format(line,sizeof(line),"Condition %s%%",condition);
        racer_native_text(0x407,line,scene_x+4,176,scene_w-8,5,RACER_UI_INK);
        racer_format(line,sizeof(line),"Installed %s%%",installed_condition);
        racer_native_text(0x40F,line,scene_x+4,187,scene_w-8,5,RACER_UI_MUTED);
        char value[40];unsigned int field=fields[part->category];racer_stat_value(value,sizeof(value),field,repaired[field]);
        racer_native_text(0x411,"Fully repaired",scene_x+4,198,scene_w-8,5,RACER_UI_MUTED);
        racer_format(line,sizeof(line),"%s: %s",racer_stat_name(field),value);
        racer_native_text(0x40E,line,scene_x+4,209,scene_w-8,5,RACER_UI_CHANGED);
        int unused;
        racer_format(line,sizeof(line),"Repaired trade-in %d",offer_price(cursor,255,&unused));
        racer_native_text(0x40D,line,scene_x+4,221,scene_w-8,4.9f,RACER_UI_MUTED);
    } else if(!affordable) {
        racer_format(line,sizeof(line),"Need %u more",(unsigned int)net-profile->truguts);
        racer_native_value(0x407,line,scene_x+4,209,scene_w-8,6,RACER_UI_WORSE);
    }
    racer_native_text(0x408,"Now",x+w*.42f,57,w*.12f,4.3f,RACER_UI_MUTED);
    racer_native_centered_text(0x409,"New / max",x+w*.56f,57,w*.42f,4.3f,RACER_UI_INK);
    int rows=advanced ? 15:7;float step=advanced ? 10.9f:23;
    for(int i=0;i<rows;++i) {
        int f=advanced ? i:fields[i];float y=64+i*step;unsigned int key=0x4300+i*16;
        unsigned int color=racer_stat_comparison_color(f,offer[f],current[f]);
        int changed=color!=RACER_UI_GOLD;
        if(changed) racer_native_rect(key+8,x+2,y-6.1f,w-4,8.4f,color==RACER_UI_BETTER ? 0x102C20FFu:color==RACER_UI_WORSE ? 0x35151FFFu:0x102B38FFu);
        racer_native_text(key+4,racer_stat_name(f),x+4,y,w*.38f-4,advanced ? 4.8f:5.5f,RACER_UI_INK);
        racer_native_compare_bar(key,f,offer[f],current[f],x+w*.56f,y,w*.42f,advanced ? 4.8f:5.5f);
        char value[48];racer_stat_value(value,sizeof(value),f,current[f]);
        racer_native_text(key+5,value,x+w*.42f,y,w*.12f,5,RACER_UI_MUTED);
    }
    if(racer_shop_purchase_open) {
        float mx=left+width*.22f,mw=width*.56f;
        racer_native_dialog(0x4400,mx,76,mw,affordable ? 92:104,"CONFIRM EXCHANGE");
        racer_native_wrap(0x4410,name,mx+6,102,mw-12,7,2,RACER_UI_GOLD);
        racer_format(line,sizeof(line),net>=0 ? "Pay %d":"Receive %d",net>=0 ? net:-net);
        racer_native_value(0x4412,line,mx+6,125,mw-12,7,affordable ? RACER_UI_INK:RACER_UI_DISABLED);
        for(int choice=0;choice<2;++choice) {
            float by=134+choice*15;unsigned int key=0x4450+choice*8;
            int enabled=choice || affordable,selected=racer_shop_purchase_choice==choice;
            unsigned int edge=enabled ? RACER_UI_GOLD:RACER_UI_DISABLED;
            racer_native_rect(key,mx+6,by,mw-12,13,selected ? RACER_UI_HIGHLIGHT:RACER_UI_PANEL);
            if(selected) racer_native_rect(key+1,mx+6,by,mw-12,.8f,edge);
            racer_native_centered_text(key+2,choice ? "KEEP CURRENT PART":"BUY",mx+8,by+9,mw-16,5.6f,
                enabled ? selected ? RACER_UI_GOLD:RACER_UI_INK:RACER_UI_DISABLED);
        }
        if(!affordable) racer_native_value(0x4414,"INSUFFICIENT TRUGUTS",mx+6,173,mw-12,5.8f,RACER_UI_WORSE);
    }
    racer_native_footer_state(0x4420,0,racer_shop_purchase_open ? "Confirm":"Buy",racer_shop_purchase_open ? "Cancel":"Back",left+width*.02f,236,width*.96f,
        affordable || (racer_shop_purchase_open && racer_shop_purchase_choice),
        racer_shop_purchase_open && !affordable ? RACER_NAV_NONE:RACER_NAV_VERTICAL);
}
