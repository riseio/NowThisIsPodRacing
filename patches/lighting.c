#include "lighting.h"
#include "fatal.h"
#include "gameplay.h"
#include "mod_api.h"
#include "race_settings.h"
#include "roster.h"
#include "lighting_color.h"
#include "pod_lighting.h"
#include "ultra64.h"
#include "rt64_raster_lighting.h"
#include "lighting_geometry.h"
#include "audio_service.h"

#define I(p,o) (*(unsigned int *)((unsigned char *)(p)+(o)))
#define F(p,o) (*(float *)((unsigned char *)(p)+(o)))
#define MAX_VOLUMES 2048u
#define MAX_COURSE_LIGHTS 768u
_Static_assert(sizeof(RT64RasterLightingV1)==2816,"Raster lighting GBI payload");
_Static_assert(sizeof(RT64RasterLightingV2)==2888,"Raster lighting catalogue payload with sky and weather");
typedef struct {
    short outgoing,incoming,next[2],previous[4];
    float position[3],normal[3],handle1[3],handle2[3],tail[5];
} NativeSplinePoint;
typedef struct {unsigned short kind,metadata;unsigned int count,unknown;NativeSplinePoint *points;} NativeSpline;
_Static_assert(sizeof(NativeSplinePoint)==84,"USA spline point stride");
_Static_assert(__builtin_offsetof(NativeSpline,points)==12,"USA spline pointer");
_Static_assert(__builtin_offsetof(NativeSpline,count)==4,"USA spline point count");
extern unsigned char *racer_scores;
extern const void *racer_course_sky_root;
extern int racer_catalog_registration_open;
extern unsigned int racer_collision_last_hit;
extern unsigned int racer_collision_probe_mode;
extern unsigned int racer_collision_backface,racer_collision_skip_face,racer_collision_transform_depth;
extern unsigned int racer_collision_query_workspace[0xC10/4];
extern double racer_frame_delta_seconds;
extern int racer_shadow_bounds_enabled;
extern float racer_shadow_camera[3];
extern Gfx *racer_draw_cursor;
void *recomp_alloc(unsigned int size);
void *func_8003F714(unsigned int,int);
int func_8003F7B8(unsigned int);
unsigned int func_80005B44(int);
void func_80005B1C(int,unsigned int);
float func_80004FB0(void *,const float *,float *,float *);
void func_8003A5D0(NativeSpline *,int,float,const int *,float *);
float cosf(float);
float func_800153C0(const float *);
unsigned int osGetCount_recomp(void);

static struct {unsigned int source;RacerLightingVolume volume;} mod_volumes[128];
static struct {unsigned int source;RacerCourseLight light;} mod_lights[256];
static unsigned int mod_volume_count,mod_light_count;
static RT64RasterLightVolume volumes[MAX_VOLUMES];
static RT64RasterLightVolume *published_volumes,*staged_volumes;
static unsigned int published_count,staged_count,staged_revision;
static float publish_cooldown;
static RacerCourseLight course_lights[MAX_COURSE_LIGHTS];
unsigned int racer_lighting_tunnel_count,racer_lighting_bake_done;
static unsigned int course_light_count,bake_point,bake_branch,bake_sample,bake_steps;
static unsigned char *judge;
static void *collision_root;
static NativeSpline *spline;
static unsigned int source_course;
static unsigned int race_start_minute,race_day_seconds;
static unsigned int race_seed,race_seed_drawn;
static unsigned int weather_hash(unsigned int);
static unsigned int weather_kind;
unsigned int racer_online_race_seed(void);
static unsigned int previous_phase;
static float elapsed,clock_minute,previous_clock_minute;
static int enabled,previous_race;
static int catalogue_accepted=1,renderer_ready;
int recomp_prepare_racer_lighting(int enabled);
void racer_native_race_load(unsigned char *,void *);
static OSTimer preparation_timer;
static OSMesgQueue preparation_queue;
static OSMesg preparation_message;
static int preparation_initialized;
RECOMP_PATCH void func_80060880(unsigned char *owner,void *layout) {
    int loading=racer_hangar && I(racer_hangar,8)==3;
    if(loading && recomp_get_racer_option(RACER_OPTION_MODERN_LIGHTING))
        recomp_prepare_racer_lighting(1);
    racer_native_race_load(owner,layout);
    if(!loading)return;
    unsigned int loaded=osGetCount_recomp();
    while(recomp_get_racer_option(RACER_OPTION_MODERN_LIGHTING) &&
            (unsigned int)(osGetCount_recomp()-loaded)<937500000u &&
            !recomp_prepare_racer_lighting(1)) {
        if(!preparation_initialized) {
            osCreateMesgQueue(&preparation_queue,&preparation_message,1);
            preparation_initialized=1;
        }
        osSetTimer(&preparation_timer,RACER_AUDIO_SERVICE_TICKS,0,&preparation_queue,(OSMesg)0);
        osRecvMesg(&preparation_queue,(OSMesg *)0,1);
        racer_service_audio();
    }
}
static unsigned int catalogue_revision=1,validated_revision;
enum {LIGHTING_PENDING=2};
int recomp_validate_racer_lighting(const RT64RasterLightVolume *, unsigned int);
static RT64RasterLightingV2 snapshots[2][4] __attribute__((aligned(16)));
static unsigned int snapshot_frames[4];
static const RT64RasterLightingV1 *active_scene;
static float previous_camera[4][3];
static struct {void *pod,*owner;unsigned int frame;float position[3],previous[3];} pod_light_history[12][5];
static RT64RasterPointLight pod_lights[60];
static unsigned int pod_light_count;
static struct {void *pod;float position[3];} enclosure_probes[2];
static unsigned int enclosure_probe_cursor;
static unsigned int native_shadow_nodes[128];
static unsigned int native_emissive_nodes[256];
static unsigned int native_glossy_nodes[256];
static unsigned int material_scopes[96],material_scope_depth,material_kind;
static unsigned int emitted_material;
static void emit_material(unsigned int kind) {
    if(kind!=emitted_material) {emitted_material=kind;gEXSetRasterMaterial(racer_draw_cursor++,kind);}
}
static unsigned int enhanced_effects,surface_detail;
static float effect_clock;
static int caster_only;
static unsigned int material_emission;
static unsigned int solar_frames[4];
typedef struct {short position[3];unsigned short flag;short uv[2];unsigned char color[4];} SolarVertex;
typedef struct {float model[16];SolarVertex vertices[24];} SolarMesh;
static SolarMesh solar_meshes[2][4] __attribute__((aligned(16)));
static const void *emissive_textures[128];
static unsigned int emissive_texture_count;
static const void *water_textures[64];
static unsigned int water_texture_count;
static unsigned char native_emissive_kinds[256];
void racer_lighting_caster_only(int value) {
    if(!value && racer_drawing_mirror_image && racer_shadow_bounds_enabled)value=G_EX_RASTER_CASTER_NONE;
    if(caster_only==value)return;
    caster_only=value;gEXSetRasterCasterOnly(racer_draw_cursor++,value);
}
static int race_scene_active(void) {
    return judge && previous_race && racer_hangar && I(racer_hangar,8)==3 && !(I(judge,4)&0x1000);
}

extern int racer_native_lens_flares;
extern int racer_native_sun_sprites[2],racer_native_flare_sprites[2][8];
extern float racer_native_sun_positions[2][3];
extern unsigned char racer_native_sun_colors[2][4];
static void native_sun_directions(float direction[2][3],int up[2]);
static float weather_sun_share(void);
static void update_weather(int new_race,float dt);
static void update_course_azimuth(void);
void func_8000A920(short,int);
void func_8000FA2C(const RacerViewport *);
void racer_measure_suns(const RacerViewport *);

static void hide_native_sun(int sun_index) {
    if(racer_native_sun_sprites[sun_index]>=0)
        func_8000A920((short)racer_native_sun_sprites[sun_index],0);
    for(int flare=0;flare<8;++flare)
        if(racer_native_flare_sprites[sun_index][flare]!=-1)
            func_8000A920((short)racer_native_flare_sprites[sun_index][flare],0);
}

void racer_draw_suns(const RacerViewport *view) {
    float saved[2][3],direction[2][3];int sprite[2],up[2];
    unsigned char opacity[2];
    if(!enabled || !catalogue_accepted || !renderer_ready || !race_scene_active()) {
        racer_measure_suns(view);func_8000FA2C(view);return;
    }
    native_sun_directions(direction,up);
    float share=weather_sun_share();
    for(int sun_index=0;sun_index<2;++sun_index) {
        sprite[sun_index]=racer_native_sun_sprites[sun_index];
        opacity[sun_index]=racer_native_sun_colors[sun_index][3];
        racer_native_sun_colors[sun_index][3]=(unsigned char)(opacity[sun_index]*share);
        float length=0;
        for(int a=0;a<3;++a) {
            saved[sun_index][a]=racer_native_sun_positions[sun_index][a];
            length+=saved[sun_index][a]*saved[sun_index][a];
        }
        length=length>0?__builtin_sqrtf(length):0;
        if(sprite[sun_index]<0) continue;
        if(!up[sun_index] || !(length>0)) {
            hide_native_sun(sun_index);
            racer_native_sun_sprites[sun_index]=-1;
            continue;
        }
        for(int a=0;a<3;++a) racer_native_sun_positions[sun_index][a]=direction[sun_index][a]*length;
    }
    racer_measure_suns(view);
    func_8000FA2C(view);
    for(int sun_index=0;sun_index<2;++sun_index) {
        racer_native_sun_sprites[sun_index]=sprite[sun_index];
        racer_native_sun_colors[sun_index][3]=opacity[sun_index];
        for(int a=0;a<3;++a) racer_native_sun_positions[sun_index][a]=saved[sun_index][a];
    }
}

