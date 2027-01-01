#include "graphics.h"
#include "fatal.h"
#include "mod_api.h"
#include "ui_geometry.h"
#include "lighting.h"
#include "hooks.h"
#include "model_detail.h"

typedef struct RacerNode {
    u32 type, flags04, flags08;
    unsigned short flags0C;
    short material_flags;
    void *material;
    int child_count;
    struct RacerNode **children;
    union { int selected_child; float transform[12]; } data;
} RacerNode;
_Static_assert(__builtin_offsetof(RacerNode, data) == 0x1C, "Racer node payload");

extern Gfx *racer_draw_cursor;
extern volatile int racer_software_render, racer_matrix_dirty;
extern volatile int racer_matrix_load_pending;
extern volatile u32 racer_geometry_override;
void func_80035598(u32);
void func_800374C4(RacerNode *);
void racer_release_menu_composition(unsigned int);
int racer_menu_icon_index(void *);
int racer_selection_hides_model(const void *);
const float *racer_menu_icon_projection(void);
const float *racer_menu_subject_projection(const void *);
void racer_begin_menu_icon_projection(int);
void racer_begin_menu_subject_projection(void);
void racer_end_menu_icon_projection(void);
extern float racer_model_camera_origin[3];
extern int racer_camera_relative_models;
extern int racer_menu_scoped_models;

#define ID_CACHE_SIZE 65536u
static struct { u32 parent, node, id, frame; } node_ids[ID_CACHE_SIZE];
static u32 next_node_id = 0x20000000u, node_id_count, parent_id, active_transform_id, active_parent_transform_id, active_mesh_id, active_batch_id;
#define LOD_CHILD_KEY 0xF000FFFFu
#define LOD_INDEX_KEY 0xF0000000u
#define LOD_BATCH_KEY 0xF1000000u
#define LOD_SAVED 16u
#define LOD_SELECTORS 256u
static int lod_scope, lod_switched;
#define DRAWING_STACK 96u
static struct {const RacerNode *node;u32 parent,transform,parent_transform;unsigned char flags;} drawing_stack[DRAWING_STACK];
static u32 drawing_depth, menu_depth;
static u32 lod_scope_transform, lod_saved_depth;
static RacerNode *active_mesh_node;
static struct { int scope, switched; u32 transform; } lod_saved[LOD_SAVED];
static struct { u32 id, frame; int selected; } lod_selections[LOD_SELECTORS];
static int in_lod_scope(u32 transform) {return lod_scope && transform == lod_scope_transform;}
static int lod_selection_changed(u32 id, int selected) {
    u32 frame = racer_graphics_frame_number, slot = (id * 2654435761u) >> 24;
    for (u32 probes = 0; probes < LOD_SELECTORS; ++probes, slot = (slot + 1) & (LOD_SELECTORS - 1)) {
        if (lod_selections[slot].id == id) {
            int changed = lod_selections[slot].frame + 1 == frame && lod_selections[slot].selected != selected;
            if (lod_selections[slot].frame != frame) {lod_selections[slot].frame = frame;lod_selections[slot].selected = selected;}
            return changed;
        }
        if (!lod_selections[slot].id || lod_selections[slot].frame + 1 < frame) {
            lod_selections[slot].id = id;lod_selections[slot].frame = frame;lod_selections[slot].selected = selected;
            return 0;
        }
    }
    return 1;
}
#define LOD_NATIVE_DISTANCE 10.0f
#define LOD_LENS 1.3f
#define LOD_KEEP .08f
#define LOD_MIRROR_IMAGE 2
#define LOD_MIRROR_DISTANCE 5.0f
#define MIRROR_IMAGE_BEHIND 100.0f
extern const RacerNode racer_mirrored_pods;
int racer_drawing_mirror_image;
extern float racer_model_stack[33][12];
extern int racer_model_stack_index;
float racer_font_resolution_scale(void);
static float level_distance(const RacerNode *node) {
    if(!drawing_depth || racer_menu_scoped_models || !racer_lighting_race_view_active() || (u32)racer_model_stack_index>=33) return LOD_NATIVE_DISTANCE;
    const float *limit=node->data.transform;
    RacerSight at=racer_sight(racer_model_stack[racer_model_stack_index]+9);
    if(!(at.distance>0)) return LOD_NATIVE_DISTANCE;
    float distance=at.distance*LOD_LENS/(at.lens*racer_font_resolution_scale());
    if(limit[2]>=1000) distance*=100;
    if(racer_drawing_mirror_image) {
        distance*=LOD_MIRROR_DISTANCE;
        if(distance<limit[LOD_MIRROR_IMAGE]) return limit[LOD_MIRROR_IMAGE];
    }
    if(!(distance>LOD_NATIVE_DISTANCE)) return LOD_NATIVE_DISTANCE;
    u32 frame=racer_graphics_frame_number,slot=(parent_id*2654435761u)>>24;
    for(u32 probes=0;probes<LOD_SELECTORS && lod_selections[slot].id;++probes,slot=(slot+1)&(LOD_SELECTORS-1)) {
        if(lod_selections[slot].id!=parent_id) continue;
        int last=lod_selections[slot].selected;
        if(lod_selections[slot].frame+1!=frame || last<0 || last>=7) break;
        if(distance>=limit[last]*(1-LOD_KEEP) && distance<limit[last+1]*(1+LOD_KEEP)) {
            if(distance<limit[last]) distance=limit[last];
            if(distance>=limit[last+1]) distance=limit[last+1]*.999f;
        }
        break;
    }
    return distance;
}
void racer_model_distance(RacerRegisters *h) {HOOK_FLOAT(h,14)=level_distance((const RacerNode *)h->r[REG_A0]);}

