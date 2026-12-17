// One disposable installation. Simulate the companion's exit transaction
// without starting a real game, requiring a shell, or opening a dialog.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../sdk/reFramework.h"
#include "Libraries.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;

void Put(const fs::path& file, const std::string& value) {
    fs::create_directories(file.parent_path());
    std::ofstream output(file, std::ios::binary);
    output << value;
    output.close();
    assert(output);
}

bool Ready() { return true; }

Mod& Lookup(Registry& mods, const wchar_t* id) {
    for (auto& m : mods) if (m.id == id) return m;
    std::abort();
}

void CheckMixedPlan(const fs::path& bin) {
    const auto root = bin / "reFramework/Mods";
    Put(root / "Provider/reFramework.json",
        R"({"id":"dep","name":"Provider","version":"2","description":"Test","management":{"type":"native"}})");
    Put(root / "Client/reFramework.json",
        R"({"id":"client","name":"Client","description":"Test","management":{"type":"native","requires":["dep"],"versions":{"DEP":"1"}}})");
    Put(root / "Invalid/reFramework.json",
        R"({"id":"bad","name":"Bad","description":"Test","management":{"type":"native","versions":{"missing":"1"}}})");
    Put(root / "Broken/reFramework.json", "{");
    for (auto folder : {"One","Two"})
        Put(root / folder / "reFramework.json",
            R"({"id":"twice","name":"Copy","description":"Test","management":{"type":"native"}})");
    auto mods = DiscoverMods();
    assert(mods.size() == 2 && CurrentDiscovery().skipped.size() == 2);
    assert(CurrentDiscovery().duplicates == std::vector<std::wstring>{L"twice"});
    auto& client = Lookup(mods,L"client");
    auto& provider = Lookup(mods,L"dep");
    provider.fields[0].saved = 1;
    std::wstring reason;
    assert(!Manage(mods, int(&client - mods.data()), 0, 1, reason));
    assert(reason.find(L"Requires dep 1 (found 2)") != reason.npos);
    assert(!fs::exists(root / "Client/reFramework.state.json"));
    client.fields[0].saved = 1;
    provider.fields[0].active = 1;
    Describe(mods);
    assert(client.fields[0].blocked && !PendingRestart(mods));
    // A real pending change must still prompt even with another mod blocked.
    ++provider.fields[1].saved;
    assert(PendingRestart(mods));
    --provider.fields[1].saved;
    auto page = mods;
    AddCompatibilityPage(page, bin);
    assert(page.front().id == L"@compatibility");
    const auto& rows = page.front().fields;
    assert(rows.size() == 8 && rows[4].label == L"Duplicate mod ID");
    assert(rows.back().label == L"Client" && rows.back().choices.front() == L"Blocked");
    provider.version.clear();
    assert(Resolve(mods).order.size() == 1);
    provider.version = L"1";
    Describe(mods);
    assert(!client.fields[0].blocked && PendingRestart(mods));
    assert(Resolve(mods).order.size() == 2 && Resolve(mods).order.front() == size_t(&provider - mods.data()));
    provider.manager.conflicts = {L"client"};
    assert(Resolve(mods).order.empty());
    fs::rename(root, bin / "SavedFixtures");
    assert(DiscoverMods().empty() && CurrentDiscovery().duplicates.empty() && CurrentDiscovery().skipped.empty());
}

