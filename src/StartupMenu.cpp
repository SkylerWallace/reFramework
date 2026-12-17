#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Startup.h"
#include "Restart.h"
#include "Settings.h"
#include "Widgets.h"
#include <shellapi.h>

namespace settings::mcm::startup {
namespace {
using ui::Obj;
struct RecoveryMenu {
    Obj title{};
    UINT_PTR timer{};
    bool restore{}, automatic{};
    std::wstring report;
};
thread_local RecoveryMenu menu;

void Options(Obj owner);

void Back(Obj owner, int) { Options(owner); }

void Confirmed(Obj owner, int index) {
    if (index != 1) return Options(owner);
    const auto result = Restart(menu.restore, menu.automatic);
    if (result == Result::Restarting) return;
    const wchar_t* labels[]{L"OK"};
    if (result == Result::ManualRestart) {
        ui::Message(owner, L"Close the game and launch it again to finish recovery.",
                    labels, 1, [](Obj, int) {});
        return;
    }
    ui::Message(owner, L"Recovery failed. Check the mod files and approvals.\nSafe Mode is still active.",
                labels, 1, Back);
}

void Details(Obj owner) {
    // Open only our own generated text file, never a path from a crash log.
    if (menu.report.empty()) menu.report = SaveReport();
    const wchar_t* labels[]{L"OK"};
    if (menu.report.empty()) {
        Trace("Recovery report write failed");
        ui::Message(owner, L"Could not save the startup report.\nCheck the recovery folder permissions.", labels, 1, Back);
        return;
    }
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    open.lpVerb = L"open";
    open.lpFile = menu.report.c_str();
    open.nShow = SW_SHOWNORMAL;
    const bool opened = ShellExecuteExW(&open) != FALSE;
    Trace("Recovery report saved opened=%d", opened);
    if (opened) return Options(owner);
    auto text = L"Could not open the text editor.\nStartup report saved to\n" + menu.report;
    ui::Message(owner, text.c_str(), labels, 1, Back);
}

void Select(Obj owner, int index) {
    Trace("Recovery title selection=%d", index);
    if (index <= 0) return; // Back also leaves this session in Safe Mode.
    if (index == (CanRestore() ? 3 : 2)) {
        Details(owner);
        return;
    }
    menu.restore = CanRestore() && index == 1;
    if (!menu.restore && index != (CanRestore() ? 2 : 1)) return;
    const wchar_t* prompt = menu.restore
        ? L"Restore the last working loadout in a new profile and restart?"
        : L"Restart with the current loadout?\nThe game may stop again.";
    menu.automatic = RestartAvailable();
    if (!menu.automatic) prompt = menu.restore ?
        L"Restore the last working loadout and exit? Launch the game again manually." :
        L"Exit to retry this loadout? Launch the game again manually.";
    ui::Question(owner, prompt, L"Cancel", menu.automatic ? L"Restart" : L"Exit Game", Confirmed);
}

void Options(Obj owner) {
    const wchar_t* labels[]{L"Continue in Safe Mode", L"Restore Last Known Good",
                            L"Retry Loadout", L"Open Diagnostics"};
    const bool available = CanRestore();
    if (!available) {
        labels[1] = labels[2];
        labels[2] = labels[3];
    }
    const auto text = available
        ? L"Startup Recovery\nThe last startup was interrupted.\nManaged mods are paused."
        : L"Startup Recovery\nThe last startup was interrupted.\nManaged mods are paused. No checkpoint is available.";
    const bool shown = ui::Message(owner, text, labels, available ? 4 : 3, Select);
    Trace("Recovery title dialog shown=%d restore=%d", shown, available);
}

// Let the title finish building its list and claiming input before opening
// the native modal. The timer belongs to the title's game thread.
void CALLBACK Open(HWND, UINT, UINT_PTR timer, DWORD) {
    if (menu.timer != timer) return;
    KillTimer(nullptr, timer);
    menu.timer = 0;
    if (ui::IsA(menu.title, "EndStartMenu")) Options(menu.title);
    else Trace("Recovery title unavailable");
}
}

void ShowRecovery(uintptr_t title) noexcept {
    menu.title = title;
    menu.timer = SetTimer(nullptr, 0, 900, Open);
    Trace("Recovery title queued=%d", !!menu.timer);
}
}
