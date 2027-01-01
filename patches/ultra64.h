#pragma once
#include "patches.h"

typedef unsigned long long OSTime;
typedef void *OSMesg;
typedef struct {
    void *blocked_on_recv, *blocked_on_send;
    int validCount, first, msgCount;
    OSMesg *msg;
} OSMesgQueue;
typedef struct OSTimer_s {
    struct OSTimer_s *next, *prev;
    OSTime interval, value;
    OSMesgQueue *mq;
    OSMesg msg;
} OSTimer;
_Static_assert(sizeof(OSMesgQueue) == 24, "MIPS message queue ABI");
_Static_assert(sizeof(OSTimer) == 32, "MIPS timer ABI");
void osCreateMesgQueue(OSMesgQueue *, OSMesg *, int);
int osRecvMesg(OSMesgQueue *, OSMesg *, int);
OSTime osGetTime(void);
unsigned int osGetCount(void);
int osSetTimer(OSTimer *, OSTime, OSTime, OSMesgQueue *, OSMesg);
