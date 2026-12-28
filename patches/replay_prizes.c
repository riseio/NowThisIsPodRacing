#include "gameplay.h"

int func_8002D9D0(signed char circuit, unsigned char course);
int racer_native_first_prize(signed char circuit, unsigned char course);
void racer_native_save_progress(void);

static unsigned int pending_replay_prize;
static unsigned char *pending_hangar;
static int paid_result;

void racer_update_replay_prizes(void) {
    if(!racer_hangar || *(int *)(racer_hangar+8)!=5) {
        pending_replay_prize=0;pending_hangar=0;paid_result=0;
    }
}

RECOMP_PATCH int func_8002DA0C(signed char circuit, unsigned char course) {
    int eligible = racer_native_first_prize(circuit, course);
    unsigned int rate = recomp_get_racer_option(RACER_OPTION_REPLAY_PRIZE);
    unsigned char *hang = racer_hangar;
    if (!eligible && !paid_result && (rate == 25 || rate == 50 || rate == 75) && hang &&
            *(int *)(hang + 8) == 5 && hang[0x6C] && (racer_results_flags & 4) &&
            (signed char)hang[0x5E] == circuit && racer_result_course == (signed char)course &&
            racer_result_rank >= 1 && racer_result_rank <= func_8002D9D0(circuit, course)) {
        int mode = (signed char)hang[0x90];
        if (mode >= 1 && mode <= 3) {
            int listed = *(short *)(hang + 0x88 + mode * 8 + racer_result_rank * 2);
            int prize = listed * (2 + circuit) / 2;
            if (prize > 0) {
                pending_replay_prize = (unsigned int)prize * rate / 100;
                pending_hangar = hang;
            }
        }
    }
    return eligible;
}

RECOMP_PATCH void func_800399F0(void) {
    unsigned int prize = pending_replay_prize;
    pending_replay_prize = 0;
    if (prize && pending_hangar == racer_hangar &&
            *(int *)(racer_hangar + 8) == 5 && (racer_results_flags & 4)) {
        paid_result=1;
        unsigned int money = racer_profiles[0].truguts;
        unsigned int limit = 0x7FFFFFFFu;
        if (money > limit) money = limit;
        if (prize > limit - money) prize = limit - money;
        racer_profiles[0].truguts = money + prize;
        racer_results_prize = (int)prize;
    }
    pending_hangar = 0;
    racer_native_save_progress();
}
