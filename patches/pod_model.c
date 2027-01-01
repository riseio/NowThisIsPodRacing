#include "graphics.h"
#include "roster.h"
#include "mod_api.h"
#include "pod_model.h"

void *recomp_alloc(unsigned int size);
void recomp_free(void *memory);
unsigned int func_8002FAFC(void);
void func_8002FAC4(unsigned int);
unsigned int func_8002FC58(void);
extern unsigned int racer_model_arena_exhausted;

#define U(p,o) (*(u32 *)((unsigned char *)(p)+(o)))
#define H(p,o) (*(unsigned short *)((unsigned char *)(p)+(o)))
#define B(p,o) (*((unsigned char *)(p)+(o)))
#define F(p,o) (*(float *)((unsigned char *)(p)+(o)))

enum {NODE_MESHES=0x3064,NODE_GROUP=0x5064,NODE_CHOICE=0x5065,NODE_LEVELS=0x5066,NODE_JOINT=0xD064,NODE_TURNED=0xD065,NODE_FACING=0xD066};
enum {NODE_COUNT=0x14,NODE_CHILDREN=0x18,NODE_PLACE=0x40,NODE_SIZE=0x20,NODE_MESH_SIZE=0x3C};
enum {MESH_SIZE=0x40,MATERIAL_SIZE=0x10,LOOK_SIZE=0x34,IMAGE_SIZE=0x40,TILE_SIZE=0x10};
#define MATERIAL_BYTES ((MATERIAL_SIZE+LOOK_SIZE+IMAGE_SIZE+TILE_SIZE+15u)&~15u)
#define KIND_POD 0x506F6464u
#define KIND_CLOSEST 0x4D416C74u
#define CLOSEST_LIST 0x416C744Eu

#define PODS 128u
#define ROM_MODELS 0x4000
#define DEPTH 40
#define MAX_PIECES 128u
#define MAX_MESHES 64u
#define MAX_PICTURES 64u
#define MAX_POINTS 1024u
#define MAX_CHILDREN 31u
#define GROUP_BYTES (16+(MAX_CHILDREN+1)*4+NODE_SIZE)

typedef struct {u32 list,points,point_count;float box[6];} Shape;
typedef struct {
    const RacerPodModel *model;
    Shape *shapes;
    int rom[4];
    u32 memory,size;
} Pod;
static Pod pods[PODS];
static u32 pod_count;

int racer_rom_model(int number) {
    u32 pod=(u32)(number-ROM_MODELS)>>2;
    return number>=ROM_MODELS && pod<pod_count ? pods[pod].rom[number&3]:number;
}
int racer_pod_model_memory(u32 address,u32 size) {
    for(u32 i=0;i<pod_count;++i)
        if(address>=pods[i].memory && address-pods[i].memory<pods[i].size && size<=pods[i].size-(address-pods[i].memory)) return 1;
    return 0;
}

static void write_list(const RacerModelMesh *mesh,RacerModelVertex *points,u32 *command,u32 *point_count,u32 *command_count) {
    u32 loaded=0,commands=1,done=0;
    while(done<mesh->triangle_count) {
        unsigned short slot[32];
        u32 used=0,end=done;
        for(;end<mesh->triangle_count;++end) {
            unsigned short fresh[3];u32 added=0;
            for(int k=0;k<3;++k) {
                unsigned short v=mesh->triangles[end][k];int known=0;
                for(u32 i=0;i<used && !known;++i) known=slot[i]==v;
                for(u32 i=0;i<added && !known;++i) known=fresh[i]==v;
                if(!known) fresh[added++]=v;
            }
            if(used+added>32) break;
            for(u32 i=0;i<added;++i) slot[used++]=fresh[i];
        }
        if(command) {
            for(u32 i=0;i<used;++i) points[loaded+i]=mesh->vertices[slot[i]];
            *command++=0x01000000u|used<<12|used<<1;*command++=(u32)&points[loaded];
        }
        loaded+=used;++commands;
        while(done<end) {
            u32 word[2]={0,0},pair=end-done>=2 ? 2:1;
            if(command) {
                for(u32 n=0;n<pair;++n) for(int k=0;k<3;++k) {
                    u32 i=0;
                    while(slot[i]!=mesh->triangles[done+n][k]) ++i;
                    word[n]|=i<<(17-8*k);
                }
                *command++=word[0]|(pair==2 ? 0x06000000u:0x05000000u);*command++=word[1];
            }
            done+=pair;++commands;
        }
    }
    if(command) {*command++=0xDF000000u;*command=0;}
    *point_count=loaded;*command_count=commands;
}

