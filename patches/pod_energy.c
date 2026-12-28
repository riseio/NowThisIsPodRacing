#include "gameplay.h"

extern unsigned char *racer_scores;
extern const float racer_roster_ref_800ADAB4,racer_roster_ref_800ADAB8;
extern const float racer_roster_ref_800ADABC,racer_roster_ref_800ADAC0;
void *func_8003F714(unsigned int,int);
int func_8002F054(void);
float cosf(float);
void func_800834F0(void *,const float *,const float *,float,float,float,float,int);

#define I(p,o) (*(unsigned int *)((unsigned char *)(p)+(o)))
#define F(p,o) (*(float *)((unsigned char *)(p)+(o)))

static float wave_size(float speed,float growth,float resting) {
    float size=speed*growth;
    size=size<1.0f ? resting:resting*size;
    return size<1.0f ? size:1.0f;
}

void racer_update_pod_energy(void) {
    if(!racer_hangar || I(racer_hangar,8)!=3 || !racer_scores || func_8002F054()) return;
    unsigned char *judge=func_8003F714(0x4A646765u,0);
    if(!judge || (I(judge,4)&0x1000u) || (I(judge,8)&15)!=1) return;
    float clock=F(judge,0xC);
    if(!(clock>=0.0f && clock<=__FLT_MAX__/67.0f)) return;
    unsigned int count=racer_hangar[0x71];
    if(count>12) return;
    static const float zero[3]={0,0,0};
    for(unsigned int i=0;i<count;++i) {
        unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);
        if(!pod || !(I(pod,0x64)&0x01000000u)) continue;
        void **parts=*(void ***)(pod+0x344);
        int distance=*(int *)(pod+0x1998);
        if(!parts || distance<0 || distance>50) continue;
        float motion=F(pod,0x1EC);
        float a=wave_size(motion,racer_roster_ref_800ADAB8,racer_roster_ref_800ADAB4);
        float b=wave_size(motion,racer_roster_ref_800ADABC,racer_roster_ref_800ADAC0);
        float phase=(float)i*1.71f;
        float wave_a=.65f*cosf(clock*37.0f+phase)+.35f*cosf(clock*61.0f+phase);
        float wave_b=.65f*cosf(clock*41.0f+phase+1.2f)+.35f*cosf(clock*67.0f+phase+1.2f);
        if(parts[0xA]) func_800834F0(parts[0xA],zero,zero,a*wave_a,1.0f,(float)distance,50.0f,0);
        if(parts[0xB] && parts[0xB]!=parts[0xA])
            func_800834F0(parts[0xB],zero,zero,b*wave_b,1.0f,(float)distance,50.0f,0);
    }
}
