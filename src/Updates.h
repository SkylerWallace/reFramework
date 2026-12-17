#pragma once
#include <string>

namespace settings::mcm::updates {
// Only explicitly provisioned releases check for updates. Test builds can
// substitute an offline feed at compile time, never through a player setting.
#ifdef RF_UPDATE_VERSION
static constexpr bool configured = true;
#else
static constexpr bool configured = false;
#endif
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
