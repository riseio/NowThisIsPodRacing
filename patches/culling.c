#include "graphics.h"
#include "lighting.h"

extern float racer_model_stack[33][12];
extern int racer_model_stack_index;
extern float racer_view_projection[16];
extern int racer_camera_relative_models;
int racer_shadow_bounds_enabled;
float racer_shadow_camera[3];
float racer_shadow_axes[2][2][3];
int racer_shadow_axes_valid;
float racer_shadow_light[3],racer_shadow_light_change;
float racer_shadow_floor;
int racer_shadow_volume_ready;
static int mesh_caster_only;
static int shadow_out_of_view(const float low[3],const float high[3]);
static int shadow_caster(const float bounds[6]) {
    if(!racer_shadow_bounds_enabled || racer_drawing_mirror_image || (unsigned int)racer_model_stack_index>=33) return 0;
    const float *model=racer_model_stack[racer_model_stack_index];
    float low[3]={1e20f,1e20f,1e20f},high[3]={-1e20f,-1e20f,-1e20f};
    for(int corner=0;corner<8;++corner) {
        float x=bounds[corner&4?3:0],y=bounds[corner&2?4:1],z=bounds[corner&1?5:2];
        for(int a=0;a<3;++a) {
            float world=model[9+a]+model[a]*x+model[3+a]*y+model[6+a]*z;
            if(world<low[a]) low[a]=world;if(world>high[a]) high[a]=world;
        }
    }
    const float caster_radius=3.0f*6144.0f;
    for(int a=0;a<3;++a) if(high[a]<racer_shadow_camera[a]-caster_radius || low[a]>racer_shadow_camera[a]+caster_radius) return 0;
    if(racer_shadow_axes_valid) {
        float size=0;
        float centre[3],half[3];
        for(int a=0;a<3;++a) {centre[a]=(low[a]+high[a])*.5f-racer_shadow_camera[a];half[a]=(high[a]-low[a])*.5f;}
        for(int axis=0;axis<2;++axis) {
            const float *v=racer_shadow_axes[0][axis];
            float radius=__builtin_fabsf(v[0])*half[0]+__builtin_fabsf(v[1])*half[1]+__builtin_fabsf(v[2])*half[2];
            if(radius>size) size=radius;
        }
        const float reach=(size<5.0f ? 543.0f+163.0f:size<17.0f ? 1827.0f:6144.0f)*1.1f+256.0f;
        int inside=0;
        for(int k=0;k<2 && !inside;++k) {
            int fits=1;
            for(int axis=0;axis<2 && fits;++axis) {
                const float *v=racer_shadow_axes[k][axis];
                float distance=v[0]*centre[0]+v[1]*centre[1]+v[2]*centre[2];
                float radius=__builtin_fabsf(v[0])*half[0]+__builtin_fabsf(v[1])*half[1]+__builtin_fabsf(v[2])*half[2];
                if(__builtin_fabsf(distance)-radius>reach) fits=0;
            }
            inside=fits;
        }
        if(!inside) return 0;
        if(shadow_out_of_view(low,high)) return 0;
    }
    return 1;
}

