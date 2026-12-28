#include "native_ui.h"
#include "menu_bounds.h"

extern unsigned char racer_roster_ref_8011A508[];
extern int racer_shop_moving,racer_roster_ref_800A4BBC;
extern short racer_roster_ref_800A4BC0;
extern int racer_pilot_cursor,racer_visible_pilot_count;
extern int racer_upgrades_cursor;
extern int racer_crew_available;
extern int racer_shop_confirming;
static void *subject;
static void *focus[5];
static int focus_count;
static int screen=-1,phase=-1,selection=-1,measured,fitted;
static float bounds[4],frame[4],lens[3]={1,0,0},original_projection[16];
static int original_available,settled,have_pose,have_bounds;
static float previous_pose[16],fit_bounds[4];
static int fit_valid;
static float lens_to[3]={1,0,0};
static int manual_camera;
static unsigned int advanced_frame;
static unsigned int selection_fit_frame;
static void *inventory_icons[8];
static void *preview_roots[13];
static int preview_root_count;
static float native_projection[16],preview_projection[16];
const float *racer_menu_subject_projection(const void *node) {
    if(original_available)for(int i=0;i<preview_root_count;++i)
        if(preview_roots[i]==node)return preview_projection;
    return 0;
}
static const float inventory_projection[16]={1,0,0,0,0,0,1.002002f,1,0,1.3333333f,0,0,0,0,-10.01001f,0};
int racer_menu_icon_index(void *node) {
    if(!racer_hangar || *(int *)(racer_hangar+8)!=8 || *(int *)(racer_hangar+0x10)!=1) return -1;
    for(int i=0;i<8;++i) if(inventory_icons[i]==node) return i;
    return -1;
}
const float *racer_menu_icon_projection(void) {return inventory_projection;}
extern unsigned int racer_menu_buttons_held[4];
extern float racer_model_stack[33][12],racer_model_camera_origin[3];
extern int racer_model_stack_index,racer_camera_relative_models,racer_matrix_dirty;
extern double racer_frame_delta_seconds;
int racer_menu_composition_cut;
int racer_menu_scoped_models;

static void place_inventory_icons(int index) {
    float saved[16],origin[3];int relative=racer_camera_relative_models;
    for(int j=0;j<16;++j) {saved[j]=racer_view_projection[j];racer_view_projection[j]=inventory_projection[j];}
    for(int j=0;j<3;++j) {origin[j]=racer_model_camera_origin[j];racer_model_camera_origin[j]=0;}
    racer_camera_relative_models=1;
    for(int i=0;i<8;++i) {
        void **model=*(void ***)(racer_roster_ref_8011A508+0x238+i*4);
        inventory_icons[i]=model ? model[0]:0;
        float card[4];racer_native_upgrade_card(i,card);
        if(model && model[0]) {
            float *old=(float *)((unsigned char *)model[0]+0x1C),pose[16];
            const float *camera=racer_viewports[index].camera_transform;
            for(int row=0;row<4;++row) for(int col=0;col<4;++col) {
                pose[row*4+col]=col==3 ? row==3:0;
                if(col<3) for(int j=0;j<3;++j)
                    pose[row*4+col]+=(old[row*3+j]-(row==3 ? camera[12+j]:0))*camera[col*4+j];
            }
            void func_80017BA8(void *,const float *);func_80017BA8(model[0],pose);
            racer_menu_show_ui_model_color(model[0]);racer_menu_place_ui_model(model[0],card);
        }
    }
    for(int j=0;j<16;++j) racer_view_projection[j]=saved[j];
    for(int j=0;j<3;++j) racer_model_camera_origin[j]=origin[j];
    racer_camera_relative_models=relative;
}

static void reset_bounds(void) {
    bounds[0]=bounds[1]=1.0e30f;
    bounds[2]=bounds[3]=-1.0e30f;
    measured=0;
}

void racer_release_menu_composition(unsigned int first_free) {
    unsigned int address=(unsigned int)subject;
    if(address>=first_free && address<RACER_BASE_RDRAM_END) {
        subject=0;focus_count=0;fitted=fit_valid=0;reset_bounds();
    }
}