static float clamp(float value,float lo,float hi) {return value<lo?lo:value>hi?hi:value;}
static float smooth(float lo,float hi,float value) {float t=clamp((value-lo)/(hi-lo),0,1);return t*t*(3-2*t);}
static int finite(float value) {return value>=-10000000 && value<=10000000;}
static int native_pointer(const void *p,unsigned int size) {
    unsigned int address=(unsigned int)p;return !(address&3) && address>=0x80000400u && size<=0x1ffffc00u && address<=0xA0000000u-size;
}
static void zero(void *p,unsigned int n) {volatile unsigned char *b=p;while(n--) *b++=0;}
static int lava_mesh(const void *mesh) {
    if(!native_pointer(mesh,8)) return 0;
    const void *behaviour=*(const void *const *)((const unsigned char *)mesh+4);
    return native_pointer(behaviour,0x30) && (I(behaviour,0x2C)&0x2000);
}
static int water_mesh(const void *mesh) {
    if(!native_pointer(mesh,8)) return 0;
    const void *behaviour=*(const void *const *)((const unsigned char *)mesh+4);
    return native_pointer(behaviour,0x30) && (I(behaviour,0x2C)&0x100);
}
static void collect_emissive_materials(const void *node,unsigned int depth,unsigned int *budget) {
    if(!*budget || depth>=33 || !native_pointer(node,0x1C)) return;
    --*budget;
    unsigned int kind=I(node,0)&0xFFFF,count=I(node,0x14);
    const void *const *children=*(const void *const *const *)((const unsigned char *)node+0x18);
    if(count>8192 || !native_pointer(children,count*4)) return;
    if(kind==0x3064) {
        for(unsigned int i=0;i<count && *budget;++i) {
            --*budget;const void *mesh=children[i];
            int lava=lava_mesh(mesh),water=!lava && water_mesh(mesh);
            if(!lava && !water) continue;
            const void *material=*(const void *const *)mesh;
            if(!native_pointer(material,16)) continue;
            const void *texture=*(const void *const *)((const unsigned char *)material+8);
            if(!native_pointer(texture,0x40)) continue;
            if(lava) {
                unsigned int at=0;while(at<emissive_texture_count && emissive_textures[at]!=texture) ++at;
                if(at==emissive_texture_count && at<128) emissive_textures[emissive_texture_count++]=texture;
            } else {
                unsigned int at=0;while(at<water_texture_count && water_textures[at]!=texture) ++at;
                if(at==water_texture_count && at<64) water_textures[water_texture_count++]=texture;
            }
        }
    } else if(kind&0x4000) {
        for(unsigned int i=0;i<count && *budget;++i) collect_emissive_materials(children[i],depth+1,budget);
    }
}
void racer_lighting_material(const void *batch) {
    unsigned int emission=0;
    if(enabled && catalogue_accepted && renderer_ready && race_scene_active() && emissive_texture_count && native_pointer(batch,4)) {
        const void *material=*(const void *const *)batch;
        if(native_pointer(material,16)) {
            const void *texture=*(const void *const *)((const unsigned char *)material+8);
            for(unsigned int i=0;i<emissive_texture_count;++i)
                if(emissive_textures[i]==texture) {emission=256;break;}
        }
    }
    if(material_emission!=emission) {
        gEXSetRasterEmissionFixed(racer_draw_cursor++,emission);material_emission=emission;
    }
    unsigned int water=0;
    if(active_scene && enhanced_effects && water_texture_count && native_pointer(batch,4) &&
       material_kind==G_EX_RASTER_MATERIAL_AUTO) {
        const void *material=*(const void *const *)batch;
        if(native_pointer(material,16)) {
            const void *texture=*(const void *const *)((const unsigned char *)material+8);
            for(unsigned int i=0;i<water_texture_count;++i)
                if(water_textures[i]==texture) {water=1;break;}
        }
    }
    if(active_scene || emitted_material) emit_material(water?G_EX_RASTER_MATERIAL_WATER:material_kind);
}
int racer_lighting_race_view_active(void) {return race_scene_active();}
int racer_lighting_glow_active(void) {return enabled && catalogue_accepted && renderer_ready && recomp_get_racer_option(RACER_OPTION_GLOW);}
RECOMP_EXPORT unsigned int racer_is_modern_lighting_enabled(void) {return enabled && catalogue_accepted && renderer_ready;}
RECOMP_EXPORT int racer_add_course_light_volume(unsigned int source,const RacerLightingVolume *v) {
    if(!racer_catalog_registration_open || source>=25 || !v || mod_volume_count==128 ||
        !finite(v->feather) || v->feather<0 || v->feather>10000) return -1;
    for(int a=0;a<3;++a) if(!finite(v->minimum[a]) || !finite(v->maximum[a]) || v->minimum[a]>=v->maximum[a]) return -1;
    unsigned int id=mod_volume_count++;mod_volumes[id].source=source;mod_volumes[id].volume=*v;return (int)id;
}
RECOMP_EXPORT int racer_add_course_light(unsigned int source,const RacerCourseLight *light) {
    if(!racer_catalog_registration_open || source>=25 || !light || mod_light_count==256 ||
        !finite(light->radius) || light->radius<=0 || light->radius>32000) return -1;
    for(int a=0;a<3;++a) if(!finite(light->position[a]) || !finite(light->color[a]) || light->color[a]<0 || light->color[a]>32) return -1;
    unsigned int id=mod_light_count++;mod_lights[id].source=source;mod_lights[id].light=*light;return (int)id;
}
static float ray(const float position[3],const float direction[3],float length,float hit[3]) {
    float query[7],normal[3];
    for(int a=0;a<3;++a) {query[a]=position[a];query[3+a]=direction[a];}
    query[6]=length;
    float distance=func_80004FB0(collision_root,query,hit,normal);
    if(distance>=0 && emissive_texture_count && course_light_count<MAX_COURSE_LIGHTS &&
       lava_mesh((const void *)racer_collision_last_hit)) {
        RacerCourseLight candidate;candidate.radius=360;
        candidate.color[0]=.9f;candidate.color[1]=.24f;candidate.color[2]=.025f;
        int valid=1;
        for(int a=0;a<3;++a) {candidate.position[a]=hit[a]+normal[a]*12;valid&=finite(candidate.position[a]);}
        if(!valid) return distance;
        int occupied=0;
        for(unsigned int i=0;i<course_light_count && !occupied;++i) {
            if(course_lights[i].color[0]!=candidate.color[0] || course_lights[i].color[1]!=candidate.color[1] ||
               course_lights[i].color[2]!=candidate.color[2]) continue;
            float separation=0;
            for(int a=0;a<3;++a) {float d=candidate.position[a]-course_lights[i].position[a];separation+=d*d;}
            occupied=separation<288*288;
        }
        if(!occupied) course_lights[course_light_count++]=candidate;
    }
    return distance;
}
static int contains_volume(const RT64RasterLightVolume *outer,const RT64RasterLightVolume *inner) {
    for(int a=0;a<3;++a)
        if(outer->minimum[a]>inner->minimum[a] || outer->maximum[a]<inner->maximum[a]) return 0;
    return 1;
}
static int add_enclosure(const RT64RasterLightVolume *source) {
    RT64RasterLightVolume candidate=*source;
    for(unsigned int i=0;i<racer_lighting_tunnel_count && candidate.maximum[3]==0;) {
        const RT64RasterLightVolume *existing=&volumes[i];
        if(existing->minimum[3]!=candidate.minimum[3] || existing->maximum[3]!=0) {++i;continue;}
        if(contains_volume(existing,&candidate)) return 1;
        int merge=contains_volume(&candidate,existing),different=-1;
        if(!merge) {
            for(int a=0;a<3;++a)
                if(existing->minimum[a]!=candidate.minimum[a] || existing->maximum[a]!=candidate.maximum[a]) {
                    if(different!=-1) {different=-2;break;}different=a;
                }
            merge=different>=0 && existing->minimum[different]<=candidate.maximum[different] &&
                candidate.minimum[different]<=existing->maximum[different];
        }
        if(!merge) {++i;continue;}
        for(int a=0;a<3;++a) {
            if(existing->minimum[a]<candidate.minimum[a])candidate.minimum[a]=existing->minimum[a];
            if(existing->maximum[a]>candidate.maximum[a])candidate.maximum[a]=existing->maximum[a];
        }
        volumes[i]=volumes[--racer_lighting_tunnel_count];
        ++catalogue_revision;
    }
    if(racer_lighting_tunnel_count==MAX_VOLUMES)return 0;
    volumes[racer_lighting_tunnel_count++]=candidate;++catalogue_revision;return 1;
}
#define ENCLOSURE_ROOF_MAX 640.0f
static int roofed(const float origin[3],const float direction[3],float distance) {
    static const float up[3]={0,0,1};
    float start[3],hit[3];
    for(int a=0;a<3;++a) start[a]=origin[a]+direction[a]*distance;
    float height=ray(start,up,ENCLOSURE_ROOF_MAX,hit);
    return height>.5f && height<ENCLOSURE_ROOF_MAX;
}
static float roof_reach(const float origin[3],const float direction[3]) {
    float reach=0;
    for(float distance=12;distance<=48;distance+=12) {
        if(!roofed(origin,direction,distance)) break;
        reach=distance;
    }
    return reach;
}
static float roof_span(const float centre[3],const float direction[3],float wall) {
    float span=0;
    static const float shares[3]={.5f,.75f,.95f};
    for(int i=0;i<3;++i) {
        if(!roofed(centre,direction,wall*shares[i])) break;
        span=shares[i];
    }
    return span;
}
static int bake_position(const float position[3],const float tangent[3]) {
    const float up[3]={0,0,1},down[3]={0,0,-1};
    float origin[3]={position[0],position[1],position[2]+6},roof[3],hit[3];
    if(emissive_texture_count) ray(origin,down,4096,hit);
    float height=ray(origin,up,ENCLOSURE_ROOF_MAX,roof);
    if(!(height>8 && height<ENCLOSURE_ROOF_MAX)) return 0;
    float horizontal[3]={tangent[0],tangent[1],0};
    float length=func_800153C0(horizontal);
    if(length<.001f) return 0;
    float right[3]={tangent[1]/length,-tangent[0]/length,0},left[3]={-right[0],-right[1],0};
    float right_wall=ray(origin,right,768,hit),left_wall=ray(origin,left,768,hit);
    if(!(right_wall>8 && right_wall<768 && left_wall>8 && left_wall<768)) return 0;
    float route[3]={tangent[0],tangent[1],tangent[2]};
    float route_length=func_800153C0(route);
    if(!(route_length>.001f)) return 0;
    float forward[3],backward[3];
    for(int a=0;a<3;++a) {forward[a]=tangent[a]/route_length;backward[a]=-forward[a];}
    float ahead=roof_reach(origin,forward);
    if(ahead<24) return 0;
    float behind=roof_reach(origin,backward);
    if(behind<24) return 0;
    float half_width=(right_wall+left_wall)*.5f;
    float centre[3]={origin[0]+right[0]*(right_wall-left_wall)*.5f,
                     origin[1]+right[1]*(right_wall-left_wall)*.5f,origin[2]};
    float span_right=roof_span(centre,right,half_width);
    float span_left=span_right>0?roof_span(centre,left,half_width):0;
    if(!(span_right>0 && span_left>0)) return 0;
    float reach_right=span_right>.9f?half_width+12:(span_right+.1f)*half_width;
    float reach_left=span_left>.9f?half_width+12:(span_left+.1f)*half_width;
    float across=(reach_right-reach_left)*.5f,half_across=(reach_right+reach_left)*.5f;
    float along=(ahead-behind)*.5f,half_length=(ahead+behind)*.5f+6;
    float heading[2]={tangent[0]/length,tangent[1]/length};
    centre[0]+=heading[0]*along+right[0]*across;centre[1]+=heading[1]*along+right[1]*across;
    if(heading[1]<0 || (heading[1]==0 && heading[0]<0)) {heading[0]=-heading[0];heading[1]=-heading[1];}
    float turn=heading[1]<.02f?0:1-heading[0];
    RT64RasterLightVolume volume,*v=&volume;
    v->minimum[0]=centre[0]-half_length;v->maximum[0]=centre[0]+half_length;
    v->minimum[1]=centre[1]-half_across;v->maximum[1]=centre[1]+half_across;
    float floor_distance=ray(origin,down,256,hit);
    float floor_z=floor_distance>0 && floor_distance<256?origin[2]-floor_distance:position[2]-6;
    v->minimum[2]=floor_z-24;v->maximum[2]=roof[2]-1;
    if(!(v->maximum[2]>v->minimum[2]+8)) return 0;
    v->minimum[3]=40;v->maximum[3]=turn;
    if(!add_enclosure(v))return 0;
    float width=half_width+12;
    if(course_light_count<MAX_COURSE_LIGHTS) {
        RacerCourseLight candidate;
        candidate.position[0]=origin[0]+right[0]*(right_wall-6);
        candidate.position[1]=origin[1]+right[1]*(right_wall-6);
        candidate.position[2]=position[2]+clamp(height*.45f,12,70);
        candidate.radius=clamp(width*2,110,300);
        candidate.color[0]=.85f;candidate.color[1]=.50f;candidate.color[2]=.25f;
        int occupied=0;
        for(unsigned int i=0;i<course_light_count && !occupied;++i) {
            float distance=0;
            for(int a=0;a<3;++a) {float d=candidate.position[a]-course_lights[i].position[a];distance+=d*d;}
            float spacing=1.25f*(candidate.radius>course_lights[i].radius?candidate.radius:course_lights[i].radius);
            occupied=distance<spacing*spacing;
        }
        if(!occupied)course_lights[course_light_count++]=candidate;
    }
    return 1;
}
static int attach_course(void) {
    unsigned char *pod=native_pointer(racer_scores,0x88)?*(unsigned char **)(racer_scores+0x84):0;
    NativeSpline *candidate=native_pointer(pod,0x140)?*(NativeSpline **)(pod+0xAC):0;
    if(!native_pointer(candidate,sizeof(*candidate)) || candidate->kind>1 || candidate->count<2 || candidate->count>1024 ||
       !native_pointer(candidate->points,candidate->count*sizeof(NativeSplinePoint)) ||
       !native_pointer(*(void **)(pod+0x13C),4)) return 0;
    collision_root=*(void **)(pod+0x13C);spline=candidate;
    unsigned int material_budget=16384;
    collect_emissive_materials(collision_root,0,&material_budget);
    return 1;
}
unsigned int racer_lighting_route(float (*places)[3],unsigned int capacity) {
    if(!spline) return 0;
    unsigned int count=0;
    for(unsigned int i=0;i<spline->count && count<capacity;++i) {
        const float *point=spline->points[i].position;
        if(!finite(point[0]) || !finite(point[1]) || !finite(point[2])) continue;
        places[count][0]=point[0];places[count][1]=point[1];places[count][2]=point[2]+14;++count;
    }
    return count;
}
static unsigned int probe_view_enclosures(unsigned int started,unsigned int tick_budget) {
    unsigned int budget=0;
    unsigned char *targets[2]={0,0};
    int cameras=func_8003F7B8(0x634D616Eu);
    for(int i=0;i<cameras;++i) {
        unsigned char *camera=func_8003F714(0x634D616Eu,i);
        if(!camera || !I(camera,0x7C)) continue;
        unsigned int view=I(camera,0x74);
        if(view<1 || view>2) continue;
        unsigned char *pod=*(unsigned char **)(camera+0xF4);
        if(!native_pointer(pod,0x140) || *(void **)(pod+0x13C)!=collision_root) continue;
        targets[view-1]=pod;
    }
    const unsigned int first=enclosure_probe_cursor;
    for(unsigned int offset=0;offset<2;++offset) {
        if(budget && (unsigned int)(osGetCount_recomp()-started)>=tick_budget) break;
        unsigned int view=(first+offset)&1u;
        unsigned char *pod=targets[view];if(!pod) continue;
        float position[3],tangent[3],distance=0;int valid=1;
        for(int a=0;a<3;++a) {
            position[a]=F(pod,0x50+a*4);tangent[a]=F(pod,0x30+a*4);
            valid&=finite(position[a]) && finite(tangent[a]);
            float delta=position[a]-enclosure_probes[view].position[a];distance+=delta*delta;
        }
        if(!valid || (enclosure_probes[view].pod==pod && distance<24*24)) continue;
        enclosure_probes[view].pod=pod;
        for(int a=0;a<3;++a) enclosure_probes[view].position[a]=position[a];
        bake_position(position,tangent);++budget;
        enclosure_probe_cursor=(view+1)&1u;
    }
    return budget;
}
static void bake_step(unsigned int sample_budget,unsigned int tick_budget,int viewed_pods) {
    if(racer_lighting_bake_done || (!spline && !attach_course())) return;
    const unsigned int started=osGetCount_recomp();
    static unsigned int workspace[0xC10/4];
    unsigned int last_hit=racer_collision_last_hit,backface=racer_collision_backface;
    unsigned int skip_face=racer_collision_skip_face,depth=racer_collision_transform_depth;
    unsigned int probe_mode=racer_collision_probe_mode;
    unsigned int any_mask=func_80005B44(3),required_mask=func_80005B44(5);
    for(unsigned int i=0;i<sizeof(workspace)/sizeof(*workspace);++i)
        workspace[i]=racer_collision_query_workspace[i];
    racer_collision_probe_mode=1;
    func_80005B1C(3,2);func_80005B1C(5,0);
    unsigned int priority=viewed_pods?probe_view_enclosures(started,tick_budget):0;
    for(unsigned int budget=priority;budget<sample_budget && bake_point<spline->count;++budget) {
        if(budget && (unsigned int)(osGetCount_recomp()-started)>=tick_budget) break;
        NativeSplinePoint *p=&spline->points[bake_point];
        int count=p->outgoing;if(count<1 || count>2) count=1;
        if(bake_branch>=(unsigned int)count) {++bake_point;bake_branch=bake_sample=bake_steps=0;--budget;continue;}
        int next=p->next[bake_branch];
        if(next<0 || (unsigned int)next>=spline->count) {++bake_branch;bake_sample=bake_steps=0;continue;}
        NativeSplinePoint *q=&spline->points[next];
        if(!bake_steps) {
            float delta[3];for(int a=0;a<3;++a) delta[a]=q->position[a]-p->position[a];
            bake_steps=(unsigned int)clamp(func_800153C0(delta)/36+1,2,96);
        }
        int indices[4]={(int)bake_point,next,0,0};
        if(!spline->kind) {
            indices[0]=p->previous[0]>=0 && (unsigned int)p->previous[0]<spline->count?p->previous[0]:(int)bake_point;
            indices[1]=(int)bake_point;indices[2]=next;
            indices[3]=q->next[0]>=0 && (unsigned int)q->next[0]<spline->count?q->next[0]:next;
        }
        float position[3],following[3],tangent[3];
        float t=(float)bake_sample/(float)bake_steps;
        func_8003A5D0(spline,1,t,indices,position);
        func_8003A5D0(spline,1,clamp(t+.01f,0,1),indices,following);
        int valid=1;for(int a=0;a<3;++a) {valid&=finite(position[a]) && finite(following[a]);tangent[a]=following[a]-position[a];}
        if(valid) bake_position(position,tangent);
        if(++bake_sample>=bake_steps) {++bake_branch;bake_sample=bake_steps=0;}
    }
    for(unsigned int i=0;i<sizeof(workspace)/sizeof(*workspace);++i)
        racer_collision_query_workspace[i]=workspace[i];
    racer_collision_last_hit=last_hit;racer_collision_backface=backface;
    racer_collision_skip_face=skip_face;racer_collision_transform_depth=depth;
    racer_collision_probe_mode=probe_mode;
    func_80005B1C(3,any_mask);func_80005B1C(5,required_mask);
    if(bake_point>=spline->count) {
        racer_lighting_bake_done=1;
    }
}
static void begin_course(unsigned char *next) {
    judge=next;elapsed=0;++catalogue_revision;catalogue_accepted=1;renderer_ready=0;racer_lighting_tunnel_count=course_light_count=0;
    published_count=staged_revision=0;publish_cooldown=0;
    emissive_texture_count=water_texture_count=0;
    RacerRaceSettings settings;racer_get_race_settings(&settings);
    if(!race_seed_drawn) race_seed=weather_hash(osGetCount_recomp()^racer_graphics_frame_number*2654435761u);
    race_seed_drawn=1;
    if(racer_online_race_seed()) race_seed=racer_online_race_seed();
    race_start_minute=settings.start_minute==RACER_START_MINUTE_RANDOM ? racer_random_start_minute(race_seed^0x54494D45u):settings.start_minute;
    race_day_seconds=settings.day_seconds;
    racer_lighting_bake_done=0;bake_point=bake_branch=bake_sample=bake_steps=0;
    zero(snapshot_frames,sizeof(snapshot_frames));zero(pod_light_history,sizeof(pod_light_history));
    pod_light_count=0;
    zero(enclosure_probes,sizeof(enclosure_probes));
    collision_root=0;spline=0;
    racer_lighting_geometry_reset();
    if(enabled) attach_course();
    source_course=racer_hangar?racer_hangar[0x5D]:25;
    for(unsigned int i=0;i<mod_volume_count;++i) if(mod_volumes[i].source==source_course) {
        RT64RasterLightVolume *v=&volumes[racer_lighting_tunnel_count++];
        for(int a=0;a<3;++a) {v->minimum[a]=mod_volumes[i].volume.minimum[a];v->maximum[a]=mod_volumes[i].volume.maximum[a];}
        v->minimum[3]=mod_volumes[i].volume.feather;v->maximum[3]=0;
    }
    for(unsigned int i=0;i<mod_light_count;++i) if(mod_lights[i].source==source_course) course_lights[course_light_count++]=mod_lights[i].light;
}
static int reclaimed(const void *pointer,unsigned int first_free) {
    unsigned int address=(unsigned int)pointer;
    return address>=first_free && address<RACER_BASE_RDRAM_END;
}
void racer_retire_lighting_references(unsigned int first_free) {
    for(unsigned int pod=0;pod<12;++pod)for(unsigned int source=0;source<5;++source)
        if(reclaimed(pod_light_history[pod][source].pod,first_free) || reclaimed(pod_light_history[pod][source].owner,first_free))
            zero(&pod_light_history[pod][source],sizeof(pod_light_history[pod][source]));
    for(unsigned int i=0;i<128;++i) if(reclaimed((const void *)native_shadow_nodes[i],first_free)) {
        zero(native_shadow_nodes,sizeof(native_shadow_nodes));break;
    }
    int material_reclaimed=0;
    for(unsigned int i=0;i<emissive_texture_count && !material_reclaimed;++i)
        material_reclaimed=reclaimed(emissive_textures[i],first_free);
    for(unsigned int i=0;i<water_texture_count && !material_reclaimed;++i)
        material_reclaimed=reclaimed(water_textures[i],first_free);
    if(material_reclaimed || reclaimed(judge,first_free) || reclaimed(collision_root,first_free) || reclaimed(spline,first_free) ||
       (native_pointer(spline,sizeof(*spline)) && reclaimed(spline->points,first_free))) {
        judge=0;collision_root=0;spline=0;previous_race=0;previous_phase=0;active_scene=0;
        racer_lighting_tunnel_count=course_light_count=racer_lighting_bake_done=0;
        racer_lighting_geometry_reset();
        emissive_texture_count=water_texture_count=0;
    }
}
static float lighting_hold_seconds;
static int lighting_resources_kept(void) {return enabled || lighting_hold_seconds>0;}
void racer_update_lighting(void) {
    enabled=recomp_get_racer_option(RACER_OPTION_MODERN_LIGHTING)!=0;
    update_course_azimuth();
    {
        extern double racer_frame_delta_seconds;
        double delta=racer_frame_delta_seconds;
        if(enabled) lighting_hold_seconds=30;
        else if(lighting_hold_seconds>0) lighting_hold_seconds-=(float)(delta>0?(delta<.25?delta:.25):0);
    }
    {
        extern double racer_frame_delta_seconds;
        double delta=racer_frame_delta_seconds;
        int func_8002F054(void);
        if(!func_8002F054()) effect_clock+=(float)(delta>0 && delta<.25?delta:0);
        if(effect_clock>=16384) effect_clock-=16384;
    }
    unsigned char *next=racer_hangar && I(racer_hangar,8)==3?func_8003F714(0x4A646765u,0):0;
    if(next && (I(next,4)&0x1000)) next=0;
    if(!next) {
        renderer_ready=recomp_prepare_racer_lighting(renderer_ready && lighting_resources_kept());
        if(!racer_hangar || I(racer_hangar,8)!=3) race_seed_drawn=0;
        judge=0;previous_race=0;previous_phase=0;return;
    }
    unsigned int phase=I(next,8)&15;
    int restart=(phase==0 && (previous_phase==1 || previous_phase==2)) ||
        (phase==1 && finite(F(next,0xC)) && F(next,0xC)<1.0f && elapsed>3.0f);
    int new_course=next!=judge || !previous_race || restart;
    if(new_course) begin_course(next);
    previous_race=1;
    previous_phase=phase;
    int clock_rewound=0;
    if(phase==1 && finite(F(judge,0xC)) && F(judge,0xC)>elapsed) elapsed=F(judge,0xC);
    else if(phase==1 && finite(F(judge,0xC)) && F(judge,0xC)+2<elapsed) {elapsed=F(judge,0xC);clock_rewound=1;}
    previous_clock_minute=clock_minute;
    float minutes=(float)race_start_minute;
    if(race_day_seconds) minutes+=elapsed*(1440.0f/(float)race_day_seconds);
    clock_minute=minutes-(float)((unsigned int)(minutes/1440))*1440;
    if(new_course || clock_rewound || !elapsed) previous_clock_minute=clock_minute;
    {
        extern double racer_frame_delta_seconds;
        int func_8002F054(void);
        double delta=racer_frame_delta_seconds;
        update_weather(new_course,!func_8002F054() && delta>0 && delta<.25?(float)delta:0);
    }
    if(enabled) {
        bake_step(phase==0?64u:8u,phase==0?93750u:23437u,1);
        racer_lighting_geometry_step(collision_root,phase==0?40000u:8000u);
    }
    racer_lighting_geometry_set_quality(recomp_get_racer_option(RACER_OPTION_AMBIENT_OCCLUSION)+1);
    {
        extern double racer_frame_delta_seconds;
        double delta=racer_frame_delta_seconds;
        if(publish_cooldown>0) publish_cooldown-=(float)(delta>0?(delta<.25?delta:.25):0);
    }
    if(!published_volumes) published_volumes=recomp_alloc(MAX_VOLUMES*sizeof(RT64RasterLightVolume));
    if(!staged_volumes) staged_volumes=recomp_alloc(MAX_VOLUMES*sizeof(RT64RasterLightVolume));
    if(enabled && published_volumes && staged_volumes) {
        if(!staged_revision && validated_revision!=catalogue_revision &&
           (publish_cooldown<=0 || racer_lighting_bake_done || !published_count)) {
            staged_count=racer_lighting_tunnel_count<=MAX_VOLUMES?racer_lighting_tunnel_count:MAX_VOLUMES;
            for(unsigned int i=0;i<staged_count;++i) staged_volumes[i]=volumes[i];
            staged_revision=catalogue_revision;publish_cooldown=.5f;
        }
        if(staged_revision) {
            int status=recomp_validate_racer_lighting(staged_volumes,staged_count);
            if(status!=LIGHTING_PENDING) {
                RT64RasterLightVolume *previous=published_volumes;
                published_volumes=staged_volumes;staged_volumes=previous;
                published_count=staged_count;
                catalogue_accepted=status;validated_revision=staged_revision;staged_revision=0;
            }
        }
    }
    renderer_ready=recomp_prepare_racer_lighting(lighting_resources_kept() && catalogue_accepted);
}
void racer_begin_lighting_frame(void) {
    active_scene=0;racer_shadow_bounds_enabled=0;caster_only=0;
    material_emission=material_kind=material_scope_depth=emitted_material=0;
    enhanced_effects=recomp_get_racer_option(RACER_OPTION_EFFECTS)!=0;
    surface_detail=recomp_get_racer_option(RACER_OPTION_SURFACE_DETAIL)!=0;
    static int node_tables_filled;
    if(node_tables_filled) {
        zero(native_shadow_nodes,sizeof(native_shadow_nodes));
        zero(native_emissive_nodes,sizeof(native_emissive_nodes));
        zero(native_glossy_nodes,sizeof(native_glossy_nodes));
        node_tables_filled=0;
    }
    if(!enabled || !catalogue_accepted || !renderer_ready || !race_scene_active() || !racer_scores) return;
    node_tables_filled=1;
    unsigned int count=racer_hangar?racer_hangar[0x71]:0;if(count>12) count=12;
    for(unsigned int i=0;i<count;++i) {
        unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);
        if(!native_pointer(pod,0x348)) continue;
        unsigned int *parts=*(unsigned int **)(pod+0x344);
        if(!native_pointer(parts,0x104)) {
            unsigned int node=native_pointer(pod,0x34C)?*(unsigned int *)(pod+0x348):0;
            if(node && native_pointer((void *)node,4)) {
                unsigned int at=(node>>4)&255,probes=0;
                while(native_glossy_nodes[at] && native_glossy_nodes[at]!=node && ++probes<256)at=(at+1)&255;
                if(probes<256)native_glossy_nodes[at]=node;
            }
            continue;
        }
        for(unsigned int part=0x3D;part<=0x40;++part) {
            unsigned int node=parts[part];if(!node) continue;
            unsigned int at=(node>>4)&127;
            while(native_shadow_nodes[at] && native_shadow_nodes[at]!=node) at=(at+1)&127;
            native_shadow_nodes[at]=node;
        }
        static const unsigned char effects[]={0x07,0x0A,0x0B,0x0C,0x0D,0x1C,0x1D,0x2A,0x2B,0x41,0x42,0x43,0x44,0x45,0x46};
        unsigned int roots[7]={parts[0],parts[1],parts[2],parts[3],parts[4],parts[5],
            native_pointer(pod,0x34C)?*(unsigned int *)(pod+0x348):0};
        for(unsigned int root=0;root<7;++root) {
            unsigned int node=roots[root];if(!node || !native_pointer((void *)node,4))continue;
            unsigned int at=(node>>4)&255,probes=0;
            while(native_glossy_nodes[at] && native_glossy_nodes[at]!=node && ++probes<256)at=(at+1)&255;
            if(probes<256)native_glossy_nodes[at]=node;
        }
        if(native_pointer(parts,0x11C))for(unsigned int part=enhanced_effects?0:1;part<sizeof(effects);++part) {
            unsigned int node=parts[effects[part]];if(!node)continue;
            unsigned int at=(node>>4)&255;
            while(native_emissive_nodes[at] && native_emissive_nodes[at]!=node)at=(at+1)&255;
            native_emissive_nodes[at]=node;
            unsigned int effect=effects[part];
            native_emissive_kinds[at]=effect>=0x43?G_EX_RASTER_MATERIAL_PARTICLE:
                !enhanced_effects?G_EX_RASTER_MATERIAL_EMISSIVE:
                effect==0x07?G_EX_RASTER_MATERIAL_ENERGY:
                (effect>=0x1C && effect<=0x2B)?G_EX_RASTER_MATERIAL_FLAME:G_EX_RASTER_MATERIAL_EMISSIVE;
        }
    }
}
static int native_shadow_node(const void *node) {
    unsigned int value=(unsigned int)node,at=(value>>4)&127;
    for(;native_shadow_nodes[at];at=(at+1)&127) if(native_shadow_nodes[at]==value) return 1;
    return 0;
}
int racer_lighting_begin_node(const void *node) {
    if(!active_scene)return 0;
    if(material_scope_depth>=96)racer_fatal("Lighting material scopes nested too deeply.");
    material_scopes[material_scope_depth++]=material_kind;
    unsigned int kind=material_kind,value=(unsigned int)node,at=(value>>4)&255;
    while(native_emissive_nodes[at] && native_emissive_nodes[at]!=value)at=(at+1)&255;
    if(node==racer_course_sky_root)kind=G_EX_RASTER_MATERIAL_SKY;
    else if(kind==G_EX_RASTER_MATERIAL_SKY) {   }
    else if(node==(&racer_course_sky_root)[6] || node==(&racer_course_sky_root)[7])kind=G_EX_RASTER_MATERIAL_PARTICLE;
    else if(native_emissive_nodes[at]==value)kind=native_emissive_kinds[at];
    else if(kind==G_EX_RASTER_MATERIAL_CONTACT || native_shadow_node(node))kind=G_EX_RASTER_MATERIAL_CONTACT;
    else if(kind==G_EX_RASTER_MATERIAL_FLAME || kind==G_EX_RASTER_MATERIAL_ENERGY) {   }
    else if(kind!=G_EX_RASTER_MATERIAL_EMISSIVE && (I(node,0)&0xFFFF)==0xD066)
        kind=G_EX_RASTER_MATERIAL_PARTICLE;
    else if(kind==G_EX_RASTER_MATERIAL_AUTO) {
        unsigned int slot=(value>>4)&255;
        for(unsigned int probe=0;probe<256 && native_glossy_nodes[slot];++probe,slot=(slot+1)&255)
            if(native_glossy_nodes[slot]==value) {kind=G_EX_RASTER_MATERIAL_GLOSSY;break;}
    }
    material_kind=kind;emit_material(kind);
    return 1;
}
void racer_lighting_end_node(void) {
    if(!material_scope_depth)racer_fatal("Unbalanced lighting material scope.");
    unsigned int previous=material_scopes[--material_scope_depth];
    material_kind=previous;emit_material(previous);
}
void racer_reset_lighting_node(const void *node) {
    if(!node || !race_scene_active() || !racer_scores) return;
    unsigned int count=racer_hangar?racer_hangar[0x71]:0;if(count>12) count=12;
    for(unsigned int i=0;i<count;++i) {
        unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);
        if(!native_pointer(pod,0x34C)) continue;
        const void **parts=*(const void ***)(pod+0x344);
        const void *root=native_pointer(parts,0x38)?parts[0]:*(const void **)(pod+0x348);
        int match=root==node;
        if(native_pointer(parts,0x38)) for(unsigned int part=1;part<=0xD;++part) match|=parts[part]==node;
        if(match) for(unsigned int source=0;source<5;++source) {
            pod_light_history[i][source].pod=0;pod_light_history[i][source].frame=0;
        }
    }
}
void racer_lighting_restore_view(Gfx **gfx) {gEXSetRasterLighting((*gfx)++,active_scene);}
static void energy_position(const unsigned char *pod,float *position) {
    extern float racer_physics_geometry[RACER_PILOTS][27];
    const unsigned int *parts=*(unsigned int *const *)(pod+0x344);
    const unsigned char *score=*(unsigned char *const *)(pod+0x1E70);
    const unsigned int *info=native_pointer(score,0x1C)?*(unsigned int *const *)(score+0x18):0;
    const float *binder=native_pointer(info,4) && info[0]<RACER_PILOTS?&racer_physics_geometry[info[0]][15]:0;
    const unsigned int engines=native_pointer(parts,0x14) && parts[3] && parts[4]?4:2;
    float sum[3]={0,0,0},distance=0;int valid=1;
    for(unsigned int engine=1;engine<=engines;++engine) {
        const unsigned char *joint=pod+0x350+64*engine;
        for(int a=0;a<3;++a) sum[a]+=F(joint,0x30+a*4)+(binder?F(joint,0x10+a*4)*binder[1]+F(joint,0x20+a*4)*binder[2]:0);
    }
    sum[2]+=F(pod,0x250)*(float)engines;
    for(int a=0;a<3;++a) {
        position[a]=F(pod,0x50+a*4);sum[a]/=(float)engines;
        float d=sum[a]-position[a];valid&=finite(sum[a]);distance+=d*d;
    }
    if(valid && distance<250*250) for(int a=0;a<3;++a) position[a]=sum[a];
}
static void add_pod_light(unsigned int pod_index,unsigned int source,unsigned char *pod,void *owner,
        const float position[3],float radius,const float color[3],float source_kind) {
    if(pod_light_count>=60)return;
    float motion=0;int valid=1;
    for(int a=0;a<3;++a) {
        valid&=finite(position[a]);float delta=position[a]-pod_light_history[pod_index][source].position[a];motion+=delta*delta;
    }
    if(!valid)return;
    int continuous=pod_light_history[pod_index][source].pod==pod &&
        pod_light_history[pod_index][source].owner==owner &&
        pod_light_history[pod_index][source].frame+1==racer_graphics_frame_number && motion<250*250;
    int same_frame=pod_light_history[pod_index][source].pod==pod &&
        pod_light_history[pod_index][source].owner==owner &&
        pod_light_history[pod_index][source].frame==racer_graphics_frame_number;
    RT64RasterPointLight *light=&pod_lights[pod_light_count++];
    for(int a=0;a<3;++a) {
        light->previousPosition[a]=same_frame?pod_light_history[pod_index][source].previous[a]:
            continuous?pod_light_history[pod_index][source].position[a]:position[a];
        pod_light_history[pod_index][source].previous[a]=light->previousPosition[a];
        light->positionRadius[a]=pod_light_history[pod_index][source].position[a]=position[a];
        light->color[a]=color[a];
    }
    light->positionRadius[3]=radius;light->previousPosition[3]=source_kind;
    light->color[3]=(float)(pod_index*5+source);
    pod_light_history[pod_index][source].pod=pod;pod_light_history[pod_index][source].owner=owner;
    pod_light_history[pod_index][source].frame=racer_graphics_frame_number;
}
typedef struct {unsigned int count,index[33];float distance[33];} NearLights;
static void near_light(NearLights *near,unsigned int index,const float *position,const float *camera,float reach,unsigned int limit) {
    float distance=0;
    for(int a=0;a<3;++a) {float d=position[a]-camera[a];distance+=d*d;}
    if(!(distance<reach*reach)) return;
    unsigned int at=near->count;
    while(at && near->distance[at-1]>distance) --at;
    if(at>limit) return;
    if(near->count<=limit) ++near->count;
    for(unsigned int j=near->count-1;j>at;--j) {near->index[j]=near->index[j-1];near->distance[j]=near->distance[j-1];}
    near->index[at]=index;near->distance[at]=distance;
}
static float near_light_level(const NearLights *near,unsigned int i,float reach,unsigned int limit) {
    if(near->count>limit) reach=__builtin_sqrtf(near->distance[limit]);
    return 1-smooth(reach*.8f,reach,__builtin_sqrtf(near->distance[i]));
}
static void prepare_pod_lights(int view) {
    pod_light_count=0;
    unsigned int pods=racer_hangar?racer_hangar[0x71]:0;if(pods>12)pods=12;
    for(unsigned int i=0;i<pods && racer_scores;++i) {
        unsigned char *pod=*(unsigned char **)(racer_scores+i*0x88+0x84);
        if(!native_pointer(pod,0x1E88) || ((I(pod,0x60)|I(pod,0x64))&0x4000))continue;
        float position[3];energy_position(pod,position);
        unsigned int *parts=*(unsigned int **)(pod+0x344);
        void *owner=native_pointer(parts,0xB0)?(void *)parts[0]:*(void **)(pod+0x348);
        float boost=((I(pod,0x60)&0x800000) || (I(pod,0x64)&0x2000))?1.5f:1;
        float core[3]={.24f*boost,.11f*boost,.42f*boost};
        add_pod_light(i,0,pod,owner,position,44,core,RT64_RASTER_LIGHT_ENERGY);
        float exhaust[4][3],powers[4];
        unsigned int engines=racer_pod_exhaust_positions(pod,&racer_viewports[view],exhaust,powers);
        unsigned int lit=0;for(unsigned int engine=0;engine<4;++engine) lit+=(engines>>engine)&1u;
        const float share=lit>2 ? 2.0f/(float)lit:1;
        for(unsigned int engine=0;engine<4;++engine) if(engines&(1u<<engine)) {
            float power=powers[engine]*powers[engine]*boost*share;
            float color[3]={.30f*power,.24f*power,.165f*power};
            add_pod_light(i,engine+1,pod,(void *)parts[engine+1],exhaust[engine],44,color,RT64_RASTER_LIGHT_EXHAUST);
        }
    }
}
static float course_azimuth[2]={1,0};
static void update_course_azimuth(void) {
    course_azimuth[0]=1;course_azimuth[1]=0;
    if(racer_native_sun_sprites[0]<0) return;
    float n[3],length=0;
    for(int a=0;a<3;++a) {n[a]=racer_native_sun_positions[0][a];length+=n[a]*n[a];}
    if(!(length>1e-6f) || !finite(length)) return;
    length=__builtin_sqrtf(length);
    for(int a=0;a<3;++a) n[a]/=length;
    float arc=n[2]/.766044443f;arc=arc<0?0:arc>1?1:arc;
    float horizontal=-__builtin_sqrtf(1-arc*arc);
    const float east=.796083799f,north=.605186406f;
    float mx=horizontal*east+arc*.642787610f*north,my=horizontal*north-arc*.642787610f*east;
    float m=__builtin_sqrtf(mx*mx+my*my),h=__builtin_sqrtf(n[0]*n[0]+n[1]*n[1]);
    if(!(m>1e-4f) || !(h>1e-4f)) return;
    course_azimuth[0]=(mx*n[0]+my*n[1])/(m*h);
    course_azimuth[1]=(mx*n[1]-my*n[0])/(m*h);
}
static void sun(float direction[4],float color[4],unsigned int index,float angle,float azimuth) {
    float arc=cosf(angle-1.570796327f),horizontal=cosf(angle);
    float east=cosf(azimuth),north=cosf(azimuth-1.570796327f);
    float altitude=arc*.766044443f;
    float x=horizontal*east+arc*.642787610f*north,y=horizontal*north-arc*.642787610f*east;
    direction[0]=x*course_azimuth[0]-y*course_azimuth[1];
    direction[1]=x*course_azimuth[1]+y*course_azimuth[0];direction[2]=altitude;
    direction[3]=(index?.135f:1.50f)*smooth(0,.16f,altitude);
    float day=smooth(0,.65f,altitude);
    if(index) {color[0]=.8f-.25f*day;color[1]=.55f+.13f*day;color[2]=.65f+.35f*day;color[3]=3;}
    else {color[0]=1;color[1]=.55f+.35f*day;color[2]=.26f+.46f*day;color[3]=1;}
}
static int native_companion(const float primary[3],float out[3]) {
    if(racer_native_sun_sprites[0]<0 || racer_native_sun_sprites[1]<0) return 0;
    float n0[3],n1[3],l0=0,l1=0;
    for(int a=0;a<3;++a) {n0[a]=racer_native_sun_positions[0][a];n1[a]=racer_native_sun_positions[1][a];l0+=n0[a]*n0[a];l1+=n1[a]*n1[a];}
    if(!(l0>1e-6f) || !(l1>1e-6f) || !finite(l0) || !finite(l1)) return 0;
    l0=1/__builtin_sqrtf(l0);l1=1/__builtin_sqrtf(l1);
    for(int a=0;a<3;++a) {n0[a]*=l0;n1[a]*=l1;}
    float k[3]={n0[1]*primary[2]-n0[2]*primary[1],n0[2]*primary[0]-n0[0]*primary[2],n0[0]*primary[1]-n0[1]*primary[0]};
    float c=n0[0]*primary[0]+n0[1]*primary[1]+n0[2]*primary[2];
    float s=__builtin_sqrtf(k[0]*k[0]+k[1]*k[1]+k[2]*k[2]);
    if(s<1e-6f) {
        if(c>0) {for(int a=0;a<3;++a) out[a]=n1[a];return 1;}
        float h=__builtin_sqrtf(n0[0]*n0[0]+n0[1]*n0[1]);
        if(h<1e-6f) {k[0]=1;k[1]=0;k[2]=0;} else {k[0]=-n0[1]/h;k[1]=n0[0]/h;k[2]=0;}
        s=0;c=-1;
    } else {for(int a=0;a<3;++a) k[a]/=s;}
    float kv=k[0]*n1[0]+k[1]*n1[1]+k[2]*n1[2];
    float cross[3]={k[1]*n1[2]-k[2]*n1[1],k[2]*n1[0]-k[0]*n1[2],k[0]*n1[1]-k[1]*n1[0]};
    for(int a=0;a<3;++a) out[a]=n1[a]*c+cross[a]*s+k[a]*kv*(1-c);
    float l=__builtin_sqrtf(out[0]*out[0]+out[1]*out[1]+out[2]*out[2]);
    if(!(l>.5f)) return 0;
    for(int a=0;a<3;++a) out[a]/=l;
    return 1;
}
static void second_light(float direction[4],float color[4],float angle) {
    if(cosf(angle-1.570796327f)>0) {
        sun(direction,color,1,angle-.24f,1.9f);
        float primary[4],primary_color[4],companion[3];
        sun(primary,primary_color,0,angle,.65f);
        if(native_companion(primary,companion)) {
            for(int a=0;a<3;++a) direction[a]=companion[a];
            float altitude=companion[2],day=smooth(0,.65f,altitude);
            direction[3]=.135f*smooth(0,.16f,altitude);
            color[0]=.8f-.25f*day;color[1]=.55f+.13f*day;color[2]=.65f+.35f*day;
        }
        direction[3]*=smooth(0,.16f,primary[2]);
        return;
    }
    sun(direction,color,0,angle+3.141592654f,.65f+3.141592654f);
    direction[3]=.21f*smooth(0,.2f,direction[2]);
    color[0]=.50f;color[1]=.60f;color[2]=.90f;color[3]=1;
}
static void native_sun_directions(float direction[2][3],int up[2]) {
    float angle=clock_minute*(6.283185307f/1440)-1.570796327f;
    float primary[4],color[4],companion[4];
    sun(primary,color,0,angle,.65f);
    if(!native_companion(primary,companion)) sun(companion,color,1,angle-.24f,1.9f);
    for(int a=0;a<3;++a) {direction[0][a]=primary[a];direction[1][a]=companion[a];}
    up[0]=primary[2]>-.01f;up[1]=companion[2]>-.01f;
}
static void ambient(float sky[4],float ground[4],float altitude) {
    float daylight=smooth(-.08f,.30f,altitude);
    float warmth=smooth(-.10f,.06f,altitude)*(1-smooth(.12f,.40f,altitude))*.55f;
    static const float warm[3]={.19f,.15f,.12f};
    sky[0]=.040f+daylight*.090f;sky[1]=.060f+daylight*.086f;sky[2]=.104f+daylight*.092f;sky[3]=1;
    for(int i=0;i<3;++i) sky[i]+=(warm[i]-sky[i])*warmth;
    ground[0]=.038f+daylight*.102f;ground[1]=.038f+daylight*.072f;ground[2]=.044f+daylight*.031f;
    ground[3]=.62f+daylight*.28f;
}
typedef struct {unsigned char kind,lightning;float fair,storm,low,high;unsigned int color;} RacerClimate;
static const RacerClimate climates[8]={
    {3,0,.22f,.10f,0.0f,.95f,0xC8A070},
    {2,0,.40f,1.0f,.25f,1.0f,0xC4CCD8},
    {1,1,.45f,1.0f,.25f,1.0f,0x8C9096},
    {1,0,.50f,.90f,0.0f,.65f,0x8C9096},
    {1,1,.42f,1.0f,.15f,.95f,0x8C9096},
    {3,0,.25f,.15f,.15f,.95f,0xA86E4E},
    {0,0,0.0f,0.0f,0.0f,0.0f,0},
    {1,1,.35f,1.0f,0.0f,.95f,0x8C9096},
};
static const RacerClimate forced_climates[3]={
    {1,1,.50f,1.0f,.60f,1.0f,0x8C9096},{2,0,.50f,1.0f,.60f,1.0f,0xC4CCD8},{3,0,.20f,.10f,.60f,1.0f,0xC8A070}};
