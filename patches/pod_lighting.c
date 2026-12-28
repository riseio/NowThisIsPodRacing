#include "pod_lighting.h"

typedef struct Node {
    unsigned int type,visible,flags;
    unsigned short transform_flags;short material_flags;
    void *material;int count;struct Node **children;float transform[12];
} Node;
_Static_assert(__builtin_offsetof(Node,transform)==0x1C,"Native model transform");
void func_80037BF8(float *,const float *,const float *);
int func_80038294(void *);
static const float identity[12]={1,0,0,0,1,0,0,0,1,0,0,0};
static struct {Node *node;int child;float world[12];} path[33];
static int pointer(const void *p,unsigned int size) {
    unsigned int address=(unsigned int)p;
    return !(address&3) && address>=0x80000400u && address<=0xA0000000u-size;
}
static void multiply(float out[12],const float local[12],const float parent[12]) {
    for(int row=0;row<3;++row)for(int col=0;col<3;++col)
        out[row*3+col]=local[row*3]*parent[col]+local[row*3+1]*parent[3+col]+local[row*3+2]*parent[6+col];
    for(int col=0;col<3;++col)
        out[9+col]=parent[9+col]+local[9]*parent[col]+local[10]*parent[3+col]+local[11]*parent[6+col];
}
static int attachment(Node *root,Node *left,Node *right,const RacerViewport *view,
        float position[3],int *side,unsigned int *budget) {
    unsigned int required=*(const unsigned int *)((const unsigned char *)view+0x158);
    unsigned int allowed=*(const unsigned int *)((const unsigned char *)view+0x15C);
    path[0].node=root;path[0].child=-1;int depth=0;
    while(depth>=0 && *budget) {
        Node *node=path[depth].node;
        if(path[depth].child<0) {
            --*budget;
            if(!pointer(node,sizeof(Node)) || (node->visible&required)!=required || !(node->visible&allowed)) {--depth;continue;}
            const float *parent=depth?path[depth-1].world:identity;
            if(node->type==0xD064 || node->type==0xD065) {
                float pivot[12];const float *local=node->transform;
                if(node->type==0xD065 && (node->transform_flags&0x10)) {
                    for(int i=0;i<12;++i)pivot[i]=local[i];
                    if(!pointer(node,0x58)) {--depth;continue;}
                    func_80037BF8(pivot,local,(const float *)((const unsigned char *)node+0x4C));local=pivot;
                }
                multiply(path[depth].world,local,parent);
            } else for(int i=0;i<12;++i)path[depth].world[i]=parent[i];
            if(node==left || node==right) {
                for(int i=0;i<3;++i)position[i]=path[depth].world[9+i];
                *side=node==left?0:1;return 1;
            }
            if(node->type==0x3064 || node->type==0xD066 || node->count<0 || node->count>1024 ||
               !pointer(node->children,(unsigned int)node->count*4)) {--depth;continue;}
            path[depth].child=0;
        }
        int child=path[depth].child++;
        if(node->type==0x5065 && *(int *)node->transform!=-1) {
            if(child) {--depth;continue;}
            child=*(int *)node->transform;
        } else if(node->type==0x5066) {
            if(child) {--depth;continue;}
            child=func_80038294(node);
        }
        if(child<0 || child>=node->count || depth>=32) {--depth;continue;}
        path[depth+1].node=node->children[child];path[++depth].child=-1;
    }
    return 0;
}
unsigned int racer_pod_exhaust_positions(void *pointer_to_pod,const RacerViewport *view,
        float positions[4][3],float powers[4]) {
    const unsigned char *pod=pointer_to_pod;
    if(!pointer(pod,0x348))return 0;
    Node **parts=*(Node ***)(pod+0x344);
    if(!pointer(parts,0xB0))return 0;
    unsigned int mask=0,budget=2048;
    for(unsigned int engine=0;engine<4;++engine) {
        int side=0;
        if(!attachment(parts[engine+1],parts[0x1D],parts[0x2B],view,positions[engine],&side,&budget))continue;
        float power=*(const float *)(pod+0x330+side*4);
        if(!(power>0 && power<=16))continue;
        float distance=0;int valid=1;
        for(int a=0;a<3;++a) {
            float value=positions[engine][a];valid&=value>=-10000000 && value<=10000000;
            float delta=value-*(const float *)(pod+0x50+a*4);distance+=delta*delta;
        }
        if(!valid || distance>250*250)continue;
        powers[engine]=power>1?1:power;mask|=1u<<engine;
    }
    return mask;
}
