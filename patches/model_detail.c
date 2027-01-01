#include "graphics.h"
#include "fatal.h"
#include "mod_api.h"
#include "model_detail.h"
#include "pod_model.h"

void *recomp_alloc(unsigned int size);
void recomp_free(void *memory);
float racer_font_resolution_scale(void);
extern float racer_model_stack[33][12];
extern int racer_model_stack_index;

#define U(p,o) (*(u32 *)((unsigned char *)(p)+(o)))
#define H(p,o) (*(unsigned short *)((unsigned char *)(p)+(o)))
#define MESH_MATERIAL 0x00
#define MESH_LIST 0x30
#define MESH_VERTICES 0x34
#define MESH_VERTEX_COUNT 0x3A
#define MESH_SEAMS 0x3E
#define MATERIAL_LIT 1u

#define PASSES 2
#define POINTS 16384u
#define TRIANGLES 12288u
#define PLACES 16384u
#define EDGES 32768u
#define MIDDLES 32768u
#define MODEL_MESHES 512u
#define RECORDS 6144u
#define BLOCKS 512u
#define DEPTH 40
#define SEAM_PLACE 0xFFFFu
#define KIND_POD 0x506F6464u
#define KIND_CLOSEST 0x4D416C74u
#define KIND_PART 0x50617274u
#define KIND_FIGURE 0x50757070u

typedef struct {short x,y,z;unsigned short flag;short s,t;signed char n[3];unsigned char alpha;} Point;
typedef struct {unsigned short v[3],mesh;} Triangle;
typedef struct {short x,y,z;unsigned short space;unsigned short next;} Place;
typedef struct {u32 key;float cosine,height;signed char a[3],b[3];unsigned short middle,uses;} Edge;
typedef struct {u32 key;unsigned short point;} Middle;
typedef struct {short low[2],high[2];} Range;
typedef struct {signed char n[4];} Normal;
typedef struct {u32 *mesh;u32 native,smooth;unsigned short block;} Record;
typedef struct {u32 mark,native;float moved;u32 unused;} Header;
#define HEADER_MARK 0x524E4452u

static struct {
    Point *points;
    unsigned short *place;
    Normal *normals;
    Triangle *triangles[2];
    Place *places;
    unsigned short *place_heads;
    Edge *edges;
    Middle *middles;
    Range *ranges;
    float *moved;
} work;
static u32 point_count,place_count,triangle_count,space_count;
static u32 *meshes[MODEL_MESHES];
static u32 mesh_count,mesh_original[MODEL_MESHES],mesh_loaded[MODEL_MESHES];
static float mesh_moved[MODEL_MESHES];
enum {PAINTED,LIT,CURVED,RING};
#define RING_FACES 32u
static unsigned char mesh_shade[MODEL_MESHES];
static int closed_only;
static Record *records;
static u32 record_count;
static struct {void *memory;u32 model;} blocks[BLOCKS];
static int smooth_shown=1,overflowed;
unsigned int racer_smooth_models,racer_smooth_meshes,racer_smooth_before,racer_smooth_after;

static int prepare(void) {
    if(records) return 1;
    work.points=recomp_alloc(POINTS*sizeof(Point));
    work.place=recomp_alloc(POINTS*sizeof(unsigned short));
    work.normals=recomp_alloc(POINTS*sizeof(Normal));
    work.triangles[0]=recomp_alloc(TRIANGLES*sizeof(Triangle));
    work.triangles[1]=recomp_alloc(TRIANGLES*sizeof(Triangle));
    work.places=recomp_alloc(PLACES*sizeof(Place));
    work.place_heads=recomp_alloc(PLACES*sizeof(unsigned short));
    work.edges=recomp_alloc(EDGES*sizeof(Edge));
    work.middles=recomp_alloc(MIDDLES*sizeof(Middle));
    work.ranges=recomp_alloc(MODEL_MESHES*sizeof(Range));
    work.moved=recomp_alloc(MODEL_MESHES*sizeof(float));
    records=recomp_alloc(RECORDS*sizeof(Record));
    if(!work.points || !work.place || !work.normals || !work.triangles[0] || !work.triangles[1] || !work.places ||
       !work.place_heads || !work.edges || !work.middles || !work.ranges || !work.moved || !records)
        racer_fatal("Out of memory while preparing smooth models.");
    return 1;
}