void LiveSwitch(const fs::path& examples, const fs::path& root) {
    auto dir = root / "Live";
    auto pulse = dir / "Mods/Pulse";
    fs::create_directories(pulse);
    auto manual = ReadConfig(examples / "Pulse/reFramework.json");
    manual.insert(manual.find(R"("hot")"), R"("autoStart":false,)");
    Put(pulse / "reFramework.json",manual);
    auto dll = pulse / "reFrameworkPlugin.dll";
    fs::copy_file("reFrameworkPlugin.dll", dll);
    fs::copy(examples / "Compass", dir / "Mods/Compass", fs::copy_options::recursive);
    auto state = StateFile(GameBin(), pulse, L"example.pulse", true);
    auto bin = GameBin();
    LibraryPage page;
    auto pages = DiscoverMods();
    page.Insert(pages);
    std::wstring error;
    page.draft.entries.push_back({dir});
    Put(dir / "Mods/Broken/reFramework.json", "{");
    assert(page.Save(pages, error) && !page.saved.Pending() && !PendingRestart(pages));
    assert(CurrentDiscovery().skipped == std::vector<std::wstring>{L"Broken"});
    assert(!GetModuleHandleW(dll.c_str()) && !fs::exists(state));
    auto& plugin = Lookup(pages, L"example.pulse");
    assert(!plugin.fields[1].active && !plugin.fields[1].saved);
    assert(Manage(pages, static_cast<int>(&plugin - pages.data()), 1, 1, error));
    assert(plugin.fields[1].active && GetModuleHandleW(dll.c_str()));
    // A startup-only dependent pending disable must keep its provider.
    Mod client = plugin;
    client.id = L"test.liveclient";
    client.manager.hot = false;
    client.manager.requiresIds = {plugin.id};
    client.fields[client.manager.first].saved = 0;
    assert(!CanRemoveLive({plugin, client}, {client}));
    client.fields[client.manager.first].active = 0;
    assert(CanRemoveLive({plugin, client}, {client}));
    const auto original = Digest(state);
    auto api = RF_GetAPI(RF_V1);
    RF_Value value{};
    for (int i = 0; i < 2; ++i) {
        assert(api->read(L"example.pulse", L"trace", &value));
        page.draft.enabled = false;
        assert(page.Save(pages, error) && !PendingRestart(pages));
        assert(!api->read(L"example.pulse", L"trace", &value) && Digest(state) == original);
        page.draft.enabled = true;
        assert(page.Save(pages, error) && !PendingRestart(pages));
        assert(Lookup(pages, L"example.pulse").fields[1].active);
    }
    // Simulate a failed pointer replacement after RF_Stop. Pulse refuses
    // a second start without a matching stop, so rollback is observable.
    Registry empty;
    assert(!SwitchLive(pages, empty, [] { return false; }, error));
    assert(api->read(L"example.pulse", L"trace", &value) && Digest(state) == original);
    page.draft = {};
    assert(page.Save(pages, error) && !page.saved.Pending());
    auto cold = dir / "Mods/Startup";
    Put(cold / "reFramework.json", R"({"id":"test.cold","name":"Startup","description":"Test","management":{"type":"native"}})");
    Put(dir / "Settings/mod-test.cold/reFramework.state.json", R"({"id":"test.cold","@enabled":true})");
    page.draft.entries.push_back({dir});
    assert(page.Save(pages, error) && PendingRestart(pages));
    assert(Lookup(pages, L"example.pulse").fields[1].active);
    auto& startup = Lookup(pages, L"test.cold").fields[0];
    assert(startup.saved && !startup.active && startup.Pending());
    auto again = DiscoverMods();
    assert(Lookup(again, L"test.cold").fields[0].Pending());
    page.draft = {};
    assert(page.Save(pages, error) && !PendingRestart(pages));
    Put(state, R"({"id":"example.pulse","@enabled":true,"sha256":"bad"})");
    page.draft.entries.push_back({dir});
    assert(!page.Save(pages, error) && ActiveLibraries(bin).empty());
    assert(CurrentDiscovery().skipped.empty());
    assert(!api->read(L"example.pulse", L"trace", &value));
    std::puts("Verified live directory discovery, explicit activation, safe stop, rollback, and mixed restart state");
}

