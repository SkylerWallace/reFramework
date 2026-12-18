#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ArchiveService.h"
#include "ArchiveFixture.h"
#include "Management.h"
#include "Layouts.h"
#include "../sdk/ArchiveCore.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings;
using namespace settings::mcm;
int loads{}, outcome{}, action = RF_PASS;
std::wstring replacement;
RF_Request request{sizeof(RF_Request), RF_LOOSE_ARCHIVE, 11, 0, L"one.pak", L"one.pak", 17};
int Prepare(void*, const RF_Request*, RF_Choice* choice) {
    choice->replacement = replacement.c_str();
    return action;
}
uintptr_t Accept(void*, const wchar_t* path) {
    ++loads;
    if (action == RF_REPLACE) assert(path && path == replacement);
    else assert(!path);
    return 123;
}
uintptr_t Reject(void*, const wchar_t* path) {
    ++loads;
    assert(path && path == replacement);
    return 0;
}
uintptr_t Nested(void*, const wchar_t*) {
    int nested{};
    assert(!archives::Route(request, Accept, nullptr, nested) && nested == RF_CONFLICT);
    return 123;
}
void Report(const char*,const char*,const wchar_t*) {}
}

int main(int argc,char** argv) {
    assert(argc == 2);
    const auto bin = GameBin();
    const std::string stage = argv[1];
    const bool inEnd = stage == "relocated" || stage == "reenabled";
    if (stage == "setup" || stage == "updated" || stage == "disabled" || inEnd) {
        const auto old = bin / "reFramework/Mods/Setup";
        const auto folder = inEnd ? bin.parent_path().parent_path() / "Mods/Setup" : old;
        const auto dll = folder / "D3DCompiler_43.dll";
        const bool enabled = stage != "disabled" && stage != "relocated";
        if (stage == "relocated") {
            fs::create_directories(folder.parent_path());
            fs::copy(old,folder,fs::copy_options::recursive);
            assert(DiscoverMods().empty()); // Duplicate IDs must never pick a winner.
            fs::remove(old/"reFramework.json");
            assert(!NativeEndPackage(bin,old));
            std::ofstream(folder/"Other.uplugin") << "{}";
            assert(DiscoverMods().empty()); // Unreal owns mixed plugin folders.
            fs::remove(folder/"Other.uplugin");
            assert(NativeEndPackage(bin,folder) && !DedicatedPackage(bin,folder));
        }
        if (stage == "setup") {
            fs::create_directories(folder);
            fs::copy_file("DualClient.dll",dll);
            std::ofstream(folder/"reFramework.json") <<
                R"({"schema":2,"id":"test.dual","name":"Test Loader","description":"Test.","management":{"type":"native","phase":"preMount","adapter":"dualMode","binary":"D3DCompiler_43.dll"}})";
        } else {
            // A different hash, but the same usable test module.
            const auto previous = Digest(dll);
            std::ofstream(dll,std::ios::binary|std::ios::app) << 'x';
            assert(Digest(dll)!=previous);
        }
        auto mods = DiscoverMods();
        assert(mods.size()==1 && mods[0].fields[0].saved==int(enabled) && !GetModuleHandleW(dll.c_str()));
        const auto source = bin/"one.pak";
        archive_fixture::Container{}.Save(source);
        request.source=source.c_str();
        request.ioStore=1;
        request.origin=RF_PLUGIN_ARCHIVE;
        assert(archives::Route(request,Accept,nullptr,outcome)==123 && loads==1);
        assert(bool(GetModuleHandleW(dll.c_str()))==enabled);
        BootMods();
        mods=DiscoverMods();
        assert(mods[0].fields[0].active==int(enabled) && !PendingRestart(mods));
        std::wstring why;
        // Persist a different order so the update has an old digest on disk.
        if (stage=="setup") assert(Manage(mods,0,1,13,why));
        else assert(mods[0].fields[1].saved==13);
        if (stage=="updated") assert(Manage(mods,0,0,0,why) && PendingRestart(mods));
        if (stage=="relocated") assert(Manage(mods,0,0,1,why) && PendingRestart(mods));
        std::printf("Local native package %s passed\n",argv[1]);
        return 0;
    }
    auto plugin = bin / "reFramework/Mods/Observer";
    fs::create_directories(plugin);
    auto manifest = plugin / "reFramework.json";
    auto file = plugin / "reFrameworkPlugin.dll";
    fs::copy_file(fs::path(argv[1]) / "ArchiveObserver/reFramework.json", manifest);
    fs::copy_file("ArchiveObserver/reFrameworkPlugin.dll", file);
    auto mods = DiscoverMods();
    assert(mods.size() == 1 && !mods.front().manager.hot);
    std::wstring why;
    assert(Manage(mods,0,0,1,why) && PendingRestart(mods));
    assert(!GetModuleHandleW(file.c_str()));
    // Same DLL by the executable and in several isolated plugin folders.
    const auto proxy=bin/"D3DCompiler_43.dll";
    fs::copy_file("DualClient.dll",proxy);
    const auto root=LoadLibraryW(proxy.c_str());
    auto mode=[](HMODULE dll) {
        assert(dll);
        const auto get=reinterpret_cast<int(*)()>(GetProcAddress(dll,"Mode"));
        assert(get);
        return get();
    };
    assert(mode(root)==-1);
    auto package=[&](const char* id,bool enable) {
        auto dir=plugin.parent_path()/id; dir.make_preferred();
        fs::create_directories(dir);
        auto path=dir/proxy.filename();
        fs::copy_file(proxy,path);
        std::ofstream(dir/"reFramework.json") << "{\"id\":\"" << id <<
            R"(","schema":2,"name":"Z Loader","description":"Test.","management":{"type":"native","autoStart":false,"phase":"preMount","adapter":"dualMode","binary":"D3DCompiler_43.dll"}})";
        auto discovered=DiscoverMods();
        bool found=false;
        for (size_t i=0;i<discovered.size();++i) if (discovered[i].folder==dir.wstring()) {
            found=true;
            if (enable) assert(Manage(discovered,int(i),0,1,why));
        }
        assert(found); assert(!GetModuleHandleW(path.c_str()));
        return path;
    };
    const auto nested=package("test.dual",true);
    const auto rejected=package("test.rejected",true);
    const auto disabled=package("test.disabled",false);
    const auto changed=package("test.changed",true);
    std::ofstream(changed,std::ios::binary|std::ios::app) << 'x';
    const auto onePath = bin/"one.pak";
    std::ofstream(onePath) << "fixture";
    request.source = onePath.c_str();
    auto api = RF_GetArchives(1);
    assert(!RF_GetArchives(2) && api && api->phase() == RF_BOOTSTRAP);
    auto newer = rf::archives::engine;
    ++newer.version;
    assert(api->offer(&newer) && api->offer(&rf::archives::engine));
    assert(api->version() == newer.version);
    newer.abi++;
    assert(!api->offer(&newer));
    RF_Handler handler{sizeof(RF_Handler),"test",10,1,nullptr,Prepare};
    assert(api->add(&handler) && !api->add(&handler));
    assert(archives::Route(request,Accept,nullptr,outcome) == 123 && loads == 1);
    assert(mode(root)==-1 && mode(GetModuleHandleW(nested.c_str()))==1);
    assert(mode(GetModuleHandleW(rejected.c_str()))==1);
    assert(!GetModuleHandleW(disabled.c_str()) && !GetModuleHandleW(changed.c_str()));
    unsigned registered{};
    for (const auto& mod : DiscoverMods()) {
        assert(mod.id!=L"@test.rejected" && mod.id!=L"@unrelated");
        if (mod.id==L"@test.dual" && mod.fields[0].saved==1) ++registered;
    }
    assert(registered==1);
    auto module = GetModuleHandleW(file.c_str());
    assert(module);
    auto count = reinterpret_cast<unsigned(*)(unsigned)>(GetProcAddress(module,"SampleCount"));
    assert(count && count(0)==1 && count(1)==1 && count(2)==RF_PRE_MOUNT);
    assert(!api->offer(&rf::archives::engine) && !api->add(&handler));
    request.source = L"second.pak";
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome == RF_CONFLICT && loads == 1);
    request.source = onePath.c_str();
    action=RF_REPLACE;
    replacement = (bin / "cached.pak").wstring();
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome == RF_INVALID);
    std::ofstream(fs::path(replacement)) << "ok";
    assert(archives::Route(request,Accept,nullptr,outcome)==123 && loads==2);
    request.ioStore=1;
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome==RF_INVALID);
    request.ioStore=0;
    RF_Handler pair[] = {handler,handler};
    assert(!rf::archives::Dispatch(&request,pair,2,Accept,nullptr,Report,&outcome));
    assert(outcome==RF_CONFLICT && loads==2);
    action = RF_SKIP;
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome==RF_SKIPPED);
    action = RF_ERROR;
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome==RF_INVALID);
    action = RF_PASS;
    assert(archives::Route(request,Nested,nullptr,outcome)==123 && loads==2);
    request.container = 66;
    action = RF_SKIP;
    assert(!archives::Route(request,Accept,nullptr,outcome) && outcome == RF_SKIPPED);
    const auto fallbackPath = bin/"fallback.pak";
    std::ofstream(fallbackPath) << "fixture";
    request.source = fallbackPath.c_str();
    action = RF_PASS;
    assert(archives::Route(request,Accept,nullptr,outcome)==123 && loads==3);
    // A rejected replacement must not fall through to the original or
    // leave a claim that prevents the next valid mount of the container.
    request.container = 77;
    const auto rejectedPath = bin/"rejected.pak";
    std::ofstream(rejectedPath) << "fixture";
    request.source = rejectedPath.c_str();
    action = RF_REPLACE;
    assert(!archives::Route(request,Reject,nullptr,outcome) && outcome==RF_REJECTED && loads==4);
    const auto retryPath = bin/"retry.pak";
    std::ofstream(retryPath) << "fixture";
    request.source = retryPath.c_str();
    action = RF_PASS;
    assert(archives::Route(request,Accept,nullptr,outcome)==123 && outcome==RF_MOUNTED && loads==5);
    BootMods();
    assert(api->phase()==RF_RUNTIME && count(2)==RF_RUNTIME);
    mods = DiscoverMods();
    assert(!PendingRestart({mods[0]}) && mods[0].fields[0].active);
    assert(Manage(mods,0,0,0,why) && PendingRestart(mods));
    assert(mods[0].fields[0].active);
    std::puts("Archive lifecycle, provider election, ownership, veto, replacement, recursion, and restart passed");
}