static int pointer(u32 address,u32 size) {
    return !(address&3) && address>=0x80000400u &&
        (address<=RACER_BASE_RDRAM_END-size || racer_pod_model_memory(address,size));
}

static u32 find_place(u32 space,int x,int y,int z) {
    u32 hash=((u32)(x*73856093)^(u32)(y*19349663)^(u32)(z*83492791)^(space*2654435761u));
    unsigned short *link=&work.place_heads[(hash>>7)&(PLACES-1)];
    for(u32 at=*link;at;at=work.places[at].next)
        if(work.places[at].x==x && work.places[at].y==y && work.places[at].z==z && work.places[at].space==space) return at;
    if(place_count>=PLACES) {overflowed=1;return 0;}
    Place *place=&work.places[place_count];
    place->x=(short)x;place->y=(short)y;place->z=(short)z;place->space=(unsigned short)space;place->next=*link;
    *link=(unsigned short)place_count;
    return place_count++;
}

static float square_root(float value);
static int rounded(float value);

static int read_ring(const Triangle *t,u32 faces,u32 first,u32 count) {
    static float normal[RING_FACES][3];
    if(faces<10 || faces>RING_FACES || count>2*RING_FACES) return 0;
    for(u32 i=0;i<faces;++i) {
        const Point *p=&work.points[t[i].v[0]],*q=&work.points[t[i].v[1]],*r=&work.points[t[i].v[2]];
        float u[3]={(float)(q->x-p->x),(float)(q->y-p->y),(float)(q->z-p->z)};
        float v[3]={(float)(r->x-p->x),(float)(r->y-p->y),(float)(r->z-p->z)},length=0;
        for(int k=0;k<3;++k) {
            int l=k==2 ? 0:k+1,m=k==0 ? 2:k-1;
            normal[i][k]=u[l]*v[m]-u[m]*v[l];length+=normal[i][k]*normal[i][k];
        }
        if(length<1.0f) return 0;
        length=1.0f/square_root(length);
        for(int k=0;k<3;++k) normal[i][k]*=length;
    }
    for(u32 i=0;i<faces;++i) {
        int neighbours=0;
        for(u32 j=0;j<faces;++j) {
            int shared=0;
            for(int a=0;a<3;++a) for(int b=0;b<3;++b) shared+=work.place[t[i].v[a]]==work.place[t[j].v[b]];
            if(i==j || shared!=2) continue;
            ++neighbours;
            if(normal[i][0]*normal[j][0]+normal[i][1]*normal[j][1]+normal[i][2]*normal[j][2]<.35f) return 0;
        }
        if(neighbours!=2) return 0;
    }
    for(u32 i=first;i<first+count;++i) {
        u32 used[8],sides=0;
        float sum[3]={0,0,0},length=0;
        for(u32 j=0;j<faces && sides<8;++j) {
            int touches=0;
            for(int k=0;k<3;++k) touches|=work.place[t[j].v[k]]==work.place[i];
            for(u32 n=0;n<sides && touches;++n) {
                const float *other=normal[used[n]];
                touches=normal[j][0]*other[0]+normal[j][1]*other[1]+normal[j][2]*other[2]<.98f;
            }
            if(!touches) continue;
            used[sides++]=j;
            for(int k=0;k<3;++k) sum[k]+=normal[j][k];
        }
        for(int k=0;k<3;++k) length+=sum[k]*sum[k];
        length=length>.01f ? 127.0f/square_root(length):0;
        for(int k=0;k<3;++k) work.normals[i].n[k]=(signed char)rounded(sum[k]*length);
    }
    return 1;
}

