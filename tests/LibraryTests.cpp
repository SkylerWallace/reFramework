// Disposable install. This fixture never opens the player's installation.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Profiles.h"
#include "Layouts.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <cstdarg>
#include <fstream>

namespace settings {
void Trace(const char* message, ...) {
    va_list args;
    va_start(args, message);
    vfprintf(stderr, message, args);
    va_end(args);
    fputc('\n', stderr);
}
}

namespace {
using namespace settings::mcm;

Mod& Find(Registry& mods, const wchar_t* id) {
    for (auto& m : mods) if (m.id == id) return m;
    std::abort();
}

void Write(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    assert(out);
}

void ArchiveTest(const fs::path& examples, const fs::path& library, bool crossVolume) {
    auto bin = GameBin();
    auto packs = bin.parent_path().parent_path() / "Content/Paks";
    auto folder = library / "Mods/Palette";
    fs::create_directories(folder / "Packages/dawn");
    fs::create_directories(packs / "~mods");
    fs::copy_file(examples / "Palette/reFramework.json", folder / "reFramework.json");
    auto pak = folder / "Packages/dawn/Light.pak";
    Write(pak, "fixture");
    auto mods = DiscoverMods();
    auto& palette = Find(mods, L"example.palette");
    palette.fields[0].saved = 1;
    std::wstring why;
    auto manifest = packs / "~mods/vortex.deployment.ff7.json";
    auto other = packs / "~mods/Other_P.pak";
    Write(other, "unrelated");
    Write(manifest, R"({"files":[{"relPath":"Other_P.pak"},{"target":"AAA-Costume","relPath":"Light.pak"}]})");
    auto view = DiscoverMods();
    assert(Find(view, L"@pak/Other_P").fields.front().choices.front() == L"Vortex");
    assert(!CheckArchives(bin, mods, why) && why.find(L"Vortex") != why.npos);
    Write(manifest, "{");
    assert(!CheckArchives(bin, mods, why));
    Write(manifest, R"({"files":[{"relPath":"Other_P.pak"}]})");
    assert(CheckArchives(bin, mods, why) && ApplyArchives(bin, mods));
    auto deployed = packs / "~reFramework/rf_10000_example.palette_P.pak";
    assert(Digest(deployed) == Digest(pak) && !Digest(pak).empty());
    // Test filesystem capability independently. Restricted environments
    // may disallow even a same-volume link. Require a copy in that case.
    std::error_code ec;
    fs::create_hard_link(pak, bin / "link-probe.bin", ec);
    assert(!crossVolume || ec);
    if (!ec) assert(fs::equivalent(deployed, pak));
    else assert(!fs::equivalent(deployed, pak));
    std::puts(ec ? "Verified archive copy" : "Verified same-volume archive hardlink");
    auto fresh = DiscoverMods();
    auto off = Find(fresh, L"example.palette");
    off.fields[0].saved = 0;
    assert(SaveManagement(Find(fresh, L"example.palette"), off));
    palette.fields[0].saved = 0;
    assert(ApplyArchives(bin, mods) && !fs::exists(deployed) && fs::exists(pak) && fs::exists(other));
}
}

