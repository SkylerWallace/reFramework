// Disposable game copy. Original files must survive every loadout transaction.
#include "AutoArchives.h"
#include "Libraries.h"
#include "Management.h"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
void Put(const fs::path& file, const std::string& data) {
    fs::create_directories(file.parent_path());
    assert(WriteConfig(file, data));
}

void Trio(const fs::path& root, const std::string& stem, char id) {
    Put(root / (stem + ".pak"), "archive");
    auto header = std::string("-==--==--==--==-");
    header.resize(64);
    header[56] = id;
    Put(root / (stem + ".utoc"), header);
    Put(root / (stem + ".ucas"), "data");
}

Mod& Find(Registry& mods, const wchar_t* id) {
    for (auto& mod : mods) if (mod.id == id) return mod;
    throw std::runtime_error("missing fixture");
}

bool Ready() { return true; }

void Run() {
    auto bin = GameBin();
    auto end = bin.parent_path().parent_path();
    auto paks = end / "Content/Paks";
    auto loose = paks / "~mods";
    auto owned = paks / "~reFramework";
    auto external = end.parent_path().parent_path() / "Library";
    auto local = bin / "reFramework/Mods";
    const auto plugins=end/"Mods";
    const auto standard=plugins/"Example";
    const auto alternate=plugins/"Example1.004";
    const fs::path sub="Content/Paks/WindowsNoEditor";
    const auto file=sub/"ExampleEnd-WindowsNoEditor.pak";
    for (auto dir : {standard,alternate}) {
        Trio(dir/sub,"ExampleEnd-WindowsNoEditor",21);
        Put(dir/"Example.uplugin","{}");
    }
    assert(PreferredPluginArchive(alternate/file,21)==standard/file);
    assert(PreferredPluginArchive(standard/file,21).empty());
    assert(PreferredPluginArchive(alternate/file,22).empty());
    Put(standard/sub/"Extra.pak","extra");
    assert(PreferredPluginArchive(alternate/file,21).empty());
    fs::remove(standard/sub/"Extra.pak");
    Put(alternate/"Example.uplugin","different");
    assert(PreferredPluginArchive(alternate/file,21).empty());
    fs::remove_all(standard);
    fs::remove_all(alternate);
    auto a = loose / "Alpha_P.pak", b = loose / "Battle/Beta.pak";
    Put(a, "vanilla");
    Trio(b.parent_path(), "Beta", 4);
    auto mods = DiscoverMods();
    assert(mods.size() == 2 && Find(mods,L"@pak/Alpha_P").readOnly);
    BeginLooseDiscovery();
    mods = DiscoverMods();
    auto& alpha = Find(mods,L"loose.alpha_p");
    auto& beta = Find(mods,L"loose.beta");
    assert(mods.size() == 2 && alpha.Managed() && beta.Managed() && alpha.fields[0].active);
    assert(beta.manager.automatic.loose && !PendingRestart(mods));
    FreezeArchiveChoices(mods);
    unsigned priority = 10;
    assert(AllowArchive(a, priority) && priority == 10);
    std::wstring error;
    assert(SaveOrder(mods, {1,0}, false, error));
    assert(Manage(mods, 0, 0, 0, error) && PendingRestart(mods));
    assert(AllowArchive(a, priority)); // input cannot change the running scan
    assert(!fs::exists(owned) && ReadConfig(a) == "vanilla");
    DiscoveryReport report;
    auto fresh = ScanPackages(report);
    FreezeArchiveChoices(fresh);
    assert(!AllowArchive(a, priority) && AllowArchive(b, priority));
    assert(AllowArchive(paks / "Alpha_P.pak", priority));
    assert(Manage(mods, 0, 0, 1, error));
    fresh = ScanPackages(report);
    FreezeArchiveChoices(fresh);
    unsigned first = 10, second = 10;
    assert(AllowArchive(b, first) && AllowArchive(a, second) && first < second);

    const auto copy=loose/"Backup/Beta.pak";
    Trio(copy.parent_path(),"Beta",4);
    DiscoveryReport copies;
    auto grouped=ScanPackages(copies);
    auto& original=Find(grouped,L"loose.beta");
    assert(copies.duplicates.empty() && original.manager.automatic.copies.size()==1);
    FreezeArchiveChoices(grouped);
    unsigned p=10, q=10;
    assert(AllowArchive(b,p) && AllowArchive(copy,q) && p==q);
    auto& enabled=original.fields[original.manager.first];
    enabled.active=enabled.saved=0;
    FreezeArchiveChoices(grouped);
    assert(!AllowArchive(b,p) && !AllowArchive(copy,q));
    Put(copy.parent_path()/"Beta.ucas","changed");
    assert(!SaveManagement(original,original));
    DiscoveryReport conflict;
    ScanPackages(conflict);
    assert(conflict.duplicates==std::vector<std::wstring>{L"loose.beta"});
    fs::remove_all(copy.parent_path());

    Put(local / "Plain.pak", "local");
    Put(local / "Unpacked/End/Content/Paks/~mods/Camera Fix_P.pak", "nested");
    Put(local / "Unpacked/Optional/Other.pak", "unselected");
    Put(local / "Hidden/reFramework.json", "{");
    Put(local / "Hidden/Owned.pak", "hidden");
    Put(local / "Partial.pak", "bad");
    Put(local / "Partial.ucas", "missing toc");
    Put(local / "Plugin/Plugin.uplugin", "{}");
    Put(local / "Plugin/Owned.pak", "not a loose pack");
    Put(local / "Readme.txt", "instructions");
    auto set = external / "Mods/Collection";
    Trio(set, "Delta", 8);
    Put(set / "Other.pak", "other");
    Put(set / "Notes.txt", "notes");
    Put(set / "reFramework.state.json", R"({"id":"auto.delta","@enabled":true})");
    Put(bin / "reFramework.library.txt", external.u8string());
    mods = DiscoverMods();
    assert(mods.size() == 7 && Find(mods,L"@pak/Partial").readOnly);
    assert(std::count_if(mods.begin(), mods.end(), [](const auto& m) {
        return m.name == L"Camera Fix" && m.icon == L"camera" && m.Managed();
    }) == 1);
    auto& delta = Find(mods,L"auto.delta");
    assert(!delta.readOnly && delta.fields[0].saved && Find(mods,L"auto.plain").fields[0].saved);
    unsigned started{};
    MountInstalledArchives(mods,[&](const fs::path& path,unsigned priority,uint64_t container) {
        assert(priority>=3 && container==(path.filename()=="Delta.pak" ? 8 : 0));
        ++started;
        return true;
    });
    assert(Find(mods,L"auto.plain").icon.empty());
    assert(started==4 && Find(mods,L"auto.plain").fields[0].active && !fs::exists(owned));
    MountInstalledArchives(mods,[](const fs::path&,unsigned,uint64_t) { assert(false); return false; });
    // Keep the external-only deployment assertions below and verify an
    // explicit Off wins over the new local default.
    for (const auto& row : mods) if (fs::path(row.manager.automatic.root)==local || row.id==L"auto.other") {
        auto off=row;
        off.fields[0].saved=0;
        assert(SaveManagement(row,off));
    }
    auto change = delta;
    change.fields[0].saved = 1;
    assert(SaveManagement(delta, change));
    assert(!fs::exists(set / "reFramework.json") && !fs::exists(set / "Packages"));
    mods = DiscoverMods();
    assert(!Find(mods,L"auto.plain").fields[0].saved);
    assert(CheckArchives(bin, mods, error) && ApplyArchives(bin, mods));
    size_t files = 0;
    for (auto& entry : fs::directory_iterator(owned)) {
        if (entry.path().filename() == "deployment.txt") continue;
        ++files;
        assert(entry.path().filename().wstring().find(L"auto.delta") != std::wstring::npos);
    }
    assert(files == 3 && ReadConfig(set / "Delta.ucas") == "data");
    assert(ReadConfig(a) == "vanilla" && ReadConfig(b) == "archive");
    auto book = ReadLibraries(bin);
    assert(StageProfile(book, L"Testing", error, Ready) && FinishLibraries(false));
    assert(Library(bin).empty() && fs::is_empty(owned) == false);
    assert(ReadConfig(owned / "deployment.txt").find("auto.delta") == std::string::npos);
    fresh = ScanPackages(report);
    assert(!Find(fresh,L"loose.alpha_p").fields[0].saved);
    book = ReadLibraries(bin);
    assert(StageProfile(book, L"Default", error, Ready) && FinishLibraries(false));
    assert(ReadConfig(owned / "deployment.txt").find("auto.delta") != std::string::npos);
    mods = DiscoverMods();
    auto& other = Find(mods,L"auto.other");
    Put(set / "Other.pak", "changed on disk");
    assert(!SaveManagement(other, other));
    Put(local / "Other.pak", "conflicting name");
    mods = DiscoverMods();
    assert(CurrentDiscovery().duplicates == std::vector<std::wstring>{L"auto.other"});
    auto receipt = loose / "vortex.deployment.test.json";
    Put(receipt, R"({"files":[{"relPath":"Battle\\Beta.utoc"}]})");
    assert(!SaveManagement(Find(mods,L"loose.beta"), Find(mods,L"loose.beta")));
    mods = DiscoverMods();
    assert(Find(mods,L"@pak/Beta").readOnly && Find(mods,L"@pak/Beta").fields.front().choices[0] == L"Vortex");
    Put(set / "Delta.utoc", "broken");
    assert(!CheckArchives(bin, mods, error));
    std::puts("Automatic PAK and IoStore discovery, startup choices, order, profile transitions, and ownership passed");
}
}
int main() { Run(); }
