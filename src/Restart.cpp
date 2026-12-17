#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "Settings.h"
#include "HostProtocol.h"
#include "GameWindow.h"

namespace settings::mcm {
namespace {
struct Companion {
    HANDLE process{}, ready{}, restart{}, deploy{};

    bool Acknowledged(DWORD timeout) const {
        // A timeout leaves the child alive. A retry may use it only after
        // the matching host has signaled readiness. Exit wins a tie.
        HANDLE handles[] = {process, ready};
        return WaitForMultipleObjects(2, handles, FALSE, timeout) == WAIT_OBJECT_0 + 1;
    }

    bool Launch() {
        if (process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) return Acknowledged(0);
        if (process) CloseHandle(process);
        process = nullptr;
        wchar_t file[MAX_PATH]{};
        auto length = GetModuleFileNameW(nullptr, file, MAX_PATH);
        if (!length || length >= MAX_PATH) return false;
        auto bin = std::filesystem::path(file).parent_path();
        auto host = bin / L"reFrameworkHost.exe";
        if (GetFileAttributesW(host.c_str()) & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) return false;
        const auto pid = std::to_wstring(GetCurrentProcessId());
        const auto prefix = HostPrefix(GetCurrentProcessId());
        if (!restart) restart = CreateEventW(nullptr, TRUE, FALSE, (prefix + L"-restart").c_str());
        if (!deploy) deploy = CreateEventW(nullptr, TRUE, FALSE, (prefix + L"-deploy").c_str());
        if (!ready) ready = CreateEventW(nullptr, TRUE, FALSE, (prefix + L"-ready").c_str());
        if (!restart || !deploy || !ready || !ResetEvent(ready)) return false;
        std::wstring cmd = L"\"" + host.wstring() + L"\" " + pid + L" " + GetCommandLineW();
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION info{};
        if (CreateProcessW(host.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, bin.c_str(), &startup, &info)) {
            process = info.hProcess;
            CloseHandle(info.hThread);
        }
        if (!process || !Acknowledged(3000)) {
            Trace("Companion unavailable: check matching reFrameworkHost.exe");
            return false;
        }
        return true;
    }
};
}

namespace { Companion host; }

bool ScheduleLibraries() {
    try { return host.Launch(); } catch (...) { return false; }
}

bool ScheduleExit(bool restart) {
    try {
        if (!host.Launch()) return false;
        if (!restart) return SetEvent(host.deploy) != 0;
        const auto window = GameWindow();
        if (!window) {
            Trace("MCM restart unavailable: no unique game window");
            return false;
        }
        if (!SetEvent(host.restart)) return false;
        if (!PostMessageW(window, WM_CLOSE, 0, 0)) {
            ResetEvent(host.restart);
            return false;
        }
        Trace("MCM requested normal game restart");
        return true;
    } catch (...) { return false; }
}
}