int wmain(int argc, wchar_t** argv) {
    assert(argc >= 2);
    const auto bin = GameBin();
    const auto install = bin.parent_path().parent_path().parent_path();
    const auto pointer = bin / "reFramework.library.txt";
    const auto library = argc == 3 ? fs::path(argv[2]) : install.parent_path() / "External library";
    const auto mods = library / "Mods";
    const auto pulse = mods / "Pulse";
    const auto settings = library / "Settings";
    const auto ini = settings / "mod-example.beacon/Beacon.ini";
    const auto examples = fs::absolute(argv[1]);
    if (argc == 4) {
        BootMods();
        auto page = DiscoverMods();
        auto& plugin = Find(page, L"example.pulse");
        assert(plugin.fields[1].active && plugin.fields[0].saved && !PendingRestart(page));
        assert(GetModuleHandleW((pulse / "reFrameworkPlugin.dll").c_str()));
        assert(!Find(page, L"example.beacon").fields[0].saved);
        std::puts("External plugin activation and isolated settings survived restart");
        return 0;
    }

    assert(!fs::exists(library) && !fs::exists(pointer));
    fs::create_directories(pulse);
    fs::copy_file(examples / "Pulse/reFramework.json", pulse / "reFramework.json");
    fs::copy_file("reFrameworkPlugin.dll", pulse / "reFrameworkPlugin.dll");
    Write(pulse / "reFramework.state.json", R"({"id":"example.pulse","@enabled":false})");
    const auto supplied = Digest(pulse / "reFramework.state.json");
    fs::copy(examples / "Beacon", mods / "Beacon", fs::copy_options::recursive);
    const auto seed = mods / "Beacon/Beacon.ini";
    const auto before = Digest(seed);
    assert(!HasSources(bin));
    Write(pointer, library.u8string() + "\nC:\\not-a-library");
    assert(Library(bin).empty());
    Write(pointer, "..\\External library");
    assert(Library(bin).empty() && DiscoverMods().empty());
    fs::create_directories(install / "Mods");
    Write(pointer, install.u8string());
    assert(Library(bin).empty());
    Write(pointer, "\xef\xbb\xbf" + library.u8string() + "\r\n");
    assert(Library(bin) == library && HasSources(bin));
    BootMods();
    auto view = DiscoverMods();
    assert(view.size() == 2 && !fs::exists(settings));
    auto& plugin = Find(view, L"example.pulse");
    assert(plugin.fields[1].active && plugin.fields[1].saved && GetModuleHandleW((pulse / "reFrameworkPlugin.dll").c_str()));
    auto& beacon = Find(view, L"example.beacon");
    assert(Commit(beacon, 0, 0) && fs::exists(ini) && before == Digest(seed));
    assert(RestoreAllDefaults(beacon) && Commit(beacon, 0, 0));
    std::wstring why;
    assert(Manage(view, 1, 1, 1, why));
    assert(Commit(plugin, 0, 1) && !fs::exists(pulse / "values.json"));
    assert(fs::exists(ValuesFile(bin, L"example.pulse", false)));
    assert(!fs::exists(settings / "mod-example.pulse/values.json"));
    assert(supplied == Digest(pulse / "reFramework.state.json"));
    assert(Manage(view, 1, 1, 0, why));

    const auto receipt = mods / "vortex.deployment.json";
    Write(receipt, R"({"files":[{"relPath":"Pulse\\reFrameworkPlugin.dll"}]})");
    assert(!Manage(view, 1, 1, 1, why));
    auto protectedView = DiscoverMods();
    assert(Find(protectedView, L"example.pulse").readOnly);
    Write(receipt, "{");
    protectedView = DiscoverMods();
    assert(Find(protectedView, L"example.pulse").readOnly);
    Write(receipt, R"({"files":[]})");
    // Reopen Options to refresh both the page and the SDK registry.
    view = DiscoverMods();
    assert(!Find(view, L"example.pulse").readOnly);
    assert(Manage(view, 1, 1, 1, why));

    const auto renamed = mods / "UpdatedBeacon";
    fs::rename(mods / "Beacon", renamed);
    Write(renamed / "Beacon.ini", "[Camera]\nGuide=true\nFOV=110\n");
    auto updated = DiscoverMods();
    assert(!Find(updated, L"example.beacon").fields[0].saved);
    const auto duplicate = bin / "reFramework/Mods/Copy";
    fs::create_directories(duplicate);
    fs::copy_file(renamed / "reFramework.json", duplicate / "reFramework.json");
    assert(DiscoverMods().size() == 1);
    fs::rename(duplicate / "reFramework.json", duplicate / "unused.txt");
    Write(pointer, "relative");
    assert(!Commit(Find(updated, L"example.beacon"), 0, 1));
    Write(pointer, library.u8string());
    assert(Manage(view, 1, 1, 0, why));
    ArchiveTest(examples, library, argc == 3);
    assert(Manage(view, 1, 1, 1, why));
    std::puts(argc == 3 ? "Verified cross-volume copy" : "Verified external state, Vortex ownership, and isolation");
}
