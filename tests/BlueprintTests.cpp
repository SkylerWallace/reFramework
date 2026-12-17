#include "Blueprints.h"
#include "BlueprintSettings.h"
#include "../tools/Cooked.h"
#include <cstring>
#include "Layouts.h"
#include "Management.h"
#include <cassert>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

namespace {
// Construct a minimal raw v2 package store with one export and two
// commands. The child can request a second bundle from its provider.
void Graph(const fs::path& base, bool child, unsigned bundles) {
    using namespace cooked;
    Bytes toc(212), header(96), asset(64+8*(bundles+2));
    const auto id=child ? 101 : 102;
    const auto graph=asset.size();
    const auto size=child ? 24 : 4;
    asset.resize(graph+size);
    Set(asset,48,64);
    Set(asset,52,graph);
    Set(asset,56,size);
    Set(asset,68,bundles==1 ? 2 : 1);
    if (bundles==2) {
        Set(asset,72,1);
        Set(asset,76,1);
    }
    if (child) {
        Set(asset,graph,1);
        Set(asset,graph+4,102);
        Set(asset,graph+12,1);
        Set(asset,graph+16,1);
        Set(header,72,1);
        Set(header,76,8);
        Set(header,80,102);
    }
    Set(header,8,1);
    Set(header,32,1);
    Set(header,36,id);
    Set(header,48,asset.size());
    Set(header,56,1);
    Set(header,60,bundles);
    std::memcpy(toc.data(),"-==--==--==--==-",16);
    Set(toc,16,2);
    Set(toc,20,144);
    Set(toc,24,2);
    Set(toc,28,2);
    Set(toc,32,12);
    Set(toc,44,65536);
    Set(toc,80,8);
    Set(toc,152,10,4,true);
    Set(toc,156,id);
    Set(toc,164,2,4,true);
    Set(toc,178,65536,5,true);
    Set(toc,200,header.size(),5);
    for (size_t i=0;i<2;++i) {
        auto length=i ? asset.size() : header.size();
        Set(toc,173+i*10,length,5,true);
        Set(toc,193+i*12,length,3);
        Set(toc,196+i*12,length,3);
    }
    auto write=[](const fs::path& file,const Bytes& b) {
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(b.data()),b.size());
    };
    header.insert(header.end(),asset.begin(),asset.end());
    write(base,toc);
    write(fs::path(base).replace_extension(".ucas"),header);
}

int calls;
bool Start(const Mod& mod, uintptr_t owner) {
    assert(owner == 37 && mod.id == L"probe" && mod.manager.actor == L"BP_Test");
    ++calls;
    return true;
}

int Find(const Registry& mods, const wchar_t* id) {
    for (int i=0; i<int(mods.size()); ++i) if (mods[i].id==id) return i;
    return -1;
}

fs::path Fixture(const fs::path& root, const char* id, const char* actor, const char* extra="") {
    const auto folder = root / id;
    const auto packs = folder / "Content/Paks/WindowsNoEditor";
    fs::create_directories(packs);
    std::ofstream(folder / (std::string(id)+".uplugin")) << "{}";
    std::ofstream(folder / "reFramework.json")
        << "{\"schema\":2,\"id\":\"" << id << "\",\"name\":\"" << id
        << "\",\"description\":\"Test\",\"management\":{\"type\":\"blueprint\",\"actor\":\""
        << actor << "\"" << extra << "}}";
    for (auto name : {"test.utoc","test.pak","test.ucas"}) std::ofstream(packs / name) << name;
    return packs;
}
}

