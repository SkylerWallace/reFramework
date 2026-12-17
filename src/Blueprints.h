#pragma once
#include "Controls.h"
#include <filesystem>

namespace settings::mcm {
// Only End/Mods plugins can currently provide a mounted Unreal package root.
bool OriginalLeidPair();
bool BlueprintName(const std::wstring& name);
bool BlueprintEntry(const std::filesystem::path& folder,const std::wstring& actor);
bool CompatibleGraphs(const std::filesystem::path& child,const std::filesystem::path& parent);
struct ReunionPlan {
    std::wstring status, detail, digest;
    blueprint::Clients clients;
};
ReunionPlan InspectReunion(const std::filesystem::path& bin) noexcept;
bool PartyPackagesExclusive(const std::filesystem::path& end,
                            const blueprint::Clients& clients=blueprint::PartyClients());
std::wstring BlueprintDigest(const Mod& mod);
void DescribeBlueprint(Mod& mod,const std::filesystem::path& descriptor);
// Set by the standalone actor host. Publish once for a whole committed page.
inline void (*blueprintSettingsChanged)(const Mod&) = nullptr;
using BlueprintStart = bool (*)(const Mod&,uintptr_t);
void SetBlueprintHost(BlueprintStart start,uintptr_t context);
bool StartBlueprint(const Mod& mod);
}