void racer_reload_current_matrix_group(void);
void racer_forget_loaded_matrix(void);
static const u32 identity_fixed[16] __attribute__((aligned(8)))={
    0x00010000,0,1,0,0,0x00010000,0,1,0,0,0,0,0,0,0,0
};
static struct {u32 node,threshold,frame;} reset_nodes[256];
static unsigned int reset_node_count;
static int transform_frame_recording;

static void prune_reset_nodes(u32 frame) {
    for(u32 i=0;i<reset_node_count;) {
        if(frame-reset_nodes[i].frame>1) reset_nodes[i]=reset_nodes[--reset_node_count];
        else ++i;
    }
}
void racer_finish_transform_frame(void) {transform_frame_recording=0;}

static void erase_node_id(u32 hole) {
    u32 scan=(hole+1)&(ID_CACHE_SIZE-1);
    for(u32 n=0;n<ID_CACHE_SIZE-1 && node_ids[scan].id;++n,scan=(scan+1)&(ID_CACHE_SIZE-1)) {
        u32 home=((node_ids[scan].parent*16777619u)^(node_ids[scan].node>>3))&(ID_CACHE_SIZE-1);
        if(((scan-home)&(ID_CACHE_SIZE-1))>=((scan-hole)&(ID_CACHE_SIZE-1))) {
            node_ids[hole]=node_ids[scan];hole=scan;
        }
    }
    node_ids[hole].id=0;--node_id_count;
}

RECOMP_EXPORT int racer_reset_node_interpolation(RacerNode *node) {
    if(!node) return 0;
    u32 frame=racer_graphics_frame_number+(transform_frame_recording?0:1);
    prune_reset_nodes(frame);
    u32 count=0,slot=reset_node_count;
    for(u32 i=0;i<reset_node_count;++i) {
        if(reset_nodes[i].frame==frame) ++count;
        if(reset_nodes[i].node==(u32)node) {
            if(reset_nodes[i].frame==frame) return 1;
            slot=i;
        }
    }
    if(count==128 || slot==256) return 0;
    racer_reset_lighting_node(node);
    if(slot==reset_node_count) ++reset_node_count;
    reset_nodes[slot].node=(u32)node;
    reset_nodes[slot].threshold=next_node_id;
    reset_nodes[slot].frame=frame;
    return 1;
}

