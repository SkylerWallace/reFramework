#include "AutoArchives.h"
#include "Libraries.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
Mod& Find(Registry& mods, const wchar_t* id) {
    for (auto& mod : mods) if (mod.id == id) return mod;
    throw std::runtime_error("expected manifest");
}

void Put(const fs::path& file, const std::string& bytes) {
    fs::create_directories(file.parent_path());
    assert(WriteConfig(file, bytes));
}

void CheckSettings(const fs::path& examples) {
    auto bin = GameBin();
    auto root = bin / "reFramework/Mods";
    fs::create_directories(root);
    auto camera = root / "QuickCamera";
    auto library = bin.parent_path().parent_path().parent_path().parent_path() / "Library";
    auto hud = library / "Mods/QuickHUD";
    fs::create_directories(hud.parent_path());
    fs::copy(examples / "QuickCamera", camera, fs::copy_options::recursive);
    fs::copy(examples / "QuickHUD", hud, fs::copy_options::recursive);
    Put(bin / "reFramework.library.txt", library.u8string());
    const auto seed = ReadConfig(hud / "HUD.json");
    auto mods = DiscoverMods();
    auto& page = Find(mods, L"example.quickcamera");
    assert(page.name == L"Quick Camera" && page.icon == L"camera" && !page.description.empty());
    assert(page.fields.size() == 3 && page.fields[0].label == L"Show Guide" && !page.fields[0].help.empty());
    assert(page.fields[0].type == Control::Toggle && page.fields[0].saved == 1);
    assert(page.fields[1].type == Control::Slider && page.fields[1].saved == 6);
    assert(page.fields[2].type == Control::Dropdown && page.fields[2].saved == 1);
    auto ini = camera / "Camera.ini";
    assert(Commit(page, 0, 0) && page.fields[0].Pending());
    assert(ReadConfig(ini).find("Guide=0 ; show framing guides") != std::string::npos);
    assert(RestoreAllDefaults(page) && ReadConfig(ini).find("zoom=5") != std::string::npos);
    assert(ReadConfig(ini).find("Keep=unchanged") != std::string::npos);
    auto& json = Find(mods, L"example.quickhud");
    assert(json.live && json.restart && json.fields[0].saved == 0 && json.fields[1].saved == 1);
    assert(Commit(json, 0, 1) && !json.fields[0].Pending());
    assert(RestoreAllDefaults(json));
    auto saved = ReadConfig(library / "Settings/mod-example.quickhud/HUD.json");
    assert(saved.find("\"hints\":true") != std::string::npos && saved.find("\"accent\":\"Blue\"") != std::string::npos);
    assert(saved.find("\"scale\":2") != std::string::npos && ReadConfig(hud / "HUD.json") == seed);
    const auto manifest = camera / "reFramework.json";
    auto text = ReadConfig(manifest);
    text.replace(text.find("\"Guide\""), 7, "\"OtherKey\"");
    Put(manifest, text);
    auto original = ReadConfig(ini);
    assert(!Commit(page, 0, 0) && original == ReadConfig(ini));
    Put(manifest, R"({"id":"short","settings":[{"id":"showHints","default":false}]})");
    mods = DiscoverMods();
    auto& simple = Find(mods, L"short");
    assert(simple.name == L"Short" && Commit(simple, 0, 1));
    assert(!fs::exists(camera / "values.json") && ReadConfig(simple.valuesPath).find("true") != std::string::npos);
    const char* invalid[] = {
        R"("config":{"file":"../bad.json"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"reFramework.json"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"x.ini"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"x.ini","section":"A"},"settings":[{"id":"x","default":true},{"id":"X","default":true}])",
        R"("config":{"file":"x.json"},"settings":[{"id":"x","default":true,"binding":{}}])",
        R"("settings":[{"id":"x","default":true,"key":"other"}])",
        R"("settings":[{"id":"x","default":1}])",
        R"("settings":[{"id":"x","default":true,"choices":["a","b"]}])",
        R"("settings":[{"id":"x","default":1,"min":0,"max":20}])",
        R"("settings":[{"id":"x","default":"a","choices":["b","c"]}])"
    };
    for (auto bad : invalid) {
        Put(manifest, std::string(R"({"id":"bad",)") + bad + "}");
        mods = DiscoverMods();
        assert(mods.size() == 1 && mods.front().id == L"example.quickhud");
    }
    assert(ReadConfig(ini) == original && ReadConfig(hud / "HUD.json") == seed);
}

void CheckMetadata(const fs::path& examples) {
    auto root = GameBin().parent_path().parent_path() / "Content/Paks/~mods";
    auto file = root / "TravelOutfit_P.reFramework.json";
    Put(root / "TravelOutfit_P.pak", "original");
    Put(root / "Other.pak", "other");
    Put(file, ReadConfig(examples / "ArchiveMetadata" / file.filename()));
    BeginLooseDiscovery();
    auto mods = DiscoverMods();
    auto& mod = Find(mods, L"loose.traveloutfit_p");
    assert(mod.DisplayName() == L"Travel Outfit" && mod.menuName.empty());
    assert(mod.name == L"Travel Outfit" && mod.icon == L"outfits" && mod.author == L"Example");
    assert(mod.version == L"1.2" && mod.description == L"A travel outfit for the party.");
    assert(Find(mods, L"loose.other").name == L"Other");
    auto next = mod;
    next.fields[0].saved = 0;
    assert(SaveManagement(mod, next));
    for (auto bad : {"{", R"({"name":"spoof","id":"spoof"})", R"({"name":"spoof","author":"<tag>"})",
                     R"({"management":{"type":"native"}})", R"({"config":{"file":"bad.ini"}})"}) {
        Put(file, bad);
        auto again = DiscoverMods();
        auto& item = Find(again, L"loose.traveloutfit_p");
        assert(item.DisplayName() == L"Travel Outfit" && item.fileStem == L"TravelOutfit_P");
        assert(item.name == L"TravelOutfit" && item.author.empty() && item.Managed() && !item.fields[0].saved);
    }
    Put(file, R"({"name":"New name"})");
    mods = DiscoverMods();
    auto& renamed = Find(mods, L"loose.traveloutfit_p");
    assert(renamed.name == L"New name" && !renamed.fields[0].saved && renamed.icon == L"outfits");
    assert(ReadConfig(root / "TravelOutfit_P.pak") == "original");
}
}

int main(int argc, char** argv) {
    assert(argc == 2);
    CheckSettings(argv[1]);
    CheckMetadata(argv[1]);
    std::puts("Compact manifests, bindings, persistence, isolation, and archive metadata passed");
}
