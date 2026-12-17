// An isolated stand-in with a real message loop. The supervisor only observes
// events. The window owner itself must start its successor exactly once.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Restart.h"
#include <cassert>
#include <cstdio>
#include <string>
namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2 && !wcscmp(argv[1],L"argument with spaces"));
    wchar_t prefix[128]{};
    bool supervisor = !GetEnvironmentVariableW(L"RF_TEST_HANDOFF",prefix,128);
    if (supervisor) {
        swprintf_s(prefix,L"Local\\reFramework-RestartTest-%lu-",GetCurrentProcessId());
        assert(SetEnvironmentVariableW(L"RF_TEST_HANDOFF",prefix));
    }
    auto event = [&](const wchar_t* suffix) {
        HANDLE result = CreateEventW(nullptr,TRUE,FALSE,(std::wstring(prefix)+suffix).c_str());
        assert(result);
        return result;
    };
    auto started=event(L"started"), done=event(L"done");
    if (supervisor) {
        STARTUPINFOW startup{};
        startup.cb=sizeof startup;
        PROCESS_INFORMATION game{};
        std::wstring cmd(GetCommandLineW());
        wchar_t image[MAX_PATH]{};
        assert(GetModuleFileNameW(nullptr,image,MAX_PATH));
        assert(CreateProcessW(image,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&game));
        DWORD code{};
        assert(WaitForSingleObject(game.hProcess,15000)==WAIT_OBJECT_0);
        assert(GetExitCodeProcess(game.hProcess,&code) && !code);
        assert(WaitForSingleObject(done,10000)==WAIT_OBJECT_0);
        CloseHandle(game.hThread);
        CloseHandle(game.hProcess);
        std::puts("Window close, single relaunch, preserved arguments, and parent exit barrier passed");
        return 0;
    }
    wchar_t pid[16]{};
    if (GetEnvironmentVariableW(L"RF_RESTART_PARENT",pid,16)) {
        assert(SetEvent(started));
        assert(WaitForPreviousGame());
        assert(!GetEnvironmentVariableW(L"RF_RESTART_PARENT",pid,16));
        assert(SetEvent(done));
        return 0;
    }
    auto window=[] {
        return CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|WS_VISIBLE,
                               -32000,-32000,1,1,nullptr,nullptr,nullptr,nullptr);
    };
    auto game=window(), other=window();
    assert(game && other && !RestartAvailable() && !CloseForRestart(true));
    assert(DestroyWindow(other) && RestartAvailable());
    assert(CloseForRestart(false));
    MSG msg{};
    assert(PeekMessageW(&msg,game,WM_CLOSE,WM_CLOSE,PM_REMOVE));
    DispatchMessageW(&msg);
    assert(!IsWindow(game) && WaitForSingleObject(started,200)==WAIT_TIMEOUT);
    game=window();
    assert(CloseForRestart(true) && !CloseForRestart(true));
    assert(PeekMessageW(&msg,game,WM_CLOSE,WM_CLOSE,PM_REMOVE));
    DispatchMessageW(&msg);
    assert(!IsWindow(game) && WaitForSingleObject(started,8000)==WAIT_OBJECT_0);
    assert(WaitForSingleObject(done,300)==WAIT_TIMEOUT);
    return 0;
}