static int usable(const void *data,u32 alignment) {return data && !((u32)data&(alignment-1));}
static const char *fault(const RacerPodModel *model,u32 *mesh_count) {
    *mesh_count=0;
    if(!usable(model,4)) return "no model";
    if(!usable(model->pieces,4) || !model->piece_count || model->piece_count>MAX_PIECES) return "piece table";
    if(model->picture_count>MAX_PICTURES || (model->picture_count && !usable(model->pictures,4))) return "picture table";
    if(model->joint_count>255 || (model->joint_count && !usable(model->joints,4))) return "joint table";
    for(u32 i=0;i<model->picture_count;++i)
        if(!usable(model->pictures[i].pixels,8) || !usable(model->pictures[i].palette,8)) return "a picture is not aligned to 8 bytes";
    for(u32 i=0;i<model->joint_count;++i) {
        const RacerModelJoint *joint=&model->joints[i];
        if(joint->model>3 || joint->part>=0x80) return "a joint's part";
        for(int k=0;k<3;++k) if(!(joint->position[k]>-10000.0f && joint->position[k]<10000.0f)) return "a joint's position";
    }
    for(u32 i=0;i<model->piece_count;++i) {
        const RacerModelPiece *piece=&model->pieces[i];
        if(piece->model>3 || (piece->part>=0x80 && piece->model!=1)) return "a piece's part";
        if(!piece->mesh_count || piece->mesh_count>MAX_MESHES || !usable(piece->meshes,4)) return "a piece's meshes";
        for(u32 m=0;m<piece->mesh_count;++m) {
            const RacerModelMesh *mesh=&piece->meshes[m];
            if(mesh->picture<-1 || mesh->picture>=(int)model->picture_count) return "a mesh's picture";
            if(!usable(mesh->vertices,2) || !mesh->vertex_count || mesh->vertex_count>MAX_POINTS) return "a mesh's points";
            if(!usable(mesh->triangles,2) || !mesh->triangle_count || mesh->triangle_count>MAX_POINTS) return "a mesh's triangles";
            for(u32 t=0;t<mesh->triangle_count;++t) for(int k=0;k<3;++k)
                if(mesh->triangles[t][k]>=mesh->vertex_count) return "a triangle's point";
        }
        *mesh_count+=piece->mesh_count;
    }
    return 0;
}

int racer_create_pod_model(const RacerPodModel *model,u32 numbers[4]) {
    u32 mesh_count,size=0;
    const char *reason=pod_count<PODS ? fault(model,&mesh_count):"too many models";
    if(reason) {return 0;}
    for(u32 i=0;i<model->piece_count;++i) for(u32 m=0;m<model->pieces[i].mesh_count;++m) {
        u32 points,commands;
        write_list(&model->pieces[i].meshes[m],0,0,&points,&commands);
        size+=points*16+16+((commands*8+15)&~15u);
    }
    Shape *shape=recomp_alloc(mesh_count*sizeof(Shape));
    unsigned char *memory=recomp_alloc(size+16);
    if(!shape || !memory) {
        if(shape) recomp_free(shape);
        if(memory) recomp_free(memory);
        return 0;
    }
    Pod *pod=&pods[pod_count];
    pod->model=model;pod->shapes=shape;pod->memory=(u32)memory;pod->size=size+16;
    memory=(unsigned char *)(((u32)memory+15)&~15u);
    for(u32 i=0;i<model->piece_count;++i) for(u32 m=0;m<model->pieces[i].mesh_count;++m,++shape) {
        const RacerModelMesh *mesh=&model->pieces[i].meshes[m];
        u32 commands;
        write_list(mesh,0,0,&shape->point_count,&commands);
        u32 *list=(u32 *)(memory+shape->point_count*16+16);
        for(int k=1;k<=4;++k) list[-k]=0;
        shape->points=(u32)memory;shape->list=(u32)list;
        write_list(mesh,(RacerModelVertex *)memory,list,&shape->point_count,&commands);
        memory=(unsigned char *)list+((commands*8+15)&~15u);
        for(int k=0;k<3;++k) {shape->box[k]=32767;shape->box[3+k]=-32768;}
        for(u32 v=0;v<mesh->vertex_count;++v) {
            const short at[3]={mesh->vertices[v].x,mesh->vertices[v].y,mesh->vertices[v].z};
            for(int k=0;k<3;++k) {
                if(at[k]<shape->box[k]) shape->box[k]=at[k];
                if(at[k]>shape->box[3+k]) shape->box[3+k]=at[k];
            }
        }
    }
    for(u32 k=0;k<4;++k) {pod->rom[k]=(int)numbers[k];numbers[k]=ROM_MODELS+(pod_count<<2)+k;}
    ++pod_count;
    return 1;
}

