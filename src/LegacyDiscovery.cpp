#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "LegacyAdapter.h"
#include "Vortex.h"
#include "Management.h"
#include "Libraries.h"
#include "Settings.h"
#include <algorithm>
#include <map>
#include <optional>

namespace settings::mcm::legacy {
namespace {
using String = std::wstring;
bool Same(const String& a, const String& b) { return !_wcsicmp(a.c_str(),b.c_str()); }
bool Plain(const fs::path& path, bool directory) {
    const auto attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attrs & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

}

bool IsProxy(const std::wstring& name) {
    for (auto file : {L"dwmapi.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"version.dll",
                      L"dinput8.dll", L"dxgi.dll", L"winmm.dll", L"dsound.dll", L"d3dcompiler_43.dll",
                      L"d3d11.dll", L"d3d12.dll", L"xinput1_4.dll", L"winhttp.dll"})
        if (Same(name,file)) return true;
    return false;
}

namespace {
enum class Location { Bin, Loader, Libraries, Plugins, Archives, UE4SS };
struct Candidate {
    fs::path path;
    String label;
    Location location;
    const Rule* rule{};
    String status;
};

// Inspect only documented locations. No runtime module loading, recursive
// search, edits to descriptors, or changes to the managed registry.
struct Scanner {
    const std::vector<Rule>& rules;
    std::vector<Candidate> files;
    size_t remaining = 4096;
    uintmax_t bytes = 64 * 1024 * 1024;
    bool incomplete{};
    const Vortex* inventory{};
    std::vector<Candidate> extras;

    // Supplemental findings never enter the rule, collision, or adapter sets.
    void Component(const fs::path& path, const String& label, Location location, const String& kind) {
        if (!inventory || !inventory->Identify(path)) return;
        if (extras.size() >= 512) { incomplete = true; return; }
        extras.push_back({path,label,location,nullptr,kind});
    }

    bool Named(const String& name) const {
        for (const auto& rule : rules) if (Same(name,rule.file)) return true;
        return false;
    }

    void Directory(const fs::path& root, const String& prefix, Location location, bool children) {
        if (!Plain(root,true)) return;
        std::error_code ec;
        for (fs::directory_iterator it(root,ec), end; !ec && it != end; it.increment(ec)) {
            if (!remaining || files.size() >= 512) { incomplete = true; return; }
            --remaining;
            const auto& path = it->path();
            const auto name = path.filename().wstring();
            if (name.front() == L'.') continue;
            if (children && Plain(path,true)) {
                if (fs::exists(path/L"reFramework.json",ec) ||
                    (location == Location::Libraries && fs::exists(path/L"settings.json",ec))) continue;
                const auto child = prefix + name + L"/";
                Directory(path,child,location,false);
                if (inventory && location == Location::UE4SS && inventory->Owns(path) && Plain(path/L"Scripts",true))
                    Component(path/L"Scripts/main.lua",child+L"Scripts/main.lua",location,L"Lua entry");
                if (location == Location::UE4SS || location == Location::Libraries)
                    Directory(path/L"dlls",child+L"dlls/",location,false);
                continue;
            }
            if (!Plain(path,false)) continue;
            const auto ext = path.extension().wstring();
            const bool native = Same(ext,L".dll") || Same(ext,L".asi");
            if (location == Location::Bin) {
                // The host or the paired bootstrap owns these names in Win64.
                if (Same(name,L"reFramework.dll") || Same(name,L"D3DCompiler_43.dll")) continue;
                if (!Same(ext,L".asi") && !IsProxy(name) && !Named(name)) {
                    if (native) Component(path,prefix+name,location,L"DLL");
                    continue;
                }
            } else if (location == Location::Loader) {
                // Other loaders own these directories. Ignore unrelated helper DLLs.
                if (!Same(ext,L".asi") && !(native && (Named(name) || IsProxy(name)))) continue;
            } else if (location == Location::Archives) {
                if (!Same(ext,L".utoc") || !Named(name)) {
                    if (Same(ext,L".utoc")) Component(path,prefix+name,location,L"IoStore index");
                    if (inventory && Same(ext,L".pak")) {
                        auto index = path;
                        index.replace_extension(L".utoc");
                        if (!inventory->Identify(index) || inventory->Identify(path) != inventory->Identify(index))
                            Component(path,prefix+name,location,L"PAK");
                    }
                    continue;
                }
            } else if (location == Location::Plugins) {
                if (!Same(ext,L".uplugin") && !native) continue;
            } else if (!native && !Same(ext,L".uplugin") &&
                       !(Same(ext,L".utoc") && Named(name))) continue;
            files.push_back({path,prefix+name,location});
        }
        if (ec) incomplete = true;
    }