void racer_native_release_model_references(u32 first_free);
RECOMP_PATCH void racer_release_model_references(u32 first_free) {
    racer_release_menu_composition(first_free);
    racer_retire_lighting_references(first_free);
    racer_retire_smooth_models(first_free);
    racer_native_release_model_references(first_free);
    for (u32 i = 0; i < ID_CACHE_SIZE;) {
        if (node_ids[i].id && node_ids[i].node >= first_free && node_ids[i].node < RACER_BASE_RDRAM_END)
            erase_node_id(i);
        else ++i;
    }
    racer_retire_node_extensions(first_free);
    racer_retire_ui_references(first_free);
}

void racer_begin_transform_frame(void) {
    transform_frame_recording=1;
    prune_reset_nodes(racer_graphics_frame_number);
    if (node_id_count > ID_CACHE_SIZE / 2) {
        static u32 prune_cursor;
        const u32 budget=node_id_count > ID_CACHE_SIZE * 7 / 8 ? ID_CACHE_SIZE : 4096u;
        for(u32 visited=0;visited<budget;++visited) {
            const u32 i=prune_cursor;
            if(node_ids[i].id && node_ids[i].frame!=racer_graphics_frame_number &&
                node_ids[i].frame+1!=racer_graphics_frame_number) {
                erase_node_id(i);
                continue;
            }
            prune_cursor=(prune_cursor+1)&(ID_CACHE_SIZE-1);
        }
    }
    parent_id = 0;
    active_transform_id = active_parent_transform_id = active_mesh_id = active_batch_id = 0;
    lod_scope = lod_switched = 0;lod_saved_depth = 0;active_mesh_node = 0;
    drawing_depth = menu_depth = 0;racer_drawing_mirror_image = 0;
}

void racer_set_transform_view(int index) {
    parent_id=active_transform_id=active_parent_transform_id=0x10000000u+index;
    active_mesh_id=active_batch_id=0;racer_forget_loaded_matrix();
}
u32 racer_transform_owner(void) {return active_transform_id;}
u32 racer_parent_transform_owner(void) {return active_parent_transform_id;}

static u32 instance_id(u32 parent, u32 node) {
    u32 bucket = ((parent * 16777619u) ^ (node >> 3)) & (ID_CACHE_SIZE - 1);
    for (u32 probes = 0; probes < ID_CACHE_SIZE; ++probes) {
        if (!node_ids[bucket].id) {
            if (next_node_id >= 0x80000000u) racer_fatal("Model interpolation IDs exhausted.");
            node_ids[bucket].parent = parent;
            node_ids[bucket].node = node;
            node_ids[bucket].id = next_node_id++;
            node_ids[bucket].frame = racer_graphics_frame_number;
            ++node_id_count;
            return node_ids[bucket].id;
        }
        if (node_ids[bucket].parent == parent && node_ids[bucket].node == node) {
            node_ids[bucket].frame = racer_graphics_frame_number;
            for(unsigned int i=0;i<reset_node_count;++i)
                if(reset_nodes[i].node==node && node_ids[bucket].id<reset_nodes[i].threshold) {
                    if(next_node_id>=0x80000000u) racer_fatal("Model interpolation IDs exhausted.");
                    node_ids[bucket].id=next_node_id++;break;
                }
            return node_ids[bucket].id;
        }
        bucket = (bucket + 1) & (ID_CACHE_SIZE - 1);
    }
    racer_fatal("Model interpolation history table exhausted.");
}

static void tag_model(Gfx **gfx, u32 id, unsigned int push) __attribute__((noinline));
static void tag_model(Gfx **gfx, u32 id, unsigned int push) {
    u32 geometry=active_batch_id?active_batch_id:active_mesh_id;
    const int level=in_lod_scope(id);
    if(geometry && id!=G_EX_ID_AUTO && id!=G_EX_ID_IGNORE)
        id=instance_id(geometry,id);
    unsigned int component = racer_projection_cut ? G_EX_COMPONENT_SKIP : G_EX_COMPONENT_INTERPOLATE;
    unsigned int stream = level && lod_switched ? G_EX_COMPONENT_SKIP : component;
    gEXMatrixGroup((*gfx)++, id, G_EX_INTERPOLATE_SIMPLE, push, 0,
        component, component, component, component, component,
        stream, component, G_EX_ORDER_LINEAR, G_EX_EDIT_NONE,
        G_EX_ASPECT_AUTO, stream, G_EX_COMPONENT_AUTO);
}
void racer_tag_model(Gfx **gfx, u32 id) {tag_model(gfx,id,G_EX_NOPUSH);}

