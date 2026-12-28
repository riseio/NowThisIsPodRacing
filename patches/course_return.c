#include "gameplay.h"

static unsigned char *return_owner;
static unsigned char return_source,return_circuit;
void func_80024704(void *);
void func_80024874(void *);

void racer_retain_course_return(unsigned char *hang) {
    if(return_owner==hang) return;
    return_owner=hang;
    return_source=hang[0x5D];return_circuit=hang[0x5E];
}

void racer_restore_course_return(unsigned char *hang) {
    unsigned char *owner=return_owner;
    return_owner=0;
    if(!owner || owner!=hang) return;
    hang[0x5D]=return_source;hang[0x5E]=return_circuit;
}

void racer_resume_native_course(unsigned char *hang) {
    racer_restore_course_return(hang);
    func_80024704(hang);
    func_80024874(hang);
}

void racer_update_course_return(void) {
    if(!racer_hangar || racer_hangar!=return_owner) {return_owner=0;return;}
    int state=*(int *)(racer_hangar+8);
    if(state==1 || state==9) return_owner=0;
}
