#include "graphics.h"
#include "menu_bounds.h"

typedef struct Node {
    u32 type,visible,flags;
    unsigned short transform_flags;short material_flags;
    void *material;int count;struct Node **children;float data[12];
} Node;
_Static_assert(__builtin_offsetof(Node,data)==0x1C,"Native node payload");
extern int racer_camera_relative_models;
extern float racer_model_camera_origin[3];
void func_80037BF8(float *,const float *,const float *);
void func_80017BA8(void *,const float *);
int func_80038294(void *);
static const float identity[12]={1,0,0,0,1,0,0,0,1,0,0,0};
typedef struct {const float *projection;void **focus;int count,visits,found,depth_found;u32 required,allowed;float bounds[4],depth[2],world[6];} Bounds;
static void multiply(float out[12],const float a[12],const float b[12]) {
    for(int row=0;row<3;++row) for(int col=0;col<3;++col)
        out[row*3+col]=a[row*3+2]*b[6+col]+(b[col]*a[row*3]+b[3+col]*a[row*3+1]);
    for(int col=0;col<3;++col) out[9+col]=b[9+col]+(b[col]*a[9]+b[3+col]*a[10]+b[6+col]*a[11]);
}
static void walk(Bounds *b,Node *node,const float parent[12],int active,int depth) {
    if(!node || depth>32 || ++b->visits>4096) return;
    if((node->visible&b->required)!=b->required || !(node->visible&b->allowed)) return;
    for(int i=0;i<b->count;++i) if(node==b->focus[i]) active=1;
    float matrix[12];const float *model=parent;
    if(node->type==0xD064 || node->type==0xD065) {
        float pivot[12];const float *local=node->data;
        if(node->type==0xD065 && (node->transform_flags&0x10)) {
            for(int i=0;i<12;++i) pivot[i]=node->data[i];
            func_80037BF8(pivot,node->data,(const float *)((unsigned char *)node+0x4C));local=pivot;
        }
        multiply(matrix,local,parent);model=matrix;
    }
    if(node->type==0x3064) {
        if(!active) return;
        const float *box=node->data,*p=b->projection;
        float low[2]={1e30f,1e30f},high[2]={-1e30f,-1e30f};
        int in_front=1;
        for(int c=0;c<8;++c) {
            float x=box[c&1 ? 3:0],y=box[c&2 ? 4:1],z=box[c&4 ? 5:2];
            float world[3];for(int j=0;j<3;++j) {
                world[j]=model[9+j]+(model[j]*x+model[3+j]*y+model[6+j]*z);
                if(racer_camera_relative_models) world[j]-=racer_model_camera_origin[j];
                if(world[j]<b->world[j]) b->world[j]=world[j];
                if(world[j]>b->world[j+3]) b->world[j+3]=world[j];
            }
            float w=p[15]+world[0]*p[3]+world[1]*p[7]+world[2]*p[11];
            if(w<b->depth[0]) b->depth[0]=w;if(w>b->depth[1]) b->depth[1]=w;
            b->depth_found=1;
            if(!(w>.0001f)) {in_front=0;continue;}
            for(int j=0;j<2;++j) {
                float v=(p[12+j]+world[0]*p[j]+world[1]*p[4+j]+world[2]*p[8+j])/w;
                if(v<low[j]) low[j]=v;if(v>high[j]) high[j]=v;
            }
        }
        if(!in_front) return;
        for(int j=0;j<2;++j) {if(low[j]<b->bounds[j]) b->bounds[j]=low[j];if(high[j]>b->bounds[j+2]) b->bounds[j+2]=high[j];}
        b->found=1;return;
    }
    if(node->type==0xD066 || node->count<0 || node->count>1024) return;
    if(node->type==0x5065) {
        int selected=*(int *)node->data;
        if(selected!=-1) {if(selected>=0 && selected<node->count) walk(b,node->children[selected],model,active,depth+1);return;}
    }
    if(node->type==0x5066) {
        int selected=func_80038294(node);
        if(selected>=0 && selected<node->count) walk(b,node->children[selected],model,active,depth+1);
        return;
    }
    for(int i=0;i<node->count;++i) walk(b,node->children[i],model,active,depth+1);
}
static int measure(void *root,void **focus,int count,const float *projection,float *out,int depth) {
    const unsigned char *view=(const unsigned char *)&racer_viewports[1];
    Bounds b={projection,focus,count,0,0,0,*(const u32 *)(view+0x158),*(const u32 *)(view+0x15C),{1e30f,1e30f,-1e30f,-1e30f},{1e30f,-1e30f},{1e30f,1e30f,1e30f,-1e30f,-1e30f,-1e30f}};
    walk(&b,root,identity,!count,0);
    if(depth) {if(b.depth_found) for(int i=0;i<(depth==2 ? 6:2);++i) out[i]=depth==2 ? b.world[i]:b.depth[i];return b.depth_found;}
    if(b.found) for(int i=0;i<4;++i) out[i]=b.bounds[i];
    return b.found;
}
int racer_menu_model_bounds(void *root,void **focus,int count,const float *projection,float *out) {return measure(root,focus,count,projection,out,0);}
int racer_menu_model_depth(void *root,void **focus,int count,const float *projection,float *out) {return measure(root,focus,count,projection,out,1);}
void racer_menu_show_ui_model_color(void *pointer) {
    Node *node=pointer;if(node) node->material_flags=0;
}