u32 racer_begin_mesh_batch(const void *batch) {
    racer_lighting_material(batch);
    u32 key=(u32)batch;
    RacerNode *mesh=active_mesh_node;
    if(in_lod_scope(active_transform_id) && mesh && mesh->child_count>0 && mesh->child_count<=8192)
        for(int i=0;i<mesh->child_count;++i)
            if((const void *)mesh->children[i]==batch) {key=LOD_BATCH_KEY|(u32)i;break;}
    active_batch_id=instance_id(active_mesh_id,key);
    if(racer_software_render) racer_reload_current_matrix_group();
    else {
        racer_tag_model(&racer_draw_cursor,active_transform_id);
        racer_gbi(&racer_draw_cursor,0xDA380001u,(u32)identity_fixed);
    }
    racer_gbi(&racer_draw_cursor,0xE7000000u,0);
    return racer_geometry_override;
}

#define NODE_DRAWN_MENU 1
#define NODE_LIGHTING 2
#define NODE_GROUP 4
#define NODE_LEVEL 8
#define NODE_MIRROR_IMAGE 16

static u32 node_identity(RacerNode *node, u32 type, unsigned char *flags) {
    const RacerNode *parent = drawing_depth ? drawing_stack[drawing_depth - 1].node : 0;
    u32 key = (u32)node;
    int joint = type == 0xD064 || type == 0xD065 || type == 0xD066, index = -1;
    if (parent && parent->child_count > 0 && parent->child_count <= 1024 &&
        (parent->type == 0x5066 || in_lod_scope(active_transform_id)))
        for (int i = 0; i < parent->child_count; ++i)
            if (parent->children[i] == node) {index = i;break;}
    if (parent && parent->type == 0x5066 && index >= 0) {
        if (lod_saved_depth >= LOD_SAVED) racer_fatal("Model LOD selectors nested too deeply.");
        lod_saved[lod_saved_depth].scope = lod_scope;
        lod_saved[lod_saved_depth].switched = lod_switched;
        lod_saved[lod_saved_depth++].transform = lod_scope_transform;
        lod_switched = lod_selection_changed(parent_id, index);
        lod_scope = 1;
        lod_scope_transform = active_transform_id;
        *flags |= NODE_LEVEL;
        if (!joint) key = LOD_CHILD_KEY;
    } else if (in_lod_scope(active_transform_id) && !joint && index >= 0) key = LOD_INDEX_KEY | (u32)index;
    return instance_id(parent_id, key);
}

static struct {
    float projection[16], origin[3];
    int relative;
    RacerLoadedMatrix matrix;
} menu_world[2];
static int begin_menu_model(RacerNode *node, u32 type) {
    int index=type==0xD065 ? racer_menu_icon_index(node):-1;
    const float *projection=index>=0 ? racer_menu_icon_projection():racer_menu_subject_projection(node);
    if(!projection) return 0;
    if(menu_depth>=2) racer_fatal("Menu preview models nested too deeply.");
    racer_capture_loaded_matrix(&menu_world[menu_depth].matrix);
    menu_world[menu_depth].relative=racer_camera_relative_models;
    for(int i=0;i<16;++i) {menu_world[menu_depth].projection[i]=racer_view_projection[i];racer_view_projection[i]=projection[i];}
    for(int i=0;i<3;++i) {menu_world[menu_depth].origin[i]=racer_model_camera_origin[i];if(index>=0)racer_model_camera_origin[i]=0;}
    ++menu_depth;
    if(index>=0) {racer_camera_relative_models=1;racer_begin_menu_icon_projection(index);}
    else racer_begin_menu_subject_projection();
    return 1;
}
static void end_menu_model(void) {
    --menu_depth;
    for(int i=0;i<16;++i) racer_view_projection[i]=menu_world[menu_depth].projection[i];
    for(int i=0;i<3;++i) racer_model_camera_origin[i]=menu_world[menu_depth].origin[i];
    racer_camera_relative_models=menu_world[menu_depth].relative;
    racer_end_menu_icon_projection();
    racer_restore_matrix_scope(&racer_draw_cursor,&menu_world[menu_depth].matrix);
}

