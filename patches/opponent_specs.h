#pragma once
static const unsigned char racer_opponent_fields[3]={3,4,7};

static inline void racer_strongest_equipment(float *best,const float *human) {
    for(unsigned int i=0;i<sizeof(racer_opponent_fields);++i) {
        unsigned int field=racer_opponent_fields[i];float value=human[field];
        if(value>0 && value<100000 &&
           (best[field]<=0 || (field==3 ? value<best[field]:value>best[field])))
            best[field]=value;
    }
}

static inline void racer_balance_opponent_specs(float *opponent,const float *best,unsigned int difficulty,int speed) {
    if(difficulty!=1 && difficulty!=2 && difficulty!=4)return;
    for(unsigned int i=0;i<sizeof(racer_opponent_fields);++i) {
        unsigned int field=racer_opponent_fields[i];float value=best[field];
        if(value<=0) continue;
        if(difficulty==4 || (field==3 ? value<opponent[field]:value>opponent[field]))
            opponent[field]=value;
    }
    float top=difficulty==4 ? .97f:1.0f;
    if(speed<0) top*=.93f;
    else if(speed>0) top*=1.03f;
    opponent[4]*=top;
}
