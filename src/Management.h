#pragma once
#include "Controls.h"
#include <filesystem>
#include <functional>

namespace settings::mcm {
struct Plan {
    std::vector<size_t> order;
    std::vector<std::wstring> errors;
};

struct SelectedPatch { size_t owner; ArchivePatch rule; };
std::vector<SelectedPatch> SelectPatches(const Registry& mods, const Plan& plan);
void AddCompatibilityPage(Registry& mods, const std::filesystem::path& bin) noexcept;

std::filesystem::path NativeBinary(const Mod& mod);
std::wstring Digest(const std::filesystem::path& file);
void DropStartupListeners(const std::wstring& owner) noexcept;
void CacheManagement(const Mod& mod);
Plan Resolve(const Registry& mods);

// Mirrors the actual startup sequence. Archive deployment has no plugin callback.
enum class LoadGroup { BeforeArchives, Archives, AfterArchives, GameReady, UIReady };
LoadGroup GroupOf(const Mod& mod);
const wchar_t* GroupName(LoadGroup group);
std::vector<size_t> GroupedOrder(const Registry& mods, const Plan& plan);
std::wstring OriginalArchiveName(const std::wstring& name);
using MountSource = std::function<bool(const std::filesystem::path&, unsigned, uint64_t)>;
void MountInstalledArchives(Registry& mods, const MountSource& mount);
void MountStartupArchives(const MountSource& mount) noexcept;
void StartPhase(uint32_t phase) noexcept;
void BootMods() noexcept;
bool NeedsStartup(const Mod& mod);
bool CanRemoveLive(const Registry& current, const Registry& next);
bool SwitchLive(Registry& current, Registry next, const std::function<bool()>& commit, std::wstring& error);
void Describe(Registry& mods);
bool SaveOrder(Registry& mods, const std::vector<size_t>& order, bool defaults, std::wstring& error);
bool Manage(Registry& mods, int selected, int row, int index, std::wstring& reason);
bool WriteRecoveryState(const Mod& mod);
bool SaveManagement(const Mod& before, const Mod& after, bool validateOnly = false);
bool Reconcile(const Registry& oldMods, Registry& next, size_t index, std::wstring& reason);
bool ApplyArchives(const std::filesystem::path& bin, const Registry& mods,
                   const std::function<bool()>& commit = {});
bool CheckArchives(const std::filesystem::path& bin, const Registry& mods, std::wstring& reason);
bool ScheduleExit(bool restart);
void ActiveArchives(Registry& mods, const std::filesystem::path& bin);
}
