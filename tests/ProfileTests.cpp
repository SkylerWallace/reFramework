#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include "Libraries.h"
#include "Management.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;

bool Ready() { return true; }
void Put(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    assert(WriteConfig(path, text));
}

Mod LoadMod() {
    auto list = DiscoverMods();
    assert(list.size() == 1);
    return list.front();
}

void Run() {
    const auto bin = GameBin();
    const auto end = bin.parent_path().parent_path();
    const auto local = bin / L"reFramework/Mods/Palette";
    const auto library = end.parent_path().parent_path() / "Wardrobe";
    const auto deployed = end / "Content/Paks/~reFramework/rf_10000_palette_P.pak";
    fs::create_directories(library / "Mods");
    fs::create_directories(end / "Content/Paks");
    Put(bin / "reFramework.library.txt", library.u8string());
    Put(local / "reFramework.json", R"({"schema":2,"id":"palette","name":"Palette","description":"Profiles",
        "settings":[{"id":"hint","type":"toggle","default":false,"label":"Hints","help":"Display hints."}],
        "management":{"type":"archive","variants":["blue","gold"]}})");
    Put(local / "Packages/blue/demo.pak", "blue");
    Put(local / "Packages/gold/demo.pak", "gold");
    const auto seed = local / "values.json";
    const auto legacy = local / "reFramework.state.json";
    Put(seed, R"({"hint":true,"foreign":3})");
    const std::string state = R"({"id":"palette","@enabled":true,"@order":11,"@variant":"gold"})";
    Put(legacy, state);

    auto book = ReadLibraries(bin);
    assert(book.valid && book.profiles.current == L"Default" && Library(bin) == library);
    const auto home = book.profiles.home;
    assert(home != ReadProfiles(bin.parent_path()).home);
    const Favorites favorites{L"palette", L"@plugin/\u661f"};
    assert(ReadFavorites().empty() && SaveFavorites({}, favorites));
    assert(ReadFavorites() == favorites && !SaveFavorites({}, {}));
    assert(SaveFavorites(favorites, {}) && ReadFavorites().empty());
    Put(home / "favorites.json", "broken");
    assert(ReadFavorites().empty() && !SaveFavorites({}, favorites));
    assert(ReadConfig(home / "favorites.json") == "broken");
    Put(home / "favorites.json", "[]");
    assert(SaveFavorites({}, favorites));
    const auto global = ValuesFile(bin, L"palette", false);
    wchar_t appdata[MAX_PATH]{};
    assert(GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH));
    assert(global == fs::path(appdata) / "reFramework/FF7Rebirth/Settings/mod-palette/values.json");
    auto mod = LoadMod();
    assert(mod.fields[0].saved && mod.fields[1].saved && mod.fields[2].saved == 11 && mod.fields[3].saved == 1);
    assert(Commit(mod, 0, 0) && ReadConfig(global).find("\"foreign\":3") != std::string::npos);
    assert(ReadConfig(seed) == R"({"hint":true,"foreign":3})");
    auto updated = mod;
    updated.fields[2].saved = 14;
    assert(SaveManagement(mod, updated) && ReadConfig(legacy) == state);
    assert(LoadMod().fields[2].saved == 14);
    assert(ApplyArchives(bin, DiscoverMods()) && ReadConfig(deployed) == "gold");

    const auto profiles = ProfilesFolder(book.profiles, true);
    assert(profiles.native().find(L'/') == std::wstring::npos);
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    IShellItem* start{};
    assert(SUCCEEDED(SHCreateItemFromParsingName(profiles.c_str(), nullptr, IID_PPV_ARGS(&start))));
    start->Release();
    CoUninitialize();
    fs::create_directory(profiles / "Party Fix");
    std::wstring error;
    LibraryPage page;
    Registry pages;
    page.Insert(pages);
    auto row = pages.front().fields.front();
    assert(row.label == L"Loadout Profile" && row.choices.at(2) == L"Party Fix");
    assert(page.Propose(row, 2, error) && page.profile == L"Party Fix" && !ReadLibraries(bin).Pending());
    for (auto bad : {L"..", L"../x", L"CON", L"Missing", L"party fix", L"Test."})
        assert(!StageProfile(book, bad, error, Ready));
    assert(!StageProfile(book, L"Party Fix", error, [] { return false; }));
    assert(!ReadLibraries(bin).Pending());
    auto stale = book;
    assert(StageProfile(book, L"Party Fix", error, Ready) && ReadLibraries(bin).Pending());
    assert(!StageLibraries(book, {}, error, Ready) && !StageProfile(stale, L"Testing", error, Ready));
    pages.clear();
    page.Insert(pages);
    assert(PendingRestart(pages) && !page.Propose(pages.front().fields[1], 0, error));
    assert(StageProfile(book, L"Default", error, Ready) && !ReadLibraries(bin).Pending());
    assert(StageProfile(book, L"Party Fix", error, Ready));
    assert(LoadMod().fields[1].saved && Library(bin) == library);
    // A failed selector write after archive retirement must restore the deployment.
    auto selector = home / "profile.txt";
    assert(SetFileAttributesW(selector.c_str(), FILE_ATTRIBUTE_READONLY));
    assert(!FinishLibraries(false) && ReadConfig(deployed) == "gold" && ReadProfiles(bin).current == L"Default");
    assert(SetFileAttributesW(selector.c_str(), FILE_ATTRIBUTE_NORMAL));
    assert(FinishLibraries(false) && !fs::exists(deployed) && Library(bin).empty());
    assert(ReadFavorites() == favorites);
    assert(!SaveManagement(updated, mod));
    auto fresh = LoadMod();
    assert(!fresh.fields[0].saved && !fresh.fields[1].saved && fresh.fields[2].saved == 5 && !fresh.fields[3].saved);
    auto blue = fresh;
    blue.fields[1].saved = 1;
    blue.fields[2].saved = 2;
    assert(SaveManagement(fresh, blue) && ApplyArchives(bin, DiscoverMods()) && ReadConfig(deployed) == "blue");
    const auto overrideFile = profiles / "Party Fix/Settings/mod-palette/values.json";
    Put(overrideFile, ReadConfig(global));
    assert(!Commit(fresh, 0, 1));
    fresh = LoadMod();
    assert(Commit(fresh, 0, 1) && LoadMod().fields[0].saved && ReadConfig(overrideFile) != ReadConfig(global));
    book = ReadLibraries(bin);
    assert(StageProfile(book, L"Default", error, Ready) && FinishLibraries(false));
    assert(ReadConfig(deployed) == "gold" && Library(bin) == library);
    assert(!LoadMod().fields[0].saved && LoadMod().fields[2].saved == 14);
    book = ReadLibraries(bin);
    assert(StageProfile(book, L"Party Fix", error, Ready) && FinishLibraries(false));
    assert(ReadConfig(deployed) == "blue" && LoadMod().fields[0].saved && LoadMod().fields[2].saved == 2);
    Put(selector, "Default\n..");
    assert(!ReadLibraries(bin).valid && !FinishLibraries(true) && ReadConfig(deployed) == "blue");

    Put(bin / "reFramework.portable", "portable");
    auto portable = ReadProfiles(bin);
    assert(ReadFavorites().empty() && SaveFavorites({}, {L"portable"}));
    assert(ReadFavorites() == Favorites{L"portable"});
    assert(portable.home == bin / L"reFramework/Data" && portable.current == L"Default");
    const auto portableValues = ValuesFile(bin, L"palette", true);
    assert(portableValues == portable.home / "Settings/mod-palette/values.json");
    Put(portableValues, R"({"hint":true})");
    assert(ReadConfig(global) != ReadConfig(portableValues));
    assert(StateFile(bin, local, L"palette", true) != StateFile(bin, library / L"Mods/Palette", L"palette", true));
}
}

int main() {
    Run();
    std::puts("Local AppData, legacy seeds, portable isolation, profiles, overrides, archive switch, and rollback passed");
}
