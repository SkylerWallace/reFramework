#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "MenuKeys.h"
#include "GameWindow.h"
#include "SliderPad.h"
#include <xinput.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include "Widgets.h"
#include "Settings.h"
#include "rebirth_addr.h"
#include <cstring>
#include <algorithm>
#include <cmath>
#pragma comment(lib, "user32.lib")

namespace settings::mcm {
namespace {
using KeyDown = void* (*)(uintptr_t, void*, const void*, const unsigned char*);
using Handled = void* (*)(void*);

struct Listener {
    KeyBinding keys;
    KeyDown stock;
    uintptr_t table;
} listener{};

// Rebirth maps the wheel to vertical list navigation before OnKey runs.
// Listen on this window thread only while a mod settings page is open.
// Never capture pointer input outside the game or generate OS input.
struct Mouse {
    HWND window{};
    HHOOK hook{};
    uintptr_t menu{};
    bool slider{};
    int remainder{};
    OrderPress press{};
    bool dragging{},searchPress{};
    int last{}, startY{};
};
thread_local Mouse mouse;

// The desktop keyboard is a non-activating Steam window. The game stays
// focused and keeps polling the controller even when Guide + X opened it.
struct KeyboardWatch {
    UINT_PTR timer{};
    HWND verified{};
    KeyboardRequest request;
    bool active{};

    void Capture(bool value) {
        if (active==value) return;
        active=value;
        ui::CaptureKeyboardPad(value);
        Trace("MCM Steam keyboard input guard=%d",value);
    }

