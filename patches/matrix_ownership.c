#include "graphics.h"
#include "fatal.h"

extern void *racer_packed_model_matrix,*racer_packed_mvp_matrix;
extern Gfx *racer_draw_cursor;
u32 racer_transform_owner(void);
u32 racer_parent_transform_owner(void);

#define MATRIX_OWNERS 4096u
static struct {void *model,*mvp;u32 owner;} owners[MATRIX_OWNERS];
static void *loaded_model,*loaded_mvp;
static u32 loaded_owner;
void racer_forget_loaded_matrix(void) {loaded_model=loaded_mvp=0;loaded_owner=G_EX_ID_AUTO;}
void racer_begin_matrix_ownership(void) {
    racer_forget_loaded_matrix();
    for(u32 i=0;i<MATRIX_OWNERS;++i) owners[i].model=0;
}
static u32 bucket(void *model,void *mvp) {
    return (((u32)model>>6)^(((u32)mvp>>6)*16777619u))&(MATRIX_OWNERS-1);
}
static void remember(void *model,void *mvp,u32 owner) {
    u32 slot=bucket(model,mvp);
    for(u32 i=0;i<MATRIX_OWNERS;++i,slot=(slot+1)&(MATRIX_OWNERS-1)) {
        if(!owners[slot].model || (owners[slot].model==model && owners[slot].mvp==mvp)) {
            owners[slot].model=model;owners[slot].mvp=mvp;owners[slot].owner=owner;return;
        }
    }
    racer_fatal("Model matrix ownership registry exhausted.");
}
static u32 owner_of(void *model,void *mvp) {
    u32 slot=bucket(model,mvp);
    for(u32 i=0;i<MATRIX_OWNERS;++i,slot=(slot+1)&(MATRIX_OWNERS-1)) {
        if(!owners[slot].model) return G_EX_ID_AUTO;
        if(owners[slot].model==model && owners[slot].mvp==mvp) return owners[slot].owner;
    }
    return G_EX_ID_AUTO;
}
static void append_pair(Gfx **gfx,void *model,void *mvp,u32 owner) {
    racer_tag_model(gfx,owner);
    racer_gbi(gfx,0xDA380003,(u32)model);
    racer_gbi(gfx,0xDC38000E,(u32)mvp);
    racer_gbi(gfx,0xDB0C0000,0x00010000);
}
static void begin_pair(u32 owner) {racer_tag_model(&racer_draw_cursor,owner);loaded_owner=owner;}
static void end_pair(void) {
    loaded_model=(void *)racer_draw_cursor[-3].values.word1;
    loaded_mvp=(void *)racer_draw_cursor[-2].values.word1;
}
void racer_restore_loaded_matrix(Gfx **gfx) {
    if(loaded_model && loaded_mvp) append_pair(gfx,loaded_model,loaded_mvp,loaded_owner);
}
void racer_capture_loaded_matrix(RacerLoadedMatrix *state) {
    state->model=loaded_model;state->mvp=loaded_mvp;state->owner=loaded_owner;
}
void racer_restore_matrix_scope(Gfx **gfx,const RacerLoadedMatrix *state) {
    loaded_model=state->model;loaded_mvp=state->mvp;loaded_owner=state->owner;
    racer_restore_loaded_matrix(gfx);
}

void racer_reload_current_matrix_group(void) {
    racer_restore_loaded_matrix(&racer_draw_cursor);
}

void racer_native_pack_matrices(void);
void racer_native_load_matrices(void);
void racer_native_load_mesh_matrices(unsigned char *mesh);
void racer_native_restore_matrices(void);
void racer_native_load_parent_matrices(void);

RECOMP_PATCH void func_80034948(void) {
    racer_native_pack_matrices();
    remember(racer_packed_model_matrix,racer_packed_mvp_matrix,racer_transform_owner());
}

RECOMP_PATCH void func_80034DA8(void) {
    begin_pair(racer_transform_owner());
    racer_native_load_matrices();
    end_pair();
}

RECOMP_PATCH void func_8003527C(unsigned char *mesh) {
    begin_pair(owner_of(*(void **)(mesh+0x34),*(void **)(mesh+0x38)));
    racer_native_load_mesh_matrices(mesh);
    end_pair();
}

RECOMP_PATCH void func_800352E4(void) {
    begin_pair(owner_of(racer_packed_model_matrix,racer_packed_mvp_matrix));
    racer_native_restore_matrices();
    end_pair();
}

RECOMP_PATCH void func_80034E20(void) {
    begin_pair(racer_parent_transform_owner());
    racer_native_load_parent_matrices();
    end_pair();
}
