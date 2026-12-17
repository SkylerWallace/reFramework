#include "Libraries.h"
#include "Management.h"
#include "Settings.h"
#include "Vortex.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace settings::mcm {
namespace {
constexpr auto config = L"reFramework.library.txt";
thread_local const Loadout* preview{};
thread_local const std::vector<fs::path>* scanning{};

struct Preview {
    const Loadout* previous = preview;
    explicit Preview(const Loadout& candidate) { preview = &candidate; }
    ~Preview() { preview = previous; }
};

void Check(bool valid, const wchar_t* reason = L"Invalid library file") {
    if (!valid) throw reason;
}

void Append(Loadout& set, const std::string& value, bool enabled) {
    auto root = fs::u8path(value);
    root.make_preferred();
    if (!root.has_filename()) root = root.parent_path();
    Check(set.entries.size() < maxLibraries && root.is_absolute() && root.has_filename() &&
          root.root_name().wstring().size() == 2 && root.native().size() <= 1024 &&
          root.native().find_first_of(L"<>|\"*?\r\n\t") == std::wstring::npos);
    for (const auto& part : root.relative_path()) {
        auto name = part.wstring();
        Check(!name.empty() && name.back() != L'.' && name.back() != L' ' && name.find(L':') == name.npos);
    }
    for (const auto& existing : set.entries)
        Check(!Overlap(root, existing.path), L"Directory already covered");
    set.entries.push_back({root, enabled});
}

std::string Encode(const Loadout& set) {
    std::string text = set.enabled ? "on\n" : "off\n";
    for (const auto& entry : set.entries) {
        text += entry.enabled ? '+' : '-';
        text += entry.path.u8string() + "\n";
    }
    return text;
}

Loadout Decode(std::istream& in, bool& another) {
    std::string line;
    Check(bool(std::getline(in, line)) && (line == "on" || line == "off"));
    Loadout set{line == "on"};
    another = false;
    while (std::getline(in, line)) {
        if (line == "next") { another = true; break; }
        Check(line.size() > 1 && (line[0] == '+' || line[0] == '-'));
        Append(set, line.substr(1), line[0] == '+');
    }
    return set;
}

fs::path Input(const fs::path& bin, const Profiles& book) {
    auto file = LibraryFile(book, false);
    return book.current == L"Default" ? ReadPath(file, bin / config) : file;
}

bool Fresh(const fs::path& bin, const Libraries& saved) {
    auto now = ReadProfiles(bin);
    return saved.valid && now.home == saved.profiles.home && now.original == saved.profiles.original &&
           ReadConfig(Input(bin, now)) == saved.original;
}

bool Store(const fs::path& bin, Libraries& saved) {
    auto text = "RF2\n" + Encode(saved.current);
    if (saved.Pending()) text += "next\n" + Encode(saved.next);
    if (!Fresh(bin, saved) || !WriteConfig(LibraryFile(saved.profiles, true), text)) return false;
    saved.original = std::move(text);
    return true;
}

bool Uses(const Loadout& set, const fs::path& root) {
    if (set.enabled) for (const auto& dir : set.entries)
        if (dir.enabled && dir.path == root) return true;
    return false;
}

bool HasArchives(const Registry& mods) {
    for (const auto& m : mods) if (m.manager.type == Package::Archive && !m.manager.automatic.loose) {
        const auto& enabled = m.fields[m.manager.first];
        if (enabled.saved || enabled.active) return true;
    }
    return false;
}

// Check once before confirming and again in the companion after exit.
// Never import the old directory's preferences into a different loadout.
bool Transition(const fs::path& bin, Libraries& saved, bool finish, bool deploy, std::wstring& error,
                Registry* proposed = nullptr, DiscoveryReport* proposedReport = nullptr,
                const Libraries* target = nullptr) {
    DiscoveryReport prior, report;
    auto before = ScanPackages(prior);
    const Vortex previous(bin);
    ProfilePreview profile(target ? target->profiles : saved.profiles);
    Preview use(saved.next);
    const Vortex vortex(bin);
    for (const auto& dir : saved.next.entries) {
        if (!dir.enabled || !saved.next.enabled) continue;
        Check(!previous.Staged(dir.path) && !vortex.Staged(dir.path), L"Choose a deployment folder");
        Check(Available(bin, dir.path) || (!target && Uses(saved.current, dir.path)), L"Directory unavailable");
    }
    auto after = ScanPackages(report);
    if (target) {
        for (const auto& skipped : report.skipped)
            Check(std::find(prior.skipped.begin(), prior.skipped.end(), skipped) != prior.skipped.end(),
                  L"Invalid package in profile");
    }
    if (!report.duplicates.empty()) {
        error = L"Duplicate ID: " + report.duplicates.front();
        return false;
    }
    const auto plan = Resolve(after);
    const auto priorPlan = Resolve(before);
    for (size_t i = 0; i < after.size(); ++i) if (!plan.errors[i].empty()) {
        const auto old = std::find_if(before.begin(), before.end(), [&](const Mod& mod) {
            return mod.id == after[i].id && mod.folder == after[i].folder;
        });
        if (old != before.end() && priorPlan.errors[old - before.begin()] == plan.errors[i]) continue;
        error = after[i].name + L" - " + plan.errors[i];
        return false;
    }
    if (proposed) *proposed = after;
    if (proposedReport) *proposedReport = std::move(report);
    // An offline drive can hide the last deployed manifest. Still require
    // the archive checks in that case, so nothing gets left silently mounted.
    const auto receipt = bin.parent_path().parent_path() / L"Content/Paks/~reFramework/deployment.txt";
    deploy |= HasArchives(before) || HasArchives(after) || fs::exists(receipt);
    // Only known outgoing libraries can retire a previously deployed ID.
    // Disabled placeholders are for receipt validation only, never saved.
    for (auto& old : before) {
        if (old.manager.type != Package::Archive || !old.fields[old.manager.first].active) continue;
        auto root = old.manager.automatic.Present() ? fs::path(old.manager.automatic.root).parent_path()
                                                   : fs::path(old.folder).parent_path().parent_path();
        if (!Uses(saved.current, root) || Uses(saved.next, root)) continue;
        if (std::any_of(after.begin(), after.end(), [&](const Mod& m) { return m.id == old.id; })) continue;
        old.fields[old.manager.first].saved = 0;
        after.push_back(std::move(old));
    }
    if (!finish) return !deploy || CheckArchives(bin, after, error);
    saved.current = saved.next;
    auto commit = [&]() noexcept {
        try {
            if (!target) return Store(bin, saved);
            auto next = target->profiles;
            return Fresh(bin, saved) && ReadConfig(Input(bin, next)) == target->original &&
                   StoreProfiles(next);
        } catch (...) { return false; }
    };
#ifdef RF_DLL_ONLY
    // Revalidate the complete destination before publishing the selector.
    return (!deploy || CheckArchives(bin, after, error)) && commit();
#else
    return deploy ? ApplyArchives(bin, after, commit) : commit();
#endif
}
}

