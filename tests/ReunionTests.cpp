// Runs in an empty disposable End/Binaries/Win64 tree. The optional
// --reference check uses *copies* of the audited plugins and no game code.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Blueprints.h"
#include "BlueprintArchive.h"
#include "LegacyDiscovery.h"
#include "Management.h"
#include "Profiles.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
using namespace settings::blueprint;

void Put(const fs::path& file,const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    out<<text;
    assert(out.good());
}

int Group(const Registry& mods) {
    for (size_t i=0;i<mods.size();++i)
        if (mods[i].id==L"reframework.reunion") return static_cast<int>(i);
    return -1;
}

void Lifecycle() {
    std::vector<std::pair<size_t,Event>> seen;
    auto dispatch=[&](size_t i,Event e){ seen.emplace_back(i,e); return true; };
    assert(!ActivateClients(0,dispatch) && seen.empty());
    assert(ActivateClients(3,dispatch) && seen.size()==15);
    for (size_t i=0;i<seen.size();++i) {
        assert(seen[i].first==i%3 && size_t(seen[i].second)==i/3);
    }
    seen.clear();
    assert(!ActivateClients(2,[&](size_t i,Event e) {
        dispatch(i,e);
        return !(i==1 && e==Event::PostInit);
    }));
    assert(seen.size()==4);
}

void CookedImports() {
    using settings::blueprint_archive::ImportsModActor;
    cooked::Bytes b(100);
    cooked::Set(b,52,64);
    cooked::Set(b,56,36);
    cooked::Set(b,64,2);
    cooked::Set(b,68,42,8);
    cooked::Set(b,76,1);
    // Parent bytes in a bundle arc are not a package dependency.
    cooked::Set(b,80,0x99ac055ead9c7a4cULL,8);
    cooked::Set(b,88,12,8);
    assert(!ImportsModActor(b));
    cooked::Set(b,88,0x99ac055ead9c7a4cULL,8);
    assert(ImportsModActor(b));
    cooked::Set(b,96,0xffffffff);
    assert(!ImportsModActor(b));
    b.pop_back();
    assert(!ImportsModActor(b));
}

void Rules(const fs::path& bin,const fs::path& root) {
    const auto plugin=root/"Extra/Extra.uplugin";
    Put(plugin,R"({"CanContainContent":true,"Plugins":[{"Name":"FF7RML","Enabled":true}]})");
    bool graph{};
    assert(legacy::StandardClient(plugin,&graph) && !graph);
    auto mods=DiscoverMods();
    assert(Group(mods)<0 && mods.size()==1 && mods.front().readOnly);
    assert(mods.front().fields.front().choices.front()==L"Reunion client");
    Put(plugin,R"({"CanContainContent":true,"Plugins":[{"Name":"FF7RML","Enabled":false}]})");
    assert(!legacy::StandardClient(plugin,&graph));
    Put(plugin,R"({"CanContainContent":true})");
    assert(!legacy::StandardClient(plugin));
    assert(legacy::StandardClient(plugin,&graph) && graph);
    Put(plugin,R"({"CanContainContent":true,"Plugins":[]})");
    assert(!legacy::StandardClient(plugin,&graph));
    Put(plugin,R"({"CanContainContent":true,"Modules":[],"Plugins":[{"Name":"FF7RML"}]})");
    assert(!legacy::StandardClient(plugin));
    Put(plugin,R"({"CanContainContent":true,"Plugins":[{"Name":"FF7RML"},{"Name":"Unknown"}]})");
    assert(!legacy::StandardClient(plugin));
    const auto rule=bin/"reFramework/Compatibility/extra.json";
    const auto base=R"({"schema":1,"name":"Extra","id":"extra","file":"Extra.uplugin","sha256":")"+
        std::string(64,'1')+R"(","note":"Test","adapter":"reunionActor","bundleSha256":")"+
        std::string(64,'2')+R"(","actor":")";
    Put(rule,base+"BP_Extra\"}");
    std::vector<legacy::Finding> warnings;
    assert(legacy::Database(bin,warnings).back().actor==L"BP_Extra" && warnings.empty());
    Put(rule,base+"../Bad\"}");
    legacy::Database(bin,warnings);
    assert(warnings.size()==1);
    Put(root/"Dresscode/Dresscode.uplugin",R"({"Plugins":[{"Name":"FF7RML"}]})");
    for (const auto& mod:DiscoverMods()) assert(!mod.reunionWardrobe);
    Put(root/"PartyModMenu/PartyModMenu.uplugin","{}");
    assert(InspectReunion(bin).status==L"Missing provider");
    Put(root/"FF7RML/FF7RML.uplugin","{}");
    assert(InspectReunion(bin).status==L"Missing commands");
    Put(root/"FF7RModToolsAPI/FF7RModToolsAPI.uplugin","{}");
    assert(InspectReunion(bin).status==L"Other provider");
    assert(Group(DiscoverMods())<0);
}

unsigned calls{};
bool Started(const Mod& mod,uintptr_t) {
    ++calls;
    return mod.manager.reunion==PartyClients();
}