static int read_mesh(u32 *mesh,u32 space) {
    u32 material=U(mesh,MESH_MATERIAL),list=U(mesh,MESH_LIST),base=U(mesh,MESH_VERTICES);
    u32 count=H(mesh,MESH_VERTEX_COUNT),seams=H(mesh,MESH_SEAMS),lit;
    if(mesh_count>=MODEL_MESHES || !pointer(material,4) || !list ||
       !pointer(base,count*16) || !count || count>2048 || seams>16) return 0;
    lit=U(material,0)&MATERIAL_LIT ? CURVED:PAINTED;
    if(point_count+count+seams>POINTS) {overflowed=1;return 0;}
    const Point *source=(const Point *)base;
    for(u32 i=0;i<count && lit==CURVED;++i) {
        int length=0;
        for(int k=0;k<3;++k) length+=source[i].n[k]*source[i].n[k];
        if(length<110*110 || length>140*140) lit=LIT;
    }
    unsigned short slots[32];
    for(u32 i=0;i<32;++i) slots[i]=0xFFFF;
    u32 first=point_count,start=triangle_count;
    for(u32 i=0;i<count;++i) {
        work.points[first+i]=source[i];
        for(int k=0;k<3;++k) work.normals[first+i].n[k]=source[i].n[k];
        work.place[first+i]=(unsigned short)find_place(space,source[i].x,source[i].y,source[i].z);
    }
    Range *range=&work.ranges[mesh_count];
    range->low[0]=range->high[0]=source->s;range->low[1]=range->high[1]=source->t;
    for(u32 i=1;i<count;++i) for(int k=0;k<2;++k) {
        short value=k ? source[i].t:source[i].s;
        if(range->low[k]>value) range->low[k]=value;
        if(range->high[k]<value) range->high[k]=value;
    }
    for(u32 i=0;i<seams;++i) {
        work.points[first+count+i].flag=(unsigned short)i;
        work.place[first+count+i]=SEAM_PLACE;slots[i]=(unsigned short)(first+count+i);
    }
    const u32 *command=(const u32 *)list;
    u32 loads=0;
    for(u32 n=0;n<4096;++n,command+=2) {
        if(!pointer((u32)command,8)) goto unknown;
        u32 a=command[0],b=command[1],op=a>>24;
        if(op==0xDF) {
            if(overflowed || triangle_count==start) goto unknown;
            if(lit==PAINTED && read_ring(&work.triangles[0][start],triangle_count-start,first,count)) lit=RING;
            point_count+=count+seams;
            mesh_original[mesh_count]=triangle_count-start;mesh_loaded[mesh_count]=loads;mesh_moved[mesh_count]=0;mesh_shade[mesh_count]=(unsigned char)lit;meshes[mesh_count++]=mesh;
            return 1;
        }
        if(op==0x03) continue;
        if(op==0x01) {
            u32 loaded=(a>>12)&0xFF,end=(a>>1)&0x7F,offset=b-base;
            if(!loaded || end>32 || loaded>end || (offset&15) || offset/16+loaded>count) goto unknown;
            for(u32 i=0;i<loaded;++i) slots[end-loaded+i]=(unsigned short)(first+offset/16+i);
            loads+=loaded;
        } else if(op==0x05 || op==0x06) {
            for(u32 half=0;half<(op==0x05 ? 1u:2u);++half) {
                u32 word=half ? b:a;Triangle *t=&work.triangles[0][triangle_count];
                if(triangle_count>=TRIANGLES) {overflowed=1;goto unknown;}
                for(int k=0;k<3;++k) {
                    u32 slot=((word>>(16-8*k))&0xFF)>>1;
                    if(slot>=32 || slots[slot]==0xFFFF) goto unknown;
                    t->v[k]=slots[slot];
                }
                t->mesh=(unsigned short)mesh_count;++triangle_count;
            }
        } else goto unknown;
    }
unknown:
    triangle_count=start;
    return 0;
}

static float dot(const signed char *a,const signed char *b) {
    return (float)(a[0]*b[0]+a[1]*b[1]+a[2]*b[2])*(1.0f/(127.0f*127.0f));
}
static u32 edge_key(u32 a,u32 b) {
    u32 p=work.place[a],q=work.place[b];
    if(p==SEAM_PLACE || q==SEAM_PLACE || p==q) return 0;
    return p<q ? p<<16|q:q<<16|p;
}
static Edge *find_edge(u32 key) {
    u32 at=(key*2654435761u)>>17;
    for(u32 n=0;n<EDGES;++n,at=(at+1)&(EDGES-1))
        if(!work.edges[at].key || work.edges[at].key==key) return &work.edges[at];
    overflowed=1;
    return 0;
}
static float square_root(float value) {float root;__asm__("sqrt.s %0,%1":"=f"(root):"f"(value));return root;}
static int rounded(float value) {return (int)(value<0 ? value-.5f:value+.5f);}

