#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include "GameWindow.h"
#include "Restart.h"
#include "Settings.h"
#pragma comment(lib, "comctl32.lib")

namespace settings::mcm {
namespace {
constexpr wchar_t parentKey[] = L"RF_RESTART_PARENT=";
constexpr UINT_PTR subclassId = 1;
thread_local HWND requested{};
thread_local ULONGLONG deadline{};

std::wstring Image() {
    wchar_t path[MAX_PATH]{};
    const auto size = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!size || size >= MAX_PATH) return {};
    auto name = wcsrchr(path, L'\\');
    if (!name || _wcsicmp(name+1,L"ff7rebirth_.exe")) return {};
    return path;
}

// Only the replacement receives this one-shot marker. Preserve Steam's
// environment, current directory, and original command line.
std::vector<wchar_t> Environment() {
    struct Block {
        LPWCH data = GetEnvironmentStringsW();
        ~Block() { if (data) FreeEnvironmentStringsW(data); }
    } block;
    if (!block.data) return {};
    const auto entry = std::wstring(parentKey) + std::to_wstring(GetCurrentProcessId());
    std::vector<wchar_t> out;
    bool added = false;
    auto add = [&](const wchar_t* value) {
        out.insert(out.end(), value, value+wcslen(value)+1);
    };
    for (auto p=block.data; *p; p+=wcslen(p)+1) {
        if (!_wcsnicmp(p,parentKey,wcslen(parentKey))) continue;
        if (!added && _wcsicmp(p,entry.c_str())>0) { add(entry.c_str()); added=true; }
        add(p);
    }
    if (!added) add(entry.c_str());
    out.push_back(0);
    return out;
}

void Relaunch() noexcept {
    try {
        const auto image = Image();
        auto env = Environment();
        if (image.empty() || env.empty()) return;
        std::wstring command(GetCommandLineW());
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION next{};
        if (!CreateProcessW(image.c_str(),command.data(),nullptr,nullptr,FALSE,
                            CREATE_UNICODE_ENVIRONMENT,env.data(),nullptr,&startup,&next)) {
            Trace("Game relaunch failed error=%lu",GetLastError());
            return;
        }
        Trace("Game relaunch requested pid=%lu",next.dwProcessId);
        CloseHandle(next.hThread);
        CloseHandle(next.hProcess);
    } catch (...) { Trace("Game relaunch failed"); }
}

// One explicit confirmation arms one window. Never launch from DllMain,
// a normal quit, a system shutdown, or an expired close request.
LRESULT CALLBACK OnClose(HWND window, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (msg != WM_NCDESTROY && msg != WM_QUERYENDSESSION && msg != WM_ENDSESSION)
        return DefSubclassProc(window,msg,w,l);
    const bool launch = msg == WM_NCDESTROY && requested == window &&
                        GetTickCount64() <= deadline && !GetSystemMetrics(SM_SHUTTINGDOWN);
    requested = nullptr;
    RemoveWindowSubclass(window,OnClose,id);
    auto result = DefSubclassProc(window,msg,w,l);
    if (launch) Relaunch();
    return result;
}
}

// The first archive callback is outside loader lock. Do not enter profile
// recovery, activate clients, or mount managed files until the old copy exits.
bool WaitForPreviousGame() noexcept {
    wchar_t marker[16]{};
    const DWORD n = GetEnvironmentVariableW(L"RF_RESTART_PARENT",marker,16);
    if (!n) return true;
    SetEnvironmentVariableW(L"RF_RESTART_PARENT",nullptr);
    if (n >= 16 || wcsspn(marker,L"0123456789") != n) return false;
    const auto pid = wcstoul(marker,nullptr,10);
    if (!pid || pid == GetCurrentProcessId()) return false;
    HANDLE parent = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!parent) return GetLastError() == ERROR_INVALID_PARAMETER;
    wchar_t prior[MAX_PATH]{}, current[MAX_PATH]{};
    DWORD count = MAX_PATH;
    const auto length = GetModuleFileNameW(nullptr,current,MAX_PATH);
    bool done = WaitForSingleObject(parent,0) == WAIT_OBJECT_0;
    if (!done && length && length < MAX_PATH &&
        QueryFullProcessImageNameW(parent,0,prior,&count) && !_wcsicmp(prior,current))
        done = WaitForSingleObject(parent,30000) == WAIT_OBJECT_0;
    CloseHandle(parent);
    Trace("Game restart parent=%lu finished=%d",pid,done);
    return done;
}

bool ScheduleLibraries() { return true; }
bool RestartAvailable() noexcept {
    try { return !Image().empty() && GameWindow(); }
    catch (...) { return false; }
}

bool CloseForRestart(bool automatic) noexcept {
    auto window = GameWindow();
    if (!window || (requested && GetTickCount64() <= deadline)) return false;
    if (requested) {
        RemoveWindowSubclass(requested,OnClose,subclassId);
        requested=nullptr;
    }
    if (automatic) {
        if (!RestartAvailable() || !SetWindowSubclass(window,OnClose,subclassId,0)) return false;
        requested = window;
        deadline = GetTickCount64() + 30000;
    }
    if (PostMessageW(window,WM_CLOSE,0,0)) return true;
    if (requested) RemoveWindowSubclass(window,OnClose,subclassId);
    requested=nullptr;
    return false;
}

bool ScheduleExit(bool restart) { return !restart || CloseForRestart(true); }
}