void SettingsTest(const fs::path& root) {
    using namespace settings::blueprint;
    Fixture(root,"typed","BP_RFSettings");
    Fixture(root,"empty","BP_Test",",\"settingsFunction\":true");
    fs::copy_file("../examples/RFSettings/reFramework.json",root/"typed/reFramework.json",
                  fs::copy_options::overwrite_existing);
    auto mods=DiscoverMods();
    assert(Find(mods,L"empty")==-1);
    auto& mod=mods.at(Find(mods,L"example.blueprint"));
    assert(mod.fields[mod.manager.first].saved);
    assert(mod.manager.settingsFunction && mod.manager.first==3 && mod.manager.followWorld);
    auto bad=mod.fields;
    bad.resize(3);
    assert(ValidInputs(bad));
    for (auto key : {L"sHowHints",L"Applied",L"one.two",L"2Bad",L"None"}) {
        bad[1].id=key;
        assert(!ValidInputs(bad));
    }

    auto decimal=mod;
    for (auto& f:decimal.fields) if (f.id==L"zoom" || f.id==L"Zoom") {
        f.decimal=true;
        f.choices[f.active]=L"-0.25";
    }
    SettingsFrame scalar;
    assert(scalar.Bind(decimal,L"Zoom","FloatProperty",0,4,0x80));
    assert(!SettingsFrame{}.Bind(decimal,L"Zoom","IntProperty",0,4,0x80));
    float amount{};
    std::memcpy(&amount,scalar.bytes.data(),sizeof amount);
    assert(amount==-0.25f);
    SettingsFrame frame;
    assert(frame.Bind(mod,L"Theme","StrProperty",0,16,0x80));
    assert(frame.Bind(mod,L"showhints","BoolProperty",16,1,0x80));
    assert(frame.Bind(mod,L"Zoom","IntProperty",20,4,0x80));
    assert(frame.Complete(3,24) && frame.Accepted());
    assert(frame.Bind(mod,L"Applied","BoolProperty",24,1,0x180));
    assert(frame.Complete(3,25) && !frame.Accepted());
    frame.bytes[24]=1;
    assert(frame.Accepted() && !frame.Complete(3,24));
    SettingsFrame::String theme{};
    int zoom{};
    std::memcpy(&theme,frame.bytes.data(),sizeof theme);
    std::memcpy(&zoom,frame.bytes.data()+20,4);
    assert(theme.count==5 && std::wstring(theme.data)==L"Blue" && zoom==6 && !frame.bytes[16]);
    assert(!SettingsFrame{}.Bind(mod,L"Theme","ObjectProperty",0,16,0x80));
    assert(!SettingsFrame{}.Bind(mod,L"Zoom","IntProperty",0,4,0x180));
    assert(!SettingsFrame{}.Bind(mod,L"Zoom","IntProperty",0,4,0x8000080));
    assert(!SettingsFrame{}.Bind(mod,L"Zoom","IntProperty",4,4,0x80));
    assert(!SettingsFrame{}.Bind(mod,L"Missing","BoolProperty",0,1,0x80));
    SettingsFrame duplicate;
    assert(duplicate.Bind(mod,L"Zoom","IntProperty",0,4,0x80));
    assert(!duplicate.Complete(3,4));
    assert(!duplicate.Bind(mod,L"Zoom","IntProperty",4,4,0x80));

    auto actor=mod;
    Field text{L"Nickname",L"Nickname",L"",Control::Dropdown,{L"Default"}};
    text.apply=Apply::Live;
    text.presentation=Presentation::Text;
    actor.fields.insert(actor.fields.begin(),text);
    ++actor.manager.first;
    auto page=actor;
    for (auto value:{L"One",L"Two",L"Three",L"",L"Default"}) {
        auto& name=page.fields[0];
        name.active=name.Stage(value);
        name.saved=name.active;
        page.fields[1].active=1-page.fields[1].active;
        page.fields[3].saved=1; // restart-only Theme
        assert(UpdateLiveInputs(actor,page));
        const auto& current=actor.fields[0];
        assert(current.choices[current.active]==value && current.choices.size()<=4);
        assert(actor.fields[1].active==page.fields[1].active && actor.fields[3].active==0);
        SettingsFrame delivered;
        assert(delivered.Bind(actor,L"Nickname","StrProperty",0,16,0x80));
        SettingsFrame::String received{};
        std::memcpy(&received,delivered.bytes.data(),sizeof received);
        assert(std::wstring(received.data)==value);
    }
    page.fields[0].active=page.fields[0].Stage(L"Rejected");
    page.fields[3].choices[0]=L"Changed";
    assert(!UpdateLiveInputs(actor,page) && actor.fields[0].active==0);

    static unsigned updates{};
    blueprintSettingsChanged=[](const Mod& page) {
        assert(page.fields[2].active==0);
        ++updates;
    };
    assert(Commit(mod,2,1) && mod.fields[2].Pending() && !updates);
    assert(Commit(mod,0,1) && Commit(mod,1,5) && updates==2);
    assert(RestoreAllDefaults(mod) && updates==3 && !mod.fields[0].active && mod.fields[1].active==4);
    assert(RestoreAllDefaults(mod) && updates==3);
    assert(mod.fields[1].page==L"Camera/Framing");
    assert(Commit(mod,0,1) && Commit(mod,1,5) && updates==5);
    assert(RestoreAllDefaults(mod,L"Camera") && updates==6);
    assert(mod.fields[0].active && mod.fields[1].active==4);
    assert(RestoreAllDefaults(mod) && updates==7);
    blueprintSettingsChanged=nullptr;
    auto off=mod;
    off.fields[off.manager.first].saved=0;
    assert(SaveManagement(mod,off));
}

