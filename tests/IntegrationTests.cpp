#include "Controls.h"
#include "RegisteredPagesTests.h"
#include "../examples/Native/BeaconClient.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
namespace fs = std::filesystem;
std::string Read(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    assert(stream);
    return {std::istreambuf_iterator<char>(stream), {}};
}
void Write(const fs::path& file, const std::string& text) {
    std::ofstream stream(file, std::ios::binary);
    stream << text;
    assert(stream);
}
Mod& Find(Registry& mods, const wchar_t* id) {
    for (auto& mod : mods) if (mod.id == id) return mod;
    std::abort();
}
int calls;
uint64_t token;
void Once(const wchar_t* key, const RF_Value* v, void*) {
    assert(!wcscmp(key, L"guide") && v->type == RF_BOOL && !v->number);
    ++calls;
    RF_GetAPI(RF_V1)->unsubscribe(token);
}
}

int main(int argc, char** argv) {
    assert(argc == 2 || argc == 3);
    if (argc == 3) {
        // A fresh process consumes restart values through the shipped DLL,
        // without initializing Unreal or using the test executable's API.
        const auto dll = LoadLibraryW(fs::absolute(argv[2]).c_str());
        assert(dll);
        const auto add=reinterpret_cast<RF_RegisterPage>(GetProcAddress(dll,"RF_RegisterSettingsPage"));
        assert(add && add(&native_test::page) && !native_test::reads);
        BeaconClient restarted;
        assert(restarted.Start(dll) && !restarted.showGuide && restarted.startupFov == 95);
        const auto hosted=rf::Connect(dll);
        assert(hosted && rf::Read<bool>(hosted,L"@owned",L"enabled").value());
        assert(!rf::Read<bool>(hosted,L"@owned",L"run").has_value());
        restarted.Stop();
        FreeLibrary(dll);
        std::puts("Prototype DLL exported the SDK and loaded saved settings before Options");
        return 0;
    }
    const auto bin = fs::absolute(argv[0]).parent_path();
    const auto end = bin.parent_path().parent_path();
    const auto root = bin / "reFramework/Mods";
    const auto beacon = root / "Beacon";
    const auto compass = end / "Mods/Compass";
    const auto packs = end / "Content/Paks/~mods";
    const auto ini = beacon / "Beacon.ini";
    const auto config = compass / "Compass.json";
    fs::create_directories(root);
    fs::create_directories(compass.parent_path());
    fs::create_directories(packs);
    const fs::path examples(argv[1]);
    fs::copy(examples / "Beacon", beacon, fs::copy_options::recursive);
    fs::copy(examples / "Compass", compass, fs::copy_options::recursive);
    Write(compass / "Compass.uplugin", "{}");
    fs::create_directory(end / "Mods/Costume");
    Write(end / "Mods/Costume/Costume.uplugin", "{}");
    for (auto ext : {".pak",".utoc",".ucas"}) Write(packs / (std::string("Colors_P") + ext), "");
    assert(HasManifest());
    assert(!RF_GetAPI(999) && !rf::Connect(nullptr));
    const auto* api = rf::Connect(GetModuleHandleW(nullptr));
    assert(api && !rf::Read<int>(api, L"example.beacon", L"guide"));
    assert(rf::Read<std::wstring>(api, L"example.compass", L"theme").value() == L"Gold");
    BeaconClient client;
    assert(client.Start(GetModuleHandleW(nullptr)) && client.showGuide && client.startupFov == 90);
    auto mods = DiscoverMods();
    assert(mods.size() == 4);
    assert(Find(mods,L"@plugin/Costume").readOnly && !Commit(Find(mods,L"@pak/Colors_P"),0,0));
    auto& camera = Find(mods, L"example.beacon");
    auto& colors = Find(mods, L"example.compass");
    assert(camera.live && camera.restart && !colors.restart);
    token = api->subscribe(L"example.beacon", Once, nullptr);
    assert(token && !api->subscribe(L"unknown", Once, nullptr));
    assert(Commit(camera, 1, 5) && camera.fields[1].Pending());
    assert(Read(ini).find("FOV=95 ; degrees") != std::string::npos);
    assert(rf::Read<int>(api,L"example.beacon",L"fov").value() == 90 && !calls);
    assert(Commit(camera, 0, 0) && !client.showGuide && calls == 1);
    assert(Commit(camera, 0, 0) && calls == 1);
    assert(Commit(colors, 0, 2));
    assert(Read(config).find("\"size\":12") != std::string::npos &&
           Read(config).find("\"language\":\"auto\"") != std::string::npos);
    assert(rf::Read<std::wstring>(api,L"example.compass",L"theme").value() == L"White");
    mods = DiscoverMods();
    auto& reopened = Find(mods, L"example.beacon");
    assert(reopened.fields[1].saved == 5 && reopened.fields[1].Pending());
    assert(RestoreAllDefaults(reopened) && client.showGuide && !reopened.fields[1].Pending());
    assert(Read(ini).find("Lens=Standard") != std::string::npos && calls == 1);
    const auto original = Read(ini);
    Write(ini, original + "\nGuide=false\n");
    assert(!Commit(reopened, 0, 0) && client.showGuide);
    assert(DiscoverMods().size() == 3);
    Write(ini, original);
    client.Stop();
    assert(Commit(reopened, 0, 0) && client.showGuide);
    const auto manifest = beacon / "reFramework.json";
    const auto valid = Read(manifest);
    auto bad = [&](std::string from, std::string to) {
        auto changed = valid;
        changed.replace(changed.find(from), from.size(), to);
        Write(manifest, changed);
        assert(DiscoverMods().size() == 3 && !RestoreAllDefaults(reopened));
    };
    bad("Beacon.ini", "../Beacon.ini");
    bad("Beacon.ini", "Other.ini");
    bad("\"key\": \"FOV\"", "\"key\": \"Guide\"");
    bad("\"live\"", "\"unrecognized\"");
    bad("\"apply\": \"live\"", "\"apply\": \"unknown\"");
    Write(manifest, valid);
    assert(DiscoverMods().size() == 4);
    const std::wstring longName(48, L'X');
    Write(packs / (longName + L".pak"), "");
    auto withLongName = DiscoverMods();
    assert(Find(withLongName, (L"@pak/" + longName).c_str()).name.size() <= 28);
    assert(Commit(Find(withLongName, L"example.beacon"), 1, 5));
    std::puts("Layouts, INI, JSON, native SDK, pending restart, reset, and isolation passed");
}