static int pointer(u32 address,u32 size) {
    return !(address&3) && address>=0x80000400u && address<=RACER_BASE_RDRAM_END-size;
}
static u32 part_count(const u32 *parts) {
    u32 n=0;
    while(n<0x80 && parts[n]!=0xFFFFFFFFu) ++n;
    return n;
}
static u32 *closest_list(u32 *parts) {
    u32 n=part_count(parts);
    return parts[-1]==KIND_CLOSEST && parts[n]==0xFFFFFFFFu && parts[n+1]==CLOSEST_LIST ? &parts[n+2]:0;
}
static u32 *part_node(u32 *parts,u32 part) {
    u32 *list=parts,count=part_count(parts);
    if(part>=0x80) {
        list=closest_list(parts);part-=0x80;
        for(count=0;list && count<16 && list[count];) ++count;
    }
    return part<count && pointer(list[part],0x20) ? (u32 *)list[part]:0;
}

static int is_effect(const u32 *parts,u32 node) {
    static const unsigned char effects[]={0x07,0x0A,0x0B,0x0C,0x0D,0x1C,0x1D,0x2A,0x2B,0x3E,0x3F,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x48,0x49};
    if(parts[-1]!=KIND_POD && parts[-1]!=KIND_CLOSEST) return 0;
    u32 count=part_count(parts);
    for(u32 i=0;i<sizeof(effects);++i) if(effects[i]<count && parts[effects[i]]==node) return 1;
    return 0;
}

static struct {u32 *node;u32 child;} path[DEPTH];
static int depth;
static void walk_from(u32 *root) {path[0].node=root;path[0].child=0;depth=0;}
static u32 *walk_on(void) {
    while(depth>=0) {
        u32 *node=path[depth].node,children=U(node,NODE_CHILDREN),count=U(node,NODE_COUNT),child=path[depth].child++;
        if(node[0]==NODE_MESHES || child>=count || count>4096 || !pointer(children,count*4)) {--depth;continue;}
        u32 next=((u32 *)children)[child];
        if(!pointer(next,0x20) || depth+1>=DEPTH) continue;
        u32 kind=U(next,0);
        if(kind!=NODE_MESHES && kind!=NODE_GROUP && kind!=NODE_CHOICE && kind!=NODE_LEVELS && kind!=NODE_JOINT &&
           kind!=NODE_TURNED && kind!=NODE_FACING) continue;
        ++depth;path[depth].node=(u32 *)next;path[depth].child=0;
        return (u32 *)next;
    }
    return 0;
}
static u32 *visit(u32 *parts,const u32 *sought) {
    u32 *closest=closest_list(parts);
    u32 count=part_count(parts);
    for(u32 i=0;i<count || (closest && closest[i-count]);++i) {
        u32 *node=(u32 *)(i<count ? parts[i]:closest[i-count]);
        if(!pointer((u32)node,0x20) || is_effect(parts,(u32)node)) continue;
        for(walk_from(node);node;node=walk_on()) {
            if(sought && node==sought && depth>0) return path[depth-1].node;
            if(is_effect(parts,(u32)node)) --depth;
            else if(!sought && node[0]==NODE_MESHES) U(node,NODE_COUNT)=0;
        }
    }
    return 0;
}

typedef struct {unsigned short node_flags,hidden;} Side;
#define HIDES_BACK 0x08u
#define HIDES_FRONT 0x40u
static Side side_of(u32 *node) {
    Side side={0,HIDES_BACK};
    u32 back=0,front=0;
    for(walk_from(node);node;node=walk_on()) {
        u32 count=U(node,NODE_COUNT),*meshes=(u32 *)U(node,NODE_CHILDREN);
        if(node[0]!=NODE_MESHES || !count || count>4096 || !pointer((u32)meshes,count*4)) continue;
        for(u32 i=0;i<count;++i) {
            if(!pointer(meshes[i],MESH_SIZE) || !pointer(U(meshes[i],0),MATERIAL_SIZE)) continue;
            u32 hidden=U(U(meshes[i],0),0)&(HIDES_BACK|HIDES_FRONT);
            if(hidden==HIDES_BACK) back+=H(meshes[i],0x20);
            if(hidden==HIDES_FRONT) front+=H(meshes[i],0x20);
            if(hidden) side.node_flags|=H(node,0xC);
        }
    }
    if(front>back) side.hidden=HIDES_FRONT;
    return side;
}

