#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Profiles.h"
#include "Management.h"
#include "ModBrowser.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
namespace {
using namespace settings::mcm;
namespace fs = std::filesystem;

void Order() {
    Registry mods(4);
    for (int i = 0; i < 4; ++i) {
        auto& m = mods[i];
        m.id = std::wstring(1, wchar_t('a' + i));
        m.manager.type = Package::Native;
        m.fields.resize(2);
        m.fields[0].saved = 1;
    }
    mods[0].manager.requiresIds = {L"d"};
    mods[2].fields[1].saved = 1;
    assert((Resolve(mods).order == std::vector<size_t>{1, 3, 0, 2}));
    OrderDraft draft;
    draft.Start(mods);
    draft.Pick(mods, 2);
    assert(!draft.Move(0) && draft.Move(3) && draft.Dirty());
    draft.Drop(true);
    assert(!draft.Dirty());
    draft.Pick(mods, 1);
    assert(!draft.Move(2) && !draft.later.empty());
    draft.Drop(false);
    mods[0].manager.phase = RF_PRE_MOUNT;
    assert(!Resolve(mods).errors[0].empty());
    mods[3].manager.phase = RF_PRE_MOUNT;
    assert(Resolve(mods).errors[0].empty());
    mods[3].manager.phase = mods[0].manager.phase = RF_GAME_READY;
    mods[0].manager.type = Package::Archive;
    assert(!Resolve(mods).errors[0].empty());
    mods[0].manager.type = Package::Native;
    mods[3].manager.requiresIds = {L"a"};
    assert((Resolve(mods).order == std::vector<size_t>{1, 2}));
    mods[3].manager.requiresIds = {L"missing"};
    assert((Resolve(mods).order == std::vector<size_t>{1, 2}));
    mods[2].manager.conflicts = {L"b"};
    assert(Resolve(mods).order.empty());
    mods[1].fields[0].saved = 0;
    assert((Resolve(mods).order == std::vector<size_t>{2}));
}

void PhaseGroups() {
    Registry mods(7);
    const uint32_t phases[]{RF_UI_READY, RF_GAME_READY, RF_PRE_MOUNT, RF_GAME_READY,
                            RF_POST_MOUNT, RF_GAME_READY, RF_UI_READY};
    for (size_t i = 0; i < mods.size(); ++i) {
        auto& m = mods[i];
        m.manager.type = Package::Native;
        m.manager.phase = phases[i];
        m.id = std::to_wstring(i);
        m.fields.resize(2);
        m.fields[0].active = m.fields[0].saved = 1;
    }
    mods[3].manager.type = Package::Archive;
    mods[5].manager.type = Package::Blueprint;
    mods[0].manager.requiresIds = {mods[5].id};
    OrderDraft draft;
    draft.Start(mods);
    assert((draft.rows == std::vector<size_t>{2,3,4,1,5,0,6}));
    assert(draft.LineCount() == 12);
    for (int i=0; i<7; ++i) assert(draft.Position(draft.Line(i)) == i);
    assert(draft.Number(4)==2 && draft.Number(5)==1);
    draft.Pick(mods,4);
    assert(!draft.Move(5) && draft.Move(3));
    draft.Drop(false);
    draft.Reset(mods);
    assert(!draft.Dirty());
    Describe(mods);
    assert(mods[5].manager.status == L"Game Ready  #2");
    assert(mods[0].manager.status == L"UI Ready  #1");
    auto wrong = draft.rows;
    std::swap(wrong[4],wrong[5]);
    std::wstring error;
    assert(!SaveOrder(mods,wrong,false,error) && error == L"Keep mods in their startup phase.");
}

void ArchiveTests(const fs::path& bin, const fs::path& source) {
    const auto end = bin.parent_path().parent_path();
    const auto packs = end / "Content/Paks";
    const auto palette = bin / "reFramework/Mods/Palette";
    const auto files = palette / "Packages";
    fs::create_directories(files / "dawn");
    fs::create_directories(files / "dusk");
    fs::create_directories(packs);
    fs::create_directories(end / "Mods");
    fs::copy_file(source / "Palette/reFramework.json", palette / "reFramework.json");
    auto mods = DiscoverMods();
    assert(mods.size() == 1 && mods[0].fields.size() == 3);
    auto& fields = mods[0].fields;
    fields[0].saved = 1;
    std::wstring error;
    assert(!CheckArchives(bin, mods, error));
    std::ofstream(files / "dawn/Dawn.pak") << "archive";
    std::ofstream(files / "dusk/Dusk.pak") << "alternate";
    std::ofstream(end / "Mods/dawn.pak") << "external";
    assert(!CheckArchives(bin, mods, error));
    fs::rename(end / "Mods/dawn.pak", end / "Mods/unrelated.pak");
    assert(ApplyArchives(bin, mods));
    ActiveArchives(mods, bin);
    assert(!PendingRestart(mods));
    fields[2].saved = 1;
    assert(PendingRestart(mods));
    std::string toc(64, '\0');
    toc.replace(0, 16, "-==--==--==--==-");
    toc[56] = 17;
    std::ofstream(files / "dusk/Dusk.utoc", std::ios::binary) << toc;
    assert(!CheckArchives(bin, mods, error));
    std::ofstream(files / "dusk/Dusk.ucas") << "data";
    std::ofstream(packs / "foreign.utoc", std::ios::binary) << toc;
    assert(!CheckArchives(bin, mods, error));
    toc[56] = 21;
    std::ofstream(packs / "foreign.utoc", std::ios::binary) << toc;
    assert(ApplyArchives(bin, mods));
    ActiveArchives(mods, bin);
    assert(!PendingRestart(mods));
    auto dir = packs / "~reFramework";
    auto output = dir / "rf_10000_example.palette_P.pak";
    assert(Digest(output) == Digest(files / "dusk/Dusk.pak"));
    mods.front().manager.preserveName = true;
    if (!CheckArchives(bin, mods, error)) std::fwprintf(stderr, L"Fixed name: %ls\n", error.c_str());
    assert(CheckArchives(bin, mods, error));
    assert(ApplyArchives(bin, mods));
    assert(fs::exists(dir / "Dusk.pak") && !fs::exists(output));
    mods.front().manager.preserveName = false;
    assert(ApplyArchives(bin, mods) && fs::exists(output));
    fields[0].saved = 0;
    std::ofstream(dir / "unknown.pak") << "unowned";
    assert(!ApplyArchives(bin, mods) && fs::exists(output));
    fs::rename(dir / "unknown.pak", packs / "unknown.pak");
    assert(ApplyArchives(bin, mods) && !fs::exists(output));
    // Persist the fixture's final Off choice before testing hot plugins.
    auto original = DiscoverMods();
    auto disabled = original.front();
    disabled.fields[0].saved = 0;
    assert(SaveManagement(original.front(), disabled));
}
}

