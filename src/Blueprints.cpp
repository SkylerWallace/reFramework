#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <algorithm>
#include "Blueprints.h"
#include "PackageIds.h"
#include <set>
#include "BlueprintData.h"
#include "BlueprintConfig.h"
#include "BlueprintDecoder.h"
#include "Management.h"
#include "Layouts.h"
#include "Settings.h"
#include "Vortex.h"
#include "LegacyDiscovery.h"

namespace settings::mcm {
namespace {
namespace fs=std::filesystem;
BlueprintStart host{};
uintptr_t owner{};

bool Plain(const fs::path& path,bool directory=false) {
    auto attrs=GetFileAttributesW(path.c_str());
    return attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attrs&FILE_ATTRIBUTE_DIRECTORY)==directory;
}


std::wstring Display(std::wstring s,size_t limit) {
    if (s.size()>limit) s.resize(limit);
    if (!s.empty() && s.back()>=0xd800 && s.back()<=0xdbff) s.pop_back();
    for (auto& c : s) if (c<32 || c==L'<' || c==L'>' || c==L'$') c=L' ';
    return s;
}

bool ReadData(const fs::path& path,BlueprintData& out) {
    if (!Plain(path)) return false;
    auto size=fs::file_size(path);
    if (!size || size>1024*1024) return false;
    std::vector<uint8_t> bytes(size);
    return std::ifstream(path,std::ios::binary).read(reinterpret_cast<char*>(bytes.data()),size) &&
           ReadBlueprintData(bytes,out);
}
}

