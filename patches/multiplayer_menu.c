#include "native_ui.h"
#include "online_connection.h"
#include "online_game.h"

extern signed char racer_online_ref_800A238C;
extern int racer_roster_ref_800A4BBC,racer_roster_ref_800A4BDC;
extern int racer_pod_selection_destination;
extern float racer_main_menu_attract_time;
extern double racer_frame_delta_seconds;
void racer_native_main_menu(unsigned char *);
int func_8002E8D4(int);
void func_8002D4C4(int);
void recomp_racer_quit_game(void);

enum {MAIN,CONNECTION,JOIN,NAME,IP};
static int screen,cursor,main_cursor,first;
#define MAIN_ROWS 6
#define MAIN_ONLINE 4
#define MAIN_QUIT 5
static int quit_confirm;
int racer_multiplayer_quit_confirm_open(void){return quit_confirm && racer_multiplayer_main_owns_screen() && screen==MAIN;}
static unsigned int held,pending,waiting,canceling;
static float repeat;
extern unsigned int racer_menu_buttons_held[4];
static RacerConnectionStatus connection;
static char player_name[49];
static char ip_address[49],editing[49];
void racer_online_open_lobby(unsigned char *,int);
static int edit_return;
static unsigned int name_length,name_letter;
static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_.:[]";
static const char *letters(void) {return screen==IP?"0123456789.:[]abcdefABCDEF":alphabet;}
int racer_multiplayer_main_can_accept(void) {return main_cursor!=3 || func_8002E8D4(1);}
static unsigned int widget(unsigned int key){return 0x900000u+(unsigned int)screen*0x1000u+key;}
static char quick_identity[72];
#define QUICK_VANISH_UPDATES 15
static int quick_vanish_lock;
static unsigned int quick_tick;
static int quick_renewing;
static int lan_rows(void){return connection.count<16 ? (int)connection.count:16;}
static int quick_rows(void){return lan_rows()+(connection.recent_count<8 ? (int)connection.recent_count:8);}
static void row_identity(int index,char *out,unsigned int size) {
    int lan=lan_rows(),quick=quick_rows();
    if(index<lan)racer_format(out,size,"L%s",connection.nearby[index].key);
    else if(index<quick)racer_format(out,size,"R%s",connection.recent[index-lan].address);
    else racer_format(out,size,"A%d",index-quick);
}
static int same_text(const char *a,const char *b){while(*a && *a==*b){++a;++b;}return *a==*b;}
static int lan_joinable(const RacerNearbyConnection *r){return (r->flags&1) && ((r->flags&2) || r->racers<12);}
static int recent_joinable(const RacerRecentConnection *r){return !(r->flags&1) && (!(r->flags&8) || (r->flags&2) || r->racers<12);}
static int recent_watchable(const RacerRecentConnection *r){return (r->flags&13)==12;}
static void go(int next){
    int from_editor=screen==IP && next==JOIN;
    screen=next;cursor=first=0;held=~0u;repeat=.25f;
    quick_identity[0]=0;quick_vanish_lock=0;
    if(from_editor){quick_identity[0]='A';quick_identity[1]='0';quick_identity[2]=0;}
}
static void edit(int next,int previous,const char *text) {
    name_length=0;while(text[name_length] && name_length<48){editing[name_length]=text[name_length];++name_length;}
    editing[name_length]=0;name_letter=0;edit_return=previous;go(next);
}
int racer_multiplayer_main_owns_screen(void) {
    return racer_hangar && (*(unsigned int *)(racer_hangar+0x14)&1) &&
        *(int *)(racer_hangar+8)==1 && !(racer_game_render_flags&0x1000);
}
int racer_multiplayer_connection_owns_screen(void){return racer_multiplayer_main_owns_screen() && screen!=MAIN;}
static void request(unsigned int op,unsigned int flags,const char *text) {
    if(waiting && op!=RACER_CONNECT_LEAVE)return;
    unsigned int length=0;while(text && text[length])++length;
    if(recomp_racer_connection_request(op,flags,text,length)==1){pending=connection.serial;waiting=1;}
}
static unsigned int buttons(unsigned int pressed) {
    unsigned int direction=racer_menu_buttons_held[0]&(RACER_MENU_UP|RACER_MENU_DOWN|RACER_MENU_LEFT|RACER_MENU_RIGHT);
    if(held==~0u){held=direction;repeat=.32f;return 0;}
    if(direction!=held){held=direction;repeat=.32f;}
    else if(direction){repeat-=(float)racer_frame_delta_seconds;if(repeat<=0){pressed|=direction;repeat=.12f;}}
    return pressed;
}
static void browse(unsigned int pressed,int count) {
    if(count<1){cursor=first=0;return;}
    if(cursor>=count)cursor=count-1;
    if(cursor<0)cursor=0;
    if(pressed&RACER_MENU_UP){if(cursor>0)--cursor;else cursor=count-1;}
    if(pressed&RACER_MENU_DOWN){if(cursor+1<count)++cursor;else cursor=0;}
    if(cursor<first)first=cursor;if(cursor>=first+7)first=cursor-6;
    if(first>count-7)first=count>7?count-7:0;
}
void racer_multiplayer_main(unsigned char *hang) {
    int entering=racer_roster_ref_800A4BBC!=0;
    if(entering) racer_reset_local_race_settings();
    if(racer_game_render_flags&0x1000){racer_native_main_menu(hang);return;}
    unsigned int input[4];for(int i=0;i<4;++i){input[i]=racer_menu_buttons_pressed[i];racer_menu_buttons_pressed[i]=0;}
    if(entering){screen=MAIN;main_cursor=0;cursor=0;held=~0u;repeat=.25f;quit_confirm=0;}
    racer_online_ref_800A238C=(signed char)(main_cursor<MAIN_ONLINE?main_cursor:1);
    if(screen!=MAIN || quit_confirm || input[0])racer_main_menu_attract_time=30;
    if(screen==MAIN && !quit_confirm && !entering && !waiting && !canceling && !recomp_get_input_blocked() && !racer_roster_ref_800A4BDC && !(connection.flags&2)) {
        for(int i=0;i<4;++i)racer_menu_buttons_pressed[i]=input[i]&~0x3C000u;
        if(main_cursor>=MAIN_ONLINE)for(int i=0;i<4;++i)racer_menu_buttons_pressed[i]&=~0x201u;
    }
    racer_native_main_menu(hang);
    for(int i=0;i<4;++i)racer_menu_buttons_pressed[i]=input[i];
    if(recomp_get_input_blocked() || racer_roster_ref_800A4BDC || (racer_game_render_flags&0x1000))return;
    if(recomp_racer_connection_status(&connection,sizeof(connection))!=(int)sizeof(connection))return;
    if(waiting && connection.serial!=pending)waiting=0;
    {
        int wanted=screen==JOIN && !waiting && !canceling && !(connection.flags&3);
        if(wanted && (!quick_renewing || ++quick_tick>=20)){quick_tick=0;recomp_racer_connection_request(RACER_CONNECT_QUICK_HOSTS,1,0,0);}
        else if(!wanted && quick_renewing)recomp_racer_connection_request(RACER_CONNECT_QUICK_HOSTS,0,0,0);
        quick_renewing=wanted;
    }
    unsigned int pressed=buttons(input[0]);int accept=(pressed&0x201)!=0,back=(pressed&3)==2;
    if(canceling) {
        if(!waiting && !(connection.flags&3))canceling=0;
        else {if(back){go(MAIN);main_cursor=MAIN_ONLINE;}return;}
    }
    if(back && (screen==CONNECTION || screen==JOIN) &&
       (waiting || (connection.flags&3))) {
        int destination=CONNECTION;
        canceling=1;request(RACER_CONNECT_LEAVE,0,0);go(destination);
        if(destination==MAIN)main_cursor=MAIN_ONLINE;
        return;
    }
    if(screen==MAIN && quit_confirm) {
        if(accept)recomp_racer_quit_game();
        else if(back)quit_confirm=0;
        return;
    }
    if(screen==MAIN) {
        cursor=main_cursor;browse(pressed,MAIN_ROWS);main_cursor=cursor;
        if(accept) {
            if(cursor==MAIN_QUIT){quit_confirm=1;held=~0u;}
            else if(cursor==MAIN_ONLINE){go(CONNECTION);}
            else {
                if(connection.flags&2){racer_online_open_lobby(hang,1);return;}
            }
        }
        return;
    }
    if(waiting)return;
    if((connection.flags&2) && (racer_online_status.flags&2)) {racer_online_open_lobby(hang,1);return;}
    if((connection.flags&1) && (screen==CONNECTION || screen==JOIN) && accept) accept=0;
    if(screen==CONNECTION) {
        browse(pressed,3);
        if(accept) {
            if(cursor==0) {
                request(RACER_CONNECT_HOST,3,player_name[0]?player_name:connection.name);
            } else if(cursor==1)go(JOIN);
            else edit(NAME,CONNECTION,player_name[0]?player_name:connection.name);
        }
        if(back){go(MAIN);main_cursor=MAIN_ONLINE;}
    } else if(screen==JOIN) {
        int lan=lan_rows(),quick=quick_rows(),rows=quick+4,vanished=0;
        if(quick_identity[0]) {
            char id[72];int found=-1;
            for(int i=0;i<rows && found<0;++i){row_identity(i,id,sizeof(id));if(same_text(id,quick_identity))found=i;}
            if(found>=0)cursor=found;else vanished=1;
        }
        int previous_cursor=cursor;
        browse(pressed,rows);
        row_identity(cursor,quick_identity,sizeof(quick_identity));
        if(vanished)quick_vanish_lock=QUICK_VANISH_UPDATES;
        else if(cursor!=previous_cursor)quick_vanish_lock=0;
        else if(quick_vanish_lock>0)--quick_vanish_lock;
        if(quick_vanish_lock){accept=0;pressed&=~(unsigned int)RACER_MENU_Z;}
        if(accept) {
            if(cursor<lan){if(lan_joinable(&connection.nearby[cursor]))request(RACER_CONNECT_NEARBY_JOIN,0,connection.nearby[cursor].key);}
            else if(cursor<quick){RacerRecentConnection *r=&connection.recent[cursor-lan];if(recent_joinable(r))request(RACER_CONNECT_JOIN_ADDRESS,0,r->address);}
            else {
                int action=cursor-quick;
                if(action==0)edit(IP,JOIN,ip_address);
                else if(action==1 && ip_address[0])request(RACER_CONNECT_JOIN_ADDRESS,0,ip_address);
                else if(action>=2)request(action==2?RACER_CONNECT_JOIN:RACER_CONNECT_WATCH,0,0);
            }
        }
        if((pressed&RACER_MENU_Z) && !(connection.flags&1)) {
            if(cursor<lan && (connection.nearby[cursor].flags&5)==5)request(RACER_CONNECT_NEARBY_WATCH,0,connection.nearby[cursor].key);
            else if(cursor>=lan && cursor<quick && recent_watchable(&connection.recent[cursor-lan]))
                request(RACER_CONNECT_JOIN_ADDRESS,1,connection.recent[cursor-lan].address);
        }
        if(back)go(CONNECTION);
    } else if(screen==NAME || screen==IP) {
        const char *characters=letters();unsigned int count=0;while(characters[count])++count;
        if(pressed&RACER_MENU_LEFT)name_letter=(name_letter+count-1)%count;
        if(pressed&RACER_MENU_RIGHT)name_letter=(name_letter+1)%count;
        if(pressed&RACER_MENU_UP)name_letter=(name_letter+count-8)%count;
        if(pressed&RACER_MENU_DOWN)name_letter=(name_letter+8)%count;
        if((pressed&3)==1 && name_length<48){editing[name_length++]=characters[name_letter];editing[name_length]=0;}
        if((pressed&RACER_MENU_Z) && name_length) {
            while(name_length>1 && ((unsigned char)editing[name_length-1]&0xC0)==0x80)--name_length;
            editing[--name_length]=0;
        }
        if(pressed&0x200){
            if(screen==NAME && name_length){racer_format(player_name,sizeof(player_name),"%s",editing);request(RACER_CONNECT_NAME,0,editing);}
            else if(screen==IP)racer_format(ip_address,sizeof(ip_address),"%s",editing);
            go(edit_return);
        }
        if(back)go(edit_return);
    }
}
static void row(unsigned int key,int index,const char *label,const char *value,float x,float y,float w,int disabled) {
    int selected=cursor==index;
    float height=screen==MAIN ? 14:17;
    if(selected)racer_native_rect(widget(key),x,y-9,w,height,RACER_UI_HIGHLIGHT);
    if(selected)racer_native_rect(widget(key+1),x,y-9,1.5f,height,RACER_UI_GOLD);
    if(screen==MAIN) racer_native_shadow_text(widget(key+2),label,x+6,y+2,w*.94f-8,6.2f,disabled?RACER_UI_DISABLED:selected?RACER_UI_GOLD:RACER_UI_INK);
    else racer_native_text(widget(key+2),label,x+6,y+2,w*(value?.62f:.94f)-8,6.2f,disabled?RACER_UI_DISABLED:selected?RACER_UI_GOLD:RACER_UI_INK);
    if(value)racer_native_value(widget(key+3),value,x+w*.65f,y+2,w*.32f,5.6f,disabled?RACER_UI_DISABLED:RACER_UI_ACCENT);
}
static void quick_row(unsigned int key,int index,const char *tag,const char *name,const char *value,float x,float y,float w,int disabled) {
    int selected=cursor==index;
    float tag_width=w*.13f;if(tag_width>40)tag_width=40;
    if(selected)racer_native_rect(widget(key),x,y-9,w,17,RACER_UI_HIGHLIGHT);
    if(selected)racer_native_rect(widget(key+1),x,y-9,1.5f,17,RACER_UI_GOLD);
    racer_native_text(widget(key+4),tag,x+6,y+1,tag_width-4,4.4f,disabled?RACER_UI_DISABLED:RACER_UI_ACCENT);
    racer_native_text(widget(key+2),name,x+6+tag_width,y+2,w*.62f-8-tag_width,6.2f,disabled?RACER_UI_DISABLED:selected?RACER_UI_GOLD:RACER_UI_INK);
    racer_native_value(widget(key+3),value,x+w*.65f,y+2,w*.32f,5.6f,disabled?RACER_UI_DISABLED:RACER_UI_ACCENT);
}
void racer_render_multiplayer_connection(void) {
    if(!racer_multiplayer_main_owns_screen())return;
    float left=racer_ui_left(),full=racer_ui_right()-left;
    float w=full*.80f;if(w>380)w=380;float x=left+(full-w)*.5f;
    if(screen==MAIN) {
        static const char *items[MAIN_ROWS]={"TOURNAMENT","FREE PLAY","TIME ATTACK","LOCAL SPLIT-SCREEN","ONLINE MULTIPLAYER","QUIT GAME"};
        cursor=main_cursor;
        w=full*.62f;if(w>250)w=250;x=left+(full-w)*.5f;
        for(int i=0;i<MAIN_ROWS;++i)row(0x20+i*8,i,items[i],0,x+5,141+i*15,w-10,i==3 && !func_8002E8D4(1));
        if(quit_confirm) {
            racer_native_dialog(widget(0x600),x+5,131,w-10,76,"QUIT GAME?");
            racer_native_centered_text(widget(0x608),"Close Now This Is Pod Racing.",x+11,176,w-22,5.2f,RACER_UI_INK);
        }
        return;
    }
    const char *title=screen==JOIN?"JOIN GAME":screen==NAME?"PLAYER NAME":screen==IP?"HOST IP ADDRESS":"ONLINE MULTIPLAYER";
    float panel_height=screen==CONNECTION?103:screen==JOIN?162:170;
    if(screen==JOIN) {
        int rows=quick_rows()+4,info=!quick_rows(),visible=rows<7?rows:7;
        panel_height=29+(float)(visible+info)*19+(rows+info<=5?24:0);
    }
    racer_native_panel(widget(0),x,32,w,panel_height,title);
    if(screen==CONNECTION) {
        const char *items[]={"Host game","Join game","Player name"};
        for(int i=0;i<3;++i)row(0x20+i*8,i,items[i],i==2?(player_name[0]?player_name:connection.name):0,x+6,65+i*25,w-12,0);
    } else if(screen==JOIN) {
        int lan=lan_rows(),quick=quick_rows(),rows=quick+4,info=!quick;
        float top=63;
        if(info){racer_native_text(widget(0x440),"Searching for local games and recent hosts...",x+12,top+2,w-24,5.2f,RACER_UI_MUTED);top+=19;}
        for(int i=first;i<rows && i<first+7;++i) {
            unsigned int key=0x20+(unsigned int)(i-first)*8;float y=top+(float)(i-first)*19;
            if(i<lan) {
                RacerNearbyConnection *r=&connection.nearby[i];char value[32];
                racer_format(value,sizeof(value),"%u / 12%s",r->racers,(r->flags&2)?" Racing":"");
                quick_row(key,i,"LOCAL",r->name,value,x+6,y,w-12,!lan_joinable(r));
            } else if(i<quick) {
                RacerRecentConnection *r=&connection.recent[i-lan];
                quick_row(key,i,"RECENT",r->name,r->address,x+6,y,w-12,!recent_joinable(r));
            } else {
                int action=i-quick;
                if(action==0)row(key,i,"IP address",ip_address[0]?ip_address:"Enter address",x+6,y,w-12,0);
                else if(action==1)row(key,i,"Join by IP",0,x+6,y,w-12,!ip_address[0]);
                else if(action==2)row(key,i,"Paste address or link",0,x+6,y,w-12,0);
                else row(key,i,"Spectate copied address or link",0,x+6,y,w-12,0);
            }
        }
        if(rows+info<=5)
            racer_native_wrap(widget(0x100),"Enter the host's IP, or paste an IP address or Racer join link. Default port: 24872.",x+12,top+(float)rows*19+2,w-24,5,2,RACER_UI_MUTED);
    } else if(screen==NAME || screen==IP) {
        racer_native_text(widget(0x100),editing,x+12,68,w-24,7,RACER_UI_GOLD);
        const char *characters=letters();
        for(unsigned i=0;characters[i];++i){char text[2]={characters[i],0};float cell=(w-24)/8;
            float xx=x+12+(i%8)*cell,yy=89+(i/8)*12;
            if(i==name_letter)racer_native_rect(widget(0x180+i*2),xx-2,yy-8,cell-2,11,RACER_UI_BORDER);
            racer_native_centered_text(widget(0x181+i*2),characters[i]==' ' ? "SPACE":text,xx,yy,cell-4,5.5f,
                i==name_letter ? RACER_UI_GOLD:RACER_UI_INK);
        }
    }
    float status_y=44+panel_height;if(status_y>218)status_y=218;
    if(waiting || canceling || (connection.flags&1))
        racer_native_centered_text(widget(0x320),canceling?"Leaving game...":waiting?"Please wait...":"Connecting...",x+10,status_y,w-20,5,RACER_UI_ACCENT);
    else if(connection.error[0])racer_native_wrap(widget(0x300),connection.error,x+3,status_y,w-6,4.7f,2,RACER_UI_WORSE);
    if(screen==NAME || screen==IP) {
        static char accept[80],back[80],extra[80],start[80],browse[512];
        racer_prompt_label(0,0,accept,sizeof(accept));racer_prompt_label(0,1,back,sizeof(back));
        racer_prompt_label(0,2,extra,sizeof(extra));racer_prompt_label(0,3,start,sizeof(start));
        RacerMenuPrompt prompts[5];unsigned int count=0;
        prompts[count++]=(RacerMenuPrompt){accept,"Add",!waiting && !(connection.flags&1)?RACER_UI_GOLD:RACER_UI_DISABLED};
        prompts[count++]=(RacerMenuPrompt){extra,"Delete",RACER_UI_INK};
        prompts[count++]=(RacerMenuPrompt){start,"Done",RACER_UI_GOLD};
        prompts[count++]=(RacerMenuPrompt){back,"Cancel",RACER_UI_INK};
        racer_prompt_navigation(0,RACER_NAV_GRID,browse,sizeof(browse));
        if(!waiting && !canceling && !(connection.flags&1))
            prompts[count++]=(RacerMenuPrompt){browse,"Browse",RACER_UI_INK};
        racer_native_prompt_row(widget(0x380),prompts,count,left+full*.02f,236,full*.96f,5.5f);
    } else if(screen==JOIN && cursor<quick_rows()) {
        int lan=lan_rows(),idle=!waiting && !canceling && !(connection.flags&1),lan_row=cursor<lan;
        RacerNearbyConnection *n=lan_row?&connection.nearby[cursor]:0;
        RacerRecentConnection *r=lan_row?0:&connection.recent[cursor-lan];
        static char accept[80],back[80],extra[80],browse[512];
        racer_prompt_label(0,0,accept,sizeof(accept));racer_prompt_label(0,1,back,sizeof(back));
        racer_prompt_label(0,2,extra,sizeof(extra));
        int joinable=idle && (lan_row?lan_joinable(n):recent_joinable(r));
        int started=lan_row?(n->flags&2)!=0:(r->flags&10)==10;
        int watch=idle && (lan_row?(n->flags&5)==5:recent_watchable(r));
        RacerMenuPrompt prompts[4];unsigned int count=0;
        prompts[count++]=(RacerMenuPrompt){accept,started?"Rejoin race":"Join",joinable?RACER_UI_GOLD:RACER_UI_DISABLED};
        if(watch)prompts[count++]=(RacerMenuPrompt){extra,"Spectate",RACER_UI_INK};
        prompts[count++]=(RacerMenuPrompt){back,"Back",RACER_UI_INK};
        racer_prompt_navigation(0,RACER_NAV_VERTICAL,browse,sizeof(browse));
        if(idle)prompts[count++]=(RacerMenuPrompt){browse,"Browse",RACER_UI_INK};
        racer_native_prompt_row(widget(0x380),prompts,count,left+full*.02f,236,full*.96f,5.5f);
    } else {
        int action=screen==JOIN?cursor-quick_rows():cursor;
        racer_native_footer_state(widget(0x380),0,screen==JOIN?(action==0?"Edit":action==1?"Join":action==2?"Paste and join":"Paste and spectate"):"Select","Back",left+full*.02f,236,full*.96f,
            !waiting && !canceling && !(connection.flags&1) && !(screen==JOIN && action==1 && !ip_address[0]),waiting || canceling || (connection.flags&1) ? RACER_NAV_NONE:
                RACER_NAV_VERTICAL);
    }
}