bool Libraries::Pending() const { return profiles.Pending() || Encode(current) != Encode(next); }

static Libraries Load(const fs::path& bin, const Profiles& profiles) noexcept {
    try {
        Libraries book;
        book.profiles = profiles;
        book.original = ReadConfig(Input(bin, profiles));
        auto text = book.original;
        if (text.empty()) return book;
        Check(text.find('\0') == text.npos);
        if (!text.compare(0, 3, "\xef\xbb\xbf")) text.erase(0, 3);
        for (size_t i = 0; (i = text.find('\r', i)) != text.npos;) {
            Check(i + 1 < text.size() && text[i + 1] == '\n');
            text.erase(i, 1);
        }
        if (text.compare(0, 4, "RF2\n")) {
            while (!text.empty() && text.back() == '\n') text.pop_back();
            Append(book.current, text, true);
            book.next = book.current;
        } else {
            std::istringstream input(text.substr(4));
            bool more{};
            book.current = Decode(input, more);
            book.next = more ? Decode(input, more) : book.current;
            Check(!more);
        }
        return book;
    } catch (...) {
        Libraries invalid;
        invalid.valid = false;
        return invalid;
    }
}

Libraries ReadLibraries(const fs::path& bin) noexcept {
    try { return Load(bin, ReadProfiles(bin)); }
    catch (...) {
        Libraries invalid;
        invalid.valid = false;
        return invalid;
    }
}

std::vector<fs::path> ActiveLibraries(const fs::path& bin) {
    if (scanning) return *scanning;
    Libraries book;
    if (!preview) book = ReadLibraries(bin);
    const auto& set = preview ? *preview : book.current;
    std::vector<fs::path> roots;
    if (set.enabled) for (const auto& dir : set.entries)
        if (dir.enabled && Available(bin, dir.path)) roots.push_back(dir.path);
    return roots;
}

Registry ScanPackages(DiscoveryReport& report) {
    // Parse and validate the directory list once per discovery pass.
    // Writes and activations outside this scope recheck the filesystem.
    auto bin = GameBin();
    auto selected = ActiveProfiles(bin);
    ProfilePreview session(selected);
    auto roots = ActiveLibraries(bin);
    struct Scope {
        const std::vector<fs::path>* previous = scanning;
        ~Scope() { scanning = previous; }
    } guard;
    scanning = &roots;
    return ScanRoots(report);
}

// Read approvals in their original scope while resolving the snapshot's libraries.
Registry RecoverySources(const Profiles& source, const Profiles& destination) {
    const auto bin = GameBin();
    auto target = Load(bin, destination);
    Check(target.valid && !target.Pending());
    for (const auto& dir : target.current.entries)
        if (target.current.enabled && dir.enabled) Check(Available(bin, dir.path));
    Preview libraries(target.current);
    ProfilePreview profile(source);
    DiscoveryReport report;
    auto mods = ScanPackages(report);
    Check(report.duplicates.empty());
    return mods;
}

