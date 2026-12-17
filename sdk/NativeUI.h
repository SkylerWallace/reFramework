#pragma once
#include <stdint.h>
#include <wchar.h>
#include "rebirth_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

// Optional UI ABI. Query on the game thread outside DllMain. Borrowed
// objects expire when their screen closes. Do not retain a recycled cell.
enum { RF_UI_V1 = 1, RF_SCROLL_RIGHT = 1, RF_SCROLL_LEFT = 2 };
typedef void (*RF_Answer)(uintptr_t menu, int choice);
typedef struct RF_UI {
    uint32_t version, size;
    const RuiApi* equipment;  // null if the native equipment checks failed
    uintptr_t (*find)(uintptr_t owner, const char* widgetName);
    int (*text)(uintptr_t label, const wchar_t* value);
    int (*help)(uintptr_t button, const wchar_t* value);
    int (*question)(uintptr_t menu, const wchar_t* prompt, const wchar_t* accept, RF_Answer done);
    // One owner per EndVirtualScrollBox. Restore before closing or refitting.
    uint64_t (*fit)(uintptr_t list, int count, int capacity, int side);
    int (*restore)(uint64_t handle);
} RF_UI;
typedef const RF_UI* (*RF_UIQuery)(uint32_t version);
const RF_UI* RF_GetUI(uint32_t version);

#ifdef __cplusplus
}
#endif
