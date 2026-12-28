#pragma once
#include "graphics.h"
#include "gameplay.h"
#include "format.h"

#define RACER_UI_INK 0xF5F8FFFFu
#define RACER_UI_GOLD 0xFFDA35FFu
#define RACER_UI_MUTED 0xB4C1D0FFu
#define RACER_UI_PANEL 0x0B2430D0u
#define RACER_UI_HIGHLIGHT 0x174451D0u
#define RACER_UI_HEADER 0x103945D0u
#define RACER_UI_BORDER 0x478C8CD8u
#define RACER_UI_BETTER 0x77FF91FFu
#define RACER_UI_WORSE 0xFF7770FFu
#define RACER_UI_CHANGED 0x7EDFFFFFu
#define RACER_UI_DISABLED 0x788592FFu
#define RACER_UI_ACCENT 0x46BDFFFFu
extern unsigned int racer_roster_ref_800A4BA4[4];
#define racer_menu_buttons_pressed racer_roster_ref_800A4BA4
enum {RACER_MENU_Z=0x100,RACER_MENU_UP=0x4000,RACER_MENU_DOWN=0x8000,
    RACER_MENU_LEFT=0x10000,RACER_MENU_RIGHT=0x20000};
void racer_draw_text(Gfx **,const char *,float,float,float,unsigned int,unsigned int);
float racer_measure_text(const char *,float,unsigned int);
float racer_ui_left(void);
float racer_ui_right(void);
typedef struct {float top,step,height;} RacerUiRows;
RacerUiRows racer_ui_rows(float,float,unsigned int,float);
void racer_native_color(unsigned int);
void racer_native_rect(unsigned int,float,float,float,float,unsigned int);
void racer_native_text(unsigned int,const char *,float,float,float,float,unsigned int);
void racer_name_summary(char *,unsigned int,const char *,float,float);
void racer_native_name(unsigned int,const char *,float,float,float,float,unsigned int);
void racer_native_shadow_text(unsigned int,const char *,float,float,float,float,unsigned int);
void racer_native_title(unsigned int,const char *,float,float,float,float);
void racer_native_value(unsigned int,const char *,float,float,float,float,unsigned int);
void racer_native_upgrade_card(int,float *);
void racer_native_upgrade_card_bounds(int,float *);
void racer_native_wallet(unsigned int,unsigned int,float,float,float);
void racer_native_course_record(unsigned int,unsigned int,int,float,float,float,int);
void racer_native_course_grid(unsigned int,float,float,float,float,int);
void racer_native_track_details(unsigned int,float,float,float,float,unsigned int,unsigned int,unsigned int,unsigned int);
void racer_native_track_picker(unsigned int,float,float,float,float,int,unsigned int,unsigned int,unsigned int);
void racer_native_centered_text(unsigned int,const char *,float,float,float,float,unsigned int);
void racer_native_wrap(unsigned int,const char *,float,float,float,float,int,unsigned int);
const char *racer_stat_name(unsigned int);
void racer_native_stat(unsigned int,unsigned int,float,float,float,float,float);
void racer_native_stat_bar(unsigned int,unsigned int,float,float,float,float,float);
void racer_native_compare_bar(unsigned int,unsigned int,float,float,float,float,float,float);
unsigned int racer_stat_comparison_color(unsigned int,float,float);
void racer_stat_value(char *,unsigned int,unsigned int,float);
void racer_native_panel(unsigned int,float,float,float,float,const char *);
void racer_native_dialog(unsigned int,float,float,float,float,const char *);
void racer_native_preview_frame(unsigned int);
int racer_menu_preview(float rect[4]);
void racer_prompt_label(int,unsigned int,char *,unsigned int);
typedef struct {const char *binding,*label;unsigned int color;} RacerMenuPrompt;
typedef enum {RACER_NAV_NONE,RACER_NAV_VERTICAL,RACER_NAV_HORIZONTAL,RACER_NAV_GRID,RACER_NAV_ORBIT} RacerMenuNavigation;
void racer_prompt_navigation(int,RacerMenuNavigation,char *,unsigned int);
void racer_native_prompt_row(unsigned int,const RacerMenuPrompt *,unsigned int,float,float,float,float);
unsigned int racer_camera_prompts(int,RacerMenuPrompt *,char bindings[2][512]);
const char *racer_track_variant_action(void);
int racer_online_course_can_copy_invite(void);
void racer_native_footer(unsigned int,int,const char *,const char *,float,float,float,RacerMenuNavigation);
void racer_native_footer_state(unsigned int,int,const char *,const char *,float,float,float,int,RacerMenuNavigation);
void racer_render_binding_prompts(void);
int racer_multiplayer_main_can_accept(void);
void *racer_prepare_portrait(unsigned int);
void racer_native_portrait(unsigned int,void *,float,float,float,float);
void racer_render_game_ui(void);
void racer_render_selection_ui(void);
int racer_profile_heading_owns_text(void);
void racer_render_profile_heading(void);
int racer_results_ui_owns_screen(void);
void racer_render_results_ui(void);
void racer_render_shop_ui(void);
void racer_render_enhancements(void);
void racer_render_track_variants(void);
void racer_retain_course_return(unsigned char *);
void racer_restore_course_return(unsigned char *);
void racer_resume_native_course(unsigned char *);
void racer_update_course_return(void);
void racer_render_leaderboard(void);
