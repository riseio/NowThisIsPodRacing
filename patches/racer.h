#pragma once
#include "patches.h"

#define RACER_BASE_RDRAM_END 0x80800000u

extern unsigned char racer_bss_start[], racer_bss_end[];
extern volatile u32 racer_vi_mode[20], racer_vi_reference_mode[20];
extern volatile u32 racer_saved_hstart;
extern volatile u32 racer_video_mode_changed;
extern void *volatile racer_display_framebuffer;
extern volatile unsigned char racer_framebuffer_index, racer_framebuffer_set;

void racer_set_video_black(int active);
void osViSwapBuffer(void *framebuffer);
