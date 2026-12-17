#define WIN32_LEAN_AND_MEAN
#include "Management.h"
#include "Layouts.h"
#include "../sdk/reFramework.h"
#include "../sdk/reFramework.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
namespace {
using namespace settings::mcm;

int starts{}, stops{}, calls{}, mode{};
struct Trial {
    bool Start(rf::Mod& mod) {
        ++starts;
        assert(mod.Watch<bool>("hints", [](bool) { ++calls; }));
        if (mode == 1) throw 1;
        return mode == 2;
    }
    void Stop() { ++stops; }
};

void Lifecycle(Registry& mods) {
    auto api = RF_GetAPI(RF_V1);
    rf::detail::Plugin<Trial> plugin;
    for (mode = 0; mode <= 2; ++mode) {
        assert(plugin.Start("example.live", api) == (mode == 2));
        assert(Commit(mods[0], 0, 1) && RestoreAllDefaults(mods[0]));
        assert(calls == (mode == 2 ? 2 : 0));
    }
    assert(!plugin.Start("example.live", api));
    plugin.Stop();
    plugin.Stop();
    assert(starts == 3 && stops == 3);
    assert(Commit(mods[0], 0, 1) && RestoreAllDefaults(mods[0]) && calls == 2);

    RF_API invalid = *api;
    invalid.version++;
    assert(!plugin.Start("example.live", &invalid));
    invalid = *api;
    --invalid.size;
    assert(!rf::Mod("example.live", &invalid).Connected());
    invalid = *api;
    invalid.unsubscribe = nullptr;
    assert(!rf::Mod("example.live", &invalid).Connected());
    assert(!rf::Connect(nullptr) && !rf::Connect(GetModuleHandleW(L"kernel32.dll")));

    int seen = 0;
    {
        rf::Mod mod("example.live", api);
        assert(mod.Connected() && !mod.Get("hints", true) && mod.Get("hints", 17) == 17);
        assert(!mod.Watch<int>("hints", [](int) {}));
        assert(!mod.Watch<bool>("unknown", [](bool) {}));
        assert(mod.Watch<bool>("hints", [&](bool enabled) {
            assert(enabled);
            mod.Clear();
            ++seen;
        }));
        assert(mod.Watch<bool>(L"hints", [&](bool) { ++seen; }));
        assert(Commit(mods[0], 0, 1) && seen == 1);
        assert(mod.Watch<bool>("hints", [&](bool) { ++seen; }));
    }
    assert(RestoreAllDefaults(mods[0]) && seen == 1);
    rf::Mod colors("example.colors", api);
    assert(colors.Get("theme", "fallback") == "Caf\xc3\xa9");
    assert(colors.Get(L"theme", L"fallback") == L"Caf\u00e9");
    assert(colors.Get("missing", "fallback") == "fallback");
    assert(colors.Watch<std::string>("theme", [&](const std::string& s) {
        assert(s == "Sky");
        ++seen;
    }));
    assert(Commit(mods[2], 0, 1) && seen == 2);
    rf::Mod startup("example.optional", api);
    assert(startup.Get("detail", 3) == 6 && !startup.Watch<int>("detail", [](int) {}));
    assert(Commit(mods[1], 0, 2) && startup.Get("detail", 3) == 6);
    assert(RestoreAllDefaults(mods[1]));
}

std::string TraceText() {
    std::ifstream input(GameBin() / "rf-sdk-example.log");
    assert(input);
    return {std::istreambuf_iterator<char>(input), {}};
}

void Examples(Registry& mods, const fs::path& prototype) {
    const auto bin = GameBin();
    auto asi = LoadLibraryW((bin / "reFramework/Mods/OptionalClient/plugin.asi").c_str());
    assert(asi);
    auto initialize = reinterpret_cast<void(*)()>(GetProcAddress(asi, "InitializeASI"));
    assert(initialize && !rf::Connect());
    initialize();
    std::string expected = "Optional Client: provider=0 detail=3\n";
    assert(TraceText() == expected);
    for (auto name : {L"D3DCompiler_43.dll", L"reFramework.dll"}) {
        auto path = bin / name;
        fs::copy_file(prototype, path);
        assert(!rf::Connect()); // A file on disk alone must never activate a provider.
        auto provider = LoadLibraryW(path.c_str());
        assert(provider && rf::Connect() == rf::Connect(provider) && rf::Connect());
        initialize();
        expected += "Optional Client: provider=1 detail=6\n";
        assert(TraceText() == expected);
        FreeLibrary(provider);
        assert(!rf::Connect());
    }
    FreeLibrary(asi);
    std::wstring reason;
    for (int pass = 0; pass < 2; ++pass) {
        assert(Manage(mods, 0, 1, 1, reason));
        assert(Commit(mods[0], 0, 1));
        assert(Manage(mods, 0, 1, 0, reason));
        assert(RestoreAllDefaults(mods[0]));
        expected += "Live Client: hints off\nLive Client: hints on\nLive Client: stopped\n";
        assert(TraceText() == expected);
    }
}
}

int main(int argc, char** argv) {
    RF_Value decimal{RF_STRING,0,L"-0.25"};
    assert(rf::detail::Decode<float>(decimal)==-0.25f && rf::detail::Decode<double>(decimal)==-0.25);
    assert(!rf::detail::Decode<int>(decimal));
    decimal.text[2]=L',';
    assert(!rf::detail::Decode<float>(decimal));
    assert(argc == 3);
    auto bin = GameBin();
    assert(SetEnvironmentVariableW(L"TMP", bin.c_str()) && SetEnvironmentVariableW(L"TEMP", bin.c_str()));
    auto root = bin / "reFramework/Mods";
    for (auto dir : {"LiveClient", "OptionalClient"}) {
        fs::create_directories(root / dir);
        fs::copy_file(fs::path(argv[1]) / dir / "reFramework.json", root / dir / "reFramework.json");
    }
    fs::copy_file("SdkSamples/reFrameworkPlugin.dll", root / "LiveClient/reFrameworkPlugin.dll");
    fs::copy_file("SdkSamples/plugin.asi", root / "OptionalClient/plugin.asi");
    fs::create_directories(root / "Colors");
    std::ofstream(root / "Colors/reFramework.json") <<
        R"({"id":"example.colors","name":"Z colors","settings":[{"id":"theme","apply":"live",)"
        R"("choices":["Caf\u00e9","Sky"],"default":"Caf\u00e9"}]})";
    // Start the explicit live toggle fixture in the Off state.
    std::ofstream(root / "LiveClient/reFramework.state.json") <<
        R"({"id":"example.live","@enabled":false})";
    auto mods = DiscoverMods();
    assert(mods.size() == 3 && mods[0].id == L"example.live" && mods[1].id == L"example.optional");
    Lifecycle(mods);
    Examples(mods, argv[2]);
    std::puts("Standalone SDK, automatic discovery, fallback, callbacks, rollback, and hot restart passed");
}