static unsigned char *arena;
static void *take(u32 size) {
    unsigned char *memory=arena;
    arena+=(size+15)&~15u;
    for(u32 i=0;i<size;i+=4) U(memory,i)=0;
    return memory;
}

static u32 make_material(const RacerModelPicture *picture,const RacerModelMesh *mesh,u32 hidden) {
    enum {TEXEL=1,SHADE=4,PRIMITIVE=3,NOTHING=0x1F,NO_ALPHA=7};
    unsigned char *material=take(MATERIAL_BYTES),*look=material+MATERIAL_SIZE;
    U(material,0)=7u|(mesh->flags&RACER_MESH_BOTH_SIDES ? 0:hidden);
    U(material,0xC)=(u32)look;
    U(look,0)=1;H(look,4)=2;
    B(look,0x6)=TEXEL;B(look,0x7)=NOTHING;B(look,0x8)=SHADE;B(look,0x9)=NOTHING;
    B(look,0xA)=B(look,0xB)=B(look,0xC)=NO_ALPHA;B(look,0xD)=TEXEL;
    B(look,0xF)=NOTHING;B(look,0x10)=PRIMITIVE;B(look,0x11)=NOTHING;
    B(look,0x12)=B(look,0x13)=B(look,0x14)=NO_ALPHA;
    U(look,0x18)=0xC8000000u;
    U(look,0x1C)=0x00112078u;
    for(int k=0;k<4;++k) B(look,0x22+k)=picture ? 255:mesh->colour[k];
    if(!picture) return (u32)material;
    unsigned char *image=look+LOOK_SIZE,*tile=image+IMAGE_SIZE;
    U(material,8)=(u32)image;
    U(image,0)=1;
    H(image,0x4)=H(image,0x6)=RACER_MODEL_PICTURE_SIZE*4;
    B(image,0xC)=2;
    H(image,0x10)=H(image,0x12)=RACER_MODEL_PICTURE_SIZE;
    H(image,0x14)=H(image,0x16)=0x8000;
    H(image,0x18)=2048/(RACER_MODEL_PICTURE_SIZE/16);
    H(image,0x1A)=RACER_MODEL_PICTURE_SIZE*RACER_MODEL_PICTURE_SIZE/4-1;
    U(image,0x1C)=(u32)tile;
    U(image,0x38)=(u32)picture->pixels;
    U(image,0x3C)=(u32)picture->palette;
    B(tile,2)=RACER_MODEL_PICTURE_SIZE/16;
    B(tile,4)=B(tile,5)=6;
    H(tile,0xC)=H(tile,0xE)=(RACER_MODEL_PICTURE_SIZE-1)*4;
    return (u32)material;
}

static u32 levels_of(u32 mask) {
    u32 n=0;
    for(;mask;mask>>=1) n+=mask&1;
    return n;
}
static void hang_up(u32 *node,u32 child) {
    u32 count=U(node,NODE_COUNT),*old=(u32 *)U(node,NODE_CHILDREN),*children;
    if(count>MAX_CHILDREN) return;
    for(u32 i=0;i<count;++i) if(old[i]==child) return;
    children=take((count+1)*4);
    for(u32 i=0;i<count;++i) children[i]=old[i];
    children[count]=child;
    U(node,NODE_CHILDREN)=(u32)children;U(node,NODE_COUNT)=count+1;
}