int racer_draw_node_begin(RacerRegisters *h) {
    RacerNode *node=(RacerNode *)h->r[REG_S3];
    if(racer_selection_hides_model(node)) return 1;
    if(racer_drawing_mirror_image && drawing_stack[drawing_depth-1].node==&racer_mirrored_pods && racer_sight(node->data.transform+9).ahead<-MIRROR_IMAGE_BEHIND) return 1;
    int lighting=racer_lighting_begin_node(node);
    if(drawing_depth>=DRAWING_STACK) racer_fatal("Model hierarchy nested too deeply.");
    u32 type=node->type;
    unsigned char flags=lighting ? NODE_LIGHTING:0;
    u32 id=node_identity(node,type,&flags);
    if(racer_menu_scoped_models && begin_menu_model(node,type)) flags|=NODE_DRAWN_MENU;
    if(node==&racer_mirrored_pods) {flags|=NODE_MIRROR_IMAGE;racer_drawing_mirror_image=1;}
    drawing_stack[drawing_depth].node=node;
    drawing_stack[drawing_depth].parent=parent_id;
    drawing_stack[drawing_depth].transform=active_transform_id;
    drawing_stack[drawing_depth].parent_transform=active_parent_transform_id;
    parent_id=id;
    if(type==0xD064 || type==0xD065 || type==0xD066) {
        if(!racer_software_render) {
            flags|=NODE_GROUP;
            racer_forget_loaded_matrix();tag_model(&racer_draw_cursor,id,G_EX_PUSH);
        }
        active_parent_transform_id=active_transform_id;
        active_transform_id=id;
    }
    drawing_stack[drawing_depth++].flags=flags;
    return 0;
}

void racer_draw_node_end(u32 material) {
    unsigned char flags=drawing_stack[--drawing_depth].flags;
    if(flags&NODE_GROUP) gEXPopMatrixGroup(racer_draw_cursor++,0);
    if(flags&NODE_MIRROR_IMAGE) {racer_drawing_mirror_image=0;racer_lighting_caster_only(0);}
    if(flags&NODE_LEVEL) {
        --lod_saved_depth;
        lod_scope=lod_saved[lod_saved_depth].scope;
        lod_switched=lod_saved[lod_saved_depth].switched;
        lod_scope_transform=lod_saved[lod_saved_depth].transform;
    }
    parent_id=drawing_stack[drawing_depth].parent;
    active_transform_id=drawing_stack[drawing_depth].transform;
    active_parent_transform_id=drawing_stack[drawing_depth].parent_transform;
    func_80035598(material);
    if(flags&NODE_DRAWN_MENU) end_menu_model();
    if(flags&NODE_LIGHTING) racer_lighting_end_node();
}

void racer_draw_mesh(RacerNode *node) {
    int software=racer_software_render;
    u32 previous_mesh=active_mesh_id,previous_batch=active_batch_id;
    racer_lighting_caster_only(0);
    active_mesh_id=parent_id;
    active_batch_id=0;
    active_mesh_node=node;
    if(!software) {
        racer_forget_loaded_matrix();
        tag_model(&racer_draw_cursor,active_transform_id,G_EX_PUSH);
        racer_gbi(&racer_draw_cursor,0xDA380001u,(u32)identity_fixed);
    } else if(!racer_matrix_dirty && !racer_matrix_load_pending) racer_reload_current_matrix_group();
    racer_select_model_detail((void *const *)node->children,node->child_count);
    func_800374C4(node);
    racer_restore_model_detail();
    racer_lighting_material(0);
    racer_lighting_caster_only(0);
    if(!software) gEXPopMatrixGroup(racer_draw_cursor++,0);
    active_mesh_node=0;
    active_mesh_id=previous_mesh;
    active_batch_id=previous_batch;
}