    bool Visible() {
        if (verified && IsWindowVisible(verified)) return true;
        verified=nullptr;
        auto window=FindWindowW(L"SDL_app",L"Steam Input On-screen Keyboard");
        if (!window || !IsWindowVisible(window)) return false;
        DWORD pid{};
        GetWindowThreadProcessId(window,&pid);
        const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if (!process) return false;
        wchar_t path[MAX_PATH]{};
        DWORD size=MAX_PATH;
        const auto name=QueryFullProcessImageNameW(process,0,path,&size) ? wcsrchr(path,L'\\') : nullptr;
        CloseHandle(process);
        if (!name || _wcsicmp(name+1,L"steamwebhelper.exe")) return false;
        verified=window;
        return true;
    }
};
thread_local KeyboardWatch keyboard;

bool RequestDesktopKeyboard() {
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask=SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    open.lpVerb=L"open";
    open.lpFile=L"steam://open/keyboard";
    open.nShow=SW_SHOWNORMAL;
    const bool requested=ShellExecuteExW(&open)!=FALSE;
    Trace("MCM Steam keyboard desktop requested=%d",requested);
    return requested;
}

void CALLBACK CheckKeyboard(HWND,UINT,UINT_PTR timer,DWORD) {
    if (!timer || timer!=keyboard.timer) return;
    const bool visible=keyboard.Visible();
    auto& request=keyboard.request;
    if (request.deadline) {
        // Steam can briefly move focus away while creating the keyboard.
        // Only the initial user action requires foreground focus.
        const bool editing=mouse.menu && ToolTyping(mouse.menu) && !IsIconic(mouse.window);
        if (request.Retry(GetTickCount64(),visible,editing) && !RequestDesktopKeyboard())
            request.deadline=0;
    }
    keyboard.Capture(visible || request.deadline!=0);
}

void WatchKeyboard(bool open) {
    if (!open) {
        if (keyboard.timer) KillTimer(nullptr,keyboard.timer);
        keyboard.Capture(false);
        keyboard={};
    } else if (!keyboard.timer && GetModuleHandleW(L"steam_api64.dll")) {
        keyboard.timer=SetTimer(nullptr,0,50,CheckKeyboard);
        CheckKeyboard(nullptr,0,keyboard.timer,0);
    }
}

// The native Options screen can swallow horizontal D-pad presses. Read
// controller zero only for the lifetime of a regular Options slider, long Mods list, or scrolling dropdown.
// The field browser already receives these events through FieldPad.
struct GaugeInput {
    uintptr_t menu{};
    UINT_PTR timer{};
    decltype(&XInputGetState) read{};
    SliderPad pad;
};
thread_local GaugeInput gauge;

void CALLBACK PollGauge(HWND,UINT,UINT_PTR timer,DWORD) {
    if (!gauge.timer || timer!=gauge.timer) return;
    if (keyboard.active || GetForegroundWindow() != mouse.window) { gauge.pad={}; return; }
    XINPUT_STATE state{};
    if (gauge.read(0,&state)!=ERROR_SUCCESS) {
        gauge.pad={};
        return;
    }
    const auto mask=state.Gamepad.wButtons;
    const int step=gauge.pad.Sample((mask&XINPUT_GAMEPAD_DPAD_LEFT)!=0,
        (mask&XINPUT_GAMEPAD_DPAD_RIGHT)!=0,GetTickCount64());
    if (step) EditorKey(gauge.menu,step>0 ? "Gamepad_DPad_Right" : "Gamepad_DPad_Left",false);
}

void WatchGauge(uintptr_t menu) {
    if (menu==gauge.menu) return;
    if (gauge.timer) KillTimer(nullptr,gauge.timer);
    gauge={};
    if (!menu) return;
    auto module=GetModuleHandleW(L"xinput1_3.dll");
    auto read=module ? reinterpret_cast<decltype(gauge.read)>(GetProcAddress(module,"XInputGetState")) : nullptr;
    if (read) {
        const auto timer=SetTimer(nullptr,0,16,PollGauge);
        if (timer) gauge={menu,timer,read,{}};
    }
    Trace("MCM horizontal D-pad polling=%d",gauge.timer!=0);
}

// Only translate printable key presses while our own input row is active.
// Leave the game's bindings, modifiers, IME, and system shortcuts alone.
bool TypeInTool(const MSG& msg) {
    if (msg.message==WM_CHAR && msg.wParam>=32 && msg.wParam<0xffff && ToolTyping(mouse.menu))
        return ToolText(mouse.menu,wchar_t(msg.wParam));
    if (msg.message != WM_KEYDOWN || !ToolTyping(mouse.menu)) return false;
    if (msg.wParam==VK_F2) return EditorKey(mouse.menu,"F2",(msg.lParam&(1LL<<30))!=0);
    if (msg.wParam==VK_PACKET) return false; // TranslateMessage supplies WM_CHAR.
    if (msg.wParam==VK_DELETE) return EditorKey(mouse.menu,"Delete",false);
    if (msg.wParam == VK_BACK) return ToolText(mouse.menu, L'\b');
    BYTE state[256]{};
    if (!GetKeyboardState(state) || (state[VK_CONTROL] & 128) || (state[VK_MENU] & 128)) return false;
    wchar_t value[8]{};
    if (ToUnicode(UINT(msg.wParam), UINT(msg.lParam >> 16) & 255, state, value, 8, 4) != 1 ||
        value[0] < 32 || value[0] == 127) return false;
    return ToolText(mouse.menu, value[0]);
}

// Track displacement from the actual button, including native scroll
// motion. A plain click leaves the row held for a second click or keys.
bool DragOrder(const MSG& msg) {
    auto& press = mouse.press;
    if (msg.message == WM_CANCELMODE || msg.message == WM_KILLFOCUS || msg.message == WM_RBUTTONDOWN) {
        press = {};
        mouse.searchPress=false;
        return false;
    }
    if (msg.message==WM_LBUTTONUP && mouse.searchPress) {
        mouse.searchPress=false;
        return true;
    }
    if (msg.message == WM_LBUTTONDOWN || msg.message == WM_MBUTTONDOWN) {
        const bool middle = msg.message == WM_MBUTTONDOWN;
        OrderPress hit{};
        RECT area{};
        if (!GetClientRect(mouse.window,&area)) return false;
        const Pointer point{float(short(LOWORD(msg.lParam))),float(short(HIWORD(msg.lParam))),
                            float(area.right),float(area.bottom)};
        if (!middle && point.width > 0 && point.height > 0 && ui::InDialog(mouse.menu)) {
            ui::OrderDialogClick(mouse.menu,point.x/point.width,point.y/point.height);
            return false; // the game still owns the window and its close animation
        }
        if (!middle && PressSearch(mouse.menu,point)) {
            mouse.searchPress=true;
            return true;
        }
        if (middle && MiddleBrowser(mouse.menu,point)) return true;
        if (!PressOrder(mouse.menu,point,middle,hit)) return false;
        if (!middle) {
            press = hit;
            mouse.startY = msg.pt.y;
            mouse.last = press.line;
            mouse.dragging = false;
        }
        return true;
    }
    const bool up = msg.message == WM_LBUTTONUP;
    if (press.line < 0 || (!up && msg.message != WM_MOUSEMOVE)) return false;
    float offset{};
    if ((!up && !(msg.wParam & MK_LBUTTON)) || !OrderOffset(mouse.menu,offset)) {
        press = {};
        return false;
    }
    const auto start = press;
    if (up) press = {};
    const float delta = float(msg.pt.y - mouse.startY) + (offset - start.offset) * start.scale;
    const int to = start.line + int(std::round(delta / start.height));
    if (!mouse.dragging && to == start.line) return true;
    if (!up && to == mouse.last) return true;
    mouse.last = to;
    mouse.dragging = !up;
    return OrderDrag(mouse.menu, start.line, to, up);
}

// Options can consume horizontal arrows before the reflected key callback.
// Handle unmodified arrows only on a scrolling list, active gauge, or held order row.
bool ArrowJump(const MSG& msg) {
    if (msg.message != WM_KEYDOWN || (msg.wParam != VK_LEFT && msg.wParam != VK_RIGHT) ||
        ((GetKeyState(VK_CONTROL) | GetKeyState(VK_SHIFT) | GetKeyState(VK_MENU)) & 0x8000)) return false;
    const bool right = msg.wParam == VK_RIGHT;
    return mouse.slider ? EditorKey(mouse.menu,right ? "Right" : "Left",false) : JumpOrder(mouse.menu,right);
}

LRESULT CALLBACK OnMouse(int code, WPARAM action, LPARAM data) {
    const auto message = reinterpret_cast<MSG*>(data);
    if (code == HC_ACTION && action == PM_REMOVE && mouse.menu && message->hwnd == mouse.window &&
        GetForegroundWindow() == mouse.window) {
        if (TypeInTool(*message)) message->message=WM_NULL;
        else if (keyboard.active && message->message==WM_KEYDOWN && message->wParam!=VK_PACKET)
            message->message=WM_NULL;
        else if (ArrowJump(*message) || DragOrder(*message)) message->message = WM_NULL;
        else if (message->message == WM_MBUTTONDOWN) {
            if (OpenDefaults(mouse.menu)) message->message = WM_NULL;
        } else if (mouse.slider && message->message == WM_MOUSEWHEEL) {
            const int distance = mouse.remainder + GET_WHEEL_DELTA_WPARAM(message->wParam);
            mouse.remainder = distance % WHEEL_DELTA;
            if (SliderWheel(mouse.menu, distance / WHEEL_DELTA)) message->message = WM_NULL;
        }
    }
    return CallNextHookEx(nullptr, code, action, data);
}

void* OnKey(uintptr_t menu, void* reply, const void* geometry, const unsigned char* event) {
    if (event && reply) {
        uint64_t name, back;
        std::memcpy(&name, event + 0x18, sizeof name);
        std::memcpy(&back, reinterpret_cast<const void*>(listener.keys.back), sizeof back);
        const bool repeat = event[0x0A] != 0;
        char key[80]{};
        const bool named=name!=back &&
            rebirth_addr::live_name(uint32_t(name),uint32_t(name>>32),key,sizeof key);
        // If the native callback also fires, consume it without a second step.
        const bool polled=named && gauge.menu==menu &&
            (!_stricmp(key,"Gamepad_DPad_Right") || !_stricmp(key,"Gamepad_DPad_Left"));
        if (polled || (named && EditorKey(menu,key,repeat)) || PageKey(menu,back && name==back,repeat))
            return reinterpret_cast<Handled>(listener.keys.handled)(reply);
    }
    return listener.stock(menu, reply, geometry, event);
}
}

// The game owns Steam initialization and callbacks. Both keyboard paths
// send ordinary key events to the focused game. Never pass the draft to Steam.
static bool FloatingKeyboard(HMODULE module,uintptr_t field,bool numeric,const RECT& client) {
    using Utils=void* (*)();
    using Enabled=bool (*)(void*);
    using Show=bool (*)(void*,int,int,int,int,int);
    const auto utils=reinterpret_cast<Utils>(GetProcAddress(module,"SteamAPI_SteamUtils_v010"));
    const auto enabled=reinterpret_cast<Enabled>(GetProcAddress(module,"SteamAPI_ISteamUtils_IsOverlayEnabled"));
    const auto show=reinterpret_cast<Show>(GetProcAddress(module,"SteamAPI_ISteamUtils_ShowFloatingGamepadTextInput"));
    const auto api=utils && show ? utils() : nullptr;
    if (!api) return false;

    // Overlay status alone does not tell us whether the keyboard can open.
    ui::Bounds box{};
    if (!ui::PaintedBounds(field,box) || box.x<0 || box.y<0 || box.width<1 || box.height<1 ||
        box.x+box.width>client.right || box.y+box.height>client.bottom)
        box={0,0,float(client.right),float(client.bottom)/4};
    const bool shown=show(api,numeric ? 3 : 0,int(box.x),int(box.y),int(box.width),int(box.height));
    Trace("MCM Steam keyboard overlay=%d floating=%d",enabled && enabled(api),shown);
    return shown;
}

bool OpenSteamKeyboard(uintptr_t field,bool numeric) {
    const auto window=GameWindow();
    const auto module=GetModuleHandleW(L"steam_api64.dll");
    RECT client{};
    if (!module || !window || window!=GetForegroundWindow() || !GetClientRect(window,&client) ||
        client.right<=0 || client.bottom<=0) return false;
    if (keyboard.active || FloatingKeyboard(module,field,numeric,client)) return true;

    // Desktop Steam can provide its Guide + X keyboard even when the
    // overlay declines the floating keyboard. Only request it on demand.
    if (window!=GetForegroundWindow() || !GetModuleHandleW(L"steamclient64.dll") ||
        !keyboard.timer || !RequestDesktopKeyboard()) return false;
    keyboard.request.Start(GetTickCount64());
    keyboard.Capture(true);
    return true;
}

void ListenForMouse(uintptr_t menu, bool slider) {
    WatchKeyboard(menu!=0);
    WatchGauge(slider ? menu : 0);
    if (menu && mouse.menu == menu && mouse.hook) {
        mouse.slider = slider;
        mouse.remainder = 0;
        return;
    }
    if (mouse.hook) UnhookWindowsHookEx(mouse.hook);
    mouse = {};
    if (!menu) return;
    const auto window = GameWindow();
    const auto thread = GetCurrentThreadId();
    if (window && GetWindowThreadProcessId(window, nullptr) == thread) {
        mouse = {window, SetWindowsHookExW(WH_GETMESSAGE, OnMouse, nullptr, thread), menu, slider};
    }
    if (!mouse.hook) Trace("MCM mouse shortcuts unavailable on this window thread");
}

bool BindKeys(uintptr_t menu) {
    const auto table = *reinterpret_cast<uintptr_t*>(menu);
    if (listener.stock)
        return listener.keys.slot && *listener.keys.slot == reinterpret_cast<void*>(&OnKey) &&
               listener.table == table;
    const auto keys = FindKeys(table);
    if (!keys) return false;
    DWORD old, ignored;
    if (!VirtualProtect(keys.slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    const auto expected = keys.original;
    listener = {keys, reinterpret_cast<KeyDown>(expected), table};
    const auto before = InterlockedCompareExchangePointer(keys.slot,
        reinterpret_cast<void*>(&OnKey), expected);
    if (!VirtualProtect(keys.slot, sizeof(void*), old, &ignored))
        Trace("MCM warning: could not restore key table protection");
    if (before != expected) listener = {};
    return before == expected;
}
}
