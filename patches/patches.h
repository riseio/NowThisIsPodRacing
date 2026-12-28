#pragma once

#include "../sdk/include/modding.h"

#define osViSwapBuffer osViSwapBuffer_recomp
#define osGetTime osGetTime_recomp
#define osGetCount osGetCount_recomp
#define osCreateMesgQueue osCreateMesgQueue_recomp
#define osSetTimer osSetTimer_recomp
#define osRecvMesg osRecvMesg_recomp
#define osWritebackDCacheAll osWritebackDCacheAll_recomp
#define osSpTaskLoad osSpTaskLoad_recomp
#define osSpTaskStartGo osSpTaskStartGo_recomp
#define osExQueueDisplaylistEvent osExQueueDisplaylistEvent_recomp
#define cosf __cosf_recomp

typedef unsigned int u32;
void racer_main(void);