static void bend(Edge *edge) {
    const Place *p=&work.places[edge->key>>16],*q=&work.places[edge->key&0xFFFF];
    float d[3]={(float)(q->x-p->x),(float)(q->y-p->y),(float)(q->z-p->z)};
    if(edge->cosine<.25f || edge->cosine>.9995f || (closed_only && edge->uses<2)) return;
    float along_a=(d[0]*edge->a[0]+d[1]*edge->a[1]+d[2]*edge->a[2])*(1.0f/(127.0f*127.0f*8.0f));
    float along_b=(d[0]*edge->b[0]+d[1]*edge->b[1]+d[2]*edge->b[2])*(1.0f/(127.0f*127.0f*8.0f));
    float move[3],length=0,span=d[0]*d[0]+d[1]*d[1]+d[2]*d[2];
    for(int k=0;k<3;++k) {move[k]=along_b*edge->b[k]-along_a*edge->a[k];length+=move[k]*move[k];}
    if(length<1.0f) return;
    float limit=.16f*.16f*span,narrow=.35f*.35f*edge->height;
    if(limit>narrow) limit=narrow;
    float scale=length>limit ? square_root(limit/length):1.0f;
    if(limit<1.0f) return;
    int x=rounded((p->x+q->x)*.5f+move[0]*scale),y=rounded((p->y+q->y)*.5f+move[1]*scale),z=rounded((p->z+q->z)*.5f+move[2]*scale);
    if(x<-32000 || x>32000 || y<-32000 || y>32000 || z<-32000 || z>32000) return;
    u32 middle=find_place(p->space,x,y,z);
    if(middle!=(edge->key>>16) && middle!=(edge->key&0xFFFF)) edge->middle=(unsigned short)middle;
}

static void heights(const Triangle *t,float out[3]) {
    const Point *p[3]={&work.points[t->v[0]],&work.points[t->v[1]],&work.points[t->v[2]]};
    float side[3][3],normal[3],area=0;
    for(int k=0;k<3;++k) {
        const Point *a=p[k],*b=p[k==2 ? 0:k+1];
        side[k][0]=(float)(b->x-a->x);side[k][1]=(float)(b->y-a->y);side[k][2]=(float)(b->z-a->z);
    }
    for(int k=0;k<3;++k) {
        int l=k==2 ? 0:k+1,m=k==0 ? 2:k-1;
        normal[k]=side[0][l]*side[1][m]-side[0][m]*side[1][l];area+=normal[k]*normal[k];
    }
    for(int k=0;k<3;++k) {
        float length=side[k][0]*side[k][0]+side[k][1]*side[k][1]+side[k][2]*side[k][2];
        out[k]=area>0 ? area/length:1e12f;
    }
}

#define TWO_TEXELS 128
static void follow_texture(Point *m,const Point *a,const Point *b,const Point *c,const Range *range) {
    float u[3]={(float)(b->x-a->x),(float)(b->y-a->y),(float)(b->z-a->z)};
    float v[3]={(float)(c->x-a->x),(float)(c->y-a->y),(float)(c->z-a->z)};
    float d[3]={m->x-(a->x+b->x)*.5f,m->y-(a->y+b->y)*.5f,m->z-(a->z+b->z)*.5f};
    float uu=0,uv=0,vv=0,du=0,dv=0;
    for(int k=0;k<3;++k) {uu+=u[k]*u[k];uv+=u[k]*v[k];vv+=v[k]*v[k];du+=d[k]*u[k];dv+=d[k]*v[k];}
    float whole=uu*vv-uv*uv;
    if(whole<.001f*uu*vv) return;
    float along=(du*vv-dv*uv)/whole,across=(dv*uu-du*uv)/whole;
    for(int k=0;k<2;++k) {
        short *value=k ? &m->t:&m->s;
        int from=k ? a->t:a->s,to_b=(k ? b->t:b->s)-from,to_c=(k ? c->t:c->s)-from;
        int moved=*value+rounded(along*to_b+across*to_c);
        int low=range->low[k]-TWO_TEXELS,high=range->high[k]+TWO_TEXELS;
        moved=moved<low ? low:moved>high ? high:moved;
        *value=(short)(moved<-32768 ? -32768:moved>32767 ? 32767:moved);
    }
}