static int contains_node(Node *parent,Node *target,int depth,int *visits) {
    if(!parent || depth>32 || ++*visits>4096) return 0;
    if(parent->type==0x3064 || parent->type==0xD066 || parent->count<0 || parent->count>4096 || !parent->children) return 0;
    for(int i=0;i<parent->count;++i) {
        Node *child=parent->children[i];
        if(child==target || contains_node(child,target,depth+1,visits)) return 1;
    }
    return 0;
}
int racer_menu_vehicle_roots(void **table,void **roots) {
    int count=0;
    for(int i=1;i<=13;++i) {
        Node *node=table[i];if(!node || (node->type!=0xD064 && node->type!=0xD065)) continue;
        int nested=0;
        for(int j=1;j<=13 && !nested;++j) if(i!=j && table[j]) {
            int visits=0;
            if(table[j]==node) {if(j<i) nested=1;}
            else nested=contains_node(table[j],node,0,&visits);
        }
        if(!nested) roots[count++]=node;
    }
    return count;
}
void racer_menu_place_selection_pod(void *root,void **table,const float *rect) {
    void *roots[13];void *focus[5];int count=racer_menu_vehicle_roots(table,roots),focused=0;
    Node **moving=(Node **)roots;
    for(int i=1;i<=5;++i) if(table[i]) focus[focused++]=table[i];
    if(!focused) return;
    const float *p=racer_view_projection;const RacerViewport *view=&racer_viewports[1];
    int wide=recomp_get_target_aspect_ratio(4.0f/3.0f)>4.0f/3.0f;
    float vx=wide?0:view->left,vy=wide?0:view->top;
    float vw=wide?320:view->right-view->left,vh=wide?240:view->bottom-view->top;
    if(!count || vw<=0 || vh<=0) return;
    float h[3],v[3],f[3],right[3],up[3],forward[3];
    for(int j=0;j<3;++j) {h[j]=p[j*4];v[j]=p[j*4+1];f[j]=p[j*4+3];}
    for(int j=0;j<3;++j) {int a=(j+1)%3,b=(j+2)%3;
        right[j]=v[a]*f[b]-v[b]*f[a];up[j]=f[a]*h[b]-f[b]*h[a];forward[j]=h[a]*v[b]-h[b]*v[a];}
    float determinant=0;for(int j=0;j<3;++j) determinant+=h[j]*right[j];
    if(__builtin_fabsf(determinant)<.000001f) return;
    float cx=(rect[0]+rect[2]*.5f-vx)*2/vw-1,cy=1-(rect[1]+rect[3]*.5f-vy)*2/vh;
    for(int pass=0;pass<4;++pass) {
        float volume[6],depth[2];
        if(!measure(root,focus,focused,p,volume,2) || !measure(root,focus,focused,p,depth,1)) return;
        float centre[3],clip[4],delta[3];
        for(int j=0;j<3;++j) centre[j]=(volume[j]+volume[j+3])*.5f;
        for(int j=0;j<4;++j) clip[j]=p[12+j]+centre[0]*p[j]+centre[1]*p[4+j]+centre[2]*p[8+j];
        float target=64,span=depth[1]-depth[0];if(target<8+span*1.5f) target=8+span*1.5f;
        for(int j=0;j<3;++j) delta[j]=(right[j]*(cx*target-clip[0])+up[j]*(cy*target-clip[1])+forward[j]*(target-clip[3]))/determinant;
        for(int i=0;i<count;++i) {
            float pose[16];for(int r=0;r<4;++r) for(int c=0;c<4;++c)
                pose[r*4+c]=c<3 ? moving[i]->data[r*3+c]:r==3;
            for(int j=0;j<3;++j) pose[12+j]+=delta[j];
            func_80017BA8(moving[i],pose);
        }
        for(int j=0;j<3;++j) centre[j]+=delta[j];
        float bounds[4];if(!racer_menu_model_bounds(root,focus,focused,p,bounds)) return;
        float dx=bounds[2]-bounds[0],dy=bounds[3]-bounds[1];if(dx<=.00001f || dy<=.00001f) return;
        float scale=(rect[2]-10)*2/vw/dx,ys=(rect[3]-8)*2/vh/dy;if(ys<scale) scale=ys;
        if(pass==3 && scale>1) scale=1;
        if(!(scale>.00001f && scale<100)) return;
        for(int i=0;i<count;++i) {
            float pose[16];for(int r=0;r<4;++r) for(int c=0;c<4;++c)
                pose[r*4+c]=c<3 ? moving[i]->data[r*3+c]*(r<3 ? scale:1):r==3;
            for(int j=0;j<3;++j) {float origin=racer_camera_relative_models?racer_model_camera_origin[j]:0;
                pose[12+j]=centre[j]+origin+(pose[12+j]-origin-centre[j])*scale;}
            func_80017BA8(moving[i],pose);
        }
    }
    for(int pass=0;pass<3;++pass) {
        float bounds[4],depth[2];
        if(!racer_menu_model_bounds(root,focus,focused,p,bounds) ||
           !racer_menu_model_depth(root,focus,focused,p,depth))return;
        float w=(depth[0]+depth[1])*.5f;
        float dx=(cx-(bounds[0]+bounds[2])*.5f)*w,dy=(cy-(bounds[1]+bounds[3])*.5f)*w;
        for(int i=0;i<count;++i) {
            float pose[16];for(int r=0;r<4;++r)for(int c=0;c<4;++c)
                pose[r*4+c]=c<3 ? moving[i]->data[r*3+c]:r==3;
            for(int j=0;j<3;++j)pose[12+j]+=(right[j]*dx+up[j]*dy)/determinant;
            func_80017BA8(moving[i],pose);
        }
    }
}

