#pragma once
#include <windows.h>

namespace settings::mcm {
// Called on Rebirth's UI thread. Windows clears GetActiveWindow when
// the player alt-tabs, even though the game still accepts controller input.
// Do not target an overlay, an owned dialog, or another thread's window.
inline HWND GameWindow() {
    struct Match { HWND window{}; unsigned count{}; } result;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM data) -> BOOL {
        DWORD process{};
        if (!IsWindowVisible(window) || GetWindow(window,GW_OWNER) ||
            (GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) ||
            !GetWindowThreadProcessId(window,&process) || process!=GetCurrentProcessId())
            return TRUE;
        auto& found=*reinterpret_cast<Match*>(data);
        found.window=window;
        return ++found.count==1;
    },reinterpret_cast<LPARAM>(&result));
    return result.count==1 ? result.window : nullptr;
}
}