void SwitchArchives(const fs::path& first, const fs::path& second) {
    const auto bin = GameBin();
    auto paks = bin.parent_path().parent_path() / "Content/Paks";
    fs::create_directories(paks);
    auto target = paks / "~reFramework/rf_10000_test.assets_P.pak";
    auto archive = first / "Mods/Assets";
    Put(archive / "reFramework.json",
        R"({"id":"test.assets","name":"Assets","description":"Test","management":{"type":"archive"}})");
    Put(archive / "Packages/Test.pak", "sample");
    Put(first / "Mods/vortex.deployment.assets.json",
        R"({"files":[{"relPath":"Assets\\reFramework.json"},{"relPath":"Assets\\Packages\\Test.pak"}]})");
    Put(first / "Settings/mod-test.assets/reFramework.state.json",
        R"({"id":"test.assets","@enabled":true})");
    auto book = ReadLibraries(bin);
    std::wstring error;
    Loadout one{true, {{first}}}, two{true, {{second}}};
    assert(StageLibraries(book, one, error, Ready));
    assert(!fs::exists(target) && FinishLibraries(false) && fs::exists(target));
    fs::rename(archive, first / "Hidden");
    book = ReadLibraries(bin);
    assert(!StageLibraries(book, two, error, Ready) && fs::exists(target));
    fs::rename(first / "Hidden", archive);
    assert(StageLibraries(book, two, error, Ready));
    Put(target.parent_path() / "foreign.txt", "untouched");
    assert(!FinishLibraries(false) && fs::exists(target) && Library(bin) == first);
    fs::rename(target.parent_path() / "foreign.txt", bin / "untouched.txt");
    assert(FinishLibraries(false) && !fs::exists(target) && Library(bin) == second);
    assert(fs::exists(archive / "Packages/Test.pak"));
    assert(StageLibraries(book = ReadLibraries(bin), one, error, Ready) && FinishLibraries(false));
    assert(fs::exists(target));
    // Failed pointer promotion rolls back a completed deployment.
    auto mods = DiscoverMods();
    Lookup(mods, L"test.assets").fields[0].saved = 0;
    assert(!ApplyArchives(bin, mods, [] { return false; }) && fs::exists(target));
}
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    const auto bin = GameBin();
    auto root = bin.parent_path().parent_path().parent_path().parent_path();
    auto first = root / L"First \u2605";
    auto second = root / "Second";
    auto file = LibraryFile(ReadProfiles(bin), false);
    fs::create_directory(first);
    fs::create_directory(second);
    fs::create_directories(bin.parent_path().parent_path() / "Content/Paks");
    CheckMixedPlan(bin);
    LibraryPage page;
    Registry menu;
    page.Insert(menu);
    assert(menu.size() == 1 && menu[0].framework && menu[0].fields.size() == 3 && !PendingRestart(menu));
    assert(menu[0].fields.back().label==L"Create Bug Report");
    auto saved = ReadLibraries(bin);
    std::wstring error;
    Loadout both{true, {{first}, {second}}};
    assert(!StageLibraries(saved, both, error, [] { return false; }) && !fs::exists(file));
    assert(StageLibraries(saved, both, error, Ready));
    assert(fs::is_directory(first / "Mods") && fs::is_directory(second / "Settings"));
    assert(ActiveLibraries(bin).empty() && ReadLibraries(bin).Pending());
    assert(FinishLibraries(false) && ActiveLibraries(bin).size() == 2);
    saved = ReadLibraries(bin);
    assert(!StageLibraries(saved, {true, {{first}, {first / "Mods"}}}, error, Ready));
    assert(!StageLibraries(saved, {true, {{first}, {first}}}, error, Ready));
    assert(!StageLibraries(saved, {true, {{bin}}}, error, Ready));
    const auto examples = fs::path(argv[1]);
    fs::copy(examples / "Beacon", first / "Mods/Beacon", fs::copy_options::recursive);
    fs::copy(examples / "Compass", second / "Mods/Compass", fs::copy_options::recursive);
    auto local = bin / "reFramework/Mods/Local";
    fs::create_directories(local);
    fs::copy_file(examples / "SampleMod/settings.json", local / "settings.json");
    auto mods = DiscoverMods();
    assert(mods.size() == 3);
    auto receipt = first / "Mods/vortex.deployment.json";
    Put(receipt, R"({"files":[{"relPath":"Beacon\\reFramework.json"},{"relPath":"Beacon\\Beacon.ini"}]})");
    auto ini = first / "Mods/Beacon/Beacon.ini";
    auto hash = Digest(ini);
    mods = DiscoverMods();
    auto& beacon = Lookup(mods, L"example.beacon");
    assert(!beacon.readOnly && Commit(beacon, 0, 0) && Digest(ini) == hash);
    assert(fs::exists(first / "Settings/mod-example.beacon/Beacon.ini"));
    Put(first / "Settings/vortex.deployment.json", R"({"files":[{"relPath":"mod-example.beacon\\Beacon.ini"}]})");
    assert(!Commit(beacon, 0, 1));
    Put(first / "Settings/vortex.deployment.json", R"({"files":[]})");
    menu.clear();
    page.Insert(menu);
    assert(menu.front().fields.size() == 6);
    assert(menu.front().fields[1].label == L"Enable External Mods");
    assert(menu.front().fields[2].label == L"Add External Mod Directory");
    assert(page.Propose(menu.front().fields[1], 0, error) && !page.draft.enabled);
    assert(StageLibraries(saved, page.draft, error, Ready) && DiscoverMods().size() == 3);
    assert(FinishLibraries(false) && DiscoverMods().size() == 1);
    assert(ReadLibraries(bin).current.entries.size() == 2);
    assert(StageLibraries(saved = ReadLibraries(bin), both, error, Ready) && FinishLibraries(false));
    assert(page.Propose(menu.front().fields[3], 1, error) && !page.draft.entries[0].enabled);
    assert(page.Propose(menu.front().fields[3], 4, error) && page.draft.entries.size() == 1);
    assert(page.Propose(menu.front().fields[4], 2, error) && !page.draft.entries[0].enabled);
    assert(StageLibraries(saved = ReadLibraries(bin), page.draft, error, Ready));
    assert(FinishLibraries(false) && DiscoverMods().size() == 2 && Library(bin) == second);
    fs::copy(examples / "Beacon", second / "Mods/Beacon", fs::copy_options::recursive);
    assert(!StageLibraries(saved = ReadLibraries(bin), both, error, Ready) && error.find(L"Duplicate") == 0);
    mods = DiscoverMods();
    assert(Lookup(mods, L"example.beacon").fields[0].saved);
    Loadout one{true, {{first}, {second, false}}};
    assert(StageLibraries(saved, one, error, Ready) && FinishLibraries(false));
    mods = DiscoverMods();
    assert(!Lookup(mods, L"example.beacon").fields[0].saved);
    auto missing = root / "Offline";
    fs::rename(first, missing);
    assert(DiscoverMods().size() == 1);
    fs::rename(missing, first);
    auto dependent = local.parent_path() / "Client";
    Put(dependent / "reFramework.json",
        R"({"id":"test.client","name":"Client","description":"Test","management":{"type":"native","requires":["test.provider"]}})");
    Put(dependent / "reFramework.state.json", R"({"id":"test.client","@enabled":true})");
    Put(first / "Mods/Provider/reFramework.json",
        R"({"id":"test.provider","name":"Provider","description":"Test","management":{"type":"native"}})");
    Put(first / "Settings/mod-test.provider/reFramework.state.json", R"({"id":"test.provider","@enabled":true})");
    assert(!StageLibraries(saved = ReadLibraries(bin), {}, error, Ready) && error.find(L"Requires") != error.npos);
    Put(dependent / "reFramework.state.json", R"({"id":"test.client","@enabled":false})");
    assert(StageLibraries(saved, {}, error, Ready));
    assert(StageLibraries(saved, one, error, Ready) && !ReadLibraries(bin).Pending());
    assert(StageLibraries(saved, {}, error, Ready) && FinishLibraries(false));
    assert(ActiveLibraries(bin).empty() && Digest(ini) == hash);
    LiveSwitch(examples, root);
    SwitchArchives(first, second);
    Put(file, "RF2\non\n+..\\invalid\n");
    assert(!ReadLibraries(bin).valid && !StageLibraries(saved, both, error, Ready));
    std::puts("Verified multiple roots, swaps, duplicate and dependency guards, Vortex, archive exit, and rollback");
}