void racer_shape_pod_model(int number,u32 *parts) {
    u32 index=(u32)(number-ROM_MODELS)>>2,which=(u32)number&3;
    if(number<ROM_MODELS || index>=pod_count) return;
    const Pod *pod=&pods[index];
    const RacerPodModel *model=pod->model;
    static u32 materials[2][MAX_PICTURES];
    static Side sides[MAX_PIECES];
    u32 need=32+2*MATERIAL_BYTES*model->picture_count;
    for(u32 i=0;i<model->piece_count;++i) if(model->pieces[i].model==which)
        need+=NODE_MESH_SIZE+4+model->pieces[i].mesh_count*(MESH_SIZE+MATERIAL_BYTES+4)+GROUP_BYTES*(1+levels_of(model->pieces[i].levels));
    if(func_8002FC58()<need) {
        racer_model_arena_exhausted=1;
        return;
    }
    u32 first=(func_8002FAFC()+15)&~15u;
    arena=(unsigned char *)first;
    for(u32 i=0;i<model->piece_count;++i) {
        u32 *part=model->pieces[i].model==which ? part_node(parts,model->pieces[i].part):0;
        if(part) sides[i]=side_of(part);
    }
    visit(parts,0);
    for(u32 i=0;i<MAX_PICTURES;++i) materials[0][i]=materials[1][i]=0;
    for(u32 i=0;i<model->joint_count;++i) {
        const RacerModelJoint *joint=&model->joints[i];
        u32 *part=joint->model==which ? part_node(parts,joint->part):0,*holder=part ? visit(parts,part):0;
        if(holder && (holder[0]==NODE_JOINT || holder[0]==NODE_TURNED))
            for(int k=0;k<3;++k) F(holder,NODE_PLACE+4*k)=joint->position[k];
    }
    const Shape *shape=pod->shapes;
    for(u32 i=0;i<model->piece_count;shape+=model->pieces[i++].mesh_count) {
        const RacerModelPiece *piece=&model->pieces[i];
        u32 *part=piece->model==which ? part_node(parts,piece->part):0;
        if(!part) continue;
        const Side side=sides[i];
        u32 *known_materials=materials[side.hidden==HIDES_FRONT];
        u32 *node=part[0]==NODE_MESHES ? part:take(NODE_MESH_SIZE),*children=take(piece->mesh_count*4);
        if(node!=part) {node[0]=NODE_MESHES;node[1]=0xFFFFFFFFu;node[2]=0xFFFFFFFDu;H(node,0xC)=side.node_flags;}
        for(int k=0;k<6;++k) F(node,0x1C+4*k)=shape->box[k];
        for(u32 m=0;m<piece->mesh_count;++m) {
            const RacerModelMesh *mesh=&piece->meshes[m];
            const Shape *own=&shape[m];
            unsigned char *out=take(MESH_SIZE);
            int known=mesh->picture>=0 && !(mesh->flags&RACER_MESH_BOTH_SIDES);
            if(!known) U(out,0)=make_material(mesh->picture>=0 ? &model->pictures[mesh->picture]:0,mesh,side.hidden);
            else {
                u32 *material=&known_materials[mesh->picture];
                if(!*material) *material=make_material(&model->pictures[mesh->picture],mesh,side.hidden);
                U(out,0)=*material;
            }
            for(int k=0;k<6;++k) F(out,8+4*k)=own->box[k];
            H(out,0x20)=mesh->triangle_count;H(out,0x22)=3;
            U(out,0x30)=own->list;U(out,0x34)=own->points;H(out,0x3A)=(unsigned short)own->point_count;
            for(int k=0;k<3;++k) {
                if(own->box[k]<F(node,0x1C+4*k)) F(node,0x1C+4*k)=own->box[k];
                if(own->box[3+k]>F(node,0x28+4*k)) F(node,0x28+4*k)=own->box[3+k];
            }
            children[m]=(u32)out;
        }
        U(node,NODE_CHILDREN)=(u32)children;U(node,NODE_COUNT)=piece->mesh_count;
        if(node==part) continue;
        if(!piece->levels) {hang_up(part,(u32)node);continue;}
        u32 *levels=part;
        if(part[0]!=NODE_LEVELS && part[0]!=NODE_CHOICE) {
            levels=0;
            for(u32 c=0;c<U(part,NODE_COUNT) && !levels;++c) {
                u32 *child=((u32 **)U(part,NODE_CHILDREN))[c];
                if(pointer((u32)child,0x20) && (child[0]==NODE_LEVELS || child[0]==NODE_CHOICE)) levels=child;
            }
        }
        for(u32 c=0;levels && c<8 && c<U(levels,NODE_COUNT);++c) if(piece->levels>>c&1) {
            u32 *slot=(u32 *)U(levels,NODE_CHILDREN)+c,*level=(u32 *)*slot;
            if(!pointer(*slot,0x20) || (level[0]==NODE_MESHES && *slot<first)) {*slot=(u32)node;continue;}
            if(level[0]==NODE_MESHES) {
                u32 *group=take(NODE_SIZE);
                group[0]=NODE_GROUP;group[1]=0xFFFFFFFFu;group[2]=0xFFFFFFFDu;
                hang_up(group,(u32)level);
                *slot=(u32)group;level=group;
            }
            hang_up(level,(u32)node);
        }
    }
    func_8002FAC4((u32)arena);
}