static void Recovery(const fs::path& bin, const fs::path& source) {
    const auto mods = bin / "reFramework/Mods";
    const auto pulse = mods / "Pulse", broken = mods / "Broken";
    fs::create_directories(pulse);
    fs::create_directories(broken);
    fs::copy_file(source / "Pulse/reFramework.json", pulse / "reFramework.json");
    fs::copy_file("reFrameworkPlugin.dll", pulse / "reFrameworkPlugin.dll");
    const auto dll = broken / "reFrameworkPlugin.dll";
    fs::copy_file("FailedStart.dll", dll);
    std::ofstream(broken / "reFramework.json") <<
        R"({"id":"test.broken","name":"ZBroken","description":"Startup failure","management":{"type":"native","hot":true}})";
    const auto state = broken / "reFramework.state.json";
    const auto digest = Digest(dll);
    assert(!digest.empty());
    std::wofstream(state) << LR"({"id":"test.broken","@enabled":true,"@order":1,"sha256":")"
                         << digest << LR"("})";
    std::ofstream(pulse / "values.json") << R"({"trace":true})";
    std::ofstream(pulse / "reFramework.state.json") << R"({"id":"example.pulse","@order":17})";
    BootMods();
    auto pages = DiscoverMods();
    assert(pages.size() == 2 && pages[0].id == L"example.pulse");
    assert(pages[0].fields[0].saved && pages[0].fields[2].saved == 17);
    assert(pages[1].fields[0].saved && !pages[1].fields[0].active);
    assert(pages[1].FailedStartup() && !Pending(pages[1]));
    Browser filter;
    filter.plan = Resolve(pages);
    filter.mode = Browser::Conflicts;
    assert(filter.InFilter(pages[1],1));
    filter.mode = Browser::Restart;
    assert(!filter.InFilter(pages[1],1));
    auto module = GetModuleHandleW(dll.c_str());
    assert(module);
    auto calls = reinterpret_cast<int(*)()>(GetProcAddress(module,"Notifications"));
    assert(calls && calls() == 0);
    assert(Commit(pages[0], 0, 0));
    assert(calls() == 0);
    const auto good = Digest(state);
    fs::rename(state, broken / "original.json");
    std::ofstream(state) << "{";
    const auto corrupt = Digest(state);
    auto remaining = DiscoverMods();
    assert(remaining.size() == 1 && remaining[0].id == L"example.pulse");
    assert(!SaveManagement(pages[1], pages[1]) && Digest(state) == corrupt);
    fs::rename(state, broken / "damaged.json");
    fs::rename(broken / "original.json", state);
    assert(Digest(state) == good && DiscoverMods().size() == 2);
    std::puts("Failed startup listener cleanup and corrupt state recovery passed");
}

