// TestBatch runs this in a disposable Game/End/Binaries/Win64 tree.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "LegacyDiscovery.h"
#include "Libraries.h"
#include "Management.h"
#include "ArchiveService.h"
#include "Vortex.h"
#include "ReunionOptions.h"
#include "AutoArchives.h"
#include "MenuNames.h"
#include "BlueprintConfig.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;

void Put(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out << text;
    assert(out.good());
}

void ReunionKeys() {
    using namespace settings::ui::reunion;
    std::vector<uint64_t> keys;
    std::array<unsigned char,count*64> records{};
    for (size_t i=0;i<count;++i) {
        keys.push_back(i+1);
        records[i*64]=static_cast<unsigned char>(count-i);
    }
    Slots slots{};
    assert(Resolve(records.data(),records.size(),64,16,17,keys,slots));
    assert(slots[0]==records.data()+64*(count-1)+25);
    records[24]=1;
    assert(!Resolve(records.data(),records.size(),64,16,17,keys,slots));
    records[24]=0;
    records[0]=1;
    assert(!Resolve(records.data(),records.size(),64,16,17,keys,slots));
    assert(!Resolve(records.data(),records.size()-1,64,16,17,keys,slots));
}

void Run(bool inEnd, bool embedded=false) {
    ReunionKeys();
    const auto bin = GameBin();
    const auto game = bin.parent_path().parent_path().parent_path();
    const auto staging = game.parent_path() / "staging";
    const auto receipt = game / "vortex.deployment.combo.json";
    assert(game.filename() == "Game" && game.parent_path().filename() == "Vortex");
    assert(!fs::exists(receipt) && !fs::exists(staging));
    const std::string source = "Sample Plus 1.0.5 2573 1.0.5 2026-12-09T22-49Z 8nk4FGdiv";
    const std::string old = "Test Robe-588-1-0-1740841063";
    const std::string dll = "End/Binaries/Win64/ue4ss/Mods/Sample/dlls/main.dll";
    const std::string lua = "End/Binaries/Win64/ue4ss/Mods/Sample/Scripts/main.lua";
    const std::string pak = "End/Content/Paks/~mods/Bundle.pak";
    const std::string other = "End/Binaries/Win64/Custom.dll";
    auto entry = [](std::string path, std::string folder, std::string target = "") {
        return "{\"source\":\"" + folder + "\",\"target\":\"" + target + "\",\"relPath\":\"" + path + "\"}";
    };
    auto deploy = [&](std::string path, std::string folder, std::string target = "") {
        const auto staged = staging / folder / path;
        const auto installed = game / target / path;
        Put(staged,"example");
        fs::create_directories(installed.parent_path());
        fs::create_hard_link(staged,installed);
        return entry(path,folder,target);
    };
    auto write = [&](std::string rows, std::string method = "hardlink_activator", std::string root = "") {
        if (root.empty()) root = game.generic_u8string();
        Put(receipt, R"({"version":1,"gameId":"finalfantasy7rebirth","deploymentMethod":")" +
            method + R"(","targetPath":")" + root + R"(","stagingPath":")" + staging.generic_u8string() +
            R"(","files":[)" + rows + "]}");
    };
    auto rows = deploy(dll,source) + "," + deploy(lua,source) + "," + deploy(pak,source) + "," +
                deploy("Custom.dll",old,"End/Binaries/Win64");
    write(rows);
    const auto hash = Digest(game/dll);
    Vortex scan(bin);
    const auto* group = scan.Identify(game/dll);
    assert(group && group->name == L"Sample Plus" && group->nexus == L"2573" && group->version == L"1.0.5");
    assert(group == scan.Identify(game/lua) && group == scan.Identify(game/pak));
    auto second = scan.Identify(game/other);
    assert(second && second != group && second->name == L"Test Robe" &&
           second->nexus == L"588" && second->version == L"1.0");
    auto found = legacy::Inspect(bin);
    auto it = std::find_if(found.begin(),found.end(),[](const auto& f){ return f.label == L"Sample Plus"; });
    assert(it != found.end() && it->status == L"Managed by Vortex" && it->detail.find(L"matches: 3") != it->detail.npos);
    assert(found.end()-it >= 4 && it[1].status == L"Unknown build");
    assert(it[2].status == L"Lua entry" && it[2].label == L"  Sample Lua" && it[3].status == L"PAK");
    assert(found.size() == 5 && found.back().label == L"Test Robe");
    assert(found.back().detail.find(L"Custom.dll") != std::wstring::npos);
    DiscoveryReport report;
    auto mods = ScanRoots(report);
    auto mod = std::find_if(mods.begin(),mods.end(),[](const auto& m){ return m.id == L"@pak/Bundle"; });
    assert(mod != mods.end() && mod->readOnly && !mod->Managed());
    assert(mod->description.find(L"Sample Plus") != mod->description.npos);
    assert(mod->DisplayName() == L"Sample Plus" && mod->fileStem == L"Bundle");
    assert(labels::Words(L"z300_Yuffie_EC_BahamutMantle_P", true) == L"Yuffie EC Bahamut Mantle");
    Mod longName;
    longName.fileStem=L"z855_GoldenCollar_EC_RubberCollar_P";
    longName.menuName=labels::Words(longName.fileStem,true);
    assert(labels::Expanded(longName)==L"Golden Collar EC Rubber Collar");
    longName.menuName=L"Custom...";
    assert(labels::Expanded(longName).empty());
    assert(labels::Words(L"ZRedXIII_P", true) == L"Red XIII");
    assert(labels::Words(L"Zack_P", true) == L"Zack");
    assert(labels::Words(L"FF7RML", false) == L"FF7RML");
    assert(labels::Words(L"ChapterSelectPlus_P", true) == L"Chapter Select Plus");
    assert(!labels::UsefulTitle(L"Version 1.005") && !labels::UsefulTitle(L"DressCode - 1.005"));
    assert(!labels::UsefulTitle(L"reLink Settings") && !labels::UsefulTitle(L"reFramework Settings"));
    assert(!labels::UsefulTitle(L"Load Order") && !labels::UsefulTitle(L"<button=square>"));
    auto archive = deploy("End/Content/Paks/~mods/GuardianBlade_P.pak",source);
    write(rows + "," + archive);
    auto grouped = ScanRoots(report);
    auto hasTitle = [](const Registry& pages, const wchar_t* id, const wchar_t* title) {
        return std::any_of(pages.begin(), pages.end(), [&](const Mod& page) {
            return page.id == id && page.DisplayName() == title;
        });
    };
    assert(hasTitle(grouped,L"@pak/Bundle",L"Bundle"));
    assert(hasTitle(grouped,L"@pak/GuardianBlade_P",L"Guardian Blade"));
    write(rows);

    auto unattributed = [&] {
        Vortex fresh(bin);
        assert(fresh.Owns(game/dll) && !fresh.Identify(game/dll));
    };
    write(rows + "," + entry(dll,old));
    unattributed();
    write(entry(dll,"../Sample"));
    unattributed();
    write(rows,"copy");
    unattributed();
    assert(hasTitle(ScanRoots(report),L"@pak/Bundle",L"Bundle"));
    write(rows,"hardlink_activator",staging.generic_u8string());
    unattributed();
    write(entry(dll,old));
    unattributed();
    write(rows);
    // One Options opening should describe one deployment, even if a
    // replacement arrives between building the registry and rendering it.
    auto menu = DiscoverMods(true);
    assert(CurrentDiscovery().legacyFiles && CurrentDiscovery().legacyFiles->size() == found.size());
    fs::remove(game/dll);
    Put(game/dll,"example"); // same bytes, independent replacement
    assert(Digest(game/dll) == hash);
    unattributed();
    auto hasDll = [](const Registry& pages) {
        auto page = std::find_if(pages.begin(),pages.end(),[](const auto& m){ return m.id == L"@compatibility"; });
        assert(page != pages.end());
        for (const auto& field : page->fields)
            if (field.help.find(L"matches: 3") != std::wstring::npos) return true;
        return false;
    };
    AddCompatibilityPage(menu,bin);
    assert(hasDll(menu));
    menu = DiscoverMods(true);
    AddCompatibilityPage(menu,bin);
    assert(!hasDll(menu));
    DiscoverMods();
    assert(!CurrentDiscovery().legacyFiles);
    // Different Nexus downloads can both be named "Version 1.005".
    auto one = deploy("End/Mods/Staff/Staff.uplugin","Version 1.005-123-1-0-1740841063");
    auto two = deploy("End/Mods/Horn/Horn.uplugin","Version 1.005-456-1-0-1740841063");
    write(one + "," + two);
    assert(hasTitle(ScanRoots(report), L"@plugin/Staff", L"Staff"));
    auto repeated = legacy::Inspect(bin);
    auto identifies = [&](const wchar_t* label, const wchar_t* id) {
        return std::any_of(repeated.begin(),repeated.end(),[&](const auto& f) {
            return f.label==label && f.status==L"Managed by Vortex" && f.detail.find(id)!=f.detail.npos;
        });
    };
    assert(identifies(L"Staff",L"Nexus #123") && identifies(L"Horn",L"Nexus #456"));
    write(one);
    repeated = legacy::Inspect(bin);
    assert(identifies(L"Version 1.005",L"Nexus #123"));
    const auto folder=game/"End/Mods/Client";
    std::string bundle=deploy("End/Mods/Client/Client.uplugin",source);
    std::string base="End/Mods/Client/Content/Paks/WindowsNoEditor/ClientEnd-WindowsNoEditor";
    for (auto ext : {".utoc",".pak"}) bundle+=","+deploy(base+ext,source);
    write(bundle);
    Put(folder/"Client.uplugin", R"({"FriendlyName":"Author Name"})");
    assert(hasTitle(ScanRoots(report), L"@plugin/Client", L"Author Name"));
    assert(!Vortex(bin).VerifiedBlueprintSource(folder));
    auto data=deploy(base+".ucas",source);
    write(bundle+","+data);
    assert(Vortex(bin).VerifiedBlueprintSource(folder));
    auto material=[&]{ return ClientMaterial(L"Client",Vortex(bin)); };
    const auto original=material();
    assert(original.size()==256);
    const auto packs=(game/base).parent_path();
    Put(packs/"__folder_managed_by_vortex","Managed");
    assert(material()==original);
    Put(packs/"unlisted.pak","unexpected");
    assert(material().empty());
    fs::remove(packs/"unlisted.pak");
    BeginLooseDiscovery();
    const std::wstring descriptor=L"\ufeff{\"CanContainContent\":true}";
    Put(folder/"Client.uplugin",std::string(reinterpret_cast<const char*>(descriptor.data()),
                                          descriptor.size()*sizeof(wchar_t)));
    Put(game/(base+".utoc"),std::string("-==--==--==--==-")+std::string(48,'0'));
    write(bundle+","+data+","+entry(pak,source));
    auto controlled=ScanRoots(report);
    auto byFile=[](Registry& mods, const fs::path& file) -> Mod& {
        auto it=std::find_if(mods.begin(),mods.end(),[&](const Mod& m){return m.manager.automatic.pak==file;});
        assert(it!=mods.end() && !it->readOnly && it->Managed());
        return *it;
    };
    // A copied plugin may have Vortex folder markers but no active claims.
    const auto copy=game/"End/Mods/Copied";
    const auto copyBase=copy/"Content/Paks/WindowsNoEditor/CopiedEnd-WindowsNoEditor";
    const auto copyPak=fs::path(copyBase.wstring()+L".pak");
    Put(copy/"Copied.uplugin",R"({"CanContainContent":true})");
    Put(copy/"__folder_managed_by_vortex","marker");
    Put(copyPak,"test");
    auto unmanaged=[&] {
        auto pages=ScanRoots(report);
        return std::none_of(pages.begin(),pages.end(),[&](const Mod& m){return m.manager.automatic.pak==copyPak;});
    };
    assert(unmanaged());
    Put(copyBase.wstring()+L".ucas","data");
    Put(copyBase.wstring()+L".utoc",std::string("-==--==--==--==-")+std::string(48,'0'));
    auto copied=ScanRoots(report);
    auto& copiedMod=byFile(copied,copyPak);
    auto off=copiedMod;
    off.fields.at(0).saved=0;
    assert(SaveManagement(copiedMod,off,false));
    FreezeArchiveChoices(ScanRoots(report));
    unsigned copyRank=0;
    assert(!AllowArchive(copyPak,copyRank));
    Put(copy/"Copied.uplugin",R"({"CanContainContent":true,"Modules":[]})");
    assert(unmanaged() && !SaveManagement(copiedMod,off,false));

    const auto clientPak=game/(base+".pak");
    auto& client=byFile(controlled,clientPak);
    auto& loose=byFile(controlled,game/pak);
    for (auto* page : {&client,&loose}) {
        auto after=*page;
        after.fields.at(0).saved=0;
        assert(SaveManagement(*page,after,false));
    }
    auto restarted=ScanRoots(report);
    FreezeArchiveChoices(restarted);
    unsigned priority=0;
    assert(!AllowArchive(clientPak,priority) && !AllowArchive(game/pak,priority));
    assert(AllowArchive(game/"Another"/"Bundle.pak",priority));
    assert(fs::equivalent(clientPak,staging/source/(base+".pak")) && fs::equivalent(game/pak,staging/source/pak));
    auto& disabled=byFile(restarted,clientPak);
    assert(SaveManagement(disabled,client,false));
    FreezeArchiveChoices(ScanRoots(report));
    assert(AllowArchive(clientPak,priority) && !AllowArchive(game/pak,priority));
    write(bundle+","+data+","+data);
    assert(!SaveManagement(disabled,client,false));
    assert(material().empty());
    assert(!Vortex(bin).VerifiedBlueprintSource(folder));
    fs::remove(game/(base+".ucas"));
    write(bundle+","+deploy(base+".ucas",old));
    assert(!Vortex(bin).VerifiedBlueprintSource(folder));
    // A paired local loader can start from a verified Vortex deployment
    // and store its Off switch without editing either installed file.
    const std::string dir=inEnd ? "End/Mods/Dual/" : "End/Binaries/Win64/reFramework/Mods/Dual/";
    const auto manifest=deploy(dir+"reFramework.json",source);
    const auto binary=deploy(dir+"D3DCompiler_43.dll",source);
    const auto loader=game/dir/"D3DCompiler_43.dll";
    Put(game/dir/"reFramework.json",
        R"({"schema":2,"id":"test.dual","name":"Dual","description":"Fixture","management":{"type":"native","adapter":"dualMode","phase":"preMount","binary":"D3DCompiler_43.dll","autoStart":true}})");
    fs::copy_file("DualClient.dll",loader,fs::copy_options::overwrite_existing);
    if (embedded) {
        assert(EmbeddedManifest(loader).empty()); // An explicit sidecar takes precedence.
        fs::remove(game/dir/"reFramework.json");
        assert(EmbeddedManifest(loader).empty()); // No implicit activation by filename.
        fs::copy_file("EmbeddedClient.dll",loader,fs::copy_options::overwrite_existing);
        assert(!EmbeddedManifest(loader).empty() && !GetModuleHandleW(loader.c_str()));
        Put(game/dir/"Other.uplugin","{}");
        assert(!NativeEndPackage(bin,loader.parent_path()));
        fs::remove(game/dir/"Other.uplugin");
        Put(game/dir/"reFramework.json","invalid");
        assert(EmbeddedManifest(loader).empty());
        fs::remove(game/dir/"reFramework.json");
    }
    const auto before=Digest(loader);
    auto index=[](const Registry& pages) {
        for (size_t i=0;i<pages.size();++i) if (pages[i].id==L"test.dual") return int(i);
        return -1;
    };
    if (embedded) {
        write(binary);
    } else {
        write(manifest);
        auto partial=DiscoverMods();
        assert(index(partial)>=0 && partial[index(partial)].readOnly);
        write(manifest+","+binary);
    }
    auto local=DiscoverMods();
    const int row=index(local);
    assert(row>=0 && local[row].Managed() && local[row].fields[0].saved);
    if (embedded) assert(local[row].manifest == embeddedClient && !GetModuleHandleW(loader.c_str()));
    settings::archives::Begin();
    assert(GetModuleHandleW(loader.c_str()));
    auto live=DiscoverMods();
    std::wstring why;
    assert(Manage(live,index(live),0,0,why));
    assert(!fs::exists(game/dir/"reFramework.state.json") && Digest(loader)==before);
    if (embedded) {
        auto saved=DiscoverMods();
        assert(index(saved)>=0 && !saved[index(saved)].fields[0].saved);
        assert(!fs::exists(game/dir/"reFramework.json"));
        std::puts("Embedded manifest discovery, Vortex activation, and profile persistence passed");
    }
    assert(!GetModuleHandleW(L"Custom.dll"));
    std::puts("Vortex grouped identity, targets, refusal, read-only ownership, and refresh passed");
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 1) { Run(false); return 0; }
    if (argc == 2 && std::wstring(argv[1]) == L"--end-mods") { Run(true); return 0; }
    if (argc == 2 && std::wstring(argv[1]) == L"--embedded") { Run(true,true); return 0; }
    if (argc != 3 || std::wstring(argv[1]) != L"--inventory") return 2;
    for (const auto& item : settings::mcm::legacy::Inspect(argv[2]))
        std::wprintf(L"%ls | %ls | %ls\n", item.label.c_str(), item.status.c_str(), item.detail.c_str());
    return 0;
}