static u32 middle_point(u32 a,u32 b,u32 c,const Edge *edge,u32 mesh) {
    u32 shade=mesh_shade[mesh];
    u32 key=a<b ? a<<16|b:b<<16|a,at=(key*2654435761u)>>17;
    for(u32 n=0;n<MIDDLES;++n,at=(at+1)&(MIDDLES-1)) {
        Middle *middle=&work.middles[at];
        if(middle->key==key) return middle->point;
        if(middle->key) continue;
        if(point_count>=POINTS) break;
        const Point *p=&work.points[a],*q=&work.points[b];
        const Place *place=&work.places[edge->middle];
        const signed char *pn=work.normals[a].n,*qn=work.normals[b].n;
        signed char *mn=work.normals[point_count].n;
        Point *m=&work.points[point_count];
        for(int k=0;k<3;++k) m->n[k]=(signed char)(shade==PAINTED || shade==RING ?
            ((unsigned char)p->n[k]+(unsigned char)q->n[k])>>1:(p->n[k]+q->n[k])/2);
        if(shade>=CURVED) {
            float n[3],length=0;
            for(int k=0;k<3;++k) {n[k]=(float)(pn[k]+qn[k]);length+=n[k]*n[k];}
            length=length<1.0f ? 0:127.0f/square_root(length);
            for(int k=0;k<3;++k) {
                mn[k]=length>0 ? (signed char)rounded(n[k]*length):pn[k];
                if(shade==CURVED) m->n[k]=mn[k];
            }
        }
        m->x=place->x;m->y=place->y;m->z=place->z;m->flag=p->flag;
        m->s=(short)((p->s+q->s)>>1);m->t=(short)((p->t+q->t)>>1);m->alpha=(unsigned char)((p->alpha+q->alpha)>>1);
        if(shade<CURVED || dot(pn,qn)>.97f)
            if(work.place[c]!=SEAM_PLACE) follow_texture(m,p,q,&work.points[c],&work.ranges[mesh]);
        work.place[point_count]=edge->middle;
        middle->key=key;middle->point=(unsigned short)point_count;
        return point_count++;
    }
    overflowed=1;
    return a;
}

static void add_triangle(Triangle *out,u32 *count,u32 mesh,u32 a,u32 b,u32 c) {
    if(*count>=TRIANGLES) {overflowed=1;return;}
    Triangle *t=&out[(*count)++];
    t->v[0]=(unsigned short)a;t->v[1]=(unsigned short)b;t->v[2]=(unsigned short)c;t->mesh=(unsigned short)mesh;
}