static int widened_view;
static float view_projection[16],view_camera[3],widened_x,widened_y,camera_slack,plane_norm[6];
static float column_length(const float *p,int column) {
    float sum=0;for(int row=0;row<3;++row) sum+=p[row*4+column]*p[row*4+column];
    return __builtin_sqrtf(sum);
}
static float axis_cosine(const float *a,const float *b,int column) {
    float la=column_length(a,column),lb=column_length(b,column),dot=0;
    if(!(la>0) || !(lb>0)) return -1;
    for(int row=0;row<3;++row) dot+=a[row*4+column]*b[row*4+column];
    float c=dot/(la*lb);
    return c>1 ? 1:c< -1 ? -1:c;
}
static float widen(float limit,float tangent) {
    float d=1-limit*tangent;
    return d<=1e-4f ? 1e30f:(limit+tangent)/d;
}
typedef struct {float projection[16],camera[3];unsigned int frame;} CullCamera;
static CullCamera camera_history[4];
void racer_culling_begin_view(int index,int cut,unsigned int frame,const float projection[16],const float camera[3]) {
    widened_view=racer_shadow_volume_ready=0;
    if((unsigned int)index>=4) return;
    CullCamera *history=&camera_history[index];
    int continuous=index>0 && !cut && history->frame && history->frame+1==frame;
    if(continuous) {
        float cosine=1,travel=0;
        for(int column=0;column<3;++column) {
            float c=axis_cosine(history->projection,projection,column==2 ? 3:column);
            if(c<cosine) cosine=c;
        }
        for(int i=0;i<3;++i) {float d=camera[i]-history->camera[i];travel+=d*d;}
        float fx=column_length(projection,0),fy=column_length(projection,1),fw=column_length(projection,3);
        float px=column_length(history->projection,0),py=column_length(history->projection,1),pw=column_length(history->projection,3);
        if(fx>0 && fy>0 && fw>0 && cosine>.07f) {
            float tangent=__builtin_sqrtf(1-cosine*cosine)/cosine;
            float limit_x=racer_culling_aspect_scale*fw/fx,limit_y=fw/fy;
            if(px>0 && py>0 && pw>0) {
                float previous_x=racer_culling_aspect_scale*pw/px,previous_y=pw/py;
                if(previous_x>limit_x) limit_x=previous_x;
                if(previous_y>limit_y) limit_y=previous_y;
            }
            widened_x=widen(limit_x,tangent*__builtin_sqrtf(1+limit_y*limit_y))*fx/fw;
            widened_y=widen(limit_y,tangent*__builtin_sqrtf(1+limit_x*limit_x))*fy/fw;
            extern double racer_frame_delta_seconds;
            float objects=960.0f*(float)racer_frame_delta_seconds;
            if(!(objects>=16)) objects=16;
            if(objects>64) objects=64;
            camera_slack=__builtin_sqrtf(travel)+objects;
            for(int i=0;i<16;++i) view_projection[i]=projection[i];
            for(int i=0;i<3;++i) view_camera[i]=camera[i];
            for(int plane=0;plane<6;++plane) {
                float sum=0;
                for(int row=0;row<3;++row) {
                    const float *r=projection+row*4;
                    float n=plane==0 ? r[0]+widened_x*r[3]:plane==1 ? widened_x*r[3]-r[0]:
                        plane==2 ? r[1]+widened_y*r[3]:plane==3 ? widened_y*r[3]-r[1]:plane==4 ? r[3]:r[3]-r[2];
                    sum+=n*n;
                }
                plane_norm[plane]=__builtin_sqrtf(sum);
            }
            widened_view=1;
        }
    }
    for(int i=0;i<16;++i) history->projection[i]=projection[i];
    for(int i=0;i<3;++i) history->camera[i]=camera[i];
    history->frame=frame;
}
static int visible_between_frames(const float bounds[6]) {
    if(!widened_view || (unsigned int)racer_model_stack_index>=33) return 0;
    for(int i=0;i<16;++i) if(racer_view_projection[i]!=view_projection[i]) return 0;
    const float *model=racer_model_stack[racer_model_stack_index],*p=view_projection;
    unsigned int all=0x3F;
    for(int corner=0;corner<8 && all;++corner) {
        float x=bounds[corner&4?3:0],y=bounds[corner&2?4:1],z=bounds[corner&1?5:2],r[3],c[4];
        for(int i=0;i<3;++i) r[i]=model[9+i]+model[i]*x+model[3+i]*y+model[6+i]*z-
            (racer_camera_relative_models ? view_camera[i]:0);
        for(int j=0;j<4;++j) c[j]=p[12+j]+p[j]*r[0]+p[4+j]*r[1]+p[8+j]*r[2];
        float value[6]={c[0]+widened_x*c[3],widened_x*c[3]-c[0],c[1]+widened_y*c[3],widened_y*c[3]-c[1],c[3],c[3]-c[2]};
        unsigned int out=0;
        for(int plane=0;plane<6;++plane) if(value[plane]< -camera_slack*plane_norm[plane]) out|=1u<<plane;
        all&=out;
    }
    return !all;
}