enum {WEATHER_OFF,WEATHER_RANDOM,WEATHER_RAIN,WEATHER_SNOW,WEATHER_SANDSTORM,WEATHER_CLIMATE};
typedef struct {unsigned int kind,color;float intensity,cover,wetness,snow,lightning,previous_lightning,wind[2],drift[2],haze;} RacerWeather;
static RacerWeather weather;
static unsigned int weather_seed,weather_planet=0xFFFFFFFFu,weather_mode=0xFFFFFFFFu;
static float weather_age,lightning_wait,lightning_age=99;
static unsigned int weather_hash(unsigned int v) {v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
static float weather_unit(unsigned int v) {return (float)(weather_hash(v)&0xFFFFFFu)*(1.0f/16777216.0f);}
static float wave(float x) {return cosf(x-1.570796327f);}
static float expf_(float x) {
    if(x<-16)return 0;
    float y=1+x*(1.0f/16);
    y*=y;y*=y;y*=y;y*=y;return y;
}
static float approach(float value,float target,float dt,float rise,float fall) {
    float tau=target>value?rise:fall;return value+(target-value)*(dt/(tau+dt));
}
static unsigned int random_weather(unsigned int seed) {
    float draw=weather_unit(seed);
    return draw<.34f ? 0:1+(unsigned int)((draw-.34f)*(3/.6601f));
}
static void update_weather(int new_race,float dt) {
    unsigned int mode=enabled?recomp_get_racer_option(RACER_OPTION_WEATHER):0;
    unsigned int planet=judge?I(judge,0x1AC):0;
    if(planet>7)planet=6;
    int fresh=new_race || mode!=weather_mode || planet!=weather_planet;
    if(fresh) {
        weather_mode=mode;weather_planet=planet;
        weather_seed=weather_hash(race_seed^planet*97u^(judge?I(judge,0x1C0):0)*131u^mode*8191u);
        weather_kind=mode==WEATHER_RANDOM ? random_weather(weather_seed+4):
            mode>=WEATHER_RAIN && mode<=WEATHER_SANDSTORM ? mode-WEATHER_RAIN+1:
            mode==WEATHER_CLIMATE ? climates[planet].kind:0;
        weather_age=0;lightning_wait=4+8*weather_unit(weather_seed+9);lightning_age=99;
    }
    if(!enabled) {zero(&weather,sizeof(weather));return;}
    int climate_only=mode==WEATHER_CLIMATE;
    const RacerClimate *climate=weather_kind && !climate_only &&
        (mode!=WEATHER_RANDOM || climates[planet].kind!=weather_kind) ? &forced_climates[weather_kind-1]:&climates[planet];
    weather_age+=dt;
    float a=weather_age*(6.2831853f/71.0f)+weather_unit(weather_seed)*6.2831853f;
    float b=weather_age*(6.2831853f/29.0f)+weather_unit(weather_seed+1)*6.2831853f;
    float swell=.32f*wave(a)+.18f*wave(b);
    float storminess=climate_only?weather_unit(weather_seed+2)*1.3f-.25f:mode==WEATHER_RANDOM?.4f+.6f*weather_unit(weather_seed+2):1;
    float level=clamp(storminess+swell,0,1);
    float low=mode==WEATHER_RANDOM && climate->low<.3f ? .3f:climate->low;
    level=low+(climate->high-low)*level;
    if(!weather_kind) level=0;
    weather.kind=weather_kind;weather.color=climate->color;
    weather.intensity=fresh?level:approach(weather.intensity,level,dt,3,3);
    float fair=climate->fair*(mode==WEATHER_RANDOM && !weather_kind ? .3f+1.4f*weather_unit(weather_seed+5):1);
    float target_cover=clamp(fair+(climate->storm-fair)*weather.intensity,0,1);
    weather.cover=fresh?target_cover:approach(weather.cover,target_cover,dt,6,6);
    float heading=weather_unit(weather_seed+3)*6.2831853f+.35f*wave(weather_age*(6.2831853f/97.0f));
    float speed=weather.kind==3?120+180*weather.intensity:weather.kind==1?25+40*weather.intensity:weather.kind==2?12+25*weather.intensity:20;
    weather.wind[0]=cosf(heading)*speed;weather.wind[1]=cosf(heading-1.570796327f)*speed;
    for(int i=0;i<2;++i) weather.drift[i]=weather.wind[i]*(weather.kind==3?.15f:.5f)+weather.wind[i]/speed*20;
    float wet_target=weather.kind==1?weather.intensity:0;
    float snow_target=weather.kind==2?.25f+.7f*weather.intensity:0;
    weather.wetness=fresh?wet_target:approach(weather.wetness,wet_target,dt,6,30);
    weather.snow=fresh?snow_target*.8f:approach(weather.snow,snow_target,dt,25,60);
    weather.previous_lightning=fresh?0:weather.lightning;
    lightning_age+=dt;
    if(weather.kind==1 && climate->lightning && weather.intensity>.55f) {
        lightning_wait-=dt;
        if(lightning_wait<=0) {
            lightning_age=0;
            lightning_wait=3+10*weather_unit(weather_seed+(unsigned int)(weather_age*7.0f))*(1.25f-weather.intensity);
        }
    }
    float strike=lightning_age<1?3.5f*expf_(-lightning_age*14):0;
    if(lightning_age>=.12f && lightning_age<1) strike+=2.0f*expf_(-(lightning_age-.12f)*10);
    weather.lightning=clamp(strike,0,4);
    weather.haze=weather.kind==3?1500*weather.intensity:weather.kind==1?50+230*weather.intensity:
        weather.kind==2?70+250*weather.intensity:0;
}
static float weather_sun_share(void) {
    float share=1-.9f*smooth(.55f,1,weather.cover);
    if(weather.kind==3) share*=1-.95f*clamp(weather.intensity,0,1);
    return clamp(share,0,1);
}
int racer_weather_replaces_native(void) {
    return enabled && catalogue_accepted && renderer_ready && race_scene_active() && weather_mode;
}
int racer_weather_view_active(void) {return weather.kind && weather.intensity>.001f;}
static void apply_weather(RT64RasterLightingV2 *snapshot,float altitude) {
    RT64RasterLightingV1 *scene=&snapshot->scene;
    float cover=weather.cover,daylight=smooth(-.08f,.30f,altitude);
    float dim=(1-.6f*cover*cover)*(weather.kind==3?1-.65f*weather.intensity:1);
    float direct=altitude>0?altitude*smooth(0,.16f,altitude):scene->sunDirection[1][3]*scene->sunDirection[1][2];
    float grey=.07f*cover*daylight+(1-dim)*.75f*(direct>0?direct:0);
    for(int i=0;i<2;++i) {scene->sunDirection[i][3]*=dim;scene->previousSunDirection[i][3]*=dim;}
    static const float flash[3]={.25f,.27f,.35f};
    for(int a=0;a<3;++a) {
        scene->skyAmbient[a]+=grey+weather.lightning*flash[a];
        scene->previousSkyAmbient[a]+=grey+weather.previous_lightning*flash[a];
        scene->groundAmbient[a]+=grey*.35f;scene->previousGroundAmbient[a]+=grey*.35f;
    }
    int clear_air=recomp_get_racer_option(RACER_OPTION_REMOVE_FOG)!=0;
    if(weather.haze>0 && (weather.kind==3 || !clear_air)) {
        unsigned int density=(unsigned int)weather.haze;
        if(density>scene->hazeDensity) scene->hazeDensity=density;
        if(weather.kind==3) scene->hazeColor=weather.color;
    }
    snapshot->cloudCover=clamp(cover,0,1);
    snapshot->cloudDrift[0]=clamp(weather.drift[0],-4000,4000);snapshot->cloudDrift[1]=clamp(weather.drift[1],-4000,4000);
    snapshot->weatherKind=weather.kind;snapshot->weatherIntensity=clamp(weather.intensity,0,1);
    snapshot->weatherWind[0]=clamp(weather.wind[0],-4000,4000);snapshot->weatherWind[1]=clamp(weather.wind[1],-4000,4000);
    snapshot->wetness=clamp(weather.wetness,0,1);snapshot->snowCover=clamp(weather.snow,0,1);
    snapshot->lightning=clamp(weather.lightning,0,4);snapshot->weatherColor=weather.color;
}
static float exposure_state[4];
static float outdoor_exposure(float altitude) {
    float daylight=smooth(-.08f,.40f,altitude);
    return 1.45f+(1.0f-1.45f)*daylight;
}
static float adapted_exposure(int view,float altitude,int continuous) {
    float target=outdoor_exposure(altitude);
    float dt=(float)racer_frame_delta_seconds;
    if(!(dt>0))dt=0;
    if(dt>.25f)dt=.25f;
    if(!continuous || !(exposure_state[view]>0))exposure_state[view]=target;
    else exposure_state[view]+=(target-exposure_state[view])*(dt/(.45f+dt));
    return exposure_state[view];
}
static void draw_solar_background(Gfx **gfx,int view,const RT64RasterLightingV1 *scene) {
    if(solar_frames[view]==racer_graphics_frame_number)return;
    solar_frames[view]=racer_graphics_frame_number;
    float near_plane=*(float *)((unsigned char *)&racer_viewports[view]+0x140);
    float far_plane=*(float *)((unsigned char *)&racer_viewports[view]+0x144);
    if(!finite(near_plane) || !finite(far_plane) || near_plane<=0 || far_plane<=near_plane)return;
    float distance=near_plane*16;
    if(distance>far_plane*.5f)distance=far_plane*.5f;
    if(distance<near_plane*2)return;
    racer_reserve_graphics(*gfx,48);
    RacerLoadedMatrix previous;racer_capture_loaded_matrix(&previous);
    if(caster_only)gEXSetRasterCasterOnly((*gfx)++,0);
    gEXPushGeometryMode((*gfx)++);gEXPushOtherMode((*gfx)++);
    gEXPushCombineMode((*gfx)++);gEXPushPrimColor((*gfx)++);
    racer_gbi(gfx,0xE7000000,0);
    racer_gbi(gfx,0xD9000000,0x00200004);
    racer_gbi(gfx,0xE3000A01,0);racer_gbi(gfx,0xE200001C,0x0F0A4000);
    racer_gbi(gfx,0xFC323864u,0xFF73FFFFu);racer_gbi(gfx,0xFA000000,0xFFFFFFFFu);
    static const signed char corners[24][3]={
        {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1},
        {-1,1,-1},{1,1,-1},{1,-1,-1},{-1,-1,-1},
        {-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1},
        {1,1,-1},{-1,1,-1},{-1,1,1},{1,1,1},
        {-1,1,-1},{-1,-1,-1},{-1,-1,1},{-1,1,1},
        {1,-1,-1},{1,1,-1},{1,1,1},{1,-1,1}};
    const short *racer_view_background(int);
    const short *background=racer_view_background(view);
    SolarMesh *mesh=&solar_meshes[racer_framebuffer_set][view];
    zero(mesh,sizeof(*mesh));
    for(int a=0;a<3;++a)mesh->model[a*5]=distance/1000;
    mesh->model[15]=1;
    for(unsigned int i=0;i<24;++i) {
        for(unsigned int a=0;a<3;++a) {
            mesh->vertices[i].position[a]=corners[i][a]*1000;
            unsigned int value=(unsigned int)background[a]+4;
            if(value>255)value=255;
            value>>=3;
            mesh->vertices[i].color[a]=(unsigned char)((value<<3)|(value>>2));
        }
        mesh->vertices[i].color[3]=255;
    }
    unsigned int component=racer_projection_cut?G_EX_COMPONENT_SKIP:G_EX_COMPONENT_INTERPOLATE;
    gEXMatrixGroup((*gfx)++,0x7A000000u+(unsigned int)view*2,
        G_EX_INTERPOLATE_SIMPLE,G_EX_PUSH,0,component,0,component,0,0,component,0,
        G_EX_ORDER_LINEAR,G_EX_EDIT_NONE,G_EX_ASPECT_AUTO,0,0);
    racer_matrix_float(gfx,mesh->model,3);
    racer_gbi(gfx,0x01000000u|(24u<<12)|(24u<<1),(unsigned int)mesh->vertices);
    for(unsigned int face=0;face<6;++face) {
        unsigned int a=face*4;
        racer_gbi(gfx,0x06000000u|(a<<17)|((a+1)<<9)|((a+2)<<1),
            (a<<17)|((a+2)<<9)|((a+3)<<1));
    }
    racer_gbi(gfx,0xD8380002,64);gEXPopMatrixGroup((*gfx)++,0);
    racer_gbi(gfx,0xE7000000,0);
    gEXPopPrimColor((*gfx)++);gEXPopCombineMode((*gfx)++);
    gEXPopOtherMode((*gfx)++);gEXPopGeometryMode((*gfx)++);
    racer_restore_matrix_scope(gfx,&previous);
    if(caster_only)gEXSetRasterCasterOnly((*gfx)++,caster_only);
    gEXSetRasterLighting((*gfx)++,scene);
}

unsigned int racer_lighting_background(unsigned int native_color) {
    if(!enabled || !catalogue_accepted || !renderer_ready || !race_scene_active()) return native_color;
    float sky[4],ground[4];
    float angle=clock_minute*(6.283185307f/1440)-1.570796327f;
    float altitude=cosf(angle-1.570796327f)*.766044443f;
    ambient(sky,ground,altitude);
    float daylight=smooth(-.12f,.30f,altitude),sun_height=smooth(-.05f,.45f,altitude);
    float day=1.03f*(.62f+.38f*sun_height);
    float scale[3];for(int i=0;i<3;++i) scale[i]=sky[i]*.5f+(day-sky[i]*.5f)*daylight;
    return racer_lighting_sky_color(native_color,scale);
}
static unsigned int packed_view_forward(void) {
    const float *m=racer_view_projection;
    float a[3]={m[0],m[4],m[8]},b[3]={m[1],m[5],m[9]},w[3]={m[3],m[7],m[11]};
    float d[3]={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    float side=d[0]*w[0]+d[1]*w[1]+d[2]*w[2];
    float largest=0;
    for(int i=0;i<3;++i) {float v=d[i]<0?-d[i]:d[i];if(v>largest) largest=v;}
    if(!(largest>1e-20f) || side==0) return 0;
    float scale=(side<0?-511.0f:511.0f)/largest;
    unsigned int packed=0x80000000u;
    for(int i=0;i<3;++i) {
        int v=(int)(d[i]*scale+(d[i]*scale<0?-.5f:.5f));
        if(v>511)v=511;if(v<-511)v=-511;
        packed|=((unsigned int)v&0x3FFu)<<(i*10);
    }
    return packed;
}
static unsigned int geometry_frame=0xFFFFFFFFu,geometry_revision;
static const void *geometry_sent;
void racer_lighting_set_view(Gfx **gfx,int view) {
    if(geometry_frame!=racer_graphics_frame_number) {
        geometry_frame=racer_graphics_frame_number;
        const RT64RasterGeometryV1 *catalogue=lighting_resources_kept() && catalogue_accepted && renderer_ready && race_scene_active()?
            racer_lighting_geometry_catalogue():0;
        unsigned int revision=catalogue?catalogue->revision:0;
        if(catalogue!=geometry_sent || revision!=geometry_revision) {
            racer_reserve_graphics(*gfx,1);
            gEXSetRasterGeometry((*gfx)++,catalogue);
            geometry_sent=catalogue;geometry_revision=revision;
        }
    }
    if(view==0 || (unsigned int)view>=4 || !enabled || !catalogue_accepted || !renderer_ready || !race_scene_active()) {
        active_scene=0;racer_shadow_bounds_enabled=0;racer_lighting_restore_view(gfx);return;
    }
    RT64RasterLightingV2 *snapshot=&snapshots[racer_framebuffer_set][view];
    RT64RasterLightingV1 *scene=&snapshot->scene;
    if(snapshot_frames[view]!=racer_graphics_frame_number) {
        zero(snapshot,sizeof(*snapshot));scene->version=RT64_RASTER_LIGHTING_CATALOG_VERSION;
        scene->byteSize=sizeof(*snapshot);scene->sceneId=(unsigned int)view;
        float angle=clock_minute*(6.283185307f/1440)-1.570796327f;
        float previous_angle=previous_clock_minute*(6.283185307f/1440)-1.570796327f;
        sun(scene->sunDirection[0],scene->sunColor[0],0,angle,.65f);
        second_light(scene->sunDirection[1],scene->sunColor[1],angle);
        sun(scene->previousSunDirection[0],scene->previousSunColor[0],0,previous_angle,.65f);
        second_light(scene->previousSunDirection[1],scene->previousSunColor[1],previous_angle);
        ambient(scene->skyAmbient,scene->groundAmbient,scene->sunDirection[0][2]);
        ambient(scene->previousSkyAmbient,scene->previousGroundAmbient,scene->previousSunDirection[0][2]);
        scene->paintRelight=179;
        {
            const short *racer_view_background(int);
            const short *background=racer_view_background(view);
            unsigned int rgb=0;
            for(int a=0;a<3;++a) {int v=background[a];rgb=(rgb<<8)|(unsigned int)(v<0?0:v>255?255:v);}
            scene->hazeColor=rgb?rgb:1;
        }
        unsigned int volumetrics=recomp_get_racer_option(RACER_OPTION_VOLUMETRICS);
        int clear_air=recomp_get_racer_option(RACER_OPTION_REMOVE_FOG)!=0;
        scene->hazeDensity=volumetrics && !clear_air?(unsigned int)(35.0f+45.0f*(1-smooth(.1f,.6f,scene->sunDirection[0][2]))):0;
        snapshot->volumetricQuality=volumetrics?volumetrics+1:1;
        snapshot->viewForward=packed_view_forward();
        snapshot->effectTime=effect_clock;
        snapshot->effectFlags=(enhanced_effects?RT64_RASTER_EFFECTS:0u)|(surface_detail?RT64_RASTER_SURFACE_DETAIL:0u);
        {
            unsigned int flags=RT64_RASTER_SKY_MOON;
            float direction[2][3];int up[2];
            native_sun_directions(direction,up);
            if(racer_native_lens_flares && racer_native_sun_sprites[0]>=0 && up[0]) flags|=RT64_RASTER_SKY_PRODUCER_SUN0;
            if(racer_native_lens_flares && racer_native_sun_sprites[1]>=0 && up[1] && scene->sunDirection[0][2]>0) flags|=RT64_RASTER_SKY_PRODUCER_SUN1;
            snapshot->skyFlags=flags;
            apply_weather(snapshot,scene->sunDirection[0][2]);
        }
        int continuous=!racer_projection_cut && snapshot_frames[view] &&
            snapshot_frames[view]+1==racer_graphics_frame_number;
        for(int a=0;a<3;++a) {
            scene->camera[a]=racer_viewports[view].camera_transform[12+a];
            scene->previousCamera[a]=continuous?previous_camera[view][a]:scene->camera[a];
            previous_camera[view][a]=scene->camera[a];
        }
        float previous_exposure=exposure_state[view];
        scene->skyAmbient[3]=adapted_exposure(view,scene->sunDirection[0][2],continuous);
        scene->previousSkyAmbient[3]=continuous && previous_exposure>0?previous_exposure:scene->skyAmbient[3];
        scene->camera[3]=48;scene->previousCamera[3]=(float)racer_frame_delta_seconds;
        snapshot->volumeAddress=(unsigned int)published_volumes;
        snapshot->volumeCount=published_volumes?published_count:0;
        NearLights near;near.count=0;
        for(unsigned int i=0;i<course_light_count;++i) near_light(&near,i,course_lights[i].position,scene->camera,1800,12);
        prepare_pod_lights(view);
        const unsigned int course_count=near.count<12?near.count:12,limit=32-course_count;
        for(unsigned int i=0;i<course_count;++i) {
            RacerCourseLight *source=&course_lights[near.index[i]];RT64RasterPointLight *light=&scene->points[limit+i];
            float level=near_light_level(&near,i,1800,12);
            for(int a=0;a<3;++a) {light->positionRadius[a]=light->previousPosition[a]=source->position[a];light->color[a]=source->color[a]*level;}
            light->previousPosition[3]=RT64_RASTER_LIGHT_LAMP;
            light->positionRadius[3]=source->radius;light->color[3]=(float)(60+near.index[i]);
        }
        near.count=0;
        for(unsigned int i=0;i<pod_light_count;++i) near_light(&near,i,pod_lights[i].positionRadius,scene->camera,900,limit);
        scene->pointCount=near.count<limit?near.count:limit;
        for(unsigned int i=0;i<scene->pointCount;++i) {
            float level=near_light_level(&near,i,900,limit);
            scene->points[i]=pod_lights[near.index[i]];
            for(int a=0;a<3;++a) scene->points[i].color[a]*=level;
        }
        for(unsigned int i=0;i<course_count;++i) scene->points[scene->pointCount++]=scene->points[limit+i];
        snapshot_frames[view]=racer_graphics_frame_number;
    }
    active_scene=scene;
    racer_shadow_bounds_enabled=scene->sunDirection[0][3]>0 || scene->sunDirection[1][3]>0 ||
        scene->previousSunDirection[0][3]>0 || scene->previousSunDirection[1][3]>0;
    for(int a=0;a<3;++a) racer_shadow_camera[a]=scene->camera[a];
    {
        extern float racer_shadow_axes[2][2][3],racer_shadow_light[3],racer_shadow_light_change,racer_shadow_floor;
        extern int racer_shadow_axes_valid,racer_shadow_volume_ready;
        unsigned int light=scene->sunDirection[0][3]>0 || scene->previousSunDirection[0][3]>0 ? 0:1;
        racer_shadow_axes_valid=1;racer_shadow_volume_ready=0;racer_shadow_light_change=0;
        if(racer_lighting_geometry_floor(&racer_shadow_floor)) racer_shadow_floor-=500.0f;
        else racer_shadow_floor=-1e20f;
        for(int k=0;k<2;++k) {
            const float *d=k?scene->previousSunDirection[light]:scene->sunDirection[light];
            float vector[3]={d[0],d[1],d[2]};
            float length=func_800153C0(vector);
            if(!(length>1e-6f) || d[2]/length<=-.999f) {racer_shadow_axes_valid=0;break;}
            float x=d[0]/length,y=d[1]/length,z=d[2]/length,basis=-1.0f/(1.0f+z),cross=x*y*basis;
            float *right=racer_shadow_axes[k][0],*up=racer_shadow_axes[k][1];
            right[0]=1.0f+x*x*basis;right[1]=cross;right[2]=-x;
            up[0]=cross;up[1]=1.0f+y*y*basis;up[2]=-y;
            float light_now[3]={x,y,z};
            for(int a=0;a<3;++a) {
                if(!k) racer_shadow_light[a]=light_now[a];
                else {float change=light_now[a]-racer_shadow_light[a];racer_shadow_light_change+=change*change;}
            }
        }
        racer_shadow_light_change=__builtin_sqrtf(racer_shadow_light_change);
    }
    racer_lighting_restore_view(gfx);
    draw_solar_background(gfx,view,scene);
}
