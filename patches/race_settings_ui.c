#include "native_ui.h"
#include "race_settings.h"

const char *racer_speed_class_name(unsigned int value) {
    static const char *const names[]={"Sport","Super","Hyper"};
    return value<RACER_CLASS_COUNT?names[value]:"Super";
}
const char *racer_track_time_name(unsigned int value) {
    static const char *const names[]={"Saved time","Night","Morning","Noon","Evening","Real time","Random"};
    return value<=RACER_TRACK_TIME_RANDOM?names[value]:"Noon";
}
void racer_apply_track_time(RacerRaceSettings *settings,unsigned int time,unsigned int local_minute) {
    if(!time || time>RACER_TRACK_TIME_RANDOM)return;
    settings->start_minute=time==RACER_TRACK_TIME_REAL?local_minute%1440:
        time==RACER_TRACK_TIME_RANDOM?RACER_START_MINUTE_RANDOM:
        time==RACER_TRACK_TIME_NIGHT?0:time==RACER_TRACK_TIME_MORNING?540:
        time==RACER_TRACK_TIME_EVENING?1020:720;
    settings->day_seconds=time==RACER_TRACK_TIME_REAL?86400:0;
}

unsigned int racer_random_start_minute(unsigned int seed) {
    static const unsigned short periods[]={0,360,540,720,1020,1080};
    seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;seed^=seed>>16;
    return (periods[(seed>>8)%6]+1440u-30u+(seed>>20)%61u)%1440u;
}