bool BlueprintName(const std::wstring& name) {
    return !name.empty() && name.size()<=64 && name.find_first_not_of(
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==name.npos;
}

bool BlueprintEntry(const fs::path& folder,const std::wstring& actor) {
    const auto name=folder.filename().wstring();
    if (!BlueprintName(name) || !BlueprintName(actor) || folder.parent_path()!=
        GameBin().parent_path().parent_path()/L"Mods") return false;
    return Plain(folder.parent_path(),true) && Plain(folder,true) &&
           Plain(folder/(name+L".uplugin"));
}

namespace {
// Each plugin must supply exactly one matching content trio.
fs::path AddBundle(const fs::path& folder,std::wstring& material,uintmax_t limit=UINT64_MAX,
                   const Vortex* deployment=nullptr) {
    auto packs=folder;
    for (auto part : {L"Content",L"Paks",L"WindowsNoEditor"}) {
        packs/=part;
        if (!Plain(packs,true)) return {};
    }
    fs::path toc;
    int count=0;
    for (const auto& e : fs::directory_iterator(packs)) {
        if (!Plain(e.path())) return {};
        // Vortex creates a housekeeping file outside the receipt in
        // directories it created. It must never count as a fourth archive.
        if (e.path().filename()==L"__folder_managed_by_vortex" && deployment &&
            fs::file_size(e.path())<=4096 && deployment->VerifiedBlueprintSource(folder)) continue;
        if (++count>3) return {};
        if (e.path().extension()==L".utoc") toc=e.path();
    }
    if (count!=3 || toc.empty()) return {};
    for (const auto& path : {folder/(folder.filename().wstring()+L".uplugin"),toc,
            fs::path(toc).replace_extension(".pak"),fs::path(toc).replace_extension(".ucas")}) {
        if (!Plain(path) || fs::file_size(path)>limit) return {};
        auto hash=Digest(path);
        if (hash.empty()) return {};
        material+=hash;
    }
    return toc;
}
}

// The reference group is the independently cooked V8 provider, Modded
// Command Menu beta, and optional PMM 1.1.0. Pin each complete plugin, not
// the descriptor alone. SHA-256 of four concatenated lowercase hex hashes,
// in descriptor, UTOC, PAK, UCAS order (same as prepare_party.py).
namespace {
std::wstring HashBytes(const void* data,size_t length) {
    unsigned char hash[32]{};
    if (length>MAXDWORD || BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
          static_cast<PUCHAR>(const_cast<void*>(data)),ULONG(length),hash,sizeof hash)) return {};
    std::wstring result;
    constexpr auto digits=L"0123456789abcdef";
    for (auto b : hash) {
        result+=digits[b>>4];
        result+=digits[b&15];
    }
    return result;
}

bool Absent(const fs::path& path) {
    if (GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES) return false;
    const auto error=GetLastError();
    return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
}

bool Pin(const fs::path& folder,const wchar_t* expected,const Vortex& vortex,std::string& receipt,
         bool client=false) {
    if (!BlueprintEntry(folder,L"Actor") || vortex.Uncertain(folder) ||
        (vortex.Owns(folder) && !(client && vortex.VerifiedBlueprintSource(folder))) ||
        !Absent(folder/L"reFramework.json") || !Absent(folder/L"Binaries")) return false;
    std::wstring material;
    const auto toc=AddBundle(folder,material,64*1024*1024,client ? &vortex : nullptr);
    if (toc.empty() || toc.filename()!=folder.filename().wstring()+L"End-WindowsNoEditor.utoc") return false;
    std::string hex;
    for (auto c : material) hex+=static_cast<char>(c);
    if (HashBytes(hex.data(),hex.size())!=expected) return false;
    receipt+=hex;
    return true;
}

constexpr auto leidBundle=L"226c83a1f5a79f9f124bfbd809536e62e998917f2cddabde236fa5b3e647c499";

// A built-in or local rule may opt an audited content-only singleton into the
// same fixed lifecycle as the built-in clients. No guessed class paths,
// callbacks, additional loaders, or editor dependencies.
bool AppendClients(const fs::path& bin,const fs::path& mods,const Vortex& vortex,
                   blueprint::Clients& clients,std::string& receipt) {
    std::vector<legacy::Finding> warnings;
    auto rules=legacy::Database(bin,warnings);
    // The discovery database remains informational. Only this host pairs
    // a reviewed descriptor with an actor and a complete content pin.
    for (auto& rule : rules) {
        if (rule.id==L"getleid" && rule.file==L"GetLeid.uplugin") {
            rule.actor=L"ModActor";
            rule.bundle=leidBundle;
        }
    }
    std::set<std::wstring> ids;
    std::vector<const legacy::Rule*> selected;
    for (const auto& rule : rules) {
        if (rule.actor.empty()) continue;
        const auto stem=fs::path(rule.file).stem();
        const auto folder=mods/stem;
        const auto descriptor=folder/rule.file;
        if (Absent(folder)) continue;
        if (!Plain(folder,true) || !Plain(descriptor) || fs::file_size(descriptor)>65536) return false;
        const auto hash=Digest(descriptor);
        if (hash.empty() || _wcsicmp(hash.c_str(),rule.sha256.c_str())) return false;
        for (const auto& other : rules) {
            if (&other!=&rule && !_wcsicmp(other.file.c_str(),rule.file.c_str()) &&
                !_wcsicmp(other.sha256.c_str(),rule.sha256.c_str())) return false;
        }
        if (!ids.insert(rule.id).second || selected.size()>=8) return false;
        selected.push_back(&rule);
    }
    // Dependencies are restricted to the provider and command menu. No
    // filesystem order or user-supplied callback determines activation.
    std::sort(selected.begin(),selected.end(),[](auto a,auto b){ return a->id<b->id; });
    for (const auto* rule : selected) {
        auto plugin=fs::path(rule->file).stem().wstring();
        auto folder=mods/plugin;
        bool needsGraph{};
        if (!Pin(folder,rule->bundle.c_str(),vortex,receipt,true) ||
            !legacy::StandardClient(folder/rule->file,&needsGraph)) return false;
        clients.push_back({plugin,rule->actor,needsGraph});
        receipt+="|"+fs::path(plugin).string()+"/"+fs::path(rule->actor).string()+"|";
    }
    return true;
}
}

std::wstring ClientMaterial(const std::wstring& plugin,const Vortex& ownership) {
    const auto folder=GameBin().parent_path().parent_path()/L"Mods"/plugin;
    std::wstring material;
    if (!BlueprintEntry(folder,L"Actor") || !Absent(folder/L"reFramework.json") ||
        AddBundle(folder,material,64*1024*1024,&ownership).empty()) return {};
    return material;
}

