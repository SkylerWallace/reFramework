#pragma once
#include "Layouts.h"
#include "Profiles.h"
#include "Controls.h"
#include "LegacyDiscovery.h"
#include <optional>

namespace settings::mcm {
struct Directory {
    fs::path path;
    bool enabled{true};
};
struct Loadout {
    bool enabled{true};
    std::vector<Directory> entries;
};
struct Libraries {
    Loadout current, next;
    Profiles profiles;
    std::string original;
    bool valid{true};
    bool Pending() const;
};

constexpr size_t maxLibraries = 64;
Libraries ReadLibraries(const fs::path& bin) noexcept;
std::vector<fs::path> ActiveLibraries(const fs::path& bin);
bool Available(const fs::path& bin, const fs::path& root);
bool PrepareLibrary(const fs::path& bin, const fs::path& root, bool create);
bool Overlap(const fs::path& a, const fs::path& b);

// The game and companion use the same planner. Preview must never publish
// candidate mods to the SDK or activate plugins.
struct DiscoveryReport {
    std::vector<std::wstring> duplicates, skipped;
    // Options requests these alongside the mod list. Startup and previews skip them.
    std::optional<std::vector<legacy::Finding>> legacyFiles;
    bool failed{};
};
Registry ScanRoots(DiscoveryReport& report);
Registry ScanPackages(DiscoveryReport& report);
Registry RecoverySources(const Profiles& source, const Profiles& destination);
const DiscoveryReport& CurrentDiscovery();
void PublishDiscovery(DiscoveryReport report);
bool ScheduleLibraries();
bool StageLibraries(Libraries& saved, Loadout next, std::wstring& error, bool (*schedule)() = ScheduleLibraries, Registry* live = nullptr);
bool StageProfile(Libraries& saved, const std::wstring& name, std::wstring& error, bool (*schedule)() = ScheduleLibraries);
bool FinishLibraries(bool deploy);
std::string ReadConfig(const fs::path& file);
bool WriteConfig(const fs::path& file, const std::string& bytes);

struct LibraryPage {
    Libraries saved;
    Loadout draft;
    std::wstring question, profile;
    void Insert(Registry& mods);
    bool Propose(const Field& field, int choice, std::wstring& error);
    bool adding{};
    bool Save(Registry& pages, std::wstring& error);
    void Build(Mod& page);
};
int RunDirectoryPicker(const std::wstring& prefix, bool profiles = false);
fs::path PickDirectory(std::wstring& error, bool profiles = false);
}
