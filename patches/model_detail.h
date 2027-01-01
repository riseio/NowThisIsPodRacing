#pragma once
void racer_retire_smooth_models(unsigned int first_free);
void racer_show_smooth_models(int shown);
void racer_select_model_detail(void *const *batches,int count);
void racer_restore_model_detail(void);
extern unsigned int racer_frame_native_meshes;
extern unsigned int racer_smooth_models,racer_smooth_meshes,racer_smooth_before,racer_smooth_after;

typedef struct {
    float ahead;
    float distance;
    float lens;
} RacerSight;
extern float racer_view_projection[16],racer_model_camera_origin[3];
extern int racer_camera_relative_models;
static inline RacerSight racer_sight(const float point[3]) {
    const float *view=racer_view_projection;
    float at[4],scale[4]={0,0,0,0},apart=0;
    RacerSight sight={0,0,0};
    for(int k=0;k<4;++k) {
        at[k]=view[12+k];
        for(int a=0;a<3;++a) {
            at[k]+=view[k+4*a]*(point[a]-(racer_camera_relative_models ? racer_model_camera_origin[a]:0));
            scale[k]+=view[k+4*a]*view[k+4*a];
        }
        if(k==2) continue;
        if(!(scale[k]>0)) return sight;
        apart+=at[k]*at[k]/scale[k];
    }
    __asm__("sqrt.s %0,%1":"=f"(apart):"f"(apart));
    __asm__("sqrt.s %0,%1":"=f"(sight.ahead):"f"(1/scale[3]));
    __asm__("sqrt.s %0,%1":"=f"(sight.lens):"f"(scale[1]/scale[3]));
    sight.ahead*=at[3];
    sight.distance=sight.ahead>apart*.5f ? sight.ahead:apart*.5f;
    return sight;
}