static int split(void) {
    const Triangle *in=work.triangles[0];Triangle *out=work.triangles[1];
    for(u32 i=0;i<EDGES;++i) work.edges[i].key=0;
    for(u32 i=0;i<MIDDLES;++i) work.middles[i].key=0;
    float height[3];
    for(u32 i=0;i<triangle_count;++i) for(int k=0;k<3;++k) {
        int curved=mesh_shade[in[i].mesh]>=CURVED;
        if(!k) heights(&in[i],height);
        u32 a=in[i].v[k],b=in[i].v[k==2 ? 0:k+1],key=edge_key(a,b);
        if(!key) continue;
        Edge *edge=find_edge(key);
        if(!edge) return 0;
        if(work.place[a]>work.place[b]) {u32 swap=a;a=b;b=swap;}
        float cosine=curved ? dot(work.normals[a].n,work.normals[b].n):2.0f;
        if(!edge->key) {edge->uses=0;edge->height=1e12f;}
        ++edge->uses;
        if(edge->height>height[k]) edge->height=height[k];
        if(edge->key && edge->cosine<=cosine) continue;
        edge->key=key;edge->cosine=cosine;edge->middle=0;
        for(int n=0;n<3;++n) {edge->a[n]=work.normals[a].n[n];edge->b[n]=work.normals[b].n[n];}
    }
    u32 places=place_count;
    for(u32 i=0;i<EDGES;++i) if(work.edges[i].key) bend(&work.edges[i]);
    if(overflowed || places==place_count) return 0;
    u32 count=0;
    for(u32 i=0;i<mesh_count;++i) work.moved[i]=0;
    for(u32 i=0;i<triangle_count;++i) {
        u32 v[3]={in[i].v[0],in[i].v[1],in[i].v[2]},m[3],mask=0,mesh=in[i].mesh;
        for(int k=0;k<3;++k) {
            u32 a=v[k],b=v[k==2 ? 0:k+1],key=edge_key(a,b);
            Edge *edge=key ? find_edge(key):0;
            m[k]=0;
            if(!edge || !edge->middle) continue;
            m[k]=middle_point(a,b,v[k==0 ? 2:k-1],edge,mesh);mask|=1u<<k;
            const Point *p=&work.points[a],*q=&work.points[b],*n=&work.points[m[k]];
            float x=n->x-(p->x+q->x)*.5f,y=n->y-(p->y+q->y)*.5f,z=n->z-(p->z+q->z)*.5f,moved=x*x+y*y+z*z;
            if(work.moved[mesh]<moved) work.moved[mesh]=moved;
        }
        if(!mask) {add_triangle(out,&count,mesh,v[0],v[1],v[2]);continue;}
        if(mask==7) {
            add_triangle(out,&count,mesh,v[0],m[0],m[2]);add_triangle(out,&count,mesh,m[0],v[1],m[1]);
            add_triangle(out,&count,mesh,m[2],m[1],v[2]);add_triangle(out,&count,mesh,m[0],m[1],m[2]);
            continue;
        }
        int turn=0;
        if(mask==2 || mask==6) turn=1;
        else if(mask==4 || mask==5) turn=2;
        u32 a=v[turn],b=v[(turn+1)%3],c=v[(turn+2)%3],ab=m[turn],bc=m[(turn+1)%3];
        if(mask==1 || mask==2 || mask==4) {
            add_triangle(out,&count,mesh,a,ab,c);add_triangle(out,&count,mesh,ab,b,c);
        } else {
            add_triangle(out,&count,mesh,ab,b,bc);add_triangle(out,&count,mesh,a,ab,bc);add_triangle(out,&count,mesh,a,bc,c);
        }
    }
    if(overflowed) return 0;
    for(u32 i=0;i<mesh_count;++i) mesh_moved[i]+=square_root(work.moved[i]);
    work.triangles[1]=work.triangles[0];work.triangles[0]=out;triangle_count=count;
    return 1;
}

static u32 write_mesh(const Triangle *t,u32 count,u32 seams,unsigned char *memory,u32 *list,u32 *loads) {
    u32 slots[32],used=seams,bytes=0,done=0;
    Point *point=(Point *)memory;
    u32 *command=0;
    u32 commands=0,points=0;
    for(int writing=0;writing<=(memory ? 1:0);++writing) {
        if(writing) {command=(u32 *)(memory+points*16+sizeof(Header));*list=(u32)command;}
        done=0;points=commands=0;
        while(done<count) {
            u32 end=done;used=seams;
            while(end<count) {
                u32 added=0,fresh[3];
                for(int k=0;k<3;++k) {
                    u32 v=t[end].v[k],known=work.place[v]==SEAM_PLACE;
                    for(u32 i=seams;i<used && !known;++i) known=slots[i]==v;
                    for(u32 i=0;i<added && !known;++i) known=fresh[i]==v;
                    if(!known) fresh[added++]=v;
                }
                if(used+added>32) break;
                for(u32 i=0;i<added;++i) slots[used++]=fresh[i];
                ++end;
            }
            if(writing && used>seams) {
                for(u32 i=seams;i<used;++i) point[points+i-seams]=work.points[slots[i]];
                command[0]=0x01000000u|(used-seams)<<12|used<<1;command[1]=(u32)&point[points];command+=2;
            }
            commands+=used>seams;points+=used-seams;
            for(;done<end;) {
                u32 word[2]={0,0},pair=end-done>=2 ? 2:1;
                if(writing) {
                    for(u32 n=0;n<pair;++n) for(int k=0;k<3;++k) {
                        u32 v=t[done+n].v[k],slot;
                        if(work.place[v]==SEAM_PLACE) slot=work.points[v].flag;
                        else for(slot=seams;slots[slot]!=v;++slot);
                        word[n]|=slot<<(17-8*k);
                    }
                    command[0]=word[0]|(pair==2 ? 0x06000000u:0x05000000u);command[1]=word[1];command+=2;
                }
                ++commands;done+=pair;
            }
        }
        if(writing) {command[0]=0xDF000000u;command[1]=0;}
        ++commands;
    }
    bytes=points*16+sizeof(Header)+commands*8;
    if(loads) *loads=points;
    return (bytes+15)&~15u;
}

