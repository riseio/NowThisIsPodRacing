extern double racer_fire_extinguish_chance,racer_fire_hazard_chance;
__asm__(
    ".pushsection .text.racer_fire_extinguish_threshold,\"ax\",@progbits\n"
    ".set push\n.set noreorder\n.set noat\n.balign 4\n"
    ".globl racer_fire_extinguish_threshold\n.type racer_fire_extinguish_threshold,@function\n"
    "racer_fire_extinguish_threshold:\n"
    "lui $at,%hi(racer_fire_extinguish_chance)\n"
    "jr $ra\n"
    "ldc1 $f14,%lo(racer_fire_extinguish_chance)($at)\n"
    ".size racer_fire_extinguish_threshold,.-racer_fire_extinguish_threshold\n"
    ".globl racer_fire_hazard_threshold\n.type racer_fire_hazard_threshold,@function\n"
    "racer_fire_hazard_threshold:\n"
    "lui $at,%hi(racer_fire_hazard_chance)\n"
    "jr $ra\n"
    "ldc1 $f8,%lo(racer_fire_hazard_chance)($at)\n"
    ".size racer_fire_hazard_threshold,.-racer_fire_hazard_threshold\n"
    ".set pop\n.popsection\n"
);
