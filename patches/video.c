#include "racer.h"
#include "ui_funcs.h"
#include "ultra64.h"
#include "mod_api.h"
#include "gameplay.h"
#include "championship.h"
#include "online_game.h"
extern float racer_main_menu_attract_time;
extern unsigned int racer_graphics_frame_number;
void racer_update_selection_ui(void);
void racer_update_shop_ui(void);
void racer_update_enhancement_panels(void);
void racer_update_leaderboard(void);
void racer_update_track_variants(void);
void racer_update_replay_prizes(void);
void racer_update_race_audio(void);
void racer_update_lighting(void);
void racer_update_pod_energy(void);
void racer_finish_list(void);

static OSTime next_frame;
static OSTimer frame_timer;
static OSMesgQueue frame_queue;
static OSMesg frame_message;
static int pacing_initialized;
int racer_pacing_on_schedule = 1;

static void pace_frame(void) {
    const OSTime frame_ticks = 46875000 / 60;
    if (!pacing_initialized) {
        osCreateMesgQueue(&frame_queue, &frame_message, 1);
        pacing_initialized = 1;
    }
    OSTime now = osGetTime();
    if (next_frame > now && next_frame - now <= frame_ticks) {
        osSetTimer(&frame_timer, next_frame - now, 0, &frame_queue, (OSMesg)0);
        osRecvMesg(&frame_queue, (OSMesg *)0, 1);
        racer_pacing_on_schedule = 1;
    } else if (next_frame <= now && now - next_frame < frame_ticks) {
        racer_pacing_on_schedule = 1;
    } else {
        next_frame = now;
        racer_pacing_on_schedule = 0;
    }
    next_frame += frame_ticks;
}

void racer_native_spatial_audio_update(void);

RECOMP_PATCH void func_8000BC10(void) {
    racer_finish_list();
    recomp_run_ui_callbacks();
    racer_update_online();
    racer_update_online_pause();
    if (recomp_get_input_blocked() && racer_hangar &&
        *(int *)(racer_hangar + 8) == 1) {
        racer_main_menu_attract_time = 30.0f;
    }
    racer_update_replay_prizes();
    racer_update_championship();
    racer_update_race_audio();
    racer_update_pod_energy();
    racer_update_shop_ui();
    racer_update_track_variants();
    racer_update_enhancement_panels();
    racer_update_leaderboard();
    racer_on_frame(racer_graphics_frame_number);
    racer_native_spatial_audio_update();
}

void racer_native_present_frame(void);
RECOMP_PATCH void racer_present_frame(void) {
    pace_frame();
    racer_native_present_frame();
}
