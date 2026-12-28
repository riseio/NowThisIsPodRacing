#pragma once
#include "season.h"
enum {RACER_COURSE_NATIVE,RACER_COURSE_CHAMPIONSHIP,RACER_COURSE_NATIVE_CONSUMED};
int racer_championship_course(unsigned char *,int entering);
int racer_championship_owns_screen(void);
void racer_render_championship(void);
void racer_update_championship(void);
int racer_championship_pilot(unsigned int index);
unsigned int racer_championship_racers(void);