int main(int argc, char** argv) {
    const auto bin = fs::absolute(argv[0]).parent_path();
    if (argc == 3 && std::string(argv[2]) == "recovery") {
        Recovery(bin, argv[1]);
        return 0;
    }
    const auto pulse = bin / "reFramework/Mods/Pulse";
    const auto dll = pulse / "reFrameworkPlugin.dll";
    if (argc == 2) {
        Order();
        PhaseGroups();
        ArchiveTests(bin, argv[1]);
        fs::create_directories(pulse);
        // Exercise the manual, hash-pinned activation path here.
        std::ifstream sample(fs::path(argv[1]) / "Pulse/reFramework.json");
        std::string text((std::istreambuf_iterator<char>(sample)), {});
        text.insert(text.find(R"("hot")"), R"("autoStart":false,)");
        std::ofstream(pulse / "reFramework.json") << text;
        fs::copy_file("reFrameworkPlugin.dll", dll);
    }
    BootMods();
    BootMods();
    auto mods = DiscoverMods();
    assert(mods.size() == (argc == 2 ? 2u : 3u) && mods[1].id == L"example.pulse");
    auto& mod = mods[1];
    std::wstring why;
    if (argc == 2) {
        assert(!GetModuleHandleW(dll.c_str()));
        std::ofstream(pulse / "reFramework.state.json") << R"({"id":"example.pulse","@order":1})";
        assert(!Manage(mods, 1, 1, 1, why) && !GetModuleHandleW(dll.c_str()));
        std::ofstream(pulse / "reFramework.state.json") << R"({"id":"example.pulse","@order":5})";
        for (int enable : {1,0,1}) {
            assert(Manage(mods, 1, 1, enable, why));
            assert(mod.fields[1].active == enable && !PendingRestart(mods));
        }
        assert(GetModuleHandleW(dll.c_str()));
        assert(Commit(mod, 0, 1) && RestoreAllDefaults(mod));
        assert(!mod.fields[0].saved && mod.fields[1].saved);
        assert(Manage(mods, 1, 2, 19, why) && DiscoverMods()[1].fields[2].saved == 19);
        assert(Manage(mods, 1, 2, 7, why) && PendingRestart(DiscoverMods()));
        assert(Manage(mods, 1, 2, 5, why) && !PendingRestart(DiscoverMods()));
        assert(Manage(mods, 1, 2, 7, why));

        // A second independent module has the same basename. It uses
        // Pulse's API as its client and must stop before Pulse can stop.
        const auto client = pulse.parent_path() / "Second";
        fs::create_directory(client);
        fs::copy_file(dll, client / dll.filename());
        std::ofstream(client / "reFramework.json") <<
            R"({"id":"example.second","name":"Second","description":"Pulse client",)"
            R"("management":{"type":"native","autoStart":false,"hot":true,"requires":["example.pulse"]}})";
        auto pair = DiscoverMods();
        assert(pair.size() == 3 && Manage(pair, 2, 0, 1, why));
        auto second = GetModuleHandleW((client / dll.filename()).c_str());
        assert(second && second != GetModuleHandleW(dll.c_str()));
        assert(!SaveOrder(pair,{2,1},false,why));
        assert(!SaveOrder(pair,{1,1},false,why));
        // Force the second write to fail after the first one succeeds.
        assert(Manage(pair,2,1,17,why));
        const auto state = StateFile(bin, client, L"example.second", false);
        assert(SetFileAttributesW(state.c_str(), FILE_ATTRIBUTE_READONLY));
        assert(!SaveOrder(pair,{1,2},true,why));
        assert(SetFileAttributesW(state.c_str(), FILE_ATTRIBUTE_NORMAL));
        auto reverted = DiscoverMods();
        assert(reverted[1].fields[2].saved == 7 && reverted[2].fields[1].saved == 17);
        assert(SaveOrder(pair,{1,2},true,why) && DiscoverMods()[1].fields[2].saved == 5);
        assert(Manage(pair,1,2,7,why));
        assert(!Manage(pair, 1, 1, 0, why) && pair[1].fields[1].saved);
        assert(Manage(pair, 2, 0, 0, why));
        assert(Manage(pair, 2, 0, 1, why));
    } else {
        bool trusted = argc == 3;
        assert(mod.fields[1].saved && mod.fields[2].active == 7);
        assert(bool(GetModuleHandleW(dll.c_str())) == trusted && bool(mod.fields[1].active) == trusted);
        assert(bool(mods[2].fields[0].active) == trusted);
        if (!trusted) {
            assert(mod.FailedStartup() && mods[2].FailedStartup());
            assert(mods[2].manager.status.find(L"example.pulse") != std::wstring::npos);
        }
        if (!trusted) assert(mod.fields[1].help.find(L"Inactive") != std::wstring::npos);
    }
    std::puts("Manager, activation, archive isolation, and restart state passed");
}
