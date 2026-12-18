#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <chrono>
#include "ArchiveService.h"
#include "Libraries.h"
#include "Management.h"
#include "Restart.h"
#include "AutoArchives.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

int main() {
    auto bin = GameBin();
    auto paks = bin.parent_path().parent_path() / "Content/Paks";
    auto root = bin / "reFramework/Mods";
    fs::create_directories(paks);
    std::ofstream(bin / "reFramework.portable");
    fs::create_directories(root / "A/Packages");
    fs::create_directories(root / "A/Patches/Fix");
    fs::create_directories(root / "B/Packages");
    std::ofstream(root / "A/Packages/A.pak") << "a";
    std::ofstream(root / "A/Patches/Fix/Fix.pak") << "patch";
    std::ofstream(root / "B/Packages/B.pak") << "b";
    std::ofstream(root / "B/Packages/B.ucas") << "data";
    std::string header = "-==--==--==--==-";
    header.resize(64);
    header[56] = 7;
    std::ofstream(root / "B/Packages/B.utoc",std::ios::binary) << header;
    std::ofstream(root / "A/reFramework.json") << R"({
      "schema":2,"id":"a","name":"A","description":"Test",
      "management":{"type":"archive","patches":[
      {"id":"fix","path":"Patches/Fix","requires":["b"]}]}})";
    std::ofstream(root / "B/reFramework.json") << R"({
      "schema":2,"id":"b","name":"B","description":"Test","management":{"type":"archive"}})";
    auto book = ReadLibraries(bin);
    fs::create_directory(ProfilesFolder(book.profiles,true) / "Testing");
    std::wstring error;
    assert(StageProfile(book,L"Testing",error) && ReadProfiles(bin).current == L"Default");
    fs::create_directory(paks / "~reFramework");
    assert(!FinishLibraries(false) && ReadProfiles(bin).current == L"Default");
    fs::remove(paks / "~reFramework");
    // A rejected parent must stop before its dependent patch.
    DiscoveryReport report;
    auto rejected = ScanPackages(report);
    // The second package explicitly depends on the first in this case.
    rejected[1].manager.requiresIds.push_back(L"a");
    unsigned calls = 0;
    try {
        MountInstalledArchives(rejected,[&](const fs::path&,unsigned,uint64_t){ ++calls; return false; });
        assert(false);
    } catch (const wchar_t*) { assert(calls == 1 && !rejected[0].fields[0].active); }
    // Independent packages survive failures in either direction. A patch
    // needs both its owner and every input to have succeeded.
    for (auto bad : {"A.pak","B.pak"}) {
        auto independent = ScanPackages(report);
        calls = 0;
        try {
            MountInstalledArchives(independent,[&](const fs::path& path,unsigned,uint64_t) {
                ++calls;
                assert(path.filename() != "Fix.pak");
                return path.filename() != bad;
            });
            assert(false);
        } catch (const wchar_t*) {
            assert(calls == 2);
            assert((independent[0].fields[0].active != 0) == (std::string(bad) != "A.pak"));
            assert((independent[1].fields[0].active != 0) == (std::string(bad) != "B.pak"));
        }
    }
    // A foreign broken index, an empty merge folder, and a bad patch
    // must not prevent either independent base package from starting.
    fs::create_directories(bin/"reFramework/Merges");
    std::ofstream(paks/"unrelated.utoc") << "short";
    const auto fix=root/"A/Patches/Fix/Fix.pak";
    fs::rename(fix,bin/"saved.pak");
    auto isolated=ScanPackages(report);
    calls=0;
    try {
        MountInstalledArchives(isolated,[&](const fs::path& file,unsigned,uint64_t) {
            assert(file.filename()=="A.pak" || file.filename()=="B.pak");
            ++calls;
            return true;
        });
        assert(false);
    } catch (const wchar_t*) { assert(calls==2); }
    fs::rename(bin/"saved.pak",fix);
    fs::remove(paks/"unrelated.utoc");
    fs::remove(bin/"reFramework/Merges");
    // Give C the same source filename as B, with a separate destination.
    const auto extra=root/"C";
    fs::create_directories(extra/"Packages");
    std::ofstream(extra/"reFramework.json") << R"({
      "schema":2,"id":"c","name":"C","description":"Test","management":{"type":"archive"}})";
    for (auto ext : {".pak",".utoc",".ucas"}) {
        const auto name=std::string("B")+ext;
        fs::copy_file(root/"B/Packages"/name,extra/"Packages"/name);
    }
    auto checkMounts=[&](bool expectFailure, unsigned expected) {
        auto packages=ScanPackages(report);
        assert(packages.size()==3);
        unsigned attempts=0;
        bool failed=false;
        try {
            MountInstalledArchives(packages,[&](const fs::path& file,unsigned,uint64_t) {
                if (expected==1) assert(file.filename()=="A.pak");
                ++attempts;
                return true;
            });
        } catch (const wchar_t*) { failed=true; }
        assert(attempts==expected && failed==expectFailure);
    };
    checkMounts(false,3); // Identical sets share a single mount.
    std::ofstream(extra/"Packages/B.ucas") << "different";
    checkMounts(true,3); // Same ID, distinct payload. A and its patch survive.
    header[56]=8;
    std::ofstream(extra/"Packages/B.utoc",std::ios::binary) << header;
    checkMounts(false,4); // Distinct IDs can share the filename.
    const auto rules=bin/"reFramework/Merges";
    fs::create_directories(rules);
    std::ofstream(rules/"pair.txt") << std::string(64,'0') << " b c";
    checkMounts(true,1); // Failed merge blocks B, C, and the dependent patch.
    fs::remove(rules/"pair.txt");
    fs::remove(rules);
    fs::rename(extra,bin/"held-C");
    assert(FinishLibraries(false) && ReadProfiles(bin).current == L"Testing");
    auto disabled = ScanPackages(report);
    assert(disabled.size()==2 && !disabled[0].fields[0].saved && !disabled[1].fields[0].saved);
    book = ReadLibraries(bin);
    assert(StageProfile(book,L"Default",error));
    StartPhase(RF_PRE_MOUNT);
    assert(ReadProfiles(bin).current == L"Default" && !ReadLibraries(bin).Pending());
    std::vector<fs::path> seen;
    unsigned rank = 0;
    MountStartupArchives([&](const fs::path& file, unsigned priority, uint64_t id) {
        assert(priority > rank && id == (file.filename()=="B.pak" ? 7 : 0));
        rank = priority;
        seen.push_back(file.filename());
        return true;
    });
    assert((seen == std::vector<fs::path>{"A.pak","B.pak","Fix.pak"}));
    MountStartupArchives([](const fs::path&,unsigned,uint64_t){ assert(false); return false; });
    auto mods = DiscoverMods();
    assert(mods.size()==2 && mods[0].fields[0].active && mods[1].fields[0].active);
    assert(Manage(mods,1,0,0,error) && PendingRestart(mods));
    assert(!fs::exists(paks / "~reFramework") && ReadConfig(root / "B/Packages/B.pak")=="b");
    assert(!RestartAvailable() && ScheduleExit(false) && !ScheduleExit(true));
    assert(!CloseForRestart(true));
    assert(WaitForPreviousGame());
    SetEnvironmentVariableW(L"RF_RESTART_PARENT",L"invalid");
    assert(!WaitForPreviousGame() && WaitForPreviousGame());
    auto loose = paks/"~mods"/"Stock_P.pak";
    fs::create_directories(loose.parent_path());
    std::ofstream(loose) << "stock";
    std::ofstream(root/"Independent.pak") << "addon";
    std::ofstream(paks/"Independent.ucas") << "orphan";
    auto mixed = ScanPackages(report);
    FreezeArchiveChoices(mixed);
    unsigned priority = 3;
    assert(AllowArchive(loose,priority) && priority == 3);
    calls = 0;
    try {
        MountInstalledArchives(mixed,[&](const fs::path& file,unsigned,uint64_t) {
            ++calls;
            assert(file.filename()=="A.pak");
            return true;
        });
        assert(false);
    } catch (const wchar_t*) { assert(calls == 1); }
    std::puts("DLL-only profile validation, direct mounts, patch priority, and restart guards passed");
}
