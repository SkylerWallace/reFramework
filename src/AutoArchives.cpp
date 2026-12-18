#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "AutoArchives.h"
#include "Libraries.h"
#include "Management.h"
#include "Profiles.h"
#include "Settings.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>

namespace settings::mcm {
namespace {
bool Plain(const fs::path& file, bool folder) {
    auto attr = GetFileAttributesW(file.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attr & FILE_ATTRIBUTE_DIRECTORY) == folder;
}

bool PackageFolder(const fs::path& folder) {
    // A manifest owns its whole directory, even if it is invalid or inaccessible.
    for (auto name : {L"reFramework.json", L"settings.json", L"reFrameworkPlugin.dll", L"plugin.asi", embeddedClient}) {
        if (GetFileAttributesW((folder / name).c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    }
    WIN32_FIND_DATAW info{};
    auto plugin = FindFirstFileW((folder / L"*.uplugin").c_str(), &info);
    if (plugin == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    FindClose(plugin);
    return false;
}

bool ValidRoot(const fs::path& bin, const fs::path& root, bool loose) {
    if (!Plain(root, true)) return false;
    if (loose) {
        auto end = bin.parent_path().parent_path();
        return root == end / L"Content/Paks/~mods" && Plain(end / L"Content", true) &&
               Plain(root.parent_path(), true);
    }
    if (root == bin / L"reFramework/Mods") return Plain(root.parent_path(), true);
    for (const auto& library : ActiveLibraries(bin)) if (root == library / L"Mods") return true;
    return false;
}

// Recognize common unzipped layouts without recursively importing backups,
// optional variants, or other loader trees.
constexpr const wchar_t* layouts[] = {L"Packages", L"End/Content/Paks/~mods", L"Content/Paks/~mods"};

bool ValidParent(const fs::path& parent, const fs::path& root, bool loose) {
    if (parent == root) return true;
    auto relative = parent.lexically_relative(root);
    if (relative.empty() || relative.begin()->wstring().front() == L'.') return false;
    auto top = root / *relative.begin();
    if (!Plain(top, true) || !PackageFolder(top)) return false;
    if (top == parent) return true;
    if (loose) return false;
    for (auto suffix : layouts) {
        auto dir = top / suffix;
        if (dir != parent) continue;
        dir = top;
        for (const auto& element : fs::path(suffix)) {
            dir /= element;
            if (!Plain(dir, true) || !PackageFolder(dir)) return false;
        }
        return true;
    }
    return false;
}

std::wstring Key(const fs::path& path) {
    auto value = path.lexically_normal().wstring();
    CharLowerBuffW(value.data(), static_cast<DWORD>(value.size()));
    return value;
}

std::wstring Id(const Source& source) {
    // Keep simple names readable. Bound and disambiguate names containing spaces,
    // unicode, or punctuation. The source root is separately scoped by the profile.
    auto stem = Key(source.path.stem());
    std::wstring prefix = source.loose ? L"loose." : L"auto.";
    if (stem.size() <= 48 && !stem.empty() && stem.back() != L'.' &&
        stem.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") == stem.npos)
        return prefix + stem;
    return prefix + L"set-" + PathKey(source.path.stem());
}

const wchar_t* Category(const fs::path& path) {
    auto name = Key(path.stem());
    struct Hint { const wchar_t* word; const wchar_t* category; };
    static constexpr Hint hints[] = {
        {L"music",L"music"}, {L"audio",L"audio"}, {L"voice",L"voice"}, {L"camera",L"camera"},
        {L"outfit",L"outfits"}, {L"dress",L"outfits"}, {L"hair",L"hair"}, {L"sword",L"weapons"},
        {L"weapon",L"weapons"}, {L"texture",L"graphics"}, {L"combat",L"combat"}, {L"balance",L"balance"},
        {L"materia",L"materia"}, {L"fix",L"fixes"}, {L"menu",L"menus"}, {L"hud",L"hud"}
    };
    for (const auto& hint : hints) if (name.find(hint.word) != name.npos) return hint.category;
    return L""; // No category hint. Use the same default as a manifest without an icon.
}

std::wstring Stamp(const fs::path& file) {
    return std::to_wstring(fs::file_size(file)) + L"/" +
           std::to_wstring(fs::last_write_time(file).time_since_epoch().count()) + L";";
}

// Validate all siblings before granting control. An incomplete trio is never
// downgraded to a PAK-only package. Never open a redirected file.
std::wstring Inspect(const Source& source, const Vortex& vortex, bool& claimed) {
    const auto& pak = source.path;
    const auto& root = source.archiveRoot;
    auto parent = pak.parent_path();
    if (_wcsicmp(pak.extension().c_str(), L".pak") || vortex.Staged(pak)) return {};
    const bool plugin = source.loose && root == GameBin().parent_path().parent_path() / L"Mods";
    std::wstring stamp;
    if (plugin) {
        const auto folder = parent.parent_path().parent_path().parent_path();
        const auto name = folder.filename().wstring();
        if (folder.parent_path()!=root || parent!=folder/L"Content/Paks/WindowsNoEditor" ||
            pak.filename()!=name+L"End-WindowsNoEditor.pak") return {};
        for (auto dir=parent; dir!=root.parent_path(); dir=dir.parent_path())
            if (!Plain(dir,true)) return {};
        const auto descriptor = folder / (name + L".uplugin");
        if (!Plain(descriptor,false) || vortex.Uncertain(folder) ||
            (vortex.Owns(folder) && !vortex.VerifiedBlueprintSource(folder))) return {};
        stamp = Stamp(descriptor);
        for (const auto& entry : fs::directory_iterator(parent))
            if (!_wcsicmp(entry.path().extension().c_str(),L".pak") && entry.path()!=pak) return {};
    } else if (!ValidRoot(GameBin(), root, source.loose) || !ValidParent(parent, root, source.loose)) return {};
    if (parent != root) {
        // A nested deployment receipt is outside the standard Vortex scan.
        // Do not infer exclusive ownership of any sibling in that directory.
        for (auto dir = parent; dir != root; dir = dir.parent_path()) {
            WIN32_FIND_DATAW info{};
            auto receipt = FindFirstFileW((dir / L"vortex.deployment.*.json").c_str(), &info);
            if (receipt != INVALID_HANDLE_VALUE) {
                FindClose(receipt);
                claimed = true;
                return {};
            }
            if (GetLastError() != ERROR_FILE_NOT_FOUND) return {};
        }
    }
    auto toc = fs::path(pak).replace_extension(L".utoc");
    auto data = fs::path(pak).replace_extension(L".ucas");
    auto missing = [](const fs::path& file) {
        return GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES &&
               GetLastError() == ERROR_FILE_NOT_FOUND;
    };
    const bool single = missing(toc) && missing(data);
    if (plugin && single) return {};
    // Only in-place mounts can use a Vortex source. Never stage or
    // redeploy it. Require the entire set to match a single deployment.
    const auto* owner = source.loose ? vortex.Identify(pak) : nullptr;
    for (const auto& file : {pak, toc, data}) {
        if (vortex.Uncertain(file) || (owner ? vortex.Identify(file)!=owner : vortex.Owns(file))) {
            claimed = true;
            return {};
        }
        if (!Plain(file, false) || !fs::file_size(file)) return {};
        stamp += Stamp(file);
        if (single) break;
    }
    if (!single) {
        char header[64]{};
        std::ifstream input(toc, std::ios::binary);
        if (!input.read(header, sizeof header) || memcmp(header, "-==--==--==--==-", 16)) return {};
    }
    return stamp;
}

struct Decision {
    bool enabled;
    unsigned rank;
};
std::atomic_bool routed{};
std::map<std::wstring, Decision> decisions;
std::map<std::wstring, unsigned> deployedRanks;
}

void FindArchives(const fs::path& root, bool loose, std::vector<Source>& results) {
    auto visit = [&](const fs::path& folder, bool children, auto& self) -> void {
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const auto file = it->path();
            if (!_wcsicmp(file.extension().c_str(), L".pak") && Plain(file, false))
                results.push_back({file, false, root, loose});
            else if (children && Plain(file, true) && file.filename().wstring().front() != L'.') {
                try {
                    if (!PackageFolder(file)) continue;
                    self(file, false, self);
                    if (!loose) for (auto layout : layouts) {
                        auto nested = file / layout;
                        if (ValidParent(nested, root, false)) self(nested, false, self);
                    }
                } catch (...) { Trace("MCM inaccessible archive folder"); }
            }
        }
    };
    visit(root, true, visit);
}

bool DescribeArchive(Mod& mod, const Source& source, const Vortex& vortex) {
    bool claimed = false;
    auto stamp = Inspect(source, vortex, claimed);
    if (stamp.empty() || (source.loose && !routed)) {
        if (mod.fields.empty()) return false;
        if (claimed) {
            mod.description = L"Check Vortex deployment and ownership.";
            mod.fields.front().choices = {L"Vortex"};
        } else if (stamp.empty()) {
            mod.description = L"Check for an empty PAK, incomplete IoStore files, or an unsafe path.";
            mod.fields.front().choices = {L"Check files"};
        } else mod.description = L"Native mount control unavailable. The game controls loading.";
        mod.fields.front().help = mod.description;
        return false;
    }
    mod.id = source.loose && vortex.Identify(source.path) ?
        L"deployed." + PathKey(source.path.lexically_relative(source.archiveRoot)) : Id(source);
    mod.icon = Category(source.path);
    if (mod.name.size() > 2 && !_wcsicmp(mod.name.c_str() + mod.name.size() - 2, L"_P"))
        mod.name.resize(mod.name.size() - 2);
    mod.folder = source.path.parent_path().wstring();
    mod.manager.type = Package::Archive;
    mod.manager.automatic = {source.archiveRoot.wstring(), source.path.wstring(), stamp, source.loose};
    mod.readOnly = false;
    mod.fields.clear();
    mod.description = source.loose ? L"Changes apply on restart without moving files."
        : source.archiveRoot == GameBin() / L"reFramework/Mods"
            ? L"Local archive. Changes apply at startup."
            : L"Detected archive. Enable to deploy on the next launch.";
    return true;
}

// Group only unowned loose trios with the same automatic ID. Never
// collapse distinct builds, manifest definitions, or separate metadata.
void GroupLooseCopies(Registry& mods, std::map<std::wstring,int>& counts) {
    std::map<std::wstring,std::vector<size_t>> looseGroups;
    for (size_t i=0; i<mods.size(); ++i) {
        const auto& m = mods[i];
        if (counts.at(m.id)>1 && m.id.compare(0,6,L"loose.")==0 &&
            m.manager.type==Package::Archive && m.manager.automatic.loose)
            looseGroups[m.id].push_back(i);
    }
    std::vector<bool> remove(mods.size());
    for (auto& [id,indices] : looseGroups) {
        if (indices.size()!=size_t(counts.at(id))) continue;
        auto archive = [&](size_t i) -> ArchiveSet& { return mods[i].manager.automatic; };
        std::sort(indices.begin(),indices.end(),[&](size_t a,size_t b) {
            const auto& x=archive(a).pak;
            const auto& y=archive(b).pak;
            return x.size()==y.size() ? x<y : x.size()<y.size();
        });
        auto& first=archive(indices.front());
        auto fingerprint = [](const fs::path& pak) -> std::wstring {
            std::error_code ec;
            if (fs::exists(fs::path(pak).replace_extension(L".reFramework.json"),ec) || ec) return {};
            std::ifstream toc(fs::path(pak).replace_extension(L".utoc"),std::ios::binary);
            uint64_t container{};
            if (!toc.seekg(56).read(reinterpret_cast<char*>(&container),8) ||
                !container || container==UINT64_MAX) return {};
            std::wstring result;
            for (auto ext : {L".utoc",L".pak",L".ucas"}) {
                auto hash=Digest(fs::path(pak).replace_extension(ext));
                if (hash.empty()) return {};
                result+=hash;
            }
            return result;
        };
        const auto key=fingerprint(first.pak);
        if (key.empty() || !std::all_of(indices.begin()+1,indices.end(),[&](size_t i) {
                return archive(i).root==first.root && fingerprint(archive(i).pak)==key;
            })) continue;
        for (size_t i : indices) if (i!=indices.front()) {
            first.copies.emplace_back(archive(i).pak,archive(i).stamp);
            remove[i]=true;
        }
        counts[id]=1;
        Trace("MCM grouped identical loose archives id=%ls count=%zu",id.c_str(),indices.size());
    }
    for (size_t i=mods.size(); i>0; --i)
        if (remove[i-1]) mods.erase(mods.begin()+i-1);
}

bool SameArchive(const ArchiveSet& archive, const Vortex& vortex) {
    bool claimed = false;
    for (const auto& [pak,stamp] : archive.copies)
        if (Inspect({pak,false,archive.root,true},vortex,claimed)!=stamp) return false;
    return !archive.stamp.empty() &&
           Inspect({archive.pak, false, archive.root, archive.loose}, vortex, claimed) == archive.stamp;
}

// The engine can enumerate two builds of one content plugin in either
// order. Only resolve the conventional Name versus Name1.004 layout.
fs::path PreferredPluginArchive(const fs::path& pak, uint64_t container) {
    if (!container || container==UINT64_MAX) return {};
    try {
        const auto root=GameBin().parent_path().parent_path()/L"Mods";
        const auto relative=pak.lexically_normal().lexically_relative(root);
        constexpr std::wstring_view suffix=L"End-WindowsNoEditor.pak";
        const auto file=pak.filename().wstring();
        if (file.size()<=suffix.size() || file.compare(file.size()-suffix.size(),suffix.size(),suffix)) return {};
        const auto name=file.substr(0,file.size()-suffix.size());
        if (relative.empty()) return {};
        const auto folder=relative.begin()->wstring();
        if (folder.size()<=name.size() || folder.compare(0,name.size(),name)) return {};
        const auto version=folder.substr(name.size());
        if (version.size()!=5 || version[1]!=L'.' || version.find_first_not_of(L"0123456789.")!=version.npos ||
            version.find(L'.')!=1 || version.rfind(L'.')!=1) return {};
        const auto tail=fs::path(L"Content/Paks/WindowsNoEditor")/file;
        if (relative!=fs::path(folder)/tail || name==L"." || name==L".." ||
            name.find_first_of(L":/\\")!=name.npos || name.back()==L'.' || name.back()==L' ') return {};
        const auto preferred=root/name/tail;
        const Vortex vortex(GameBin());
        std::wstring descriptor;
        for (auto& dir : {folder,name}) {
            const auto parent=root/dir;
            const auto path=parent/tail;
            if (vortex.Staged(path) || vortex.Uncertain(path)) return {};
            for (auto p=path.parent_path(); p!=root.parent_path(); p=p.parent_path())
                if (p==p.parent_path() || !Plain(p,true)) return {};
            if (fs::exists(parent/L"Binaries") || fs::exists(parent/L"Scripts") ||
                fs::exists(parent/L"reFramework.json") || fs::exists(parent/L"settings.json")) return {};
            for (const auto& entry : fs::directory_iterator(path.parent_path()))
                if (Key(entry.path().extension())==L".pak" && entry.path()!=path) return {};
            auto hash=Digest(parent/(name+L".uplugin"));
            if (hash.empty() || (!descriptor.empty() && descriptor!=hash)) return {};
            descriptor=hash;
            for (auto ext : {L".pak",L".utoc",L".ucas"})
                if (!Plain(fs::path(path).replace_extension(ext),false)) return {};
        }
        char header[64]{};
        std::ifstream toc(fs::path(preferred).replace_extension(L".utoc"),std::ios::binary);
        if (!toc.read(header,sizeof header) || memcmp(header,"-==--==--==--==-",16) ||
            memcmp(header+56,&container,sizeof container)) return {};
        return preferred;
    } catch (...) { return {}; }
}

void BeginLooseDiscovery() { routed = true; }

void FreezeArchiveChoices(const Registry& mods) {
    // Never read an edited profile midway through an engine scan.
    std::map<std::wstring, Decision> choices;
    auto active = mods;
#ifndef RF_DLL_ONLY
    for (auto& mod : active) if (mod.Managed())
        for (auto& field : mod.fields) if (field.command != Command::None) field.saved = field.active;
#endif
    auto plan = Resolve(active);
    std::map<std::wstring, unsigned> ranks;
    bool ordered = false;
    for (const auto& mod : mods) {
        auto& m = mod.manager;
        if (m.type != Package::Archive) continue;
        const auto& enabled = mod.fields[m.first];
        const auto& order = mod.fields[m.first + 1];
        if (m.automatic.loose) choices.emplace(Key(m.automatic.pak), Decision{enabled.active != 0, 0});
#ifdef RF_DLL_ONLY
        // A library install alone must not break native priority ties.
        ordered |= enabled.saved && order.saved != order.initial;
#else
        ordered |= enabled.active && order.active != order.initial;
#endif
    }
    if (ordered && !choices.empty()) {
        unsigned rank = 0;
        for (auto i : plan.order) {
            const auto& m = mods[i].manager;
            if (m.type != Package::Archive) continue;
            ++rank;
            if (m.automatic.loose) choices.at(Key(m.automatic.pak)).rank = rank;
            else if (!m.preserveName) ranks.emplace(mods[i].id, rank);
        }
    }
    for (const auto& mod : mods) {
        const auto& archive=mod.manager.automatic;
        for (const auto& copy : archive.copies)
            choices.emplace(Key(copy.first),choices.at(Key(archive.pak)));
    }
    decisions.swap(choices);
    deployedRanks.swap(ranks);
}

bool AllowArchive(const fs::path& source, unsigned& priority) {
    auto it = decisions.find(Key(source));
    if (it == decisions.end()) {
        // Only rank our own generated names when mixing both layouts.
        if (!deployedRanks.empty() && Key(source.parent_path().filename()) == L"~reframework") {
            const auto name = Key(source.filename());
            if (name.size() > 15 && name.compare(0, 3, L"rf_") == 0 && name[8] == L'_' &&
                name.compare(name.size() - 6, 6, L"_p.pak") == 0) {
                auto rank = deployedRanks.find(name.substr(9, name.size() - 15));
                if (rank != deployedRanks.end() && rank->second <= UINT_MAX - priority) priority += rank->second;
            }
        }
        return true;
    }
    const auto& choice = it->second;
    if (choice.rank <= UINT_MAX - priority) priority += choice.rank;
    Trace("MCM loose archive enabled=%d priority=%u file=%.180ls", choice.enabled, priority, source.filename().c_str());
    return choice.enabled;
}
}