static u32 triangles_of(u32 mesh,u32 *start) {
    u32 first=*start,end=first;
    while(end<triangle_count && work.triangles[0][end].mesh==mesh) ++end;
    *start=end;
    return end-first;
}

static void read_model(const u32 *parts) {
    static struct {const u32 *node;u32 child,space;} path[DEPTH];
    u32 part=0,closest=0;
    for(;part<512;++part) {
        if(!closest && parts[part]==0xFFFFFFFFu) {
            if(parts[-1]!=KIND_CLOSEST || parts[part+1]!=0x416C744Eu) return;
            closest=1;++part;continue;
        }
        if(closest && !parts[part]) return;
        if(!pointer(parts[part],0x20)) continue;
        int depth=0;
        path[0].node=(const u32 *)parts[part];path[0].child=0;path[0].space=++space_count;
        while(depth>=0) {
            const u32 *node=path[depth].node;
            u32 type=node[0],count=node[5],children=node[6],child=path[depth].child++;
            if(count>4096 || child>=count || !pointer(children,count*4)) {--depth;continue;}
            u32 next=((const u32 *)children)[child];
            if(!pointer(next,0x40)) continue;
            if(type==0x3064) {
                int known=0;
                for(u32 i=0;i<mesh_count && !known;++i) known=meshes[i]==(u32 *)next;
                if(!known) read_mesh((u32 *)next,path[depth].space);
                continue;
            }
            u32 kind=U(next,0);
            if(kind!=0x3064 && kind!=0x5064 && kind!=0x5065 && kind!=0x5066 && kind!=0xD064 && kind!=0xD065 && kind!=0xD066) continue;
            if(depth+1>=DEPTH || space_count>=0xFFF0u) continue;
            ++depth;
            path[depth].node=(const u32 *)next;path[depth].child=0;
            path[depth].space=type==0x5066 || (kind&0xF000)==0xD000 ? ++space_count:path[depth-1].space;
        }
    }
}

static int is_rebuilt(const u32 *parts,const u32 *mesh) {
    static const unsigned char rebuilt[]={0x07,0x0A,0x0B,0x0C,0x0D};
    for(u32 i=0;i<sizeof(rebuilt);++i) {
        for(u32 n=0;n<=rebuilt[i];++n) if(parts[n]==0xFFFFFFFFu) return 0;
        const u32 *node=(const u32 *)parts[rebuilt[i]];
        for(int depth=0;depth<8 && pointer((u32)node,0x20) && node[5] && node[5]<=64 && pointer(node[6],node[5]*4);++depth) {
            const u32 *children=(const u32 *)node[6];
            if(node[0]==0x3064) {
                for(u32 c=0;c<node[5];++c) if(children[c]==(u32)mesh) return 1;
                break;
            }
            node=(const u32 *)children[0];
        }
    }
    return 0;
}

static void smooth_model(const u32 *parts,int pod,int jointed) {
    u32 block=0,size=0;
    while(block<BLOCKS && blocks[block].memory) ++block;
    if(block==BLOCKS || !prepare()) return;
    for(u32 i=0;i<PLACES;++i) work.place_heads[i]=0;
    closed_only=jointed;
    point_count=place_count=1;triangle_count=mesh_count=space_count=0;overflowed=0;
    read_model(parts);
    if(overflowed) return;
    u32 before=triangle_count;
    for(int pass=0;pass<PASSES && split();++pass);
    if(triangle_count==before) return;
    for(u32 i=0,start=0;i<mesh_count;++i) {
        u32 first=start,count=triangles_of(i,&start);
        if(count>mesh_original[i]) size+=write_mesh(&work.triangles[0][first],count,H(meshes[i],MESH_SEAMS),0,0,0);
    }
    unsigned char *memory=recomp_alloc(size+16);
    if(!memory) return;
    blocks[block].memory=memory;blocks[block].model=(u32)parts;
    memory=(unsigned char *)(((u32)memory+15)&~15u);
    for(u32 i=0,start=0;i<mesh_count;++i) {
        u32 first=start,count=triangles_of(i,&start);
        if(count<=mesh_original[i] || record_count>=RECORDS || (pod && is_rebuilt(parts,meshes[i]))) continue;
        Record *record=&records[record_count++];
        record->mesh=meshes[i];record->native=U(meshes[i],MESH_LIST);record->block=(unsigned short)block;
        u32 loads;
        memory+=write_mesh(&work.triangles[0][first],count,H(meshes[i],MESH_SEAMS),memory,&record->smooth,&loads);
        Header *header=(Header *)record->smooth-1;
        header->mark=HEADER_MARK;header->native=record->native;header->moved=loads==mesh_loaded[i] ? 1e9f:mesh_moved[i];
        if(smooth_shown) U(meshes[i],MESH_LIST)=record->smooth;
        ++racer_smooth_meshes;racer_smooth_before+=mesh_original[i];racer_smooth_after+=count;
    }
    ++racer_smooth_models;
}

