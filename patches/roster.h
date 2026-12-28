#pragma once
#define RACER_PILOTS 40
#define RACER_CATALOG_CAPACITY 1024
extern int racer_catalog_cursor,racer_catalog_size;
extern unsigned int racer_catalog_ids[RACER_CATALOG_CAPACITY];
extern unsigned int racer_catalog_info[RACER_CATALOG_CAPACITY][13];
extern float racer_catalog_stats[RACER_CATALOG_CAPACITY][15];
int racer_select_catalog_pilot(int index,int player);
int racer_get_catalog_pilot(unsigned int resident);
unsigned int racer_resident_base_pilot(unsigned int resident);
int racer_get_pilot_key(unsigned int pilot,unsigned int *key);
unsigned int racer_get_pilot_count(void);
int racer_find_pilot_key(const unsigned int *key);
int racer_get_saved_catalog_pilot(unsigned int slot);
extern int racer_catalog_registration_open;
extern int racer_roster_voice_source[RACER_PILOTS];
extern unsigned int racer_roster_info[RACER_PILOTS][13];
extern float racer_roster_stats[RACER_PILOTS][15];
extern float racer_roster_geometry[RACER_PILOTS][27];
extern unsigned int racer_roster_selection[RACER_PILOTS][2];
void racer_initialize_roster(void);