    void Match(Candidate& file) {
        const auto name = file.path.filename().wstring();
        file.status = L"Unlisted";
        if (!Named(name)) return;
        std::error_code ec;
        const auto size = fs::file_size(file.path,ec);
        if (ec || !size || size > bytes || size > 32 * 1024 * 1024) {
            file.status = L"Not checked";
            return;
        }
        bytes -= size;
        const auto hash = Digest(file.path);
        if (hash.empty()) { file.status = L"Not checked"; return; }
        for (const auto& rule : rules) {
            if (!Same(name,rule.file) || !Same(hash,rule.sha256)) continue;
            if (file.rule) {
                file.rule = nullptr;
                file.status = L"Ambiguous rules";
                return;
            }
            file.rule = &rule;
        }
        if (!file.rule) { file.status = L"Unknown build"; return; }
        const auto ext = file.path.extension().wstring();
        file.status = Same(ext,L".uplugin") ? L"Descriptor match" :
                      Same(ext,L".utoc") ? L"Index match" : L"File match";
    }
};

String Safe(String s) {
    for (auto& c : s) if (c < 32 || c == L'<' || c == L'>' || c == L'$') c = L'_';
    return s;
}

// Only an isolated package folder can supply a managed module. Leave
// Win64, Unreal plugins, mixed packages, and other loaders in control.
bool Isolated(const fs::path& bin, const fs::path& binary, const Vortex& vortex) {
    const auto folder = binary.parent_path();
    if (!DedicatedPackage(bin,folder) || vortex.Uncertain(folder) || vortex.Owns(folder) ||
        vortex.Staged(folder)) return false;
    size_t count{};
    for (const auto& item : fs::directory_iterator(folder)) {
        if (++count > 256 || !Plain(item.path(),false)) return false;
        if (item.path() == binary) continue;
        const auto ext = item.path().extension().wstring();
        for (auto type : {L".asi",L".dll",L".uplugin",L".pak",L".utoc",L".ucas"})
            if (Same(ext,type)) return false;
        const auto name = item.path().filename().wstring();
        if (Same(name,L"settings.json") || Same(name,L"reFramework.json")) return false;
    }
    return true;
}

bool Eligible(const Candidate& file, const Scanner& scan, const fs::path& bin, const Vortex& vortex) {
    if (scan.incomplete || file.location != Location::Libraries || !Isolated(bin,file.path,vortex))
        return false;
    for (const auto& other : scan.files) {
        if (&other == &file) continue;
        if (other.rule && Same(other.rule->sha256,file.rule->sha256)) return false;
        if (other.location != Location::Libraries &&
            Same(other.path.filename().wstring(),file.path.filename().wstring())) return false;
    }
    return HasAsiEntry(file.path);
}

String ShortLabel(String name) {
    if (name.size() > 28) {
        name.resize(25);
        if (name.back() >= 0xd800 && name.back() <= 0xdbff) name.pop_back();
        name += L"...";
    }
    return Safe(name);
}

struct PackageGroup {
    const VortexPackage* package;
    std::vector<Finding> components;
    String pluginLabel;
};

void Report(const Scanner& scan, std::vector<Finding>& result, const fs::path& bin,
            std::vector<Adapter>* adapters, const Vortex& vortex) {
    std::vector<PackageGroup> packages;
    std::map<const VortexPackage*,size_t> positions;
    auto append = [&](const Candidate& file, String name, String status, String detail) {
        if (adapters) return;
        auto label = Safe(file.label);
        if (auto package = vortex.Identify(file.path)) {
            const auto [it, inserted] = positions.emplace(package, packages.size());
            if (inserted) packages.push_back({package,{}});
            auto& group = packages[it->second];
            if (!file.rule && Same(file.path.extension().wstring(),L".uplugin"))
                group.pluginLabel = ShortLabel(file.path.stem().wstring());
            if (!file.rule && (Same(name,L"main.lua") || Same(name,L"main.dll"))) {
                const auto folder = file.path.parent_path().parent_path().filename().wstring();
                name = folder + (Same(name,L"main.lua") ? L" Lua" : L" DLL");
            }
            group.components.push_back({ShortLabel(name),status,label + L"  " + detail});
        } else {
            result.push_back({ShortLabel(name),status,detail + L"  " + label});
        }
    };
    std::map<String,size_t> installed, copies;
    for (const auto& file : scan.files) if (file.rule) {
        ++copies[file.rule->id];
        if (file.location != Location::Libraries) ++installed[file.rule->id];
    }
    for (const auto& file : scan.files) {
        auto name = file.path.filename().wstring();
        auto status = file.status;
        String detail;
        if (auto rule = file.rule) {
            name = rule->name;
            if (!rule->version.empty()) detail = rule->version + L". ";
            if (!rule->sibling.empty() && std::none_of(scan.files.begin(),scan.files.end(),
                [&](const Candidate& other) {
                    return other.rule && other.rule->id == rule->sibling &&
                           other.path.parent_path() == file.path.parent_path();
                })) {
                status = L"Check requirements";
                detail += L"No matching companion DLL in this folder. ";
            }
            for (const auto& id : rule->dependencies) if (!installed.count(id)) {
                status = L"Check requirements";
                detail += L"No installed match for " + id + L". ";
            }
            if (!rule->oneOf.empty() && std::none_of(rule->oneOf.begin(),rule->oneOf.end(),
                [&](const String& id){ return installed.count(id); })) {
                status = L"Check requirements";
                detail += L"No matching provider found. ";
            }
            for (const auto& id : rule->conflicts) if (installed.count(id)) {
                status = L"Check conflict";
                detail += L"Also found " + id + L". ";
            }
            if (copies.at(rule->id)>1) status = L"Multiple copies";
            detail += rule->note;
        } else if (status == L"Ambiguous rules") {
            detail = L"Multiple definitions match this file. No definition selected.";
        } else if (status == L"Unknown build") {
            detail = L"Filename found but the SHA-256 differs. Check the version.";
        } else if (status == L"Not checked") {
            detail = L"File unavailable, empty, or over the scan limit.";
        } else {
            detail = L"No matching definition. Check the original loader instructions.";
        }
        if (file.location == Location::Loader)
            detail = L"External loader folder. Keep one copy enabled. " + detail;
        if (IsProxy(file.path.filename().wstring())) {
            const bool collision = std::any_of(scan.files.begin(),scan.files.end(),[&](const Candidate& other) {
                return &file != &other && Same(file.path.filename().wstring(),other.path.filename().wstring());
            });
            if (collision) {
                status = L"Proxy name clash";
                detail = L"Same proxy filename in multiple locations. Do not overwrite a loader. " + detail;
            } else if (file.location == Location::Bin) {
                detail = (GetModuleHandleW(file.path.c_str()) ?
                    L"Loaded in this process. " : L"On disk. Activation unconfirmed. ") + detail;
            }
        }
        if (file.rule && file.rule->initializeAsi && status == L"File match") {
            bool ready{};
            try {
                ready = Eligible(file,scan,bin,vortex);
            } catch (...) {}
            if (ready) {
                if (adapters) adapters->push_back({file.path,*file.rule});
                status = L"Adapter available";
                detail = L"InitializeASI. Enable only if trusted in Mods. Restart required. " + detail;
            } else {
                status = L"Adapter blocked";
                detail = L"Check isolated folder, ownership, other copies, and x64 entry point. " + detail;
            }
        } else if (file.location == Location::Libraries) detail = L"Library only. " + detail;
        append(file,name,status,detail);
    }
    for (const auto& file : scan.extras)
        append(file,file.path.filename().wstring(),file.status,L"Deployment only. Activation unknown.");
    // Some downloads share a title like "Version 1.005". Use the plugin
    // stem for colliding single-plugin rows. Leave ownership and IDs alone.
    std::map<String,size_t> titles;
    for (const auto& group : packages) ++titles[ShortLabel(group.package->name)];
    for (const auto& group : packages) {
        const auto& package = *group.package;
        // A one-file deployment should cost one of the native page's 128
        // rows. Keep exact rule names and warnings visible even when folded.
        if (group.components.size() == 1) {
            auto item = group.components.front();
            if (item.status == L"PAK" || item.status == L"IoStore index" ||
                item.status == L"Lua entry" || item.status == L"DLL" || item.status == L"Unlisted") {
                item.label = ShortLabel(package.name);
                if (titles.at(item.label) > 1 && !group.pluginLabel.empty())
                    item.label = group.pluginLabel;
                item.status = L"Managed by Vortex";
            }
            item.detail = package.Description() + L". " + item.detail;
            result.push_back(std::move(item));
            continue;
        }
        result.push_back({ShortLabel(package.name),L"Managed by Vortex",package.Description() +
            L". Hardlink matches: " + std::to_wstring(group.components.size()) +
            L". Change deployment in Vortex. Activation unknown."});
        for (auto item : group.components) {
            item.label = ShortLabel(L"  " + item.label);
            item.detail = L"Vortex: " + ShortLabel(package.name) + L". " + item.detail;
            result.push_back(std::move(item));
        }
    }
}

std::vector<Finding> Collect(const fs::path& bin, std::vector<Adapter>* adapters, const Vortex* receipts) {
    std::vector<Finding> result;
    try {
        if (!Same(bin.filename().wstring(),L"Win64") ||
            !Same(bin.parent_path().filename().wstring(),L"Binaries") ||
            !Same(bin.parent_path().parent_path().filename().wstring(),L"End")) return {};
        CheckDataPath(bin,false);
        const auto rules = Database(bin,result);
        if (adapters && std::none_of(rules.begin(),rules.end(),[](const Rule& rule) {
                return rule.initializeAsi;
            })) return {};
        for (auto& warning : result) warning.detail = Safe(warning.detail);
        std::optional<Vortex> local;
        if (!receipts) receipts = &local.emplace(bin);
        Scanner scan{rules};
        if (!adapters) scan.inventory = receipts;
        const auto end = bin.parent_path().parent_path();
        scan.Directory(bin,L"Win64/",Location::Bin,false);
        for (const auto* folder : {L"scripts", L"plugins", L"asi"})
            scan.Directory(bin/folder, String(L"Win64/")+folder+L"/", Location::Loader,false);
        if (Plain(bin/L"ue4ss",true)) {
            scan.Directory(bin/L"ue4ss",L"ue4ss/",Location::UE4SS,false);
            scan.Directory(bin/L"ue4ss/Mods",L"ue4ss/Mods/",Location::UE4SS,true);
        }
        scan.Directory(end/L"Mods",L"End/Mods/",Location::Plugins,true);
        if (Plain(end/L"Content",true) && Plain(end/L"Content/Paks",true))
            scan.Directory(end/L"Content/Paks/~mods",L"~mods/",Location::Archives,true);
        if (Plain(bin/L"reFramework",true))
            scan.Directory(bin/L"reFramework/Mods",L"reFramework/Mods/",Location::Libraries,true);
        size_t number{};
        for (const auto& root : ActiveLibraries(bin)) {
            CheckDataPath(root,false);
            scan.Directory(root/L"Mods",L"External "+std::to_wstring(++number)+L"/",Location::Libraries,true);
        }
        std::sort(scan.files.begin(),scan.files.end(),[](const auto& a,const auto& b){ return a.label < b.label; });
        for (auto& file : scan.files) scan.Match(file);
        if (scan.incomplete) result.push_back({L"Legacy inventory",L"Incomplete",L"Folder inaccessible or scan limit reached."});
        std::sort(scan.extras.begin(),scan.extras.end(),[](const auto& a,const auto& b){ return a.label < b.label; });
        Report(scan,result,bin,adapters,*receipts);
    } catch (...) {
        if (adapters) adapters->clear();
        Trace("MCM legacy inventory unavailable");
        return {{L"Legacy inventory",L"Unavailable",L"Check installation and library paths."}};
    }
    return result;
}
}

std::vector<Finding> Inspect(const fs::path& bin, const Vortex* receipts) noexcept {
    return Collect(bin,nullptr,receipts);
}

std::vector<Adapter> Adapters(const fs::path& bin) {
    std::vector<Adapter> result;
    Collect(bin,&result,nullptr);
    return result;
}
}
