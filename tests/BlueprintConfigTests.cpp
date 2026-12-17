// Provider integration against disposable End/Binaries/Win64 fixtures.
// Optional arguments point to local inspected snapshots, never a live plugin.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#include "Profiles.h"
#include "BlueprintConfig.h"
#include "BlueprintFixture.h"
#include "Layouts.h"
#include "../sdk/BlueprintConfig.h"
#include "../sdk/reFramework.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;
namespace {
const auto api=RF_GetBlueprintConfig(RF_BLUEPRINT_CONFIG_V1);
const auto values=RF_GetAPI(RF_V1);

RF_BPValue Text(const wchar_t* text) {
    RF_BPValue value{RF_BP_STRING};
    wcscpy_s(value.text,text);
    return value;
}

struct Actor {
    std::vector<RF_BPValue> state;
    bool reject{}, ignore{}, failRead{}, partial{}, refuseRollback{};
    int writes{};
    uint64_t token{};
    static int Read(void* context, RF_BPValue* out, uint32_t count) {
        auto& self=*static_cast<Actor*>(context);
        assert(count==self.state.size());
        if (self.failRead) return 0;
        std::copy(self.state.begin(),self.state.end(),out);
        return 1;
    }
    static int Apply(void* context, const RF_BPValue* in, uint32_t count) {
        auto& self=*static_cast<Actor*>(context);
        assert(count==self.state.size());
        if (self.token) assert(!api->unregisterProvider(self.token)); // reentry
        ++self.writes;
        if (self.reject) return 0;
        if (self.ignore) return 1;
        std::copy_n(in,self.partial ? 1u : count,self.state.begin());
        const bool complete=!self.partial;
        self.partial=false;
        if (!complete && self.refuseRollback) self.reject=true;
        return complete;
    }
    RF_BPProvider Provider(const wchar_t* plugin, const RF_BPField* fields) {
        return {sizeof(RF_BPProvider),plugin,static_cast<uint32_t>(state.size()),fields,this,Read,Apply};
    }
};

void Write(const fs::path& file, const Bytes& bytes) {
    std::ofstream out(file,std::ios::binary);
    assert(out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
}

Bytes Load(const fs::path& file) {
    std::ifstream data(file,std::ios::binary);
    assert(data);
    return {std::istreambuf_iterator<char>(data),{}};
}

fs::path Prepare(const std::wstring& plugin, const Bytes& config) {
    auto bin=GameBin();
    assert(bin.filename()=="Win64" && bin.parent_path().filename()=="Binaries" &&
           bin.parent_path().parent_path().filename()=="End");
    auto folder=bin.parent_path().parent_path()/L"Mods"/plugin;
    auto preview=bin/L"reFramework/Blueprints"/plugin;
    assert(!fs::exists(folder) && !fs::exists(preview));
    fs::create_directories(folder);
    fs::create_directories(preview);
    std::ofstream(folder/(plugin+L".uplugin"))<<"{}";
    Write(preview/L"DA_ModConfig.uasset",config);
    return preview;
}

Mod Page(const wchar_t* plugin=L"Demo") {
    auto mods=DiscoverMods();
    for (auto& mod : mods) if (mod.id==std::wstring(L"@plugin/")+plugin) return mod;
    assert(false);
    return {};
}

void Demo(const wchar_t* exe, bool resume) {
    RF_BPValue numbers[]={{RF_BP_INT,-2},{RF_BP_INT,37},{RF_BP_INT,50}};
    RF_BPValue speeds[]={{RF_BP_FLOAT,0,2.5f},{RF_BP_FLOAT,0,5.0f}};
    RF_BPValue messages[]={Text(L"text"),Text(L"\u2605 Test")};
    RF_BPField fields[]={{L"Switch",RF_BP_BOOL},{L"Count",RF_BP_INT,3,numbers},
                         {L"Speed",RF_BP_FLOAT,2,speeds},{L"Message",RF_BP_STRING,2,messages}};
    Actor actor{{{RF_BP_BOOL,0},numbers[1],speeds[1],messages[0]}};
    auto provider=actor.Provider(L"Demo",fields);
    if (resume) {
        actor.token=api->registerProvider(&provider);
        assert(actor.token && actor.writes==1 && actor.state[1].number==-2 &&
               actor.state[2].decimal==2.5f && !wcscmp(actor.state[3].text,messages[1].text));
        auto fresh=Page();
        assert(!fresh.readOnly && fresh.fields[3].active==1);
        assert(api->unregisterProvider(actor.token));
        return;
    }
    auto original=Fixture{}.Config();
    auto preview=Prepare(L"Demo",original);
    auto snapshot=preview/L"DA_ModConfig.uasset";
    auto profile=ValuesFile(GameBin(),L"Demo",false,true);
    auto legacy=Page();
    assert(legacy.readOnly && legacy.fields.size()==5 && !Commit(legacy,1,0));
    assert(!fs::exists(profile));
    auto invalid=provider;
    invalid.apply=nullptr;
    assert(!api->registerProvider(&invalid));
    invalid=provider;
    invalid.plugin=L"../Demo";
    assert(!api->registerProvider(&invalid));
    fields[0].key=L"Missing";
    assert(!api->registerProvider(&provider));
    fields[0].key=L"Switch";
    fields[0].type=RF_BP_STRING;
    assert(!api->registerProvider(&provider));
    fields[0].type=RF_BP_BOOL;
    speeds[1].decimal=10; // missing authored default
    assert(!api->registerProvider(&provider));
    speeds[1].decimal=5;
    actor.failRead=true;
    assert(!api->registerProvider(&provider));
    actor.failRead=false;
    actor.state[0].type=RF_BP_INT;
    assert(!api->registerProvider(&provider));
    actor.state[0].type=RF_BP_BOOL;
    actor.state[0].number=2;
    assert(!api->registerProvider(&provider));
    actor.state[0].number=0;
    actor.token=api->registerProvider(&provider);
    assert(actor.token && !api->registerProvider(&provider));
    auto fieldPage=[] {
        for (auto& mod:FieldMods()) if (mod.id==L"@plugin/Demo") return mod;
        assert(false);
        return Mod{};
    };
    assert(fieldPage().live && fieldPage().fields[0].saved==0);
    actor.state[0].number=1;
    assert(fieldPage().fields[0].saved==1);
    actor.state[0].number=0;
    actor.failRead=true;
    assert(fieldPage().readOnly && !fieldPage().live);
    actor.failRead=false;
    auto page=Page();
    assert(!page.readOnly && page.live && page.fields.size()==4 && !actor.writes);
    assert(page.fields[0].initial==1 && page.fields[0].saved==0);
    assert(!Commit(page,-1,0) && !Commit(page,2,2));
    actor.reject=true;
    assert(!Commit(page,0,1) && !page.fields[0].saved && !fs::exists(profile));
    actor.reject=false;
    actor.ignore=true;
    assert(!Commit(page,0,1) && !page.fields[0].saved && !fs::exists(profile));
    actor.ignore=false;
    actor.partial=true;
    assert(!Commit(page,0,1) && !actor.state[0].number && !fs::exists(profile));

    assert(Commit(page,1,0) && actor.state[1].number==-2);
    assert(Commit(page,2,0) && actor.state[2].decimal==2.5f);
    assert(Commit(page,3,1) && !wcscmp(actor.state[3].text,messages[1].text));
    RF_Value out{};
    assert(values->read(page.id.c_str(),L"Count",&out) && out.type==RF_INT && out.number==-2);
    assert(values->read(page.id.c_str(),L"Speed",&out) && out.type==RF_STRING && !wcscmp(out.text,L"2.5"));
    auto saved=Load(profile);
    assert(_wspawnl(_P_WAIT,exe,L"BlueprintConfigTests",L"--resume",nullptr)==0);
    int before=actor.writes;
    actor.state[0].number=1;
    assert(!Commit(page,1,2) && actor.writes==before);
    actor.state[0].number=0;
    Write(snapshot,Fixture{}.Config(1));
    assert(!Commit(page,1,2) && actor.writes==before && Page().readOnly);
    Write(snapshot,original);
    Write(profile,Bytes{'x'});
    assert(!Commit(page,1,2) && actor.writes==before && Page().readOnly);
    Write(profile,saved);
    auto receipt=GameBin()/L"vortex.deployment.bp-config-test.json";
    assert(!fs::exists(receipt));
    std::ofstream(receipt)<<R"({"files":[{"relPath":"reFramework/Blueprints/Demo/reFramework.values"}]})";
    assert(!Commit(page,1,2) && actor.writes==before && Page().readOnly);
    assert(fs::remove(receipt));
    auto locked=CreateFileW(profile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    assert(locked!=INVALID_HANDLE_VALUE);
    assert(!RestoreAllDefaults(page) && actor.writes==before+2);
    CloseHandle(locked);
    assert(!actor.state[0].number && actor.state[1].number==-2 && saved==Load(profile));

    auto old=actor.token;
    assert(api->unregisterProvider(old) && !api->unregisterProvider(old));
    assert(fieldPage().readOnly && !fieldPage().live);
    assert(!Commit(page,0,1) && Page().readOnly);
    actor.state={{RF_BP_BOOL,1},numbers[1],speeds[1],messages[0]};
    actor.token=api->registerProvider(&provider);
    assert(actor.token && actor.token!=old && !actor.state[0].number && actor.state[1].number==-2);
    assert(actor.state[2].decimal==2.5f && !wcscmp(actor.state[3].text,messages[1].text));
    assert(!Commit(page,0,1)); // stale registration
    page=Page();
    before=actor.writes;
    assert(RestoreAllDefaults(page) && actor.writes==before+1);
    assert(actor.state[0].number==1 && actor.state[1].number==37 &&
           actor.state[2].decimal==5 && !wcscmp(actor.state[3].text,L"text"));
    assert(!PendingRestart({page}) && original==Load(snapshot));
    // The actor may return to defaults outside the MCM. A confirmed reset
    // must still retire the older saved override without a redundant apply.
    assert(Commit(page,0,0));
    actor.state[0].number=1;
    page=Page();
    before=actor.writes;
    assert(RestoreAllDefaults(page) && actor.writes==before);
    assert(api->unregisterProvider(actor.token));
    actor.token=api->registerProvider(&provider);
    assert(actor.token && actor.state[0].number==1 && actor.writes==before);
    page=Page();
    actor.failRead=true;
    assert(Page().readOnly && !Commit(page,0,0));
    actor.failRead=false;
    actor.partial=actor.refuseRollback=true;
    assert(!Commit(page,0,0) && Page().readOnly);
    assert(api->unregisterProvider(actor.token));
    actor.reject=actor.refuseRollback=false;
    actor.token=api->registerProvider(&provider);
    assert(actor.token && actor.state[0].number==1);
    page=Page();
    DropBlueprintConfigs(GetModuleHandleW(nullptr));
    assert(!Commit(page,0,0) && Page().readOnly);
    Write(profile,Bytes{'x'});
    assert(!api->registerProvider(&provider) && Page().readOnly);
}

// A minimal raw single-chunk v2 archive. No codec, provider files, or
// exported defaults are present in the test tree.
void Automatic() {
    const auto bin=GameBin();
    const auto root=bin.parent_path().parent_path()/"Mods/Auto";
    const auto base=root/"Content/Paks/WindowsNoEditor/AutoEnd-WindowsNoEditor";
    const auto preview=bin/"reFramework/Blueprints/Auto";
    fs::create_directories(base.parent_path());
    std::ofstream(root/"Auto.uplugin")<<"{}";
    Bytes asset=Fixture{}.Config();
    std::string old="/Demo/", replacement="/Auto/";
    auto pos=std::search(asset.begin(),asset.end(),old.begin(),old.end());
    assert(pos!=asset.end());
    std::copy(replacement.begin(),replacement.end(),pos);

    // One filename in the directory table, pointing to export zero.
    Bytes directory(32);
    Set(directory,8,1);
    Set(directory,24,1);
    constexpr char name[]="DA_ModConfig.uasset";
    Set(directory,28,sizeof name);
    directory.insert(directory.end(),name,name+sizeof name);
    Bytes toc(178);
    std::memcpy(toc.data(),"-==--==--==--==-",16);
    Set(toc,16,2);
    Set(toc,20,144);
    Set(toc,24,1);
    Set(toc,28,1);
    Set(toc,32,12);
    Set(toc,44,65536);
    Set(toc,48,directory.size());
    Set(toc,80,8);
    Set(toc,152,2,4,true);
    Set(toc,161,asset.size(),5,true);
    Set(toc,171,asset.size(),3);
    Set(toc,174,asset.size(),3);
    toc.insert(toc.end(),directory.begin(),directory.end());
    auto hash=cooked::ChunkHash(asset);
    toc.insert(toc.end(),hash.begin(),hash.end());
    toc.resize(178+directory.size()+33);
    const auto ucas=base.wstring()+L".ucas";
    Write(base.wstring()+L".utoc",toc);
    Write(base.wstring()+L".pak",Bytes{1});
    Write(ucas,asset);
    assert(!fs::exists(preview) && Page(L"Auto").readOnly);
    const auto defaults=ExtractClientDefaults(L"Auto");
    assert(defaults.config==asset && defaults.data.options.size()==4);
    assert(ExtractClientDefaults(L"../Auto").config.empty());
    Actor actor{{{RF_BP_BOOL,1}}};
    RF_BPField field{L"Switch",RF_BP_BOOL};
    auto apiInput=actor.Provider(L"Auto",&field);
    assert(!api->registerProvider(&apiInput)); // ordinary SDK still needs the explicit snapshot
    actor.token=RegisterClientConfig(&apiInput,defaults);
    auto running=FieldMods();
    bool connected=false;
    for (const auto& mod:running) if (mod.id==L"@plugin/Auto")
        connected=mod.live && !mod.readOnly && mod.description.find(L"Enable the group")==std::wstring::npos;
    assert(connected);
    auto page=Page(L"Auto");
    assert(actor.token && !page.readOnly && page.fields.size()==1 && page.fields[0].initial==1);
    assert(Commit(page,0,0) && !actor.state[0].number);
    const auto profile=ValuesFile(bin,L"Auto",false,true);
    assert(fs::exists(profile) && !fs::exists(preview) && Load(ucas)==asset);
    assert(api->unregisterProvider(actor.token));
    actor.state[0].number=1;
    actor.token=RegisterClientConfig(&apiInput,defaults);
    assert(actor.token && !actor.state[0].number && !Commit(page,0,1));
    page=Page(L"Auto");
    assert(RestoreAllDefaults(page) && actor.state[0].number);
    auto saved=Load(profile);
    auto corrupt=asset;
    corrupt.back()^=1;
    Write(ucas,corrupt);
    assert(ExtractClientDefaults(L"Auto").config.empty());
    assert(Page(L"Auto").readOnly && !Commit(page,0,0) && saved==Load(profile));
    assert(api->unregisterProvider(actor.token) && !RegisterClientConfig(&apiInput,defaults));
    Write(ucas,asset);
    toc.resize(150);
    Write(base.wstring()+L".utoc",toc);
    assert(ExtractClientDefaults(L"Auto").config.empty());
    std::cout<<"Automatic Blueprint archive settings, persistence, reset, and invalidation passed\n";
}

void Inspected(const fs::path& party, const fs::path& commands) {
    auto partyAsset=Load(party);
    auto preview=Prepare(L"PartyModMenu",partyAsset);
    RF_BPValue names[]={Text(L"Party Mod Manager"),Text(L"Party")};
    RF_BPField keys[]={{L"MemberControl",RF_BP_BOOL},{L"OverrideOptions",RF_BP_BOOL},
        {L"DebugOptions",RF_BP_BOOL},{L"BrokenOptions",RF_BP_BOOL},{L"CommandMenuName",RF_BP_STRING,2,names}};
    Actor host{{{RF_BP_BOOL,0},{RF_BP_BOOL,1},{RF_BP_BOOL,0},{RF_BP_BOOL,0},names[0]}};
    auto provider=host.Provider(L"PartyModMenu",keys);
    assert(Page(provider.plugin).readOnly);
    host.token=api->registerProvider(&provider);
    auto mod=Page(provider.plugin);
    assert(host.token && !mod.readOnly && mod.fields.size()==5);
    for (auto& field : mod.fields) assert(field.saved==field.initial);
    assert(Commit(mod,0,1) && host.state[0].number && RestoreAllDefaults(mod) && !host.state[0].number);
    assert(api->unregisterProvider(host.token) && Load(preview/L"DA_ModConfig.uasset")==partyAsset);

    auto commandAsset=Load(commands);
    Prepare(L"FF7RModToolsAPI",commandAsset);
    RF_BPValue choices[]={{RF_BP_FLOAT,0,3},{RF_BP_FLOAT,0,5}};
    RF_BPField key{L"DebugInputTimer",RF_BP_FLOAT,2,choices};
    Actor command{{choices[1]}};
    auto subset=command.Provider(L"FF7RModToolsAPI",&key);
    command.token=api->registerProvider(&subset);
    mod=Page(subset.plugin);
    assert(command.token && mod.fields.size()==1 && mod.fields[0].initial==1);
    assert(Commit(mod,0,0) && command.state[0].decimal==3);
    assert(RestoreAllDefaults(mod) && command.state[0].decimal==5);
    assert(api->unregisterProvider(command.token));
    std::cout<<"PMM and Command Menu inspected defaults verified with test providers\n";
}
}

int wmain(int argc,wchar_t** argv) {
    assert(api && !RF_GetBlueprintConfig(2) && api->size==sizeof(RF_BlueprintConfig));
    const bool resume=argc==2 && !wcscmp(argv[1],L"--resume");
    Demo(argv[0],resume);
    if (resume) return 0;
    Automatic();
    if (argc==3) Inspected(argv[1],argv[2]);
    std::cout<<"Blueprint provider binding, live readback, rollback, and persistence passed\n";
}