void racer_compose_menu_scene(int index) {
    original_available=racer_menu_composition_cut=0;
    racer_menu_scoped_models=0;
    preview_root_count=0;
    if(index==-1) {
        float rect[4];
        int state=racer_hangar ? *(int *)(racer_hangar+8):-1;
        int mode=racer_hangar ? *(int *)(racer_hangar+0x10):-1;
        if(!racer_hangar || !racer_menu_preview(rect) || state!=screen || mode!=phase) {
            subject=0;focus_count=0;screen=phase=selection=-1;
            fitted=fit_valid=settled=have_pose=have_bounds=manual_camera=0;
            lens[0]=lens_to[0]=1;lens[1]=lens[2]=lens_to[1]=lens_to[2]=0;
            reset_bounds();
        }
        return;
    }
    if(index!=1 || !racer_hangar) return;
    float rect[4];if(!racer_menu_preview(rect)) return;
    for(int i=0;i<16;++i)native_projection[i]=racer_view_projection[i];
    int state=*(int *)(racer_hangar+8),mode=*(int *)(racer_hangar+0x10);
    int crew=state==7 && mode==1;
    int shop=state==4 || (state==7 && mode==0);
    int cursor=shop ? racer_pilot_cursor : crew ? racer_crew_available : 0;
    if(crew && (cursor<=0 || cursor>3)) cursor=1;
    int selection_key=state==8 && mode==1 ? cursor+((racer_upgrades_cursor+1)<<2) : cursor;
    if(shop && (cursor<0 || cursor>=racer_visible_pilot_count || cursor>=35)) return;
    void **table=*(void ***)(racer_roster_ref_8011A508+(crew ? 0xCC : shop ? 0x188 : 0x3C)+cursor*4);
    void *root=table ? table[0] : 0;
    focus_count=0;
    if(root && !shop && !crew) {
        for(int i=1;i<=5;++i) if(table[i]) focus[focus_count++]=table[i];
    }
    if(root && !focus_count) focus[focus_count++]=root;
    if((state==9 && (mode==0 || mode==1 || mode==3)) || (state==8 && mode==1)) {
        if(root && selection_fit_frame!=racer_graphics_frame_number) {
            selection_fit_frame=racer_graphics_frame_number;
            racer_menu_place_selection_pod(root,table,rect);
        }
        if(state==8) {place_inventory_icons(index);racer_menu_scoped_models=1;}
        return;
    }
    if(!root) {
        if(screen!=state || phase!=mode) return;
        goto apply_lens;
    }
    int subject_changed=screen!=state || phase!=mode || selection!=selection_key || subject!=root;
    int changed=subject_changed;
    for(int i=0;i<4;++i) if(frame[i]!=rect[i]) changed=1;
    int resizing=changed && !subject_changed && fit_valid;
    if(changed) {
        racer_menu_composition_cut=1;
        if(screen!=state || phase!=mode) {
            lens[0]=1;lens[1]=lens[2]=0;
        }
        for(int i=0;i<3;++i) lens_to[i]=lens[i];
        fitted=settled=have_pose=have_bounds=manual_camera=0;reset_bounds();
        if(subject_changed) fit_valid=0;
        if(resizing) {for(int i=0;i<4;++i) bounds[i]=fit_bounds[i];measured=1;}
        subject=root;screen=state;phase=mode;selection=selection_key;
        for(int i=0;i<4;++i) frame[i]=rect[i];
    }
    unsigned int held=racer_menu_buttons_held[0];
    if(state==8 && mode==0 && fitted && held!=0xFFFFFFFFu && (held&0x3FFFCu)) manual_camera=1;
    if(!resizing && !manual_camera) {
        int stable=have_pose && have_bounds && !racer_shop_moving && !racer_roster_ref_800A4BBC &&
            (!shop || !racer_shop_confirming) &&
            (racer_roster_ref_800A4BC0==0 || racer_roster_ref_800A4BC0==5);
        float *pose=racer_viewports[index].camera_transform;
        for(int i=0;i<16;++i) {
            if(__builtin_fabsf(pose[i]-previous_pose[i])>.0001f*(1+__builtin_fabsf(pose[i]))) stable=0;
            previous_pose[i]=pose[i];
        }
        settled=stable ? settled+1 : 0;
        have_pose=1;have_bounds=measured;
    }
    reset_bounds();
    static float frozen_back;
    if(changed) frozen_back=0;
    if(manual_camera && frozen_back>0) {
        const float *p=racer_view_projection;
        float forward[3]={p[3],p[7],p[11]};
        float length=forward[0]*forward[0]+forward[1]*forward[1]+forward[2]*forward[2];
        if(length>.000001f) for(int j=0;j<4;++j)
            racer_view_projection[12+j]+=frozen_back*(forward[0]*p[j]+forward[1]*p[4+j]+forward[2]*p[8+j])/length;
    }
    if(!manual_camera) {
        float depth[2];
        frozen_back=0;
        if(racer_menu_model_depth(root,focus,focus_count,racer_view_projection,depth)) {
            float back=10+(depth[1]-depth[0])*.75f-depth[0];
            const float *p=racer_view_projection;
            float forward[3]={p[3],p[7],p[11]};
            float length=forward[0]*forward[0]+forward[1]*forward[1]+forward[2]*forward[2];
            if(back>0 && length>.000001f) {
                frozen_back=back;
                for(int j=0;j<4;++j)
                    racer_view_projection[12+j]+=back*(forward[0]*p[j]+forward[1]*p[4+j]+forward[2]*p[8+j])/length;
            }
        }
    }
    if(!manual_camera) measured=racer_menu_model_bounds(root,focus,focus_count,racer_view_projection,bounds);
    if(measured && !manual_camera) {
        RacerViewport *view=&racer_viewports[index];
        int wide=recomp_get_target_aspect_ratio(4.0f/3.0f)>4.0f/3.0f;
        float vx=wide ? 0 : view->left,vy=wide ? 0 : view->top;
        float vw=wide ? 320 : view->right-view->left;
        float vh=wide ? 240 : view->bottom-view->top;
        if(fit_valid && settled>0) for(int i=0;i<2;++i) {
            if(fit_bounds[i]<bounds[i]) bounds[i]=fit_bounds[i];
            if(fit_bounds[i+2]>bounds[i+2]) bounds[i+2]=fit_bounds[i+2];
        }
        float dx=bounds[2]-bounds[0],dy=bounds[3]-bounds[1];
        if(dx>.00001f && dy>.00001f && vw>0 && vh>0) {
            int titled=shop;
            float content_top=rect[1]+(titled ? 27 : 6),content_bottom=rect[1]+rect[3]-7;
            float sx=(rect[2]-14)*1.65f/vw/dx,sy=(content_bottom-content_top)*1.65f/vh/dy;
            float scale=sx<sy ? sx : sy;
            if(scale>.001f && scale<100) {
                lens_to[0]=scale;
                lens_to[1]=(rect[0]+rect[2]*.5f-vx)*2/vw-1-scale*(bounds[0]+bounds[2])*.5f;
                lens_to[2]=1-((content_top+content_bottom)*.5f-vy)*2/vh-scale*(bounds[1]+bounds[3])*.5f;
                for(int i=0;i<4;++i) fit_bounds[i]=bounds[i];
                fitted=fit_valid=1;
                if(subject_changed) for(int i=0;i<3;++i) lens[i]=lens_to[i];
                if(resizing) racer_menu_composition_cut=1;
            }
        }
    }
apply_lens:
    if(advanced_frame!=racer_graphics_frame_number) {
        advanced_frame=racer_graphics_frame_number;
        for(int i=0;i<3;++i) lens[i]=lens_to[i];
    }
    reset_bounds();
    for(int i=0;i<16;++i) original_projection[i]=racer_view_projection[i];
    for(int i=0;i<4;++i) {
        racer_view_projection[i*4]=original_projection[i*4]*lens[0]+original_projection[i*4+3]*lens[1];
        racer_view_projection[i*4+1]=original_projection[i*4+1]*lens[0]+original_projection[i*4+3]*lens[2];
    }
    original_available=1;
    preview_root_count=!root ? 0:shop || crew ? 1:racer_menu_vehicle_roots(table,preview_roots);
    if(shop || crew)preview_roots[0]=root;
    racer_menu_scoped_models=preview_root_count!=0;
    for(int i=0;i<16;++i) {
        preview_projection[i]=racer_view_projection[i];
        racer_view_projection[i]=native_projection[i];
    }
}

int racer_menu_composition_projection(float matrix[16],float adjustment[3]) {
    if(!original_available) return 0;
    for(int i=0;i<16;++i) matrix[i]=original_projection[i];
    for(int i=0;i<3;++i) adjustment[i]=lens[i];
    return 1;
}
