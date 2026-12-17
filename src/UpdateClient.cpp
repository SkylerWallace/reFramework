#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "UpdateChannel.h"

namespace settings::mcm::updates {
bool OpenNexusFiles() noexcept {
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    open.lpVerb = L"open";
    open.lpFile = nexusFiles;
    open.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&open) != FALSE;
}

View Read(const std::wstring& approvedVersion) noexcept {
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