int main() {
    using namespace settings::blueprint;
    Events events;
    assert(Add(events,L"PostInit") && Add(events,L"Shutdown") && Add(events,L"Activate"));
    assert(!Add(events,L"PostInit") && !Add(events,L"ExecConsoleCommand"));
    assert(Add(events,L"IsDeactivated") && Add(events,L"OpenWidget") && Add(events,L"OnNewChar"));
    Events called;
    assert(Initialize(events,[&](Event event,bool*) { called.push_back(event); return true; }));
    assert(called==Events({Event::IsDeactivated,Event::PostInit,Event::Activate}));
    called.clear();
    assert(!Initialize(events,[&](Event event,bool* out) {
        called.push_back(event);
        if (out) *out=true;
        return true;
    }));
    assert(called==Events({Event::IsDeactivated}));
    const auto bin=GameBin();
    const auto child=bin/"child.utoc", parent=bin/"parent.utoc";
    Graph(child,true,1);
    Graph(parent,false,1);
    assert(!CompatibleGraphs(child,parent));
    Graph(parent,false,2);
    assert(CompatibleGraphs(child,parent));
    std::ofstream(parent,std::ios::binary) << "truncated";
    assert(!CompatibleGraphs(child,parent));
    const auto root=bin.parent_path().parent_path() / "Mods";
    SettingsTest(root);
    const auto group=bin/"reFramework/Mods/PartyCompatibility";
    fs::create_directories(group);
    std::ofstream(group/"reFramework.json") << R"({"schema":2,"id":"reframework.party","name":"Party","description":"test","management":{"type":"legacyParty"}})";
    auto initial=DiscoverMods();
    auto groupIndex=Find(initial,L"reframework.party");
    assert(groupIndex>=0 && initial[groupIndex].manager.legacyParty);
    assert(BlueprintDigest(initial[groupIndex]).empty());
    const auto isolated=bin/"ownership";
    unsigned nextId=1;
    auto index=[](const fs::path& file,unsigned id) {
        fs::create_directories(file.parent_path());
        cooked::Bytes bytes(166);
        std::memcpy(bytes.data(),"-==--==--==--==-",16);
        cooked::Set(bytes,16,2);
        cooked::Set(bytes,20,144);
        cooked::Set(bytes,24,1);
        cooked::Set(bytes,32,12);
        cooked::Set(bytes,144,id);
        bytes[155]=2;
        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    };
    for (auto name : {"FF7RML","FF7RModToolsAPI","PartyModMenu"})
        index(isolated/"Mods"/name/"Content/Paks/WindowsNoEditor/main.utoc",nextId++);
    assert(PartyPackagesExclusive(isolated));
    auto bundled=isolated/"Mods/Other/Content/Paks/WindowsNoEditor/renamed.utoc";
    index(bundled,1);
    assert(!PartyPackagesExclusive(isolated));
    index(bundled,4);
    assert(PartyPackagesExclusive(isolated));
    auto patch=isolated/"Content/Paks/~reFramework/another.utoc";
    index(patch,2);
    assert(!PartyPackagesExclusive(isolated));
    index(patch,4); // A collision unrelated to the party group is allowed.
    assert(PartyPackagesExclusive(isolated));
    std::ofstream(patch)<<"invalid";
    assert(!PartyPackagesExclusive(isolated));
    std::string receipt;
    for (auto name : {"FF7RML","FF7RModToolsAPI","PartyModMenu"}) {
        auto folder=root/name;
        auto dir=folder/"Content/Paks/WindowsNoEditor";
        fs::create_directories(dir);
        auto descriptor=folder/(std::string(name)+".uplugin");
        std::ofstream(descriptor)<<"{}";
        for (auto path : {descriptor,dir/"a.utoc",dir/"a.pak",dir/"a.ucas"}) {
            if (path!=descriptor) std::ofstream(path)<<name;
            auto hash=Digest(path);
            for (wchar_t digit : hash) receipt.push_back(static_cast<char>(digit));
        }
    }
    std::ofstream(group/"contracts.sha256",std::ios::binary)<<receipt;
    assert(BlueprintDigest(initial[groupIndex]).size()==64);
    std::ofstream(root/"PartyModMenu/Content/Paks/WindowsNoEditor/a.pak")<<"changed";
    assert(BlueprintDigest(initial[groupIndex]).empty());
    fs::rename(root/"FF7RML",root/"inactive");
    fs::create_directories(root / "Legacy");
    std::ofstream(root / "Legacy/Legacy.uplugin")
        << R"({"FriendlyName":"Legacy actor","Plugins":[{"Name":"FF7RML","Enabled":true},{"Name":"FF7RModToolsAPI","Enabled":false}]})";
    Fixture(root,"probe","BP_Test");
    Fixture(root,"unsafe","BP_Test",",\"callbacks\":[\"Unknown\"]");
    Fixture(root,"invalid","../Other");
    Fixture(root,"hot","BP_Test",",\"hot\":true");
    Fixture(root,"missing","BP_Test",",\"autoStart\":false,\"requires\":[\"absent\"]");
    Fixture(bin / "reFramework/Mods","wrongroot","BP_Test");
    auto changed=Fixture(root,"changed","BP_Test",",\"autoStart\":false");
    auto extra=Fixture(root,"extra","BP_Test");
    std::ofstream(extra / "other.pak") << "ambiguous";
    auto mods=DiscoverMods();
    assert(Find(mods,L"invalid")==-1 && Find(mods,L"hot")==-1 && Find(mods,L"wrongroot")==-1);
    assert(Find(mods,L"unsafe")==-1);
    int legacy=Find(mods,L"@plugin/Legacy");
    assert(legacy>=0 && mods[legacy].readOnly && mods[legacy].name==L"Legacy actor");
    assert(mods[legacy].fields.size()==2 && mods[legacy].fields[1].choices[0]==L"Missing");
    fs::create_directories(root/"FF7RML");
    std::ofstream(root/"FF7RML/FF7RML.uplugin")
        << R"({"FriendlyName":"reFramework experimental legacy provider"})";
    auto independent=DiscoverMods();
    const auto& dependency=independent.at(Find(independent,L"@plugin/Legacy")).fields.at(1);
    assert(dependency.label==L"Independent provider" && dependency.choices[0]==L"Installed");
    std::wstring error;
    for (auto id : {L"missing",L"extra"}) {
        int i=Find(mods,id);
        assert(i>=0 && !Manage(mods,i,0,1,error));
    }
    for (auto id : {L"probe",L"changed"}) {
        int i=Find(mods,id);
        assert(i>=0 && bool(mods[i].fields[0].saved)==(std::wstring(id)==L"probe") && !mods[i].manager.hot);
        assert(Manage(mods,i,0,1,error));
        assert(!mods[i].fields[0].active && mods[i].fields[0].saved);
    }
    assert(PendingRestart(mods) && calls==0);
    std::ofstream(changed / "test.ucas",std::ios::app) << "modified";
    SetBlueprintHost(Start,37);
    BootMods();
    BootMods();
    SetBlueprintHost(nullptr,0);
    assert(calls==1);
    auto after=DiscoverMods();
    int probe=Find(after,L"probe");
    assert(after.at(probe).fields[0].active && !after.at(Find(after,L"changed")).fields[0].active);
    assert(!StartBlueprint(after[probe]));
    assert(Manage(after,probe,0,0,error) && PendingRestart(after));
    assert(after[probe].fields[0].active && !after[probe].fields[0].saved);
}
