#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "JsonApartment.h"
#include "LegacyAdapter.h"
#include "Blueprints.h"
#include "Libraries.h"
#include <algorithm>
#include <stdexcept>

namespace settings::mcm::legacy {
namespace {
using namespace winrt::Windows::Data::Json;
using String = std::wstring;

// File fingerprints from the Steam 1.005 compatibility fixtures. In particular,
// a descriptor identifies neither the archive bytes nor an active loader.
std::vector<Rule> Defaults() {
    return {
        {L"reunion", L"Reunion Mod Loader", L"ff7rml.uplugin",
         originalReunionHash,
         L"Use a single FF7RML provider.", {}, {L"party.provider"}, L"1.2.0"},
        {L"reunion.menu", L"Reunion Mod Menu", L"ff7rmodmenu.uplugin",
         L"62fbc9bb932e23df921657d7248b830377932127aa8ac3f6fdbbefc3559f154c",
         L"Original Reunion menu. The independent party provider does not host this menu.", {L"reunion"}, {}, L"1.2.0"},
        {L"dresscode", L"Dresscode", L"dresscode.uplugin",
         dresscodeHash,
         L"Use original Reunion and its data library for Dresscode. Keep the independent provider separate.", {L"reunion"}},
        {L"party.provider", L"Independent party provider", L"ff7rml.uplugin",
         L"c80a1ce6dbb7ca464ccd5bb3680362043e86ded9372b3081fa587c853db3c466",
         L"Check Reunion clients above. Keep Reunion separate.", {}, {L"reunion"}},
        {L"commands", L"Modded Command Menu", L"ff7rmodtoolsapi.uplugin",
         L"399cb7ebb894ce0acfe2977b687f90a7ec025562d6cbb13a29a73eac654b983d",
         L"Needs FF7RML or the verified independent party group.", {}, {}, L"1.0.0-Beta", {L"reunion",L"party.provider"}},
        {L"getleid", L"Get Lei'd", L"GetLeid.uplugin",
         L"35e1cd5e71ac9461034ee52d95e648f866f32621b489c8448e538c8896cc21a2",
         L"Cooked actor uses Reunion. The independent group also needs Modded Command Menu.",
         {}, {}, L"1.0.1", {L"reunion",L"party.provider"}},
        {L"pmm", L"Party Mod Manager", L"partymodmenu.uplugin",
         L"fcb3edf57050f91261692160be41775203146e03edb8cd3c91bec82addf5b20e",
         L"Needs a compatible FF7RML provider and command menu.", {L"commands"}, {}, L"1.1.0", {L"reunion",L"party.provider"}},
        {L"ffviihook", L"FFVIIHook", L"xinput1_3.dll",
         L"84c029a04c49e4d497a41f8bce47d020e862ee77e4a1a907d496dc7ebdfddf9d",
         L"Win64 proxy. Keep a single owner of xinput1_3.dll.", {}, {}, L"2.2i"},
        {L"ue4ss", L"UE4SS", L"ue4ss.dll",
         L"3f5e8d934fe91ff26be2ce3585cef0940d3c73b40295adc09fa6e7b62bc0018f",
         L"Optional external runtime. Check UE4SS.log for startup."},
        {L"ue4ss.proxy", L"UE4SS proxy", L"dwmapi.dll",
         L"f00b628189009bf16ed0ab40c34fbb8d0d960cc2a1ab1796c48bac2e76b03e64",
         L"Keep the original proxy and runtime together.", {L"ue4ss"}},
        {L"ue4ss.kismet", L"Kismet Debugger", L"main.dll",
         L"2ed131f6ae9a0538a78eca7dda0e72a2cedac9cbb664f2f462439382d61c7abc",
         L"Bundled UE4SS module. Check its enablement in UE4SS.", {L"ue4ss"}},
        {L"partyfix.index", L"Party Fix", L"partyfix_p.utoc",
         L"9d6b9c8195a4362330d1343c1d532bca9ae5573c886fbc880ee952e657e14ee4",
         L"Guest management needs PMM. The UE4SS modules are separate from the archive.", {L"pmm"}, {}, L"1.01"},
        {L"partyfix.chocobo", L"Party Fix Chocobo Support", L"chocoboplayersupportnative.dll",
         L"d0c5d123d443530f55474169c749552e82c999adc69383ee398209755fca46cd",
         L"Keep beside the Party Fix main.dll in the original dlls folder.", {L"ue4ss", L"partyfix.index"}, {}, {}, {}, L"partyfix"},
        {L"partyfix.warp", L"Party Boss Warp Fix", L"main.dll",
         L"64ef89bc333114971d2f27697ae93f52259480a00c47548558b6f862fad03e44",
         L"Experimental UE4SS add-on. Keep PartyBossWarpFix.dll beside main.dll.", {L"ue4ss", L"partyfix.index"}, {}, {}, {}, L"partyfix.warp.native"},
        {L"partyfix.warp.native", L"Party Boss Warp Fix Native", L"partybosswarpfix.dll",
         L"009ab62ca499cc5eefe094c8d3c25702b24aa734be8d2cb8c995b124578160dd",
         L"Keep beside the optional Party Boss Warp Fix main.dll.", {L"ue4ss", L"partyfix.index"}, {}, {}, {}, L"partyfix.warp"},
        {L"partyfix.animation", L"Party Fix Battle Animations", L"partyfixzacksephbattleanim_p.utoc",
         L"0d7729990a04db59b8f3100e70667eabc55d21e271c9385deecbeb83a64a4325",
         L"Optional Zack and Sephiroth animations. Keep the main Party Fix archive installed.", {L"partyfix.index"}},
        {L"partyfix", L"Party Fix DLL", L"main.dll",
         L"eb872f72dc8717d90938efa3ceec33dfbb72464b58ebfff875411e35bab53345",
         L"Keep ChocoboPlayerSupportNative.dll beside main.dll. Native support uses UE4SS.", {L"ue4ss", L"partyfix.index"}, {}, {}, {}, L"partyfix.chocobo"},
        {L"ue4ss.fix", L"UE4SS 1.005 Fix", L"main.dll",
         L"53838938c893963dafe3d686d0c708fb276dfb448c31972b9626ab11b3bb6d0c",
         L"Check the game version before using this UE4SS module.", {L"ue4ss"}},
        {L"chapters.dll", L"Chapter Select Plus DLL", L"main.dll",
         L"2ad9af3371b4441bf6eb654579c866fab8aa55b7b753223934e03b0af5c821f5",
         L"Check the UE4SS scripts and the companion archive.", {L"ue4ss", L"chapters"}},
        {L"story", L"StoryStepsCore", L"storystepscore_p.utoc",
         L"084c37cac933934e59414e9c1afb14c7bec84e2076bfb5b6e781877946884f82",
         L"Keep StoryStepsCore_P.utoc in ~mods. Check the UE4SS scripts separately."},
        {L"chapters", L"Chapter Select Plus", L"chapterselectplus_p.utoc",
         L"144dbf87b89acc99493c74fc153358384f270041528b17b8a9cad8e3feb8701a",
         L"Keep the original ~mods filenames and check the UE4SS scripts.", {L"story"}}
    };
}

void Require(bool ok) {
    if (!ok) throw std::runtime_error("invalid compatibility rule");
}

String Text(const winrt::hstring& s, size_t limit) {
    Require(!s.empty() && s.size() <= limit);
    String result(s.c_str(), s.size());
    for (auto c : result) Require(c >= 32 && c != L'<' && c != L'>' && c != L'$');
    return result;
}

String Id(const winrt::hstring& s) {
    auto id = Text(s,48);
    Require(id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") == String::npos);
    return id;
}

std::vector<String> References(const JsonObject& object, const wchar_t* key, const String& owner) {
    std::vector<String> result;
    if (object.HasKey(key)) for (const auto& item : object.GetNamedArray(key)) {
        auto id = Id(item.GetString());
        Require(result.size() < 8 && id != owner && std::find(result.begin(),result.end(),id) == result.end());
        result.push_back(id);
    }
    return result;
}

Rule Parse(const fs::path& path) {
    auto bytes = ReadConfig(path);
    if (bytes.compare(0,3,"\xef\xbb\xbf") == 0) bytes.erase(0,3);
    auto obj = JsonObject::Parse(winrt::to_hstring(bytes));
    for (auto entry : obj) {
        auto key = entry.Key();
        Require(key == L"schema" || key == L"id" || key == L"name" || key == L"file" ||
                key == L"sha256" || key == L"version" || key == L"note" ||
                key == L"actor" || key == L"bundleSha256" || key == L"sibling" ||
                key == L"adapter" || key == L"requires" || key == L"conflicts" || key == L"oneOf");
    }
    Require(obj.GetNamedNumber(L"schema") == 1);
    Rule rule;
    rule.id = Id(obj.GetNamedString(L"id"));
    rule.name = Text(obj.GetNamedString(L"name"),28);
    rule.file = Text(obj.GetNamedString(L"file"),128);
    Require(rule.file.find_first_of(L"/\\:*?\"|") == String::npos && rule.file.front() != L'.');
    const auto ext = fs::path(rule.file).extension().wstring();
    Require(!_wcsicmp(ext.c_str(),L".dll") || !_wcsicmp(ext.c_str(),L".asi") ||
            !_wcsicmp(ext.c_str(),L".uplugin") || !_wcsicmp(ext.c_str(),L".utoc"));
    rule.sha256 = Text(obj.GetNamedString(L"sha256"),64);
    Require(rule.sha256.size() == 64 && rule.sha256.find_first_not_of(L"0123456789abcdefABCDEF") == String::npos);
    if (obj.HasKey(L"version")) rule.version = Text(obj.GetNamedString(L"version"),24);
    rule.note = Text(obj.GetNamedString(L"note"),120);
    rule.dependencies = References(obj,L"requires",rule.id);
    rule.conflicts = References(obj,L"conflicts",rule.id);
    rule.oneOf = References(obj,L"oneOf",rule.id);
    if (obj.HasKey(L"sibling")) {
        // Folder relationships are diagnostic only. Never expand an adapter's trusted file set.
        Require(!obj.HasKey(L"adapter") && !_wcsicmp(ext.c_str(),L".dll"));
        rule.sibling = Id(obj.GetNamedString(L"sibling"));
        Require(rule.sibling != rule.id);
    }
    for (const auto& id : rule.dependencies)
        Require(std::find(rule.conflicts.begin(),rule.conflicts.end(),id) == rule.conflicts.end());
    for (const auto& id : rule.oneOf)
        Require(std::find(rule.conflicts.begin(),rule.conflicts.end(),id) == rule.conflicts.end());
    if (obj.GetNamedString(L"adapter",L"")==L"reunionActor") {
        const auto name=fs::path(rule.file).stem().wstring();
        Require(ext==L".uplugin" && BlueprintName(name));
        Require(rule.dependencies.empty() && rule.oneOf.empty() && rule.conflicts.empty());
        for (auto reserved : {L"FF7RML",L"PartyModMenu",L"FF7RModToolsAPI"})
            Require(_wcsicmp(name.c_str(),reserved)!=0);
        for (const auto& known : Defaults()) Require(rule.id!=known.id);
        rule.actor=Text(obj.GetNamedString(L"actor"),64);
        Require(BlueprintName(rule.actor));
        rule.bundle=Text(obj.GetNamedString(L"bundleSha256"),64);
        Require(rule.bundle.size()==64 && rule.bundle.find_first_not_of(L"0123456789abcdefABCDEF")==String::npos);
        for (auto& c : rule.bundle) if (c>=L'A' && c<=L'F') c+=L'a'-L'A';
        return rule;
    }
    Require(!obj.HasKey(L"actor") && !obj.HasKey(L"bundleSha256"));
    if (obj.HasKey(L"adapter")) {
        Require(obj.GetNamedString(L"adapter") == L"initializeASI" && rule.id.back() != L'.');
        Require(!_wcsicmp(ext.c_str(),L".dll") || !_wcsicmp(ext.c_str(),L".asi"));
        Require(!IsProxy(rule.file));
        for (auto reserved : {L"reFramework.dll",L"reFrameworkPlugin.dll",L"UE4SS.dll",L"main.dll"})
            Require(_wcsicmp(rule.file.c_str(),reserved) != 0);
        for (const auto& builtIn : Defaults())
            Require(rule.id != builtIn.id && _wcsicmp(rule.sha256.c_str(),builtIn.sha256.c_str()) != 0);
        for (auto& c : rule.sha256) if (c >= L'A' && c <= L'F') c += L'a' - L'A';
        rule.initializeAsi = true;
    }
    return rule;
}
}

bool StandardClient(const fs::path& descriptor, bool* needsGraph) {
    if (needsGraph) *needsGraph=false;
    JsonApartment apartment;
    auto bytes=ReadConfig(descriptor);
    if (bytes.compare(0,3,"\xef\xbb\xbf")==0) bytes.erase(0,3);
    const auto data=JsonObject::Parse(winrt::to_hstring(bytes));
    if (!data.GetNamedBoolean(L"CanContainContent",false) || data.HasKey(L"Modules")) return false;
    if (!data.HasKey(L"Plugins")) {
        if (!needsGraph) return false;
        *needsGraph=true;
        return true;
    }
    bool reunion{};
    for (auto item : data.GetNamedArray(L"Plugins")) {
        auto entry=item.GetObject();
        if (!entry.GetNamedBoolean(L"Enabled",true)) continue;
        auto name=entry.GetNamedString(L"Name");
        if (name==L"FF7RML") reunion=true;
        else if (name!=L"FF7RModToolsAPI") return false;
    }
    return reunion;
}

std::vector<Rule> Database(const fs::path& bin, std::vector<Finding>& warnings) {
    auto rules = Defaults();
    const auto root = bin / L"reFramework/Compatibility";
    try {
        CheckDataPath(root,false);
        if (!fs::exists(root)) return rules;
        std::vector<fs::path> paths;
        size_t visited{};
        for (auto& item : fs::directory_iterator(root)) {
            Require(++visited <= 512);
            if (!_wcsicmp(item.path().extension().c_str(),L".json")) paths.push_back(item.path());
            Require(paths.size() <= 128);
        }
        std::sort(paths.begin(),paths.end());
        JsonApartment apartment;
        for (const auto& path : paths) {
            try { rules.push_back(Parse(path)); }
            catch (...) { warnings.push_back({L"Legacy definition",L"Invalid",path.filename().wstring()}); }
        }
    } catch (...) {
        warnings.push_back({L"Legacy database",L"Unavailable",L"Check the local Compatibility folder and rule limits."});
    }
    return rules;
}
}
