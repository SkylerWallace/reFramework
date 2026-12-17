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

bool SameArchive(const ArchiveSet& archive, const Vortex& vortex) {
    bool claimed = false;
    return !archive.stamp.empty() &&
           Inspect({archive.pak, false, archive.root, archive.loose}, vortex, claimed) == archive.stamp;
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
        ordered |= enabled.saved && (!m.automatic.loose || order.saved != order.initial);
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