u32 *racer_native_load_model(int number);
RECOMP_PATCH u32 *func_800305E8(int number) {
    u32 *parts=racer_native_load_model(racer_rom_model(number));
    if(parts) {
        racer_shape_pod_model(number,parts);
        u32 kind=parts[-1];
        if(kind==KIND_POD || kind==KIND_CLOSEST) smooth_model(parts,1,0);
        else if(kind==KIND_PART) smooth_model(parts,0,0);
        else if(kind==KIND_FIGURE) smooth_model(parts,0,1);
    }
    return parts;
}

void racer_retire_smooth_models(unsigned int first_free) {
    for(u32 b=0;b<BLOCKS;++b) if(blocks[b].memory && blocks[b].model>=first_free) {
        for(u32 i=0;i<record_count;) {
            if(records[i].block!=b) {++i;continue;}
            if((u32)records[i].mesh<first_free) U(records[i].mesh,MESH_LIST)=records[i].native;
            records[i]=records[--record_count];
        }
        recomp_free(blocks[b].memory);blocks[b].memory=0;
    }
}

void racer_show_smooth_models(int shown) {
    if(shown==smooth_shown) return;
    smooth_shown=shown;
    for(u32 i=0;i<record_count;++i) U(records[i].mesh,MESH_LIST)=shown ? records[i].smooth:records[i].native;
}

#define PIXELS .4f
#define EXCHANGED 64u
static struct {u32 *mesh,smooth;} exchanged[EXCHANGED];
static u32 exchanged_count;
unsigned int racer_frame_native_meshes;
static float length3(float x,float y,float z) {return square_root(x*x+y*y+z*z);}
void racer_select_model_detail(void *const *batches,int count) {
    if(!smooth_shown || !record_count || (unsigned int)racer_model_stack_index>=33 || count>8192) return;
    const float *model=racer_model_stack[racer_model_stack_index];
    float units=length3(model[0],model[1],model[2]);
    if(!(units>0)) return;
    for(int i=0;i<count && exchanged_count<EXCHANGED;++i) {
        u32 *mesh=(u32 *)batches[i],list=U(mesh,MESH_LIST);
        if(list<RACER_BASE_RDRAM_END) continue;
        const Header *header=(const Header *)list-1;
        if(header->mark!=HEADER_MARK) continue;
        if(!racer_drawing_mirror_image) {
            const float *box=(const float *)(mesh+2);
            float middle[3],centre[3];
            for(int k=0;k<3;++k) middle[k]=(box[k]+box[3+k])*.5f;
            for(int k=0;k<3;++k) centre[k]=model[9+k]+model[k]*middle[0]+model[3+k]*middle[1]+model[6+k]*middle[2];
            RacerSight at=racer_sight(centre);
            float near=at.distance-length3(box[3]-middle[0],box[4]-middle[1],box[5]-middle[2])*units;
            if(!(near>0) || header->moved*units*at.lens*120.0f*racer_font_resolution_scale()>PIXELS*near) continue;
        }
        exchanged[exchanged_count].mesh=mesh;exchanged[exchanged_count++].smooth=list;
        U(mesh,MESH_LIST)=header->native;
        ++racer_frame_native_meshes;
    }
}
void racer_restore_model_detail(void) {
    while(exchanged_count) {--exchanged_count;U(exchanged[exchanged_count].mesh,MESH_LIST)=exchanged[exchanged_count].smooth;}
}
