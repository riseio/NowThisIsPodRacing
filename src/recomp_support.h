#pragma once
#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif
void recomp_trigger_event(uint8_t* rdram, recomp_context* context, uint32_t event_index);
void osExQueueDisplaylistEvent_recomp(uint8_t* rdram, recomp_context* context);
void osContGetReadData_recomp(uint8_t* rdram, recomp_context* context);
void osContStartReadData_recomp(uint8_t* rdram, recomp_context* context);
void recomp_get_target_aspect_ratio(uint8_t* rdram, recomp_context* context);
void recomp_get_target_hud_aspect_ratio(uint8_t* rdram, recomp_context* context);
void recomp_alloc(uint8_t* rdram, recomp_context* context);
void recomp_free(uint8_t* rdram, recomp_context* context);
void recomp_puts(uint8_t* rdram, recomp_context* context);
void recomp_get_window_resolution(uint8_t* rdram, recomp_context* context);
void recomp_get_resolution_scale(uint8_t* rdram, recomp_context* context);
void recomp_get_framebuffer_scale(uint8_t* rdram, recomp_context* context);
void recomp_get_target_framerate(uint8_t* rdram, recomp_context* context);
void recomp_get_racer_option(uint8_t* rdram, recomp_context* context);
void recomp_racer_import_audio_levels(uint8_t* rdram, recomp_context* context);
void recomp_racer_quitting(uint8_t* rdram, recomp_context* context);
void recomp_racer_quit_game(uint8_t* rdram, recomp_context* context);
void recomp_error(uint8_t* rdram, recomp_context* context);
void recomp_get_racer_action(uint8_t* rdram, recomp_context* context);
void recomp_get_input_blocked(uint8_t* rdram, recomp_context* context);
void recomp_load_racer_season(uint8_t* rdram, recomp_context* context);
void recomp_save_racer_season(uint8_t* rdram, recomp_context* context);
void recomp_load_racer_names(uint8_t* rdram, recomp_context* context);
void recomp_save_racer_names(uint8_t* rdram, recomp_context* context);
void recomp_flush_racer_save(uint8_t* rdram, recomp_context* context);
void recomp_validate_racer_lighting(uint8_t* rdram, recomp_context* context);
void recomp_prepare_racer_lighting(uint8_t* rdram, recomp_context* context);
void recomp_racer_light_visibility(uint8_t* rdram, recomp_context* context);
void recomp_racer_network_status(uint8_t* rdram, recomp_context* context);
void recomp_racer_network_send(uint8_t* rdram, recomp_context* context);
void recomp_racer_network_receive(uint8_t* rdram, recomp_context* context);
void recomp_racer_network_command(uint8_t* rdram, recomp_context* context);
void recomp_load_racer_online(uint8_t* rdram, recomp_context* context);
void recomp_save_racer_online(uint8_t* rdram, recomp_context* context);
void recomp_racer_online_settings(uint8_t* rdram, recomp_context* context);
void recomp_racer_connection_status(uint8_t* rdram, recomp_context* context);
void recomp_racer_connection_request(uint8_t* rdram, recomp_context* context);
#ifdef __cplusplus
}
#endif
