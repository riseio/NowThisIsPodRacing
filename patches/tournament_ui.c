#include "native_ui.h"
#include "roster.h"

extern unsigned char racer_roster_ref_800A2580,racer_roster_ref_800D73E8[];
extern unsigned char racer_roster_ref_800A21B8[];
extern int racer_roster_ref_800A2570,racer_options_accepted;
extern volatile int racer_text_count;
extern short racer_text_positions[64][2];
extern char racer_text_strings[64][128];
const char *func_8002D598(signed char);

static char prizes[4][32],winnings[48],qualification[96],notice[96];
static unsigned int prize_count;
static int favorite=-1;
static void *favorite_portrait;

int racer_tournament_ui_owns_screen(void) {
    return racer_hangar && *(int *)(racer_hangar+8)==13 && racer_hangar[0x6C];
}
static int native_choice(unsigned int field) {
    unsigned int count=racer_roster_ref_800A2580;if(count>12)return -1;
    for(unsigned int i=0;i<count;++i)if(racer_roster_ref_800D73E8[i]==field)return (int)i;
    return -1;
}
static void native_label(char *out,unsigned int capacity,const char *text) {
    while(text[0]=='~' && text[1]) {
        unsigned char code=text[1];text+=2;
        if(code=='f')while(*text>='0' && *text<='9')++text;
    }
    while(*text==' ')++text;
    unsigned int n=0;
    while(*text && n+1<capacity) {unsigned char c=*text++;out[n++]=c<32 || c==127 ? ' ':c;}
    while(n && out[n-1]==' ')--n;out[n]=0;
}
void racer_prepare_tournament_options(void) {
    prize_count=0;winnings[0]=qualification[0]=notice[0]=0;
    favorite=-1;favorite_portrait=0;
    if(!racer_tournament_ui_owns_screen() || racer_options_accepted)return;
    unsigned int source=racer_hangar[0x5D];if(source>=25)return;
    int prize_row=native_choice(1);
    int count=racer_text_count;if(count>64)count=64;
    for(int i=0;i<count;++i) {
        int x=racer_text_positions[i][0],y=racer_text_positions[i][1];
        const char *text=racer_text_strings[i];
        if(x==105 && y>=170 && y<=220 && prize_count<4)
            native_label(prizes[prize_count++],sizeof(prizes[0]),text);
        if(prize_row>=0 && x==85 && y==160+prize_row*10)native_label(winnings,sizeof(winnings),text);
        if(x==160 && y==115)native_label(qualification,sizeof(qualification),text);
        if(x==160 && y==205)native_label(notice,sizeof(notice),text);
    }
    favorite=(signed char)racer_roster_ref_800A21B8[source*12+10];
    if(favorite>=0 && favorite<25)favorite_portrait=racer_prepare_portrait(racer_catalog_info[favorite][10]);
}
void racer_render_tournament_options(void) {
    if(!racer_tournament_ui_owns_screen() || racer_options_accepted)return;
    unsigned int source=racer_hangar[0x5D];if(source>=25)return;
    float left=racer_ui_left(),width=racer_ui_right()-left,x=left+width*.02f,w=width*.96f;
    char name[256];
    racer_native_title(0x820000,"TOURNAMENT",x,17,w,10);
    racer_plain_name(name,sizeof(name),func_8002D598((signed char)source),"");
    racer_native_rect(0x820010,x,22,w,28,RACER_UI_HEADER);
    racer_native_centered_text(0x820020,name,x+4,38,w-8,8,RACER_UI_GOLD);
    if(notice[0] || qualification[0])racer_native_shadow_text(0x820030,notice[0] ? notice:qualification,x,65,w,5.6f,notice[0] ? RACER_UI_WORSE:RACER_UI_GOLD);

    float column=w*.32f,right=x+w-column;
    int prize_row=native_choice(1),rows=prize_row>=0 ? 2:1;
    racer_native_panel(0x820040,x,76,column,62,"RACE SETUP");
    for(int row=0;row<rows;++row) {
        int index=native_choice(row ? 1:0),selected=index>=0 && index==racer_roster_ref_800A2570;
        unsigned int key=0x820100+row*8,color=index<0 ? RACER_UI_MUTED:selected ? RACER_UI_GOLD:RACER_UI_INK;
        float top=96+row*16;
        if(selected)racer_native_rect(key,x+3,top,column-6,13,RACER_UI_HIGHLIGHT);
        racer_native_text(key+1,row ? "Winnings":"Direction",x+6,top+9,column*.48f-9,5.6f,color);
        racer_native_value(key+2,row ? winnings:racer_hangar[0x6E] ? "Mirror":"Normal",x+column*.50f,top+9,column*.47f-3,5.6f,color);
    }
    if(prize_count) {
        racer_native_panel(0x820050,x,144,column,82,"PLACING PRIZES");
        RacerUiRows rows=racer_ui_rows(160,220,prize_count,4);
        static const char *const labels[]={"1st","2nd","3rd","4th"};
        for(unsigned int i=0;i<prize_count;++i) {
            unsigned int key=0x820180+i*8;float top=rows.top+i*rows.step,y=top+rows.height*.5f+3;
            racer_native_rect(key,x+4,top,column-8,rows.height,0x06192370u);
            racer_native_text(key+1,labels[i],x+7,y,column*.35f,6,RACER_UI_INK);
            racer_native_value(key+2,prizes[i],x+column*.45f,y,column*.50f-3,6,RACER_UI_GOLD);
        }
    }
    racer_native_panel(0x820060,right,76,column,62,"BEST TIMES");
    racer_native_course_record(0x820200,source,0,right+5,103,column-10,1);
    racer_native_course_record(0x820210,source,1,right+5,128,column-10,1);
    if(favorite>=0 && favorite<25) {
        racer_native_panel(0x820070,right,144,column,82,"TRACK FAVORITE");
        racer_native_portrait(0x820220,favorite_portrait,right+5,170,32,44);
        racer_plain_name(name,sizeof(name),(const char *)racer_catalog_info[favorite][5],(const char *)racer_catalog_info[favorite][6]);
        racer_native_wrap(0x820230,name,right+42,181,column-48,5.5f,3,RACER_UI_GOLD);
    }
    unsigned int count=racer_roster_ref_800A2580;
    racer_native_footer(0x820300,0,"Garage","Courses",x,236,w,
        count>=2 ? RACER_NAV_GRID:count ? RACER_NAV_HORIZONTAL:RACER_NAV_NONE);
}
