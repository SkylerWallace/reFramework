#pragma once

#include "BlueprintData.h"
#include "Controls.h"
#include <filesystem>

struct RF_BPProvider;
namespace settings::mcm {
// Private input to the trusted actor host. External SDK providers still
// require a snapshot and cannot opt into automatic archive access.
struct ClientDefaults {
    uintptr_t thumbnail{};
    std::string textureName;
    BlueprintData data;
    std::vector<uint8_t> config;
    std::wstring material;
};
struct Vortex;
std::wstring ClientMaterial(const std::wstring& plugin,const Vortex& ownership);
ClientDefaults ExtractClientDefaults(const std::wstring& plugin) noexcept;
uint64_t RegisterClientConfig(const RF_BPProvider* api,const ClientDefaults& defaults) noexcept;
bool AutomaticPreview(const Mod& mod,BlueprintData& out);

// An unregistered, stale, or unreadable provider leaves the inventory page intact.
bool OpenBlueprintConfig(Mod& mod, const std::filesystem::path& preview,
                         const BlueprintData& data) noexcept;
bool IsBlueprintConfig(const Mod& mod) noexcept;
void BlueprintSummary(Mod& mod,const BlueprintData& data);
void RefreshFieldBlueprint(Mod& mod);
bool CommitBlueprintConfig(Mod& mod, int row, int index) noexcept;
bool ResetBlueprintConfig(Mod& mod) noexcept;
void DropBlueprintConfigs(void* module) noexcept;
}
