#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "HostProtocol.h"
#include "Libraries.h"
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace settings::mcm::updates {
bool WaitAndFinish(const fs::path& bin, HANDLE game, DWORD pid, HANDLE deploy, bool& handedOff);
}

// The helper owns no game hooks. Open a handle to the exact sibling game
// before acknowledging readiness, then wait without polling or killing it.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR args, int) {
    using namespace settings::mcm;
    namespace fs = std::filesystem;
    try {
        wchar_t file[MAX_PATH]{};
        DWORD length = GetModuleFileNameW(nullptr, file, MAX_PATH);
        if (!length || length >= MAX_PATH) return 1;
        auto bin = fs::path(file).parent_path();
        auto game = bin / L"ff7rebirth_.exe";
        wchar_t* original{};
        DWORD pid = wcstoul(args, &original, 10);
        if (!pid || *original != L' ' || !original[1]) return 2;
        HANDLE parent = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        length = MAX_PATH;
        if (!parent || !QueryFullProcessImageNameW(parent, 0, file, &length) || _wcsicmp(file, game.c_str())) return 3;
        const auto prefix = HostPrefix(pid);
        if (!wcscmp(original + 1, L"--pick-directory")) return RunDirectoryPicker(prefix);
        if (!wcscmp(original + 1, L"--pick-profile")) return RunDirectoryPicker(prefix, true);
        auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, (prefix + L"-ready").c_str());
        auto deploy = OpenEventW(SYNCHRONIZE, FALSE, (prefix + L"-deploy").c_str());
        auto restart = OpenEventW(SYNCHRONIZE, FALSE, (prefix + L"-restart").c_str());
        if (!deploy || !restart || !ready || !SetEvent(ready)) return 4;
        bool handedOff = false;
        if (!updates::WaitAndFinish(bin,parent,pid,deploy,handedOff)) {
            MessageBoxW(nullptr, L"Profile, library, or archive change failed. Check the packages and previous deployment before launching again.",
                        L"reFramework", MB_ICONWARNING);
            return 6;
        }
        if (handedOff || WaitForSingleObject(restart, 0) != WAIT_OBJECT_0) return 0;
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(game.c_str(), original + 1, nullptr, nullptr, FALSE, 0, nullptr,
                            bin.c_str(), &startup, &child)) {
            MessageBoxW(nullptr, L"Please relaunch Rebirth manually.", L"reFramework", MB_ICONWARNING);
            return 7;
        }
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return 0;
    } catch (...) { return 8; }
}
