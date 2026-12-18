// The runner lives in a new End/Binaries/Win64 tree for every build.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "LegacyDiscovery.h"
#include "Libraries.h"
#include "Management.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
using namespace settings::mcm::legacy;
using Findings = std::vector<Finding>;

void Put(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path,std::ios::binary);
    out << bytes;
    assert(out.good());
}

bool Has(const Findings& found, const wchar_t* name, const wchar_t* status) {
    return std::any_of(found.begin(),found.end(),[&](const Finding& f) {
        return f.label == name && f.status == status;
    });
}

std::string RuleFor(const fs::path& file, const std::string& id, const std::string& extra = "") {
    auto hash = Digest(file);
    assert(hash.size() == 64);
    std::string hex;
    for (auto c : hash) hex.push_back(static_cast<char>(c));
    return R"({"schema":1,"name":"Fixture","note":"Read only","file":")" +
        file.filename().string() + R"(","id":")" + id + R"(","sha256":")" +
        hex + "\"" + extra + "}";
}

void Run() {
    auto bin = GameBin();
    auto end = bin.parent_path().parent_path();
    auto library = end.parent_path().parent_path() / "ExternalLegacy";
    auto rules = bin / "reFramework/Compatibility";
    auto local = bin / "reFramework/Mods";
    auto plugin = end / "Mods/Old/Old.uplugin";
    auto client = bin / "ue4ss/Mods/Sample/dlls/main.dll";
    // Built-in file identities are informational. A known filename or
    // component of another download must never grant execution.
    Findings warnings;
    const auto defaults = Database(bin,warnings);
    assert(warnings.empty());
    for (const auto& rule : defaults) {
        assert(rule.sha256.size()==64 && rule.sha256.find_first_not_of(L"0123456789abcdef")==rule.sha256.npos);
        assert(!rule.initializeAsi && rule.actor.empty());
        assert(std::count_if(defaults.begin(),defaults.end(),[&](const auto& other) {
            return rule.id == other.id || (rule.file == other.file && rule.sha256 == other.sha256);
        }) == 1);
        if (!rule.sibling.empty()) {
            assert(std::any_of(defaults.begin(),defaults.end(),[&](const auto& other) {
                return other.id == rule.sibling && other.sibling == rule.id;
            }));
        }
        for (const auto& dependency : rule.dependencies)
            assert(std::any_of(defaults.begin(),defaults.end(),[&](const auto& other){ return other.id == dependency; }));
    }
    Put(bin / "dstorage.dll","not a candidate");
    Put(bin / "reFramework.dll","host");
    Put(local / "Managed/reFramework.json","{}");
    Put(local / "Managed/plugin.asi","already managed");
    Put(local / "Ignored/nested/unknown.dll","out of scope");
    assert(Inspect(bin).empty());
    Put(bin/"scripts/OtherLoader.asi","external");
    Put(bin/"plugins/Unrelated.dll","helper");
    Put(bin/"asi/Subfolder/Hidden.asi","out of scope");
    Put(bin/"D3D11.dll","not a real proxy");
    auto external = Inspect(bin);
    assert(Has(external,L"OtherLoader.asi",L"Unlisted"));
    assert(Has(external,L"D3D11.dll",L"Unlisted"));
    assert(external.size()==2 && !GetModuleHandleW((bin/"scripts/OtherLoader.asi").c_str()));
    Put(bin/"plugins/d3d11.dll","another owner");
    assert(Has(Inspect(bin),L"D3D11.dll",L"Proxy name clash"));
    fs::remove(bin/"scripts/OtherLoader.asi");
    fs::remove(bin/"plugins/d3d11.dll");
    fs::remove(bin/"D3D11.dll");

    Put(plugin,R"({"FriendlyName":"Old"})");
    Put(client,"sample");
    const auto original = Digest(client);
    const auto definition = RuleFor(client,"fixture",
        R"(,"version":"2","requires":["old"],"conflicts":["other"])");
    Put(rules / "sample.json",definition);
    auto result = Inspect(bin);
    assert(Has(result,L"Fixture",L"Check requirements"));
    assert(Has(result,L"Old.uplugin",L"Unlisted"));
    Put(rules / "old.json",RuleFor(plugin,"old"));
    result = Inspect(bin);
    assert(Has(result,L"Fixture",L"Descriptor match"));
    assert(Has(result,L"Fixture",L"File match"));

    Put(rules / "old.json",RuleFor(plugin,"old",R"(,"oneOf":["a","b"])"));
    assert(Has(Inspect(bin),L"Fixture",L"Check requirements"));
    Put(rules / "old.json",RuleFor(plugin,"old",R"(,"oneOf":["a","fixture"])"));
    assert(!Has(Inspect(bin),L"Fixture",L"Check requirements"));

    auto other = bin / "Other.asi";
    fs::copy_file("LegacyExample.asi",other);
    Put(rules / "other.json",RuleFor(other,"other"));
    assert(Has(Inspect(bin),L"Fixture",L"Check conflict"));
    assert(!GetModuleHandleW(L"Other.asi"));
    Put(rules / "collision.json",definition);
    assert(Has(Inspect(bin),L"main.dll",L"Ambiguous rules"));
    Put(rules / "collision.json",RuleFor(client,"owner",R"(,"activate":true)"));
    Put(rules / "invalid.json","{");
    Put(rules / "invalid-path.json",R"({"schema":1,"id":"x","file":"../app.dll","name":"x","note":"x","sha256":")" +
        std::string(64,'0') + "\"}");
    result = Inspect(bin);
    assert(std::count_if(result.begin(),result.end(),[](const auto& f){return f.status==L"Invalid";})==3);
    assert(Has(result,L"Fixture",L"Check conflict"));
    Put(client,"different");
    assert(Has(Inspect(bin),L"main.dll",L"Unknown build"));
    Put(client,"sample");

    Put(library / "Mods/Addon/Old.uplugin",ReadConfig(plugin));
    Put(library / "Mods/Addon/dinput8.dll","second");
    Put(bin / "dinput8.dll","first");
    assert(!Has(Inspect(bin),L"dinput8.dll",L"Proxy name clash"));
    Put(bin / "reFramework.library.txt",library.u8string());
    result = Inspect(bin);
    assert(Has(result,L"Fixture",L"Multiple copies"));
    assert(Has(result,L"dinput8.dll",L"Proxy name clash"));
    auto book = ReadLibraries(bin);
    std::wstring error;
    assert(StageLibraries(book, {true,{{library,false}}},error,[] {return true;}));
    assert(FinishLibraries(false));
    assert(!Has(Inspect(bin),L"dinput8.dll",L"Proxy name clash"));
    assert(!Has(Inspect(bin),L"Fixture",L"Multiple copies"));
    Put(end / "Mods/PartyModMenu/PartyModMenu.uplugin","{}");
    assert(Has(Inspect(bin),L"PartyModMenu.uplugin",L"Unknown build"));
    Put(end / "Content/Paks/~mods/StoryStepsCore_P.utoc","unverified");
    assert(Has(Inspect(bin),L"StoryStepsCore_P.utoc",L"Unknown build"));

    Put(bin / "xinput1_3.dll","other proxy");
    Put(end / "Mods/Dresscode/Dresscode.uplugin","{}");
    Put(end / "Content/Paks/~mods/PartyFix_P.utoc","different index");
    Put(client.parent_path() / "PartyBossWarpFix.dll","different companion");
    result = Inspect(bin);
    for (auto file : {L"xinput1_3.dll", L"Dresscode.uplugin", L"PartyFix_P.utoc", L"PartyBossWarpFix.dll"})
        assert(Has(result,file,L"Unknown build"));

    // Two unrelated modules can have the same main.dll name. A matching
    // helper in the wrong directory must not complete a module.
    auto host = bin / "ue4ss/Mods/Pair/dlls/main.dll";
    auto helper = host.parent_path() / "Support.dll";
    auto elsewhere = bin / "ue4ss/Mods/Elsewhere/dlls/Support.dll";
    Put(host,"paired host");
    Put(elsewhere,"paired helper");
    Put(rules / "paired.json",RuleFor(host,"paired",R"(,"sibling":"helper")"));
    Put(rules / "helper.json",RuleFor(elsewhere,"helper"));
    auto pairStatus = [&] {
        for (const auto& item : Inspect(bin))
            if (item.detail.find(L"Pair/dlls/main.dll") != std::wstring::npos) return item.status;
        return std::wstring{};
    };
    assert(pairStatus()==L"Check requirements");
    Put(helper,"different");
    assert(pairStatus()==L"Check requirements");
    fs::remove(elsewhere);
    Put(helper,"paired helper");
    assert(pairStatus()==L"File match");
    fs::remove(helper);
    assert(pairStatus()==L"Check requirements");
    Put(rules / "paired.json",RuleFor(host,"paired",R"(,"sibling":"paired")"));
    assert(Has(Inspect(bin),L"Legacy definition",L"Invalid"));
    Put(helper,"paired helper");
    Put(rules / "paired.json",RuleFor(helper,"paired",R"(,"sibling":"helper","adapter":"initializeASI")"));
    assert(Has(Inspect(bin),L"Legacy definition",L"Invalid"));
    fs::remove(rules / "paired.json");
    assert(!GetModuleHandleW(L"Support.dll"));

    Registry mods;
    AddCompatibilityPage(mods,bin);
    assert(mods.size()==1 && mods.front().readOnly && mods.front().id==L"@compatibility");
    assert(!mods.front().Managed() && Resolve(mods).order.empty());
    assert(Digest(client)==original && !GetModuleHandleW(L"Other.asi"));
    for (int i=0; i<150; ++i) Put(local/("Sample"+std::to_string(i)+".asi"),"example");
    Registry many;
    AddCompatibilityPage(many,bin);
    assert(many.front().fields.size()==maxSettings);
    std::puts("Legacy file identity, requirements, conflicts, library isolation, and read-only reporting passed");
}
}

int main() { Run(); }
