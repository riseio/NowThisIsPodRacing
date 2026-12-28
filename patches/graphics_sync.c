#include "graphics.h"
#include "ultra64.h"
#include "ultramodern/extensions.h"

void func_8002E124(void);
void func_8002E2FC(void);
void osSpTaskLoad(void *);
int recomp_racer_quitting(void);
void racer_native_submit_graphics(void);

static void park(void) {
    static OSMesgQueue queue;
    static OSMesg slot;
    OSMesg message;
    osCreateMesgQueue(&queue, &slot, 1);
    for (;;) osRecvMesg(&queue, &message, 1);
}

void racer_wait_for_audio(void) {
    if (recomp_racer_quitting()) park();
    func_8002E124();
}

enum {PARSED_MESSAGE = 1, SERVICE_MESSAGE = 2};
static OSMesgQueue parsed_queue;
static OSMesg parsed_messages[4];
static int service_pending;

void racer_load_graphics_task(void *task) {
    static int initialized;
    OSMesg message;
    if (!initialized) {
        osCreateMesgQueue(&parsed_queue, parsed_messages, 4);
        initialized = 1;
    }
    while (osRecvMesg(&parsed_queue, &message, 0) != -1)
        if (message == (OSMesg)SERVICE_MESSAGE) service_pending = 0;
    osExQueueDisplaylistEvent(&parsed_queue, (OSMesg)PARSED_MESSAGE,
        *(void **)((unsigned char *)task + 0x30), OS_EX_DISPLAYLIST_EVENT_PARSED);
    osSpTaskLoad(task);
}

static void wait_until_parsed(void) {
    static OSTimer service_timer;
    const OSTime service_ticks = 46875000 / 250;
    OSMesg message;
    for (;;) {
        if (recomp_racer_quitting()) park();
        if (!service_pending) {
            osSetTimer(&service_timer, service_ticks, 0, &parsed_queue, (OSMesg)SERVICE_MESSAGE);
            service_pending = 1;
        }
        osRecvMesg(&parsed_queue, &message, 1);
        if (message == (OSMesg)PARSED_MESSAGE) return;
        service_pending = 0;
        func_8002E124();
        func_8002E2FC();
    }
}

RECOMP_PATCH void racer_submit_graphics(void) {
    racer_check_graphics_capacity();
    racer_finish_transform_frame();
    racer_finish_visibility_frame();
    racer_native_submit_graphics();
    wait_until_parsed();
}