bool StageLibraries(Libraries& saved, Loadout next, std::wstring& error, bool (*schedule)(), Registry* live) {
    try {
        const auto bin = GameBin();
        Check(Fresh(bin, saved), L"Reopen Options to refresh");
        Check(!saved.profiles.Pending(), L"Switch or cancel the profile first");
        Libraries candidate = saved;
        candidate.next = {};
        candidate.next.enabled = next.entries.empty() || next.enabled;
        for (const auto& dir : next.entries)
            Append(candidate.next, dir.path.u8string(), dir.enabled);
        for (const auto& dir : candidate.next.entries) {
            const auto& old = saved.next.entries;
            if (std::any_of(old.begin(), old.end(), [&](const Directory& e) { return e.path == dir.path; })) continue;
            Check(!Vortex(bin).Staged(dir.path), L"Choose a deployment folder");
            Check(PrepareLibrary(bin, dir.path, true), L"Choose an empty folder or library");
        }
        Registry proposed;
        DiscoveryReport report;
        if (candidate.Pending() && !Transition(bin, candidate, false, false, error, &proposed, &report))
            return false;
        // Keep a complete outgoing deployment available for the companion
        // if a mounted archive or startup-only plugin still owns it.
        if (live && candidate.Pending() && CanRemoveLive(*live, proposed)) {
            Preview use(candidate.next);
            for (const auto& m : proposed) if (m.manager.type == Package::Archive) {
                const auto& enabled = m.fields[m.manager.first];
                if (enabled.saved != enabled.active) {
                    Check(ScheduleExit(false), L"Cannot schedule changes for the next launch");
                    break;
                }
            }
            candidate.current = candidate.next;
            auto commit = [&] { return Store(bin, candidate); };
            if (!SwitchLive(*live, std::move(proposed), commit, error)) return false;
            PublishDiscovery(std::move(report));
        } else {
            if (candidate.Pending()) Check(schedule(), L"Cannot schedule changes for the next launch");
            Check(Store(bin, candidate), L"Cannot save directories");
        }
        saved = std::move(candidate);
        Trace("MCM libraries saved count=%zu pending=%d", saved.next.entries.size(), saved.Pending());
        return true;
    } catch (const wchar_t* reason) { error = reason; }
    catch (...) { error = L"Directory or config unavailable"; }
    return false;
}

// Profile switches never hot-start a second set of plugins. Validate both
// views now and again on exit. Only the deployment commit changes the selector.
static bool Switch(const fs::path& bin, Libraries saved, bool finish, bool deploy, std::wstring& error) {
    Check(Encode(saved.current) == Encode(saved.next), L"Finish directory changes first");
    auto target = saved.profiles;
    target.current = target.next;
    auto folder = ProfilesFolder(target, false) / target.current;
    if (!finish) CheckDataPath(folder, true);
    Check(fs::is_directory(folder), L"Profile unavailable");
    auto destination = Load(bin, target);
    Check(destination.valid && !destination.Pending(), L"Check the target profile");
    saved.next = destination.current;
    return Transition(bin, saved, finish, deploy, error, nullptr, nullptr, &destination);
}

bool StageProfile(Libraries& saved, const std::wstring& name, std::wstring& error, bool (*schedule)()) {
    try {
        auto bin = GameBin();
        Check(Fresh(bin, saved), L"Reopen Options to refresh");
        auto names = ProfileNames(saved.profiles);
        Check(std::find(names.begin(), names.end(), name) != names.end(), L"Unknown profile");
        Libraries candidate = saved;
        candidate.profiles.next = name;
        if (candidate.profiles.Pending()) {
            if (!Switch(bin, candidate, false, false, error)) return false;
            Check(schedule(), L"Cannot schedule changes for the next launch");
        }
        Check(StoreProfiles(candidate.profiles), L"Cannot save profile");
        saved = std::move(candidate);
        Trace("MCM profile current=%ls next=%ls", saved.profiles.current.c_str(), name.c_str());
        return true;
    } catch (const wchar_t* message) { error = message; }
      catch (...) { error = L"Cannot switch profile"; }
    return false;
}

bool FinishLibraries(bool deploy) {
    try {
        auto bin = GameBin();
        auto saved = ReadLibraries(bin);
        if (!saved.valid) return false;
        if (saved.profiles.Pending()) {
            std::wstring error;
            return Switch(bin, saved, true, deploy, error);
        }
#ifdef RF_DLL_ONLY
        if (!saved.Pending()) return !deploy;
#else
        if (!saved.Pending()) return !deploy || ApplyArchives(bin, DiscoverMods());
#endif
        std::wstring reason;
        return Transition(bin, saved, true, deploy, reason);
    } catch (...) { return false; }
}
}
