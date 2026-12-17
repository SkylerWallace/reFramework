// The build launches this fixture in an isolated Win64 folder, also
// copying it as the delayed companion for the negative case.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "HostProtocol.h"
#include "Libraries.h"
#include "Management.h"
#include <cassert>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

int wmain(int argc, wchar_t** argv) {
    assert(argc>=2);
    if (argc>2) {
        const auto pid=wcstoul(argv[1],nullptr,10);
        const auto prefix=HostPrefix(pid);
        // Even a signaled legacy ready event cannot authorize a request.
        auto old=CreateEventW(nullptr,TRUE,TRUE,(L"Local\\reFramework-"+std::to_wstring(pid)+L"-ready").c_str());
        auto release=OpenEventW(SYNCHRONIZE,FALSE,(prefix+L"-test-release").c_str());
        auto ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,(prefix+L"-ready").c_str());
        auto deploy=OpenEventW(SYNCHRONIZE,FALSE,(prefix+L"-deploy").c_str());
        assert(old && release && ready && deploy);
        assert(WaitForSingleObject(release,15000)==WAIT_OBJECT_0);
        assert(WaitForSingleObject(deploy,0)==WAIT_TIMEOUT && SetEvent(ready));
        return WaitForSingleObject(deploy,10000)==WAIT_OBJECT_0 ? 0 : 1;
    }
    if (!wcscmp(argv[1],L"delayed")) {
        const auto prefix=HostPrefix(GetCurrentProcessId());
        auto release=CreateEventW(nullptr,TRUE,FALSE,(prefix+L"-test-release").c_str());
        assert(release && !ScheduleLibraries() && !ScheduleExit(false));
        auto ready=OpenEventW(SYNCHRONIZE,FALSE,(prefix+L"-ready").c_str());
        assert(ready && SetEvent(release) && WaitForSingleObject(ready,5000)==WAIT_OBJECT_0);
        // An inactive game window can still receive a controller confirmation.
        // The fake companion below only listens for deployment, never relaunch.
        auto inactiveWindow=[] {
            return CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|WS_VISIBLE,
                                   -32000,-32000,1,1,nullptr,nullptr,nullptr,nullptr);
        };
        auto game=inactiveWindow();
        auto other=inactiveWindow();
        assert(game && other && !ScheduleExit(true));
        assert(DestroyWindow(other) && GetActiveWindow()!=game && ScheduleExit(true));
        MSG msg{};
        assert(PeekMessageW(&msg,game,WM_CLOSE,WM_CLOSE,PM_REMOVE));
        assert(DestroyWindow(game));
        assert(ScheduleExit(false));
    } else {
        assert(!wcscmp(argv[1],L"matched"));
        assert(ScheduleLibraries() && ScheduleLibraries());
    }
    std::puts("Companion handshake passed");
}
