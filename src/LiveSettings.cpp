#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <commctrl.h>
#include <dbghelp.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include "LiveSettings.h"
#include "MenuKeys.h"
#include "CallSite.h"
#include "Startup.h"
#include "Widgets.h"
#include "rebirth_addr.h"

#pragma comment(lib,"Comctl32.lib")
#pragma comment(lib,"Dbghelp.lib")

namespace settings::ui {
namespace {
using namespace live;
using Action=bool(*)();
struct NativeKey { uint64_t name{}, details{}, reference{}; };
using Down=bool(*)(NativeKey);
mcm::PauseBinding binding{};

using ReadPad=decltype(&XInputGetState);
ReadPad readPad{};
std::atomic<bool> capturePad{},keyboardPad{};
// All XInput buttons fit in a WORD. Distinguish a neutral sample from
// a paused input stream when the game stops polling in the background.
constexpr unsigned noSample=0x10000;
std::atomic<unsigned> buttons{noSample};

// PauseMenu is owned by the game. Only isolate input while browsing, then
// wait for the closing press to clear so it cannot also trigger a field action.
DWORD WINAPI FieldPad(DWORD index,XINPUT_STATE* state) {
    const auto result=readPad(index,state);
    if (index || !state) return result;
    thread_local WORD heldButtons{};
    thread_local bool left{},right{},lt{},rt{};
    thread_local DWORD packet{};
    if (result!=ERROR_SUCCESS) {
        heldButtons=0;
        left=right=lt=rt=false;
        buttons=noSample;
        return result;
    }
    const bool typing=keyboardPad.load();
    const bool active=typing || capturePad.load();
    auto& pad=state->Gamepad;
    if (active) {
        auto mask=pad.wButtons;
        if (pad.sThumbLY>18000) mask|=XINPUT_GAMEPAD_DPAD_UP;
        if (pad.sThumbLY<-18000) mask|=XINPUT_GAMEPAD_DPAD_DOWN;
        if (pad.sThumbLX>18000) mask|=XINPUT_GAMEPAD_DPAD_RIGHT;
        if (pad.sThumbLX<-18000) mask|=XINPUT_GAMEPAD_DPAD_LEFT;
        buttons=typing ? noSample : unsigned(mask);
        heldButtons=pad.wButtons;
        left=right=lt=rt=true;
    }
    if (active || heldButtons || left || right || lt || rt) {
        // Suppress only controls still held across dismissal. A drifting
        // stick must never prevent a fresh button press from reaching play.
        heldButtons&=pad.wButtons;
        pad.wButtons&=WORD(~heldButtons);
        auto stick=[](bool& held,SHORT& x,SHORT& y,int deadzone) {
            if (!held) return;
            held=std::abs(int(x))>deadzone || std::abs(int(y))>deadzone;
            x=y=0;
        };
        stick(left,pad.sThumbLX,pad.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        stick(right,pad.sThumbRX,pad.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        auto trigger=[](bool& held,BYTE& value) {
            if (!held) return;
            held=value>XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
            value=0;
        };
        trigger(lt,pad.bLeftTrigger);
        trigger(rt,pad.bRightTrigger);
        ++packet;
    }
    state->dwPacketNumber+=packet;
    return result;
}

// Match the loaded game's XInput1_3 import by resolved function identity.
// Leave any other owner's replacement intact.
bool ConnectPad() {
    auto module=GetModuleHandleW(L"xinput1_3.dll");
    if (!module) return false;
    const auto expected=GetProcAddress(module,"XInputGetState");
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    ULONG bytes{};
    auto imports=static_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        ImageDirectoryEntryToData(base,TRUE,IMAGE_DIRECTORY_ENTRY_IMPORT,&bytes));
    if (!imports || !expected) return false;
    void** match{};
    for (size_t i=0;i<bytes/sizeof(*imports) && imports[i].Name;++i) {
        if (_stricmp(reinterpret_cast<char*>(base+imports[i].Name),"XINPUT1_3.dll")) continue;
        auto slot=reinterpret_cast<void**>(base+imports[i].FirstThunk);
        for (int j=0;j<64 && slot[j];++j) if (slot[j]==reinterpret_cast<void*>(expected)) {
            if (match) return false;
            match=slot+j;
        }
    }
    DWORD old{},unused{};
    if (!match || !VirtualProtect(match,sizeof(*match),PAGE_READWRITE,&old)) return false;
    readPad=reinterpret_cast<ReadPad>(expected);
    auto prior=InterlockedCompareExchangePointer(match,reinterpret_cast<void*>(&FieldPad),reinterpret_cast<void*>(expected));
    VirtualProtect(match,sizeof(*match),old,&unused);
    if (prior!=reinterpret_cast<void*>(expected)) readPad=nullptr;
    return prior==reinterpret_cast<void*>(expected);
}

Key Button(unsigned mask) {
    if (mask&XINPUT_GAMEPAD_START) return Key::Close;
    if (mask&XINPUT_GAMEPAD_B) return Key::Back;
    if (mask&XINPUT_GAMEPAD_A) return Key::Confirm;
    if (mask&XINPUT_GAMEPAD_RIGHT_THUMB) return Key::Keyboard;
    if (mask&XINPUT_GAMEPAD_X) return Key::Reset;
    if (mask&XINPUT_GAMEPAD_Y) return Key::View;
    if (mask&XINPUT_GAMEPAD_DPAD_UP) return Key::Up;
    if (mask&XINPUT_GAMEPAD_DPAD_DOWN) return Key::Down;
    if (mask&XINPUT_GAMEPAD_DPAD_LEFT) return Key::Left;
    if (mask&XINPUT_GAMEPAD_DPAD_RIGHT) return Key::Right;
    return Key::None;
}

Key Keyboard(WPARAM key) {
    switch (key) {
        case VK_ESCAPE: return Key::Back;
        case VK_RETURN: return Key::Confirm;
        case VK_F2: return Key::Keyboard;
        case 'G': return Key::Reset;
        case 'R':
        case VK_TAB: return Key::View;
        case VK_LEFT: return Key::Left;
        case VK_RIGHT: return Key::Right;
        case VK_UP: return Key::Up;
        case VK_DOWN: return Key::Down;
        default: return Key::None;
    }
}

struct FieldSession {
    HWND window{};
    bool neutral{};
    Key previous{};
    uint64_t repeat{};
    UINT_PTR timer{};
    Obj owner{},map{},menu{},combat{},options{};
    std::string identity;
    uint64_t layout{},check{};
    bool busy{},eligible{},showing{},wantOpen{};
    Pause pause;
    bool Available() {
        // Share reflection lookups across this poll only. Read field, menu,
        // and battle state again on every check, even with the menu closed.
        rebirth_addr::LiveReadBatch reads;
        WidgetBatch widgets;
        if (!owner || !IsA(owner,"EndFieldCommandMenu") || identity!=Name(owner)) return false;
        uint8_t field{},closed{},during{},battle{};
        return Invoke(map,"EndFieldAPI","IsEnableFieldFullScreenMainMenu",&field,1) && field &&
            Invoke(menu,"EndMenuAPI","IsPauseMenuClosed",&closed,1) && closed &&
            Invoke(map,"EndFieldAPI","IsDuringBattle",&during,1) && !during &&
            Invoke(combat,"EndBattleAPI","IsInBattle",&battle,1) && !battle;
    }
    void Close() {
        wantOpen=false;
        pause={};
        if (showing) {
            showing=false;
            capturePad=false;
            mcm::CloseFieldOptions(options);
            FieldHud(owner,options,false);
            RemoveFieldOptions(options);
            layout=0;
            Trace("Live settings closed");
        }
    }
    void Open() {
        wantOpen=false;
        if (showing || !Available()) return;
        neutral=false;
        previous=Key::None;
        buttons=noSample;
        capturePad=true;
        showing=true;
        rebirth_addr::LiveReadBatch reads;
        WidgetBatch widgets;
        using Clock=std::chrono::steady_clock;
        const auto start=Clock::now();
        const bool created=CreateFieldOptions(owner,options);
        const auto ready=Clock::now();
        if (!created || !mcm::OpenFieldOptions(options)) {
            Trace("Live settings unavailable created=%d",created);
            return Close();
        }
        layout=GetTickCount64()+100;
        using Ms=std::chrono::duration<double,std::milli>;
        Trace("Live settings opened native create=%.2fms browser=%.2fms",
              Ms(ready-start).count(),Ms(Clock::now()-ready).count());
    }
    void Press(Key key) {
        if (!showing || key==Key::None) return;
        if (!Available() || key==Key::Close || !mcm::FieldKey(options,key)) Close();
    }
    void Tick() {
        const auto now=GetTickCount64();
        if (!owner) return Close();
        const bool wasAvailable=eligible;
        if (now>=check || wantOpen) {
            check=now+100;
            eligible=Available();
            if (!eligible) return Close();
        }
        if (eligible) IndexFieldHud(!wasAvailable,showing && !layout);
        if (wantOpen) Open();
        if (!showing) return;
        if (layout && now>=layout) {
            layout=0;
            Bounds bounds{};
            auto list=Find(Find(options,"LeftMenu"),"LeftMenu_ScrollBox");
            bool drawn=PaintedBounds(list,bounds);
            Trace("Live settings painted=%d x=%.1f y=%.1f w=%.1f h=%.1f",drawn,bounds.x,bounds.y,bounds.width,bounds.height);
            if (!drawn || bounds.x+bounds.width<=0 || bounds.y+bounds.height<=0) return Close();
            const auto before=std::chrono::steady_clock::now();
            rebirth_addr::LiveReadBatch reads;
            FieldHud(owner,options,true);
            Trace("Live settings HUD %.2fms",std::chrono::duration<double,std::milli>(
                  std::chrono::steady_clock::now()-before).count());
        }
        const auto sample=buttons.exchange(noSample);
        if (sample==noSample) return;
        const auto key=Button(sample);
        if (key==Key::None) neutral=true;
        const bool arrow=key>=Key::Up && key<=Key::Right;
        if (neutral && (key!=previous || (arrow && now>=repeat))) {
            repeat=now+(key==previous ? 100 : 350);
            Press(key);
        }
        previous=key;
    }
};
thread_local FieldSession hud;

// Called from the game's field update. Only defer a request Rebirth has
// already accepted. Return it to that same branch once on a short release.
bool FieldPause() {
    const auto request=reinterpret_cast<Action>(binding.pressed)();
    if (!hud.owner || !hud.eligible) return request;
    if (hud.showing || hud.wantOpen) return false;
    if (!request && !hud.pause.pending) return false;
    NativeKey key{};
    std::memcpy(&key.name,reinterpret_cast<const void*>(binding.key),sizeof key.name);
    const bool down=reinterpret_cast<Down>(binding.down)(key);
    const auto result=hud.pause.Sample(request,down,GetTickCount64());
    if (result==Gesture::Open) hud.wantOpen=true;
    return result==Gesture::Pause;
}

bool InstallPause() {
    if (binding) return true;
    auto route=mcm::FindPauseAction();
    if (!route) return false;
    uint32_t name[2]{};
    char label[64]{};
    std::memcpy(name,reinterpret_cast<const void*>(route.key),sizeof name);
    if (!rebirth_addr::live_name(name[0],name[1],label,sizeof label) || std::strcmp(label,"PauseMenu")) {
        Trace("Live pause action mismatch name=%s",label);
        return false;
    }
    if (!readPad && !ConnectPad()) return false;
    auto relay=AllocateRelay();
    if (!relay) return false;
    CallSite call{route.site,5};
    DWORD old{};
    if (call.Prepare(relay,reinterpret_cast<uintptr_t>(FieldPause)) &&
        VirtualProtect(relay,4096,PAGE_EXECUTE_READ,&old) &&
        FlushInstructionCache(GetCurrentProcess(),relay,16) && call.Open()) {
        int32_t displacement{};
        std::memcpy(&displacement,call.before+1,4);
        if (call.before[0]==0xe8 && route.site+5+displacement==route.pressed &&
            rebirth_addr::bytes_are(route.site,call.before,5)) {
            binding=route;
            call.Publish();
        }
        call.Close();
    }
    if (!binding) VirtualFree(relay,0,MEM_RELEASE);
    return bool(binding);
}

// The field browser follows the highlighted row. Match the native mouse
// glyphs for Confirm and Back only while the overlay owns foreground input.
Key MouseButton(UINT message) {
    if (message == WM_LBUTTONDOWN) return Key::Confirm;
    if (message == WM_RBUTTONDOWN) return Key::Back;
    return Key::None;
}

// Let releases reach the game, including the key that opened the menu.
// Ignore repeats after dismissal until a fresh down event.
LRESULT CALLBACK FieldKeys(HWND hwnd,UINT msg,WPARAM key,LPARAM data,UINT_PTR id,DWORD_PTR) {
    static thread_local bool consumed[256]{};
    if (msg==WM_NCDESTROY || msg==WM_KILLFOCUS) {
        std::memset(consumed,0,sizeof consumed);
        if (msg==WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd,FieldKeys,id);
            hud.window=nullptr;
            hud.eligible=false;
            hud.Close();
        }
    }
    if (msg==WM_KEYUP && key<256) consumed[key]=false;
    const bool repeat=(data&(1LL<<30))!=0;
    if (msg==WM_KEYDOWN && key<256 && !hud.showing) {
        if (consumed[key] && repeat) return 0;
        consumed[key]=false;
    }
    if (hud.showing && GetForegroundWindow()==hwnd) {
        Key input=Key::None;
        if (msg==WM_KEYDOWN) {
            if (!hud.busy && mcm::ToolTyping(hud.options)) {
                BYTE state[256]{};
                wchar_t value[8]{};
                if (key==VK_BACK || (GetKeyboardState(state) && !(state[VK_CONTROL]&128) &&
                    !(state[VK_MENU]&128) && ToUnicode(UINT(key),UINT(data>>16)&255,state,value,8,4)==1 &&
                    value[0]>=32 && value[0]!=127)) {
                    hud.busy=true;
                    try { mcm::ToolText(hud.options,key==VK_BACK ? L'\b' : value[0]); } catch (...) { hud.Close(); }
                    hud.busy=false;
                    return 0;
                }
            }
            if (key<256) consumed[key]=true;
            input=Keyboard(key);
            if (repeat && (input<Key::Up || input>Key::Right)) return 0;
        } else if (msg==WM_CHAR || (msg>=WM_LBUTTONDOWN && msg<=WM_MOUSELAST)) {
            input=MouseButton(msg);
            if (msg==WM_MOUSEWHEEL) input=GET_WHEEL_DELTA_WPARAM(key)>0 ? Key::Up : Key::Down;
        } else return DefSubclassProc(hwnd,msg,key,data);
        if (!hud.busy && input!=Key::None) {
            hud.busy=true;
            try { hud.Press(input); } catch (...) { hud.Close(); }
            hud.busy=false;
        }
        return 0;
    }
    return DefSubclassProc(hwnd,msg,key,data);
}

void AttachKeyboard() {
    if (hud.window) return;
    auto window=GetActiveWindow();
    if (window && GetForegroundWindow()==window &&
        GetWindowThreadProcessId(window,nullptr)==GetCurrentThreadId() &&
        SetWindowSubclass(window,FieldKeys,1,0)) hud.window=window;
}

void CALLBACK PollField(HWND,UINT,UINT_PTR,DWORD) {
    if (hud.busy) return;
    hud.busy=true;
    try {
        if (hud.owner) AttachKeyboard();
        hud.Tick();
    } catch (...) { hud.Close(); }
    hud.busy=false;
}

}

// Reuse the same input owner for title Options and the live field menu.
// A keyboard dismissal must not also choose a result or leave the menu.
void CaptureKeyboardPad(bool active) {
    if (active && !readPad && !ConnectPad()) {
        Trace("MCM Steam keyboard controller capture unavailable");
        return;
    }
    keyboardPad=active;
    buttons=noSample;
    if (hud.showing) hud.neutral=false;
}

void LiveField(Obj context) noexcept {
    try {
        if (IsA(context,"EndStartMenu")) {
            hud.owner=0;
            hud.eligible=false;
            hud.Close();
            return;
        }
        if (mcm::startup::Safe() || !IsA(context,"EndFieldCommandMenu")) return;
        if (!hud.timer) {
            static const bool connected=[] {
                if (InstallPause()) return true;
                Trace("Live native pause or input capture unavailable");
                return false;
            }();
            if (!connected) return;
            hud.timer=SetTimer(nullptr,0,16,PollField);
            if (!hud.timer) return;
            Trace("Live settings native PauseMenu connected");
        }
        AttachKeyboard();
        if (hud.owner==context && hud.identity==Name(context)) return;
        hud.Close();
        hud.eligible=false;
        hud.check=0;
        hud.owner=context;
        hud.identity=Name(context);
        auto api=[](const char* type,const char* name) {
            int cursor{};
            return rebirth_addr::live_find_instance(type,name,cursor);
        };
        hud.map=api("EndFieldAPI","Default__EndFieldAPI");
        hud.menu=api("EndMenuAPI","Default__EndMenuAPI");
        hud.combat=api("EndBattleAPI","Default__EndBattleAPI");
        Trace("Live settings field ready owner=%s",Name(context));
    } catch (...) { hud.eligible=false; }
}
}