const char *racer_difficulty_name(unsigned int mode) {
    static const char *const names[]={"Original","Competitive","Expert","Custom","Balanced"};
    return mode<5?names[mode]:"Balanced";
}
void racer_race_setting_value(const RacerRaceSettings *s,unsigned int field,char *out,unsigned int size) {
    if(field==0) racer_format(out,size,"%s",racer_difficulty_name(s->difficulty));
    else if(field==1) {
        if(s->difficulty!=3) racer_format(out,size,"%s",s->difficulty==1?"Best equipment +5%":s->difficulty==2?"Best equipment +15%":s->difficulty==4?"Your pod, 97% speed":"Course default");
        else racer_format(out,size,"%u.%02u",s->level_milli/1000,(s->level_milli%1000)/10);
    } else if(field==2) {
        if(!s->difficulty) racer_format(out,size,"Course default");
        else racer_format(out,size,"%u",s->difficulty==1 || s->difficulty==2 || s->difficulty==4?0:s->spread_milli/1000);
    }
    else if(field==3) {
        if(s->rank_speed_milli==1001) racer_format(out,size,"Default");
        else if(s->rank_speed_milli%10) racer_format(out,size,"%u.%u%%",s->rank_speed_milli/10,s->rank_speed_milli%10);
        else racer_format(out,size,"%u%%",s->rank_speed_milli/10);
    } else if(field==4) racer_format(out,size,"%s",s->fill_ai?"On":"Off");
    else if(field==5) {
        const char *name=s->start_minute==0?"Night":(s->start_minute==360 || s->start_minute==540)?"Morning":s->start_minute==720?"Noon":s->start_minute==RACER_START_MINUTE_RANDOM?"Random":(s->start_minute==1020 || s->start_minute==1080)?"Evening":0;
        if(name) racer_format(out,size,"%s",name);
        else racer_format(out,size,"%02u:%02u",s->start_minute/60,s->start_minute%60);
    } else if(field==6) {
        if(!s->day_seconds) racer_format(out,size,"Paused");
        else if(s->day_seconds==86400) racer_format(out,size,"Real time");
        else racer_format(out,size,"%u min",s->day_seconds/60);
    } else if(field==7) racer_format(out,size,"%s",s->native_speed==0?"Slow":s->native_speed==2?"Fast":"Average");
    else if(size) out[0]=0;
}
void racer_edit_race_setting(RacerRaceSettings *s,unsigned int field,int direction) {
    if(!direction || !racer_race_settings_valid(s)) return;
    if(field==0) s->difficulty=(s->difficulty+(direction>0?1:4))%5;
    else if(field==1) {
        int value=(int)s->level_milli+direction*10;
        s->level_milli=value<0?0:value>10000?10000:(unsigned int)value;s->difficulty=3;
    } else if(field==2) {
        int value=(int)s->spread_milli+direction*1000;
        s->spread_milli=value<0?0:value>200000?200000:(unsigned int)value;s->difficulty=3;
    } else if(field==3) {
        int value=s->rank_speed_milli==1001?0:(int)s->rank_speed_milli+direction*10;
        s->rank_speed_milli=value<0 || value>1000?1001:(unsigned int)value;
    } else if(field==4) s->fill_ai=!s->fill_ai;
    else if(field==5) {
        int next=s->start_minute==RACER_START_MINUTE_RANDOM?(direction>0?0:1080):(int)s->start_minute+(direction>0?360:-360);
        s->start_minute=next<0 || next>=1440?RACER_START_MINUTE_RANDOM:(unsigned int)next;
    }
    else if(field==6) {
        static const unsigned int lengths[]={0,300,600,1200,3600,86400};unsigned int i=0;
        while(i<5 && lengths[i]!=s->day_seconds) ++i;
        s->day_seconds=lengths[(i+(direction>0?1:5))%6];
    } else if(field==7) s->native_speed=(s->native_speed+(direction>0?1:2))%3;
}
static int field_count(int online,int section) {
    return section==RACER_SETTINGS_LIGHTING?2:online?6:5;
}
const char *racer_race_settings_action(int cursor,int online,int section) {
    int fields=field_count(online,section);
    return cursor==fields?"Done":cursor==fields+1?"Use preferences":"Change";
}
static unsigned int field_at(int row,int section) {
    static const unsigned char fields[]={0,7,1,2,3,4};
    return section==RACER_SETTINGS_LIGHTING?5u+(unsigned int)row:fields[row];
}
int racer_race_settings_editable(const RacerRaceSettings *settings,int cursor,int online,int section) {
    int fields=field_count(online,section);
    if(cursor<0 || cursor>fields+1) return 0;
    if(cursor>=fields) return 1;
    unsigned int field=field_at(cursor,section);
    return (field!=3 || !settings->difficulty) && (field!=7 || settings->difficulty!=3);
}
int racer_race_settings_adjustable(const RacerRaceSettings *settings,int cursor,int online,int section) {
    return cursor<field_count(online,section) && racer_race_settings_editable(settings,cursor,online,section);
}
int racer_update_race_settings_menu(RacerRaceSettings *settings,int *cursor,unsigned int pressed,int online,int section) {
    int fields=field_count(online,section),count=fields+2;
    if(pressed&RACER_MENU_UP) {if(*cursor>0) --*cursor;}
    else if(pressed&RACER_MENU_DOWN) {if(*cursor+1<count) ++*cursor;}
    int accept=(pressed&3)==1,back=(pressed&3)==2;
    if(back || (accept && *cursor==fields)) return 1;
    if(accept && *cursor==fields+1) {
        RacerRaceSettings preferences;
        racer_reset_local_race_settings();racer_get_local_race_settings(&preferences);
        if(section==RACER_SETTINGS_LIGHTING) {
            settings->start_minute=preferences.start_minute;settings->day_seconds=preferences.day_seconds;
        } else {
            settings->difficulty=preferences.difficulty;settings->level_milli=preferences.level_milli;
            settings->spread_milli=preferences.spread_milli;settings->rank_speed_milli=preferences.rank_speed_milli;
            settings->native_speed=preferences.native_speed;settings->fill_ai=preferences.fill_ai;
        }
        racer_set_local_race_settings(settings);return 0;
    }
    if(*cursor<fields) {
        unsigned int field=field_at(*cursor,section);
        int direction=pressed&RACER_MENU_LEFT?-1:pressed&RACER_MENU_RIGHT?1:accept?1:0;
        if(racer_race_settings_editable(settings,*cursor,online,section))
            racer_edit_race_setting(settings,field,direction);
    }
    racer_set_local_race_settings(settings);return 0;
}
void racer_render_race_settings_menu(const RacerRaceSettings *settings,int cursor,int online,int section,unsigned int key,float x,float y,float w) {
    static const char *const labels[]={"AI difficulty","AI Level","AI Spread","Position speed bias","Fill empty slots with AI","Starting time","Day length","Course AI speed"};
    int fields=field_count(online,section);
    float spacing=section==RACER_SETTINGS_LIGHTING?31:19;
    racer_native_panel(key,x,y,w,18+(fields+2)*spacing,0);
    for(int i=0;i<fields+2;++i) {
        float top=y+9+i*spacing;unsigned int field=i<fields?field_at(i,section):0;char value[64];value[0]=0;
        const char *label=i==fields?"Done":i==fields+1?"Use preferences":labels[field];
        int enabled=racer_race_settings_editable(settings,i,online,section);
        if(i<fields) {
            racer_race_setting_value(settings,field,value,sizeof(value));
            if(!enabled) racer_format(value,sizeof(value),"%s",field==3?"Off":"Custom Level");
        }
        unsigned int row_key=key+0x10+(unsigned int)i*4;
        if(cursor==i) racer_native_rect(row_key,x+3,top,w-6,spacing-2,RACER_UI_HIGHLIGHT);
        unsigned int color=!enabled?RACER_UI_DISABLED:cursor==i?RACER_UI_GOLD:RACER_UI_INK;
        racer_native_text(row_key+1,label,x+7,top+12,w*.61f-12,6,color);
        racer_native_value(row_key+2,value,x+w*.63f,top+12,w*.34f,5.5f,color);
    }
}
