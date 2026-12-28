#include "gameplay.h"

extern unsigned char racer_roster_ref_8011A508[];
typedef struct NameHolderNode {
    unsigned int type,flags04,flags08;
    unsigned short flags0C;short material_flags;
    void *material;int count;struct NameHolderNode **children;
} NameHolderNode;

int racer_selection_hides_model(const void *node) {
    if(!racer_hangar)return 0;
    int state=*(int *)(racer_hangar+8);
    if(state!=9 && state!=2)return 0;
    if(state==9) {
        void **pilot=*(void ***)(racer_roster_ref_8011A508+0x70);
        if(pilot && pilot[0]==node)return 1;
    }
    void **banner=*(void ***)(racer_roster_ref_8011A508+0x18);
    if(banner && banner[0]==node)return 1;
    NameHolderNode **projector=*(NameHolderNode ***)(racer_roster_ref_8011A508+0x10);
    if(projector) {
        NameHolderNode *body=projector[1],*frame=projector[4];
        if(body && frame && body->type==0xD065 && body->count==10 && body->children &&
           frame->type==0xD065 && frame->count==2) {
            if(node==frame || node==body->children[6])return 1;
        }
    }
    return 0;
}