// Called after registration of an approved actor, never during inventory
// scanning. Preserve the raw config hash used by older manual exports.
ClientDefaults ExtractClientDefaults(const std::wstring& plugin) noexcept {
    try {
        ClientDefaults result;
        result.material=ClientMaterial(plugin,Vortex(GameBin()));
        if (result.material.empty()) return {};
        const auto folder=GameBin().parent_path().parent_path()/L"Mods"/plugin;
        const auto base=folder/L"Content/Paks/WindowsNoEditor"/(plugin+L"End-WindowsNoEditor");
        blueprint_archive::Toc toc(base.wstring()+L".utoc");
        std::ifstream file(base.wstring()+L".ucas",std::ios::binary);
        blueprint_archive::GameDecoder decoder;
        auto config=toc.entries.at("DA_ModConfig.uasset");
        result.config=toc.Extract(config,file,decoder);
        if (!ReadBlueprintData(result.config,result.data) || result.data.configPlugin!=plugin) return {};
        // Optional display metadata never supplies keys or execution policy.
        try {
            auto meta=toc.entries.at("DA_ModMetaData.uasset");
            BlueprintData display;
            if (ReadBlueprintData(toc.Extract(meta,file,decoder),display) && !display.name.empty()) {
                display.options=std::move(result.data.options);
                display.configPlugin=plugin;
                result.data=std::move(display);
            }
        } catch (...) { Trace("Blueprint optional metadata unavailable plugin=%ls",plugin.c_str()); }
        Trace("Blueprint extracted plugin=%ls options=%zu",plugin.c_str(),result.data.options.size());
        return result;
    } catch (const std::exception& e) {
        Trace("Blueprint extraction unavailable plugin=%ls reason=%s",plugin.c_str(),e.what());
    } catch (...) {}
    return {};
}

// This is an ownership exclusion, never permission to start third-party code.
// Also applies when only Dresscode and Reunion are installed, without PMM.
static bool OriginalReunion(const fs::path& mods) {
    const auto file=mods/L"FF7RML/FF7RML.uplugin";
    return Plain(file.parent_path(),true) && Plain(file) && fs::file_size(file)<=65536 &&
        Digest(file)==legacy::originalReunionHash;
}

bool OriginalLeidPair() {
    const auto bin=GameBin();
    const auto mods=bin.parent_path().parent_path()/L"Mods";
    if (!OriginalReunion(mods) || !Plain(mods/L"GetLeid",true)) return false;
    Vortex ownership(bin);
    std::string receipt;
    return Pin(mods/L"GetLeid",leidBundle,ownership,receipt,true) &&
        Pin(mods/L"FF7RML",L"04e3e3a024c2b00d177485a022b699adcb4a0f5ded977d220eb772868f4f1595",
            ownership,receipt,true);
}

ReunionPlan InspectReunion(const fs::path& bin) noexcept {
    try {
        const auto end=bin.parent_path().parent_path();
        const auto mods=end/L"Mods";
        const auto provider=mods/L"FF7RML";
        const auto commands=mods/L"FF7RModToolsAPI";
        const auto party=mods/L"PartyModMenu";
        if (bin!=GameBin() || !Plain(mods,true)) return {};
        if (OriginalReunion(mods))
            return {L"Original Reunion",L"Reunion owns its Blueprint clients. Use its menu for Dresscode."};
        if (Absent(commands) && Absent(party)) return {};
        // An existing preview profile owns this group even if it is disabled
        // or malformed. Never replace an operator's explicit configuration.
        if (!Absent(bin/L"reFramework/Mods/PartyCompatibility"))
            return {L"Existing profile",L"Manage the group through Party Compatibility."};
        if (Absent(provider)) return {L"Missing provider",L"Install the independent provider in a separate profile."};
        if (Absent(commands)) return {L"Missing commands",L"Party Mod Manager requires Modded Command Menu."};
        std::string receipt;
        const Vortex vortex(bin);
        if (!Pin(provider,L"b0e0e49481b2b13bcada1b833bf3458922178e16f2ceb7ff6c3daf17ba25d397",vortex,receipt))
            return {L"Other provider",L"Keep the original loader in control. Never combine providers."};
        if (!Pin(commands,L"61ef5241113f2459d8aeb9931fcf1971ea738415746e3b39643f1edae41fa086",vortex,receipt))
            return {L"Check commands",L"Expected the original Modded Command Menu 1.0.0-Beta content plugin."};
        auto clients=blueprint::PartyClients();
        if (Absent(party)) clients.pop_back();
        else if (!Pin(party,L"41900a4eb3a7298423aa3500ac1cac7b8ae93223f6491216e5aee2b431e28d84",vortex,receipt))
            return {L"Check party plugin",L"Expected the original Party Mod Manager 1.1.0 content plugin."};
        if (!AppendClients(bin,mods,vortex,clients,receipt))
            return {L"Check actor rules",L"Check the extra client, dependencies, descriptor, unique rule, and bundle hash."};
        const auto digest=HashBytes(receipt.data(),receipt.size());
        if (digest.empty()) return {L"Unavailable",L"Failed to verify plugin files."};
        return {L"Group available",L"Verified clients start automatically in every profile.",digest,clients};
    } catch (...) {
        return {L"Unavailable",L"Check the independent provider, plugin folders, and file ownership."};
    }
}

