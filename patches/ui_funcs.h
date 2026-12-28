#pragma once

typedef enum {
    UI_EVENT_NONE, UI_EVENT_CLICK, UI_EVENT_FOCUS, UI_EVENT_HOVER,
    UI_EVENT_ENABLE, UI_EVENT_DRAG, UI_EVENT_RESERVED1, UI_EVENT_UPDATE,
    UI_EVENT_NAVIGATE, UI_EVENT_MOUSE_BUTTON, UI_EVENT_MENU_ACTION, UI_EVENT_COUNT
} RecompuiEventType;
typedef enum {
    UI_DRAG_NONE, UI_DRAG_START, UI_DRAG_MOVE, UI_DRAG_END
} RecompuiDragPhase;
typedef enum {
    UI_MENU_ACTION_NONE, UI_MENU_ACTION_ACCEPT, UI_MENU_ACTION_APPLY,
    UI_MENU_ACTION_BACK, UI_MENU_ACTION_TOGGLE, UI_MENU_ACTION_TAB_LEFT,
    UI_MENU_ACTION_TAB_RIGHT
} RecompuiMenuAction;

#if defined(__cplusplus) && !defined(__mips__)
typedef bool RecompuiBool;
#else
typedef int RecompuiBool;
#endif

typedef struct {
    RecompuiEventType type;
    union {
        struct { float x, y; } click;
        struct { RecompuiBool active; } focus;
        struct { RecompuiBool active; } hover;
        struct { RecompuiBool active; } enable;
        struct { float x, y; RecompuiDragPhase phase; } drag;
        struct { RecompuiMenuAction action; } menu_action;
    } data;
} RecompuiEventData;

#ifdef __cplusplus
#include "recomp.h"
extern "C" void recomp_run_ui_callbacks(uint8_t*, recomp_context*);
static_assert(sizeof(RecompuiEventData) == 16);
#else
void recomp_run_ui_callbacks(void);
_Static_assert(sizeof(RecompuiEventData) == 16, "UI event ABI size");
#endif
