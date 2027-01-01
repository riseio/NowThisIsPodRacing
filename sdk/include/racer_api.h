#pragma once
#include "modding.h"

#define RACER_API_VERSION 3u
#define RACER_CALLBACK(event) RECOMP_CALLBACK("*", event)
#define RACER_HOOK(symbol) RECOMP_HOOK(#symbol)
#define RACER_HOOK_RETURN(symbol) RECOMP_HOOK_RETURN(#symbol)

typedef unsigned int RacerExtension;
typedef struct RacerNode RacerNode;
typedef struct {
    unsigned int frame;
    int width, height, players;
} RacerFrameInfo;

typedef struct {
    int id,models[4];
    const char *first_name,*last_name;
    float model_scale,camera_distance;
    unsigned int flags;
    int auxiliary_models[3];
} RacerPilotInfo;
typedef struct {
    float traction,turn_response,max_turn_rate,acceleration,max_speed;
    float air_brake,coasting_deceleration,boost_thrust,heat_rate,cooling_rate;
    float hover_height,repair_rate,collision_mass,damage_multiplier,pod_size;
} RacerPilotSpecifications;

#define RACER_MODEL_PICTURE_SIZE 64
typedef struct {
    const unsigned char *pixels;
    const unsigned short *palette;
} RacerModelPicture;
typedef struct {
    short x,y,z;
    unsigned short flag;
    short s,t;
    signed char normal[3];
    unsigned char alpha;
} RacerModelVertex;
typedef struct {
    short picture;
    unsigned short flags;
    unsigned char colour[4];
    unsigned short vertex_count,triangle_count;
    const RacerModelVertex *vertices;
    const unsigned short (*triangles)[3];
} RacerModelMesh;
#define RACER_MESH_BOTH_SIDES 1u
typedef struct {
    unsigned char model;
    unsigned char part;
    unsigned char levels;
    unsigned char mesh_count;
    const RacerModelMesh *meshes;
} RacerModelPiece;
#define RACER_CLOSEST_PART(n) (0x80+(n))
typedef struct {
    unsigned char model,part,reserved[2];
    float position[3];
} RacerModelJoint;
typedef struct RacerPodModel {
    const RacerModelPicture *pictures;
    const RacerModelPiece *pieces;
    const RacerModelJoint *joints;
    unsigned short picture_count,piece_count,joint_count,reserved;
} RacerPodModel;
typedef struct {
    float cockpit[3];
    float engine[3];
    float view[3];
    float cable_cockpit[3];
    float cable_engine[3];
    float binder[3];
    float exhaust[3];
} RacerPodAttachments;

typedef struct {
    float minimum[3],maximum[3],feather;
} RacerLightingVolume;
typedef struct {
    float position[3],radius,color[3];
} RacerCourseLight;

#ifdef RACER_API_IMPLEMENTATION
#define RACER_IMPORT RECOMP_EXPORT
#define RACER_BODY(...) ;
#else
#define RACER_IMPORT EXTERNC __attribute__((section(".recomp_import.*"), noinline, weak, used))
#define RACER_BODY(...) { return (__VA_ARGS__); }
#endif

RACER_IMPORT unsigned int racer_get_api_version(void) RACER_BODY(0)
RACER_IMPORT int racer_add_course_light_volume(unsigned int source,const RacerLightingVolume *volume) RACER_BODY((void)source,(void)volume,-1)
RACER_IMPORT int racer_add_course_light(unsigned int source,const RacerCourseLight *light) RACER_BODY((void)source,(void)light,-1)
RACER_IMPORT unsigned int racer_is_modern_lighting_enabled(void) RACER_BODY(0)
RACER_IMPORT void racer_get_frame_info(RacerFrameInfo *out) RACER_BODY((void)out)
RACER_IMPORT RacerExtension racer_register_node_extension(unsigned int size) RACER_BODY((void)size, 0)
RACER_IMPORT void *racer_get_node_extension(RacerExtension extension, RacerNode *node) RACER_BODY((void)extension, (void)node, (void *)0)
RACER_IMPORT void racer_release_node_extension(RacerExtension extension, RacerNode *node) RACER_BODY((void)extension, (void)node)
RACER_IMPORT unsigned int racer_get_pilot_count(void) RACER_BODY(0)
RACER_IMPORT RacerPilotInfo *racer_get_pilot_info(unsigned int pilot) RACER_BODY((void)pilot, (RacerPilotInfo *)0)
RACER_IMPORT RacerPilotSpecifications *racer_get_pilot_specifications(unsigned int pilot) RACER_BODY((void)pilot, (RacerPilotSpecifications *)0)
#define RACER_PILOT_NAME_BYTES 255u
RACER_IMPORT int racer_clone_pilot(unsigned int slot,unsigned int source,const char *first,
    const char *last,const RacerPilotSpecifications *specifications) RACER_BODY((void)slot,(void)source,(void)first,(void)last,(void)specifications,0)
RACER_IMPORT int racer_register_pilot(unsigned int source,const char *first,const char *last,
    const RacerPilotSpecifications *specifications) RACER_BODY((void)source,(void)first,(void)last,(void)specifications,-1)
RACER_IMPORT int racer_register_pilot_key(const char *identity,unsigned int source,const char *first,const char *last,
    const RacerPilotSpecifications *specifications) RACER_BODY((void)identity,(void)source,(void)first,(void)last,(void)specifications,-1)
RACER_IMPORT int racer_set_pilot_model(unsigned int pilot,const RacerPodModel *model,
    const RacerPodAttachments *attachments) RACER_BODY((void)pilot,(void)model,(void)attachments,0)
RACER_IMPORT int racer_get_catalog_pilot(unsigned int resident) RACER_BODY((void)resident,-1)
RACER_IMPORT int racer_get_pilot_key(unsigned int pilot,unsigned int *key) RACER_BODY((void)pilot,(void)key,0)
RACER_IMPORT int racer_find_pilot_key(const unsigned int *key) RACER_BODY((void)key,-1)
RACER_IMPORT int racer_reset_node_interpolation(RacerNode *root) RACER_BODY((void)root,0)
RACER_IMPORT int racer_register_track_variant(const char *name,unsigned int source,
    unsigned int laps,unsigned int mirror) RACER_BODY((void)name,(void)source,(void)laps,(void)mirror,-1)