static bool StockContainer(const std::wstring& file) {
    if (!_wcsicmp(file.c_str(),L"global.utoc")) return true;
    if (_wcsnicmp(file.c_str(),L"pakchunk",8)) return false;
    const auto suffix=file.find_first_not_of(L"0123456789",8);
    if (suffix==8 || suffix==file.npos) return false;
    return !_wcsicmp(file.c_str()+suffix,L"-WindowsNoEditor.utoc") ||
           !_wcsicmp(file.c_str()+suffix,L"optional-WindowsNoEditor.utoc");
}

// Startup and world changes only. Do not re-scan the install on each
// settings read. A second copy may have a different plugin and file name.
bool PartyPackagesExclusive(const fs::path& end,const blueprint::Clients& clients) {
    try {
        std::set<uint64_t> reserved;
        std::set<fs::path> expected;
        size_t budget=200000, entries=20000;
        std::vector<std::wstring> plugins{L"FF7RML"};
        for (const auto& client : clients) plugins.push_back(client.plugin);
        for (const auto& name : plugins) {
            const auto folder=end/L"Mods"/name/L"Content/Paks/WindowsNoEditor";
            auto before=reserved.size();
            for (const auto& item : fs::directory_iterator(folder)) {
                auto toc=item.path();
                if (_wcsicmp(toc.extension().c_str(),L".utoc")) continue;
                if (!Plain(toc) || !packages::Exports(toc,budget,[&](uint64_t id) {
                        return reserved.insert(id).second;
                    })) return false;
                expected.insert(toc.lexically_normal());
            }
            if (before==reserved.size()) return false;
        }
        if (expected.size()!=plugins.size()) return false;
        for (const auto& root : {end/L"Mods",end/L"Content/Paks"}) {
            if (!fs::exists(root)) continue;
            if (!Plain(root,true)) return false;
            for (fs::recursive_directory_iterator it(root),last;it!=last;++it) {
                const auto& path=it->path();
                if (!entries || it.depth()>12) return false;
                --entries;
                if (!Plain(path,it->is_directory())) {
                    Trace("Blueprint ownership cannot inspect linked entry %ls",path.filename().c_str());
                    return false;
                }
                if (it->is_directory() || _wcsicmp(path.extension().c_str(),L".utoc")) continue;
                if (expected.count(path.lexically_normal())) continue;
                // Stock global and numbered game containers are not plugin roots.
                auto file=path.filename().wstring();
                if (!it.depth() && root.filename()==L"Paks" && StockContainer(file)) continue;
                uint64_t duplicate{};
                if (!packages::Exports(path,budget,[&](uint64_t id) {
                        if (reserved.count(id)) duplicate=id;
                        return !duplicate;
                    })) {
                    Trace("Blueprint ownership rejected archive=%ls duplicate=%016llX",file.c_str(),duplicate);
                    return false;
                }
            }
        }
        Trace("Blueprint party ownership verified packages=%zu",reserved.size());
        return true;
    } catch (...) { return false; }
}

// Bind consent to the selected actor, descriptor, content, and any provider.
std::wstring BlueprintDigest(const Mod& mod) {
    try {
        if (!mod.manager.reunion.empty()) {
            const auto plan=InspectReunion(GameBin());
            if (plan.clients!=mod.manager.reunion || plan.digest!=mod.manager.adapterHash ||
                !PartyPackagesExclusive(GameBin().parent_path().parent_path(),plan.clients)) return {};
            return plan.digest;
        }
        fs::path folder=mod.folder;
        if (!mod.manager.legacyParty && !BlueprintEntry(folder,mod.manager.actor)) return {};
        auto material=Digest(folder/mod.manifest);
        if (material.empty()) return {};
        material+=folder.filename().wstring()+L"/"+mod.manager.actor+L"/";
        if (mod.manager.legacyParty) {
            // The offline verifier binds the exact, unchanged provider and
            // clients. This receipt is a compatibility check, not a signature.
            if (OriginalReunion(GameBin().parent_path().parent_path()/L"Mods")) return {};
            std::wstring inspected;
            for (auto id : {L"FF7RML",L"FF7RModToolsAPI",L"PartyModMenu"}) {
                auto plugin=GameBin().parent_path().parent_path()/L"Mods"/id;
                if (!BlueprintEntry(plugin,mod.manager.actor) ||
                    fs::exists(plugin/L"reFramework.json") || AddBundle(plugin,inspected).empty()) return {};
            }
            auto file=folder/L"contracts.sha256";
            if (!Plain(file) || fs::file_size(file)!=inspected.size()) return {};
            std::string receipt(inspected.size(),'\0');
            if (!std::ifstream(file,std::ios::binary).read(receipt.data(),receipt.size()) ||
                inspected!=std::wstring(receipt.begin(),receipt.end())) return {};
            material+=inspected;
        } else if (!mod.manager.provider.empty()) {
            auto toc=AddBundle(folder,material);
            if (toc.empty()) return {};
            if (!BlueprintName(mod.manager.provider)) return {};
            auto provider=folder.parent_path()/mod.manager.provider;
            if (!BlueprintEntry(provider,mod.manager.actor)) return {};
            auto parent=AddBundle(provider,material);
            if (parent.empty() || !CompatibleGraphs(toc,parent)) {
                Trace("Blueprint rejected incompatible package graph id=%ls",mod.id.c_str());
                return {};
            }
        } else if (AddBundle(folder,material).empty()) return {};
        return HashBytes(material.data(),material.size()*sizeof(wchar_t));
    } catch (...) { return {}; }
}

