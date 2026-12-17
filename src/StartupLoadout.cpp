#include "StartupLoadout.h"
#include "Management.h"
#include <algorithm>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>

namespace settings::mcm::startup {
namespace {
void Check(bool ok) {
    if (!ok) throw std::runtime_error("incompatible recovery profile");
}

std::string Key(const Mod& mod) {
    const auto& m = mod.manager;
    auto source = m.automatic.Present() ? m.automatic.pak : mod.folder;
    auto identity = source + L"|" + mod.id + L"|" + std::to_wstring(int(m.type)) + L"|" + m.adapterFile;
    return fs::path(PathKey(identity)).u8string();
}

struct Entry {
    int enabled{}, order{};
    std::string variant, digest;
};

void Restore(Mod& mod, const Entry& saved) {
    const auto first = mod.manager.first;
    auto& enabled = mod.fields.at(first);
    auto& order = mod.fields.at(first + 1);
    Check(enabled.Contains(saved.enabled) && order.Contains(saved.order));
    enabled.saved = saved.enabled;
    order.saved = saved.order;
    auto& last = mod.fields.back();
    if (last.command == Command::Variant) {
        auto match = std::find(last.choices.begin(), last.choices.end(), fs::u8path(saved.variant).wstring());
        Check(match != last.choices.end());
        last.saved = int(match - last.choices.begin());
    } else Check(saved.variant.empty());

    // A snapshot cannot approve a DLL or actor. Carry forward only a still
    // approved digest from the source profile. Startup verifies the bytes again.
    if (enabled.saved && mod.manager.StartupPlugin())
        Check(!saved.digest.empty() && saved.digest == fs::path(mod.manager.digest).u8string());
    if (!enabled.saved) mod.manager.digest.clear();
    Check(WriteRecoveryState(mod));
}
}

// Record management choices only. Never save DLLs, mod files, or author INIs.
std::string Snapshot(const Libraries& source, const Registry& mods) {
    Check(source.valid && !source.Pending());
    std::ostringstream out;
    out << "RFL1 " << std::quoted(fs::path(source.profiles.current).u8string())
        << ' ' << std::quoted(source.original) << '\n';
    for (const auto& mod : mods) {
        if (!mod.Managed() || mod.internal) continue;
        const auto& m = mod.manager;
        const auto& last = mod.fields.back();
        const auto& enabled = mod.fields.at(m.first);
        const auto& order = mod.fields.at(m.first + 1);
        auto value = [&](const Field& f) { return m.type == Package::Archive ? f.active : f.saved; };
        auto variant = last.command == Command::Variant ? last.choices.at(value(last)) : L"";
        out << Key(mod) << ' ' << value(enabled) << ' ' << value(order) << ' '
            << std::quoted(fs::path(variant).u8string()) << ' '
            << std::quoted(fs::path(m.digest).u8string()) << '\n';
    }
    out << "end\n";
    Check(bool(out));
    return out.str();
}

std::wstring Recover(const Profiles& active, const std::string& snapshot) {
    std::istringstream in(snapshot);
    std::string key, profile, libraries;
    Check(bool(in >> key >> std::quoted(profile) >> std::quoted(libraries)) && key == "RFL1");
    auto source = active;
    source.current = source.next = fs::u8path(profile).wstring();
    auto names = ProfileNames(active);
    Check(std::find(names.begin(), names.end(), source.current) != names.end());
    std::map<std::string, Entry> entries;
    while (in >> key && key != "end") {
        Entry item;
        Check(key.size() == 24 && bool(in >> item.enabled >> item.order >>
            std::quoted(item.variant) >> std::quoted(item.digest)));
        Check(entries.emplace(key, item).second);
    }
    Check(key == "end" && (in >> std::ws).eof());

    // Build outside the profile picker. Publish only a complete profile.
    auto root = ProfilesFolder(active, true);
    auto target = active;
    target.home /= L"Recovery";
    auto staging = ProfilesFolder(target, true);
    unsigned number = 0;
    do {
        Check(++number <= 1000);
        target.current = target.next = L"Recovered " + std::to_wstring(number);
    } while (fs::exists(root / target.current) || fs::exists(staging / target.current));
    Check(fs::create_directory(staging / target.current));
    if (!libraries.empty()) Check(WriteConfig(LibraryFile(target, true), libraries));
    auto mods = RecoverySources(source, target);
    ProfilePreview destination(target);
    for (auto& mod : mods) if (mod.Managed() && !mod.internal) {
        auto match = entries.find(Key(mod));
        if (match == entries.end()) continue; // New profiles default to disabled.
        Restore(mod, match->second);
        entries.erase(match);
    }
    for (const auto& entry : entries) Check(!entry.second.enabled);
    fs::rename(staging / target.current, root / target.current);
    return target.current;
}
}
