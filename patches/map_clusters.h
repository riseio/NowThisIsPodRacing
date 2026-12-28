#pragma once
#define RACER_MAP_MARKERS 12
typedef struct {float left,top,right,bottom;int rank,local;} RacerMapMarker;
typedef struct {float left,top,right,bottom,baseline;int single_line;} RacerMapBadge;
static inline float racer_map_offset(int mode,float anchor_x,float ratio) {
    int origin=(int)(anchor_x*(1024.0f/320.0f));
    return mode==1?(ratio-1)*(320*(float)origin/1024.0f-160):160*(ratio-1);
}
static inline RacerMapBadge racer_map_badge(const RacerMapMarker *marker,int mode,
        float anchor_x,float ratio,float two_width,float one_width) {
    float offset=racer_map_offset(mode,anchor_x,ratio);
    float centre=(marker->left+marker->right)*.5f+offset;
    float baseline=(marker->top+marker->bottom)*.5f-1.5f;
    if(mode==1 && marker->top>=210) {
        baseline=marker->bottom+6;if(baseline>238)baseline=238;
        return (RacerMapBadge){centre-one_width*.5f,baseline-4.5f,centre+one_width*.5f,baseline+1,baseline,1};
    }
    if(mode==1 && marker->top<=20)baseline=marker->top-8;
    else if(mode==0 || anchor_x>=276)centre=marker->right+offset+(mode==1?5:3)+two_width*.5f;
    else centre=marker->left+offset-3-two_width*.5f;
    return (RacerMapBadge){centre-two_width*.5f,baseline-5,centre+two_width*.5f,baseline+8,baseline,0};
}
static inline void racer_group_map_markers(const RacerMapMarker *markers,unsigned int count,
        unsigned char *representative,unsigned char *members) {
    unsigned char parent[RACER_MAP_MARKERS];
    if(count>RACER_MAP_MARKERS)__builtin_trap();
    for(unsigned int i=0;i<count;++i) {parent[i]=representative[i]=i;members[i]=0;}
    for(unsigned int i=0;i<count;++i)for(unsigned int j=0;j<i;++j) {
        const RacerMapMarker *a=markers+i,*b=markers+j;
        if(a->left>b->right+2 || b->left>a->right+2 || a->top>b->bottom+2 || b->top>a->bottom+2)continue;
        unsigned int root=i,other=j;
        while(parent[root]!=root)root=parent[root];
        while(parent[other]!=other)other=parent[other];
        if(root!=other)parent[root]=other;
    }
    for(unsigned int i=0;i<count;++i) {
        unsigned int root=i;while(parent[root]!=root)root=parent[root];
        parent[i]=root;
        unsigned int previous=representative[root];
        int rank=markers[i].rank>0?markers[i].rank:13;
        int previous_rank=markers[previous].rank>0?markers[previous].rank:13;
        if(!members[root] || (markers[i].local && !markers[previous].local) ||
           (markers[i].local==markers[previous].local && rank<previous_rank))representative[root]=i;
        ++members[root];
    }
    unsigned char sizes[RACER_MAP_MARKERS],chosen[RACER_MAP_MARKERS];
    for(unsigned int i=0;i<count;++i) {sizes[i]=members[parent[i]];chosen[i]=representative[parent[i]];}
    for(unsigned int i=0;i<count;++i) {members[i]=sizes[i];representative[i]=chosen[i];}
}