void BlueprintSummary(Mod& mod,const BlueprintData& data) {
    if (!data.name.empty()) mod.name=Display(data.name,28);
    if (!data.description.empty()) mod.description=Display(data.description,128);
    if (!data.author.empty()) mod.author=Display(data.author,40);
    if (!data.version.empty()) mod.version=Display(data.version,24);
}

// Older plugins have no declaration of an executable entry point. Show
// their declared dependencies and optional inspected defaults, never run
// an arbitrary class inferred from a filename or a user's preview files.
void DescribeBlueprint(Mod& mod,const fs::path& descriptor) {
    try {
        auto bin=GameBin();
        auto base=bin/L"reFramework/Blueprints";
        auto preview=base/descriptor.stem();
        BlueprintData data;
        bool config=AutomaticPreview(mod,data);
        if (!config) {
            if (!Plain(bin/L"reFramework",true) || !Plain(base,true) || !Plain(preview,true)) return;
            bool meta=ReadData(preview/L"DA_ModMetaData.uasset",data);
            config=ReadData(preview/L"DA_ModConfig.uasset",data);
            if (!meta && !config) return;
        }
        BlueprintSummary(mod,data);
        if (config && OpenBlueprintConfig(mod,preview,data)) return;
        for (auto& option : data.options) {
            if (mod.fields.size()>=maxSettings) break;
            mod.fields.push_back({L"",Display(option.label,44),
                L"Inspected default only. Current settings are controlled by the original mod.",
                Control::Dropdown,{Display(option.value,48)}});
        }
        Trace("Blueprint defaults plugin=%ls options=%zu",descriptor.stem().c_str(),data.options.size());
    } catch (...) { Trace("Blueprint preview unavailable"); }
}

void SetBlueprintHost(BlueprintStart start,uintptr_t context) {
    host=start;
    owner=context;
}

// Decompress only after rechecking the approved group. Discovery, the
// companion, and ordinary settings reads never need the game's decoder.
static bool VerifyCookedClients(const blueprint::Clients& clients) {
    for (const auto& client : clients) {
        if (!client.needsGraph) continue;
        const auto folder=GameBin().parent_path().parent_path()/L"Mods"/client.plugin;
        const auto base=folder/L"Content/Paks/WindowsNoEditor"/(client.plugin+L"End-WindowsNoEditor");
        const auto actor=fs::path(client.actor).string()+".uasset";
        blueprint_archive::Toc toc(base.wstring()+L".utoc",actor);
        std::ifstream file(base.wstring()+L".ucas",std::ios::binary);
        blueprint_archive::GameDecoder decoder;
        const auto bytes=toc.Extract(toc.entries.at(actor),file,decoder);
        const bool imports=blueprint_archive::ImportsModActor(bytes);
        Trace("Blueprint cooked client plugin=%ls importsModActor=%d",client.plugin.c_str(),imports);
        if (!imports) return false;
    }
    return true;
}

bool StartBlueprint(const Mod& mod) {
    try {
        return owner && host && !mod.manager.digest.empty() &&
               BlueprintDigest(mod)==mod.manager.digest &&
               VerifyCookedClients(mod.manager.reunion) && host(mod,owner);
    } catch (...) {
        Trace("Blueprint startup validation failed id=%ls",mod.id.c_str());
        return false;
    }
}
}
