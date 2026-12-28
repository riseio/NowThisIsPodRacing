#pragma once
#include "gameplay.h"
enum { RACER_PROFILE_NAME_LENGTH=16 };
extern char racer_profile_name_input[RACER_PROFILE_NAME_LENGTH+1];
void racer_profile_names_prepare(void);
const char *racer_saved_profile_name(unsigned int);
const char *racer_live_profile_name(unsigned int);
void racer_profile_names_store(unsigned int,unsigned int);
void racer_profile_names_load(unsigned int,unsigned int);
int racer_profile_names_begin(int);
void racer_profile_names_commit(void);
void racer_finish_profile_name(void);
void racer_render_profile_names(void);
