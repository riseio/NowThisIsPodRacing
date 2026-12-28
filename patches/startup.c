#include "racer.h"
#include "roster.h"
#include "sprites.h"

RECOMP_DECLARE_EVENT(racer_on_init(void));

static unsigned char racer_startup_stack[0x4000] __attribute__((aligned(16)));
void racer_run_on_startup_stack(void *top);
void racer_start_extensions(void) {
    racer_initialize_sprite_storage();
    racer_initialize_roster();
    racer_on_init();
    racer_catalog_registration_open=0;
}
__asm__(
    ".pushsection .text.racer_run_on_startup_stack,\"ax\",@progbits\n"
    ".set push\n.set noreorder\n.balign 4\n"
    ".globl racer_run_on_startup_stack\n"
    ".type racer_run_on_startup_stack,@function\n"
    "racer_run_on_startup_stack:\n"
    "addiu $a0,$a0,-32\n"
    "sw $ra,28($a0)\n"
    "sw $sp,24($a0)\n"
    "jal racer_start_extensions\n"
    "move $sp,$a0\n"
    "lw $ra,28($sp)\n"
    "jr $ra\n"
    "lw $sp,24($sp)\n"
    ".size racer_run_on_startup_stack,.-racer_run_on_startup_stack\n"
    ".set pop\n.popsection\n"
);

RECOMP_PATCH void racer_bootstrap_original(void) {
    volatile u32 *word = (volatile u32 *)racer_bss_start;
    while (word < (volatile u32 *)racer_bss_end) {
        *word++ = 0;
    }
    racer_run_on_startup_stack(racer_startup_stack+sizeof(racer_startup_stack));
    racer_main();
}

RECOMP_EXPORT u32 racer_get_patch_version(void) {
    return 1;
}

void racer_enter_menu_state(void *menu, int state);
void racer_prepare_menu_objects(void *menu, float scale);
typedef struct {
    u32 before_asset_group[0x38 / sizeof(u32)];
    int asset_group;
} RacerStartupMenu;

RECOMP_PATCH void racer_update_intro_menu(RacerStartupMenu *menu) {
    racer_prepare_menu_objects(menu, 1.0f);
    menu->asset_group = -1;
    racer_enter_menu_state(menu, 1);
}
