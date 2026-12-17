#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "UpdateChannel.h"
#include <filesystem>

namespace settings::mcm::updates {
namespace {
struct Companion {
    HANDLE process{};
    ~Companion() { if (process) CloseHandle(process); }
};
Companion updater;
}

// Only the opt-in sibling executable can publish an offer. Never search PATH,
// run the old deployment host, or pass paths from a mod or update feed.
bool StartCompanion() noexcept {
    try {
        if (updater.process) return true;
        wchar_t image[MAX_PATH]{};
        const DWORD size = GetModuleFileNameW(nullptr,image,MAX_PATH);
        if (!size || size >= MAX_PATH) return false;
        const std::filesystem::path game(image);
        if (_wcsicmp(game.filename().c_str(),L"ff7rebirth_.exe")) return false;
        const auto bin = game.parent_path();
        const auto exe = bin / L"reFrameworkUpdater.exe";
        const auto flags = GetFileAttributesW(exe.c_str());
        if (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        auto command = L"\"" + exe.wstring() + L"\" " + std::to_wstring(GetCurrentProcessId());
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,
                            bin.c_str(),&startup,&child)) return false;
        CloseHandle(child.hThread);
        updater.process = child.hProcess;
        return true;
    } catch (...) { return false; }
}

bool OpenNexusFiles() noexcept {
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    open.lpVerb = L"open";
    open.lpFile = nexusFiles;
    open.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&open) != FALSE;
}

View Read(const std::wstring& approvedVersion) noexcept {
    if (!updater.process || WaitForSingleObject(updater.process,0)!=WAIT_TIMEOUT) return {};
    View result;
    try {
        auto handle = OpenFileMappingW(FILE_MAP_WRITE, FALSE, ChannelName(GetCurrentProcessId()).c_str());
        if (!handle) return {};
        auto data = static_cast<Channel*>(MapViewOfFile(handle, FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        CloseHandle(handle);
        if (!data) return {};
        const auto state = InterlockedCompareExchange(&data->state, None, None);
        wchar_t version[24]{};
        if (state >= Available && state <= Conflict) {
            result.state = State(state);
            result.managed = data->managed != 0;
            wmemcpy(version, data->version, 23);
            if (state == Available && !approvedVersion.empty() && approvedVersion == version &&
                InterlockedCompareExchange(&data->state, Requested, Available) == Available)
                result.state = Requested;
        }
        UnmapViewOfFile(data);
        result.version = version;
        if (result.version.find_first_not_of(L"0123456789.") != std::wstring::npos) return {};
    } catch (...) { return {}; }
    return result;
}

}
