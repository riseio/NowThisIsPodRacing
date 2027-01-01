#include "gameplay.h"
#include "online_game.h"
#include "online_connection.h"
#include "format.h"
#define I(p,o) (*(unsigned int *)((p)+(o)))
#define F(p,o) (*(float *)((p)+(o)))
#define S(p,o) (*(short *)((p)+(o)))
extern unsigned char *racer_scores;
extern int racer_pod_selection_destination,racer_roster_ref_800A4BDC;
void racer_native_main_menu(unsigned char *);
void racer_native_judge_update(unsigned char *);
void racer_native_judge_physics(unsigned char *);
void racer_native_hub(unsigned char *);
void racer_native_pod_update(unsigned char *);
void racer_online_remote_update(unsigned char *);
void func_800530CC(void *);
void func_80051C80(void *,unsigned int);
void func_8002D4C4(int);
void func_8003F99C(void *,void *);
extern int racer_roster_ref_800A4BBC;
void recomp_racer_online_settings(void);

RECOMP_PATCH void func_8001A408(unsigned char *hang) {
    racer_multiplayer_main(hang);
}
RECOMP_PATCH void func_8006FEE8(unsigned char *pod) {
    racer_online_before_pod(pod);
    if((I(pod,0x60)&0x40) && racer_online_human(pod)) racer_online_remote_update(pod);
    else racer_native_pod_update(pod);
}
RECOMP_PATCH void func_8005337C(unsigned char *judge) {
    if(racer_online_phase==RACER_ONLINE_ERROR ||
       ((racer_online_status.flags&2) && racer_online_phase==RACER_ONLINE_SETUP)) {
        racer_online_abort_room();
        func_80051C80(judge,0x41627274u);racer_online_phase=RACER_ONLINE_IDLE;return;
    }
    if(!racer_online_active() || racer_online_restarting()) {racer_native_judge_update(judge);return;}
    racer_online_judge_update(judge);
}
static int hub_settings(unsigned char *hang) {
    if(I(hang,8)!=3 || I(hang,0x10)!=1 || racer_pod_selection_destination!=-1) return 0;
    I(hang,0x10)=0;recomp_racer_online_settings();return 1;
}
RECOMP_PATCH void func_8001DD48(unsigned char *hang) {
    if(racer_online_recover_hub(hang)) return;
    if(!racer_roster_ref_800A4BBC && hub_settings(hang)) return;
    racer_native_hub(hang);
    hub_settings(hang);
    racer_online_launch_hub(hang);
}
void racer_online_judge_update(unsigned char *judge) {
    racer_online_native_ready(judge);
    if((racer_online_status.flags&4) && (I(judge,8)&15)==2 && racer_online_phase!=RACER_ONLINE_FINISHED &&
       racer_online_phase>=RACER_ONLINE_RACING) {
        racer_online_finish_round(judge);if(racer_online_phase!=RACER_ONLINE_FINISHED) return;
    }
    if(racer_online_phase==RACER_ONLINE_LOADING || racer_online_phase==RACER_ONLINE_PREPARING) {
        if((I(judge,8)&15)==2) racer_native_judge_update(judge);
        return;
    }
    if(racer_online_phase==RACER_ONLINE_COUNTDOWN) {
        if((int)(racer_online_now-racer_online_start_clock)<0) return;
        func_800530CC(judge);racer_online_phase=RACER_ONLINE_RACING;
        if(racer_online_start_is_mid_race()) racer_online_begin_race(judge);
    }
    racer_native_judge_update(judge);
    if(!(racer_online_status.flags&4)) racer_online_apply_scores(judge);
}
void racer_native_start_race(unsigned char *judge);
void racer_online_begin_race(unsigned char *judge) {
    if((I(judge,8)&15)==1 || (I(judge,8)&15)==2) return;
    F(judge,0xC)=-1;
    racer_native_start_race(judge);
}

