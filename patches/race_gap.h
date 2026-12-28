#pragma once

#define RACER_SPLITS_PER_LAP 128

static inline int racer_live_gap(const float *passage,int count,float furthest,
        float furthest_time,float progress,float time,float *gap) {
    float at=progress*RACER_SPLITS_PER_LAP;
    if(!(at>=0 && at<count)) return 0;
    int split=(int)at;
    if(passage[split]<0) return 0;
    float before=passage[split],after,span=1;
    if(at==split) {*gap=time-before;return 1;}
    if(split+1<count && passage[split+1]>=0) after=passage[split+1];
    else {
        span=furthest*RACER_SPLITS_PER_LAP-split;
        if(span<=0 || at-split>span) return 0;
        after=furthest_time;
    }
    *gap=time-(before+(after-before)*(at-split)/span);
    return 1;
}
