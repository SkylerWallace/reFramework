#pragma once
#include <string>

namespace settings::mcm::updates {
bool StartCompanion() noexcept;
enum State : long { None, Available, Requested, Downloading, Staged, Failed, ManagedOffline, Conflict };
struct View {
    State state{};
    std::wstring version;
    bool managed{};
};
View Read(const std::wstring& approvedVersion = {}) noexcept;

// Never take a browser destination from a receipt, mod manifest, or update feed.
inline constexpr wchar_t nexusFiles[] =
    L"https://www.nexusmods.com/finalfantasy7rebirth/mods/2635?tab=files";
bool OpenNexusFiles() noexcept;
}