typedef struct {float normal[3],offset,entering;} ShadowPlane;
static ShadowPlane shadow_planes[14];
static int shadow_plane_count;
static void build_shadow_volume(void) {
    const float *p=view_projection;
    static float normal[5][3],offset[5],leaving[5];
    float slack=camera_slack+64.0f+24576.0f*racer_shadow_light_change;
    racer_shadow_volume_ready=1;shadow_plane_count=0;
    if(racer_shadow_light_change>.01f) return;
    for(int plane=0;plane<5;++plane) {
        float value[4],norm=plane_norm[plane];
        if(!(norm>0)) return;
        for(int row=0;row<4;++row) {
            const float *r=p+row*4;
            value[row]=(plane==0 ? r[0]+widened_x*r[3]:plane==1 ? widened_x*r[3]-r[0]:
                plane==2 ? r[1]+widened_y*r[3]:plane==3 ? widened_y*r[3]-r[1]:r[3])/norm;
        }
        leaving[plane]=0;offset[plane]=value[3];
        for(int a=0;a<3;++a) {normal[plane][a]=value[a];leaving[plane]+=value[a]*racer_shadow_light[a];}
    }
    for(int i=0;i<5;++i) {
        ShadowPlane *side=&shadow_planes[shadow_plane_count++];
        for(int a=0;a<3;++a) side->normal[a]=normal[i][a];
        side->offset=offset[i]+slack;
        side->entering=leaving[i]<0 ? -leaving[i]:0;
        if(leaving[i]<0) continue;
        for(int j=0;j<5;++j) if(leaving[j]<0) {
            ShadowPlane *edge=&shadow_planes[shadow_plane_count++];
            for(int a=0;a<3;++a) edge->normal[a]=leaving[i]*normal[j][a]-leaving[j]*normal[i][a];
            edge->entering=0;
            edge->offset=leaving[i]*offset[j]-leaving[j]*offset[i]+slack*(leaving[i]-leaving[j]);
        }
    }
}
static int shadow_out_of_view(const float low[3],const float high[3]) {
    if(!widened_view) return 0;
    for(int i=0;i<16;++i) if(racer_view_projection[i]!=view_projection[i]) return 0;
    if(!racer_shadow_volume_ready) build_shadow_volume();
    float length=racer_shadow_light[2]>.01f ? (high[2]-racer_shadow_floor)/racer_shadow_light[2]:1e30f;
    if(length<0) length=0;
    for(int k=0;k<shadow_plane_count;++k) {
        const ShadowPlane *plane=&shadow_planes[k];
        float nearest=plane->offset+plane->entering*length;
        for(int a=0;a<3;++a)
            nearest+=plane->normal[a]*((plane->normal[a]>0 ? high[a]:low[a])-(racer_camera_relative_models ? view_camera[a]:0));
        if(nearest<0) return 1;
    }
    return 0;
}

int racer_native_cull_bounds(const float bounds[6],int classify_inside);
RECOMP_PATCH int racer_cull_bounds(const float bounds[6],int classify_inside) {
    float column[4],*matrix=racer_culling_matrix;
    if(classify_inside)mesh_caster_only=0;
    for(int axis=0;axis<3;++axis) {
        if(bounds[axis+3]<bounds[axis]) {racer_lighting_caster_only(0);return 0;}
    }
    for(int i=0;i<4;++i) {column[i]=matrix[i*4];matrix[i*4]/=racer_culling_aspect_scale;}
    int result=racer_native_cull_bounds(bounds,classify_inside);
    for(int i=0;i<4;++i) matrix[i*4]=column[i];
    if(!result && visible_between_frames(bounds)) result=1;
    if(classify_inside)mesh_caster_only=!result;
    if(!result) {
        int caster=shadow_caster(bounds);
        if(caster) racer_lighting_caster_only(1);
        return caster;
    }
    racer_lighting_caster_only(racer_shadow_bounds_enabled && mesh_caster_only);
    return result;
}