RECOMP_PATCH void func_80054048(unsigned char *judge) {
    if(!racer_online_active() || racer_online_restarting()) {racer_native_judge_physics(judge);return;}
    racer_online_judge_physics(judge);
}
__asm__(
    ".pushsection .text.racer_online_detail_level,\"ax\",@progbits\n"
    ".set push\n.set noreorder\n.set noat\n.balign 4\n"
    ".globl racer_online_detail_level\n"
    ".type racer_online_detail_level,@function\n"
    "racer_online_detail_level:\n"
    "lui $t3,%hi(racer_complete_pods)\n"
    "lw $t3,%lo(racer_complete_pods)($t3)\n"
    "beqz $t3,.Ldetail_native\n"
    "lui $t4,%hi(racer_arena_level)\n"
    "lw $t4,%lo(racer_arena_level)($t4)\n"
    "sll $t4,$t4,2\n"
    "lui $at,%hi(racer_arena_positions)\n"
    "addu $t4,$t4,$at\n"
    "lw $t4,%lo(racer_arena_positions)($t4)\n"
    "addu $t4,$t4,$t3\n"
    "lui $at,%hi(racer_arena_end)\n"
    "lw $at,%lo(racer_arena_end)($at)\n"
    "sltu $at,$t4,$at\n"
    "beqz $at,.Ldetail_native\n"
    "nop\n"
    "jr $ra\n"
    "addiu $s2,$zero,1\n"
    ".Ldetail_native:\n"
    "lui $at,0x4C6F\n"
    "ori $at,$at,0x636C\n"
    "bne $t2,$at,.Ldetail_remote\n"
    "addiu $s2,$zero,3\n"
    "lui $t4,%hi(racer_roster_ref_800A52BC)\n"
    "lw $t4,%lo(racer_roster_ref_800A52BC)($t4)\n"
    "slti $at,$t4,2\n"
    "beqz $at,.Ldetail_local\n"
    "addiu $s2,$zero,2\n"
    "addiu $s2,$zero,1\n"
    ".Ldetail_local:\n"
    "lui $t3,%hi(racer_online_detail_local_level)\n"
    "lw $t3,%lo(racer_online_detail_local_level)($t3)\n"
    "beqz $t3,.Ldetail_done\n"
    "nop\n"
    "jr $ra\n"
    "move $s2,$t3\n"
    ".Ldetail_remote:\n"
    "lui $t3,%hi(racer_online_detail_offset)\n"
    "lw $t3,%lo(racer_online_detail_offset)($t3)\n"
    "bltz $t3,.Ldetail_done\n"
    "nop\n"
    "lui $t4,%hi(racer_scores)\n"
    "lw $t4,%lo(racer_scores)($t4)\n"
    "addu $t4,$t4,$t3\n"
    "bne $t4,$s6,.Ldetail_done\n"
    "nop\n"
    "addiu $s2,$zero,1\n"
    ".Ldetail_done:\n"
    "jr $ra\n"
    "nop\n"
    ".size racer_online_detail_level,.-racer_online_detail_level\n"
    ".set pop\n.popsection\n"
);
__asm__(
    ".pushsection .text.racer_detail_without_players,\"ax\",@progbits\n"
    ".set push\n.set noreorder\n.set noat\n.balign 4\n"
    ".globl racer_detail_without_players\n"
    ".type racer_detail_without_players,@function\n"
    "racer_detail_without_players:\n"
    "bnez $t7,.Lplayers_done\n"
    "lui $t3,%hi(racer_complete_pods)\n"
    "lw $t3,%lo(racer_complete_pods)($t3)\n"
    "beqz $t3,.Lplayers_none\n"
    "addiu $t7,$s2,-1\n"
    "beqz $t7,.Lplayers_done\n"
    "nop\n"
    ".Lplayers_none:\n"
    "addiu $s2,$zero,3\n"
    ".Lplayers_done:\n"
    "jr $ra\n"
    "nop\n"
    ".size racer_detail_without_players,.-racer_detail_without_players\n"
    ".set pop\n.popsection\n"
);