void racer_menu_place_ui_model(void *pointer,const float *rect) {
    Node *node=pointer;if(!node || node->type!=0xD065) return;
    const float *p=racer_view_projection;
    const RacerViewport *view=&racer_viewports[1];
    int wide=recomp_get_target_aspect_ratio(4.0f/3.0f)>4.0f/3.0f;
    float vx=wide ? 0:view->left,vy=wide ? 0:view->top;
    float vw=wide ? 320:view->right-view->left,vh=wide ? 240:view->bottom-view->top;
    if(!(vw>0 && vh>0)) return;
    float horizontal[3],vertical[3],forward[3],right[3],up[3],back[3];
    for(int j=0;j<3;++j) {horizontal[j]=p[j*4];vertical[j]=p[j*4+1];forward[j]=p[j*4+3];}
    for(int j=0;j<3;++j) {
        int a=(j+1)%3,b=(j+2)%3;
        right[j]=vertical[a]*forward[b]-vertical[b]*forward[a];
        up[j]=forward[a]*horizontal[b]-forward[b]*horizontal[a];
        back[j]=horizontal[a]*vertical[b]-horizontal[b]*vertical[a];
    }
    float determinant=0;for(int j=0;j<3;++j) determinant+=horizontal[j]*right[j];
    if(__builtin_fabsf(determinant)<.000001f) return;
    float cx=(rect[0]+rect[2]*.5f-vx)*2/vw-1,cy=1-(rect[1]+rect[3]*.5f-vy)*2/vh;
    float pose[16];
    for(int row=0;row<4;++row) for(int col=0;col<4;++col)
        pose[row*4+col]=col<3 ? node->data[row*3+col]:row==3 ? 1:0;
    for(int pass=0;pass<4;++pass) {
        float volume[6],depth[2];
        if(!measure(node,0,0,p,volume,2) || !measure(node,0,0,p,depth,1)) return;
        float center[3],clip[4];
        for(int j=0;j<3;++j) center[j]=(volume[j]+volume[j+3])*.5f;
        for(int j=0;j<4;++j) clip[j]=p[12+j]+center[0]*p[j]+center[1]*p[4+j]+center[2]*p[8+j];
        float target=32,span=depth[1]-depth[0];
        if(target<8+span) target=8+span;
        float dx=cx*target-clip[0],dy=cy*target-clip[1],dw=target-clip[3];
        for(int j=0;j<3;++j) {
            float delta=(right[j]*dx+up[j]*dy+back[j]*dw)/determinant;
            pose[12+j]+=delta;center[j]+=delta;
        }
        func_80017BA8(node,pose);
        float bounds[4];if(!racer_menu_model_bounds(node,0,0,p,bounds)) return;
        float width=bounds[2]-bounds[0],height=bounds[3]-bounds[1];
        if(!(width>.00001f && height>.00001f)) return;
        float scale=(rect[2]-2)*2/vw/width,ys=(rect[3]-2)*2/vh/height;
        if(ys<scale) scale=ys;
        if(span>0 && scale>(target-6)*1.5f/span) scale=(target-6)*1.5f/span;
        if(pass==3) scale=scale<1 ? scale:1;
        if(!(scale>.00001f && scale<100)) return;
        for(int row=0;row<3;++row) for(int j=0;j<3;++j) pose[row*4+j]*=scale;
        for(int j=0;j<3;++j) {
            float origin=racer_camera_relative_models ? racer_model_camera_origin[j]:0;
            pose[12+j]=center[j]+origin+(pose[12+j]-origin-center[j])*scale;
        }
        func_80017BA8(node,pose);
    }
    for(int pass=0;pass<2;++pass) {
        float bounds[4],depth[2];
        if(!racer_menu_model_bounds(node,0,0,p,bounds) || !racer_menu_model_depth(node,0,0,p,depth)) return;
        float w=(depth[0]+depth[1])*.5f;
        float dx=(cx-(bounds[0]+bounds[2])*.5f)*w,dy=(cy-(bounds[1]+bounds[3])*.5f)*w;
        for(int j=0;j<3;++j) pose[12+j]+=(right[j]*dx+up[j]*dy)/determinant;
        func_80017BA8(node,pose);
    }
}
