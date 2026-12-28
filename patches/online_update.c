#include "patches.h"
#include "online_game.h"

void racer_native_control_pass(void);

void racer_update_fire_chances(double seconds);
extern double racer_frame_delta_seconds;
RECOMP_PATCH void func_8003F388(void) {
    racer_update_fire_chances(racer_frame_delta_seconds);
    racer_online_receive_before_update();
    if(racer_online_frozen())return;
    racer_native_control_pass();
}