// The third client has fake content. Exercise discovery and approval
// invalidation only. Never mount or run the fixture.
void AdditionalClient(const fs::path& bin,const fs::path& root) {
    const auto extra=root/"Extra";
    Put(extra/"Extra.uplugin",R"({"CanContainContent":true,"Plugins":[{"Name":"FF7RML","Enabled":true}]})");
    const auto folder=extra/"Content/Paks/WindowsNoEditor";
    for (auto ext : {"pak","utoc","ucas"})
        Put(folder/(std::string("ExtraEnd-WindowsNoEditor.")+ext),"fixture");
    assert(InspectReunion(bin).clients==PartyClients());
    const auto rule=bin/"reFramework/Compatibility/extra.json";
    Put(rule,R"({"schema":1,"id":"extra","name":"Extra","file":"Extra.uplugin",
        "sha256":"3e081c81270a5eac755cad8ad903e82da5e2cd3e7087320d9be92854172fe595",
        "bundleSha256":"01ab5a9a323a09161de528269f78a243f91550858de424f488ce54f094f7216f",
        "note":"Test fixture","adapter":"reunionActor","actor":"BP_Extra"})");
    auto expected=PartyClients();
    expected.push_back({L"Extra",L"BP_Extra"});
    assert(InspectReunion(bin).clients==expected);
    auto mods=DiscoverMods();
    assert(Group(mods)>=0 && mods.at(Group(mods)).fields.front().saved);
    // A newly verified client joins the internal group automatically.
    assert(InspectReunion(bin).detail.find(L"automatically")!=std::wstring::npos);
    std::wstring error;
    assert(!Manage(mods,Group(mods),0,0,error));
    const auto repeat=rule.parent_path()/"repeated.json";
    fs::copy_file(rule,repeat);
    assert(InspectReunion(bin).clients.empty());
    fs::remove(repeat);
    Put(folder/"ExtraEnd-WindowsNoEditor.pak","changed");
    assert(InspectReunion(bin).clients.empty());
    fs::remove(rule);
    auto restored=DiscoverMods();
    assert(Group(restored)>=0 && restored.at(Group(restored)).fields.front().saved);
}

// Run against copies of the original Reunion and Dresscode plugins, without
// the independent provider. Confirm that no competing group is scheduled.
void Original(const fs::path& bin) {
    auto plan=InspectReunion(bin);
    assert(plan.status==L"Original Reunion" && plan.clients.empty() && plan.digest.empty());
    auto mods=DiscoverMods();
    assert(Group(mods)<0);
    int wardrobes=0;
    for (const auto& mod:mods) if (mod.reunionWardrobe) {
        assert(mod.readOnly && !mod.Managed() && !mod.live);
        ++wardrobes;
    }
    assert(wardrobes==1);
    SetBlueprintHost(Started,1);
    BootMods();
    SetBlueprintHost(nullptr,0);
    assert(!calls);
    std::puts("Original Reunion retains sole ownership of Dresscode");
}

void Reference(const fs::path& bin,const fs::path& root) {
    auto plan=InspectReunion(bin);
    assert(plan.clients==PartyClients() &&
        plan.digest==L"8335ec4511f95d73fa24fe6001fe982a1dfdd8efeafc00c97215cb4bd997521d");
    auto mods=DiscoverMods();
    const auto group=Group(mods);
    assert(group>=0 && mods.at(group).fields.front().saved);
    std::wstring error;
    assert(mods[group].internal && !Manage(mods,group,0,0,error) && !calls);
    assert(GroupedOrder(mods,Resolve(mods)).empty());
    auto prepared=bin/"reFramework/Mods/PartyCompatibility";
    fs::create_directories(prepared);
    assert(Group(DiscoverMods())<0);
    fs::remove(prepared);
    fs::rename(root/"PartyModMenu",bin/"HeldParty");
    auto single=DiscoverMods();
    assert(Group(single)>=0 && single.at(Group(single)).manager.reunion.size()==1);
    assert(single.at(Group(single)).fields.front().saved);
    assert(!Manage(mods,group,0,0,error));
    fs::rename(bin/"HeldParty",root/"PartyModMenu");
    auto duplicate=root/"Duplicate/duplicate.utoc";
    fs::create_directories(duplicate.parent_path());
    fs::copy_file(root/"PartyModMenu/Content/Paks/WindowsNoEditor/PartyModMenuEnd-WindowsNoEditor.utoc",duplicate);
    assert(BlueprintDigest(mods.at(group)).empty());
    fs::remove(duplicate);
    assert(BlueprintDigest(mods.at(group))==plan.digest);
    auto client=root/"PartyModMenu/Content/Paks/WindowsNoEditor/PartyModMenuEnd-WindowsNoEditor.pak";
    fs::rename(client,bin/"original.pak");
    Put(client,"changed");
    assert(Group(DiscoverMods())<0);
    fs::remove(client);
    fs::rename(bin/"original.pak",client);
    SetBlueprintHost(Started,1);
    BootMods();
    BootMods();
    assert(calls==1);
    SetBlueprintHost(nullptr,0);
    AdditionalClient(bin,root);
    assert(!fs::exists(prepared) && !fs::exists(root/"PartyModMenu/reFramework.json"));
    std::puts("Audited group, automatic startup, internal grouping, rollback, ownership, and once-only registration passed");
}
}

int main(int argc,char** argv) {
    const auto bin=GameBin();
    const auto root=bin.parent_path().parent_path()/"Mods";
    Put(bin/"reFramework.portable","");
    Lifecycle();
    CookedImports();
    if (argc==2 && std::string(argv[1])=="--reference") Reference(bin,root);
    else if (argc==2 && std::string(argv[1])=="--original") Original(bin);
    else Rules(bin,root);
    std::puts("Reunion discovery, descriptor rules, and lifecycle passed");
}
