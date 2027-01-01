#include "graphics.h"
#include "ultra64.h"
#include "ultramodern/extensions.h"
#include "audio_service.h"

void func_8002E0A8(void);
void func_8002E124(void);
void func_8002E2FC(void);
void osSpTaskLoad(void *);
int recomp_racer_quitting(void);
void racer_native_submit_graphics(void);
void func_80010EA0(const RacerViewport *view);
void racer_apply_light_visibility(void);
void racer_hide_native_streaks(void);
int racer_weather_replaces_native(void);
void func_800118F8(void);
void func_8003140C(void *memory, int value, unsigned int size);
void func_80011CDC(unsigned int source, void *target, int size);
void func_80085AB4(void);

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

void racer_service_audio(void) {
    func_8002E124();
    func_8002E2FC();
}

enum {PARSED = 1, SERVICE = 2, COMPLETED = 3};
static OSMesgQueue event_queue;
static OSMesg event_messages[8];
static int parsing, service_pending, unfinished;

void racer_load_graphics_task(void *task) {
    static int initialized;
    void *list = *(void **)((unsigned char *)task + 0x30);
    if (!initialized) {
        osCreateMesgQueue(&event_queue, event_messages, 8);
        initialized = 1;
    }
    parsing = 1;
    ++unfinished;
    osExQueueDisplaylistEvent(&event_queue, (OSMesg)PARSED, list, OS_EX_DISPLAYLIST_EVENT_PARSED);
    osExQueueDisplaylistEvent(&event_queue, (OSMesg)COMPLETED, list, OS_EX_DISPLAYLIST_EVENT_COMPLETED);
    osSpTaskLoad(task);
}

static void wait_for_event(unsigned int longest) {
    static OSTimer service_timer;
    const OSTime service_ticks = longest < RACER_AUDIO_SERVICE_TICKS ? longest : RACER_AUDIO_SERVICE_TICKS;
    OSMesg message;
    if (recomp_racer_quitting()) park();
    if (osRecvMesg(&event_queue, &message, 0) == -1) {
        if (!service_pending) {
            osSetTimer(&service_timer, service_ticks, 0, &event_queue, (OSMesg)SERVICE);
            service_pending = 1;
        }
        osRecvMesg(&event_queue, &message, 1);
    }
    if (message == (OSMesg)PARSED) {
        parsing = 0;
        func_8002E0A8();
    }
    if (message == (OSMesg)COMPLETED) --unfinished;
    if (message == (OSMesg)SERVICE) {
        service_pending = 0;
        racer_service_audio();
    }
}

static void wait_until_unfinished(int most) {
    while (unfinished > most) wait_for_event(RACER_AUDIO_SERVICE_TICKS);
}

void racer_finish_list(void) {
    while (parsing) wait_for_event(RACER_AUDIO_SERVICE_TICKS);
}

enum {ONE_UNFINISHED = 1, NONE_UNFINISHED = 0};

void racer_draw_light_streaks(const RacerViewport *view) {
    if (racer_weather_replaces_native()) {
        racer_hide_native_streaks();
        return;
    }
    wait_until_unfinished(ONE_UNFINISHED);
    func_80010EA0(view);
}

void racer_measure_sun_visibility(void) {
    wait_until_unfinished(ONE_UNFINISHED);
    func_800118F8();
    racer_apply_light_visibility();
}

void racer_draw_color_histogram(void) {
    wait_until_unfinished(NONE_UNFINISHED);
    func_80085AB4();
}

void racer_load_model_relocations(unsigned int source, void *depth, int size) {
    wait_until_unfinished(NONE_UNFINISHED);
    func_80011CDC(source, depth, size);
}

void racer_clear_framebuffer(void *image, int value, unsigned int size) {
    wait_until_unfinished(NONE_UNFINISHED);
    func_8003140C(image, value, size);
}

#define LIST_HEAD_START (46875 * 6)

RECOMP_PATCH void racer_submit_graphics(void) {
    unsigned int submitted, waited;
    racer_check_graphics_capacity();
    racer_finish_transform_frame();
    racer_finish_visibility_frame();
    wait_until_unfinished(ONE_UNFINISHED);
    racer_native_submit_graphics();
    submitted = osGetCount();
    while (parsing && (waited = osGetCount() - submitted) < LIST_HEAD_START) {
        wait_for_event(LIST_HEAD_START - waited);
    }
}
