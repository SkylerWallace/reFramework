// Exercise the real game-thread input path with an in-memory player and
// native menu stand-ins. No game, window, or physical controller required.
#include "../src/LiveSettings.cpp"
#include <cstring>
#include <cassert>
#include <cstdio>
using namespace settings::live;
namespace {
bool battle{};
int opens{},closes{},readDepth{},widgetDepth{},checks{};
Key last{};
XINPUT_GAMEPAD player{};
bool request{},held{};
bool Request() { return request; }
DWORD WINAPI ReadPlayer(DWORD,XINPUT_STATE* state) noexcept {
    *state={};
    state->Gamepad=player;
    return ERROR_SUCCESS;
}
}
namespace rebirth_addr {
bool bytes_are(uintptr_t,const void*,size_t) { return false; }
bool live_name(uint32_t,uint32_t,char*,size_t) { return false; }
LiveReadBatch::LiveReadBatch() { ++readDepth; }
LiveReadBatch::~LiveReadBatch() { --readDepth; }
uintptr_t live_find_instance(const char*,const char*,int32_t&) { return 1; }
}
namespace settings {
void Trace(const char*,...) {}
namespace mcm {
bool ToolTyping(uintptr_t) { return false; }
bool ToolText(uintptr_t,wchar_t) { return false; }
PauseBinding FindPauseAction() { return {}; }
namespace startup { bool Safe() noexcept { return false; } }
bool OpenFieldOptions(uintptr_t) { ++opens; return true; }
void CloseFieldOptions(uintptr_t) { ++closes; }
bool FieldKey(uintptr_t,Key key) { last=key; return key!=Key::Back; }
}
namespace ui {
WidgetBatch::WidgetBatch() { ++widgetDepth; }
WidgetBatch::~WidgetBatch() { --widgetDepth; }
bool IsA(Obj object,const char* type) { return object && !std::strcmp(type,"EndFieldCommandMenu"); }
const char* Name(Obj) { return "Command"; }
bool Invoke(Obj,const char*,const char* function,void* args,unsigned) {
    assert(readDepth && widgetDepth);
    ++checks;
    *static_cast<uint8_t*>(args)=!std::strcmp(function,"IsEnableFieldFullScreenMainMenu") ||
        !std::strcmp(function,"IsPauseMenuClosed") || battle;
    return true;
}
bool CreateFieldOptions(Obj,Obj& widget) { widget=2; return true; }
void RemoveFieldOptions(Obj& widget) { widget=0; }
void IndexFieldHud(bool,bool) {}
void FieldHud(Obj,Obj,bool) {}
Obj Find(Obj,const char*) { return 3; }
bool PaintedBounds(Obj,Bounds& bounds) { bounds.width=bounds.height=1; return true; }

bool IsDown(NativeKey key) { assert(key.name==99); return held; }

void BackgroundController() {
    assert(MouseButton(WM_LBUTTONDOWN)==Key::Confirm && MouseButton(WM_RBUTTONDOWN)==Key::Back);
    assert(MouseButton(WM_LBUTTONUP)==Key::None && MouseButton(WM_RBUTTONUP)==Key::None);
    assert(Keyboard(VK_RETURN)==Key::Confirm && Keyboard(VK_ESCAPE)==Key::Back);
    assert(Keyboard('R')==Key::View && Keyboard('G')==Key::Reset);
    readPad=ReadPlayer;
    uint64_t name=99;
    binding={1,uintptr_t(Request),uintptr_t(&name),uintptr_t(IsDown)};
    LiveField(1);
    assert(hud.timer && !hud.window);
    auto poll=[](WORD value,DWORD index=0) {
        player.wButtons=value;
        XINPUT_STATE state{};
        assert(FieldPad(index,&state)==ERROR_SUCCESS);
        return state.Gamepad;
    };
    assert(Button(XINPUT_GAMEPAD_RIGHT_THUMB)==Key::Keyboard && Keyboard(VK_F2)==Key::Keyboard);
    CaptureKeyboardPad(true);
    player.sThumbLY=25000;
    auto typing=poll(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_DPAD_DOWN);
    assert(!typing.wButtons && !typing.sThumbLY && buttons==noSample);
    CaptureKeyboardPad(false);
    assert(!poll(XINPUT_GAMEPAD_A).wButtons);
    player={};
    poll(0);
    assert(poll(XINPUT_GAMEPAD_A).wButtons==XINPUT_GAMEPAD_A);
    hud.Tick();
    assert(hud.eligible && !hud.showing);
    assert(checks==4 && !readDepth && !widgetDepth);
    // The native game sees Start unmodified and decides if it maps to Pause.
    assert(poll(XINPUT_GAMEPAD_START).wButtons==XINPUT_GAMEPAD_START);
    assert(!FieldPause());
    request=held=true;
    assert(!FieldPause());
    request=false;
    hud.pause.start-=holdMs;
    assert(!FieldPause() && hud.wantOpen);
    hud.Tick();
    assert(hud.showing && capturePad && opens==1 && !hud.wantOpen);
    assert(!poll(XINPUT_GAMEPAD_START).wButtons);
    hud.Tick();
    assert(hud.showing);
    held=false;
    poll(0);
    hud.Tick();
    CaptureKeyboardPad(true);
    poll(XINPUT_GAMEPAD_DPAD_DOWN);
    hud.Tick();
    assert(last==Key::None && hud.showing);
    CaptureKeyboardPad(false);
    poll(XINPUT_GAMEPAD_B);
    hud.Tick();
    assert(hud.showing && last==Key::None);
    poll(0);
    hud.Tick();
    // Exercise movement, camera, actions, and navigation in a single sample.
    player.sThumbLX=5000;
    player.sThumbLY=-26000;
    player.sThumbRX=25000;
    player.sThumbRY=-18000;
    player.bRightTrigger=player.bLeftTrigger=255;
    const auto blocked=poll(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    assert(!blocked.wButtons && !blocked.sThumbLX && !blocked.sThumbLY &&
           !blocked.sThumbRX && !blocked.sThumbRY && !blocked.bLeftTrigger && !blocked.bRightTrigger);
    assert(poll(XINPUT_GAMEPAD_A,1).wButtons==XINPUT_GAMEPAD_A);
    hud.Tick();
    assert(last==Key::Down && hud.showing);
    last=Key::None;
    hud.repeat=0;
    hud.Tick();
    assert(last==Key::None);
    player={};
    assert(!poll(XINPUT_GAMEPAD_DPAD_DOWN).wButtons);
    hud.Tick();
    assert(last==Key::Down);
    player.sThumbRX=25000;
    assert(!poll(XINPUT_GAMEPAD_B).wButtons);
    hud.Tick();
    assert(!hud.showing && !capturePad && closes==1);
    assert(!poll(XINPUT_GAMEPAD_B).wButtons);
    const auto fresh=poll(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_A);
    assert(fresh.wButtons==XINPUT_GAMEPAD_A && !fresh.sThumbRX);
    player={};
    poll(0);
    player.sThumbRX=25000;
    assert(poll(0).sThumbRX==25000);
    player={};
    assert(poll(XINPUT_GAMEPAD_A).wButtons==XINPUT_GAMEPAD_A);
    request=held=true;
    assert(!FieldPause());
    request=held=false;
    assert(FieldPause() && !FieldPause());
    battle=true;
    hud.check=0;
    hud.Tick();
    request=true;
    assert(!hud.eligible && FieldPause() && poll(XINPUT_GAMEPAD_START).wButtons==XINPUT_GAMEPAD_START);
    KillTimer(nullptr,hud.timer);
}
}
}
int main() {
    settings::ui::BackgroundController();
    Pause h;
    assert(h.Sample(false,true,0)==Gesture::None);
    assert(h.Sample(true,false,1)==Gesture::Pause);
    assert(h.Sample(true,true,10)==Gesture::None);
    assert(h.Sample(false,false,559)==Gesture::Pause);
    h.Sample(true,true,600);
    assert(h.Sample(false,true,1150)==Gesture::Open);
    assert(h.Sample(false,true,3000)==Gesture::None);
    assert(h.Sample(false,false,3010)==Gesture::None);
    h.Sample(true,true,4000);
    h={}; // Context change while held.
    assert(h.Sample(false,true,5000)==Gesture::None);
    h.Sample(true,true,5200);
    assert(h.Sample(false,false,6000)==Gesture::Open);
    assert(Step(0,3,-1)==2 && Step(2,3,1)==0);
    std::puts("Live settings native pause, background input isolation, and list wrapping passed");
}
