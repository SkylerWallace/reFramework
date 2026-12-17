#include "Libraries.h"
#include "Settings.h"
#include "Management.h"
#include <algorithm>

namespace settings::mcm {
namespace {
constexpr int profileRow = -4;
constexpr auto browseProfiles = L"New or browse...";

Field ProfileField(const Profiles& book) {
    Field row;
    row.label = book.Pending() ? L"Loadout Profile (next launch)" : L"Loadout Profile";
    row.help = book.Pending() ? L"Current profile: " + book.current + L". The selected profile takes effect on restart." :
        L"Profiles keep separate mod settings, directories, and load orders. Changes take effect on restart.";
    row.type = Control::Dropdown;
    row.command = Command::Library;
    row.directory = profileRow;
    // Keep the native popup short. Additional profiles are available in the picker.
    row.choices = {book.current};
    if (book.Pending()) row.choices.push_back(book.next);
    row.saved = book.Pending() ? 1 : 0;
    for (auto& name : ProfileNames(book)) {
        if (row.choices.size() >= 7) break;
        if (name != book.current && name != book.next) row.choices.push_back(name);
    }
    row.choices.push_back(browseProfiles);
    return row;
}

std::wstring Short(const fs::path& path) {
    auto label = path.filename().wstring();
    if (label.size() > 25) {
        label.resize(22);
        if (label.back() >= 0xd800 && label.back() <= 0xdbff) label.pop_back();
        label += L"...";
    }
    return label;
}

Field Action(std::wstring name, std::wstring help, int directory = -1) {
    Field row;
    row.label = std::move(name);
    row.help = std::move(help);
    row.type = Control::Dropdown;
    row.command = Command::Library;
    row.directory = directory;
    return row;
}
}

void LibraryPage::Insert(Registry& mods) {
    saved = ReadLibraries(GameBin());
    Mod page;
    page.framework = true;
    page.id = L"@framework";
    page.name = L"reFramework Settings";
    page.description = L"Manage loadout profiles and external mod directories.";
    Build(page);
    AddCompatibilityPage(mods, GameBin());
    mods.insert(mods.begin(), std::move(page));
}

void LibraryPage::Build(Mod& page) {
    page.fields.clear();
    page.libraryPending = saved.Pending();
    page.readOnly = !saved.valid;
    if (saved.valid) page.fields.push_back(ProfileField(saved.profiles));
    auto& set = saved.next;
    if (!set.entries.empty()) {
        auto master = Action(L"Enable External Mods", L"Controls all external directories. Individual choices are kept while paused.", -2);
        master.choices = {L"Off", L"On"};
        master.saved = set.enabled;
        page.fields.push_back(std::move(master));
    }
    Field browse = Action(set.entries.empty() ? L"External Mod Directory" : L"Add External Mod Directory",
        L"Adds a folder to this profile. Mods installed in the game remain available.");
    browse.choices = {set.entries.empty() ? L"Not configured" : L"Browse..."};
    if (!saved.valid) {
        browse.help = L"Check your profile and external directory configuration. Your files were left unchanged.";
        browse.choices = {L"Invalid config"};
    }
    page.fields.push_back(std::move(browse));
    if (!set.entries.empty()) {
        int i = 0;
        for (const auto& entry : set.entries) {
            auto label = std::to_wstring(i + 1) + L". " + Short(entry.path);
            auto row = Action(label, entry.path.wstring(), i++);
            const bool ready = Available(GameBin(), entry.path);
            row.choices = {ready ? (entry.enabled ? (set.enabled ? L"Enabled" : L"Paused") : L"Disabled") : L"Unavailable",
                           entry.enabled ? L"Disable" : L"Enable", L"Use Only This Directory",
                           L"Change Directory", L"Remove Directory"};
            if (!ready) row.help = L"Unavailable. " + row.help;
            else if (entry.enabled && !set.enabled) row.help = L"Paused by Enable External Mods. " + row.help;
            page.fields.push_back(std::move(row));
        }
    }
    auto report=Action(L"Create Bug Report",L"Open a local text report with your mod list and recent crash details. Review it before sharing. Nothing is uploaded.",-5);
    report.choices={L"Open Report..."};
    page.fields.push_back(std::move(report));
    for (const auto& id : CurrentDiscovery().duplicates) {
        if (page.fields.size() >= maxSettings) break;
        auto conflict = Action(L"Duplicate mod ID", L"All copies were skipped because multiple sources use the same ID. " + id, -3);
        conflict.choices = {Short(id)};
        page.fields.push_back(std::move(conflict));
    }
}

bool LibraryPage::Propose(const Field& field, int choice, std::wstring& error) {
    adding = false;
    profile.clear();
    draft = saved.next;
    const int index = field.directory;
    if (index == -5 || index == -3 || !field.Contains(choice)) return false;
    if (index == profileRow) {
        if (saved.Pending() && !saved.profiles.Pending()) {
            error = L"Finish directory changes first";
            return false;
        }
        auto name = field.choices[choice];
        if (name == browseProfiles) {
            auto root = ProfilesFolder(saved.profiles, true);
            auto path = PickDirectory(error, true);
            if (path.empty()) return false;
            auto names = ProfileNames(saved.profiles);
            auto found = std::find_if(names.begin(), names.end(), [&](auto& item) {
                return !_wcsicmp(item.c_str(), path.filename().c_str());
            });
            if (found == names.end() || !fs::equivalent(root, path.parent_path())) {
                error = L"Choose a valid folder inside Profiles";
                return false;
            }
            name = *found;
        }
        if (name == saved.profiles.next) return false;
        profile = name;
        question = name == saved.profiles.current ? L"Cancel the profile switch and stay on " + name + L"?" :
            L"Switch to " + name + L" on the next launch? The current loadout will be kept.";
        return true;
    }
    if (saved.profiles.Pending()) {
        error = L"Switch or cancel the profile first";
        return false;
    }
    if (index == -2) {
        if (draft.enabled == bool(choice)) return false;
        draft.enabled = choice != 0;
        question = choice ? L"Resume external mods?" : L"Pause all external mods and keep your choices?";
        return true;
    }
    if (index == -1 || choice == 3) {
        if (index == -1 && draft.entries.size() >= maxLibraries) {
            error = L"Directory limit reached";
            return false;
        }
        auto path = PickDirectory(error);
        if (path.empty()) return false;
        if (index == -1) {
            adding = !draft.entries.empty() && draft.enabled;
            draft.entries.push_back({path, true});
            question = adding ? L"Add this directory? Enabling resumes trusted mods." :
                       draft.enabled ? L"Enable this directory? Installed mods start by default." :
                                       L"Add this directory while external mods are paused?";
        } else {
            if (draft.entries.at(index).path == path) return false;
            draft.entries[index].path = path;
            question = L"Replace this directory? Files in the old folder will be kept.";
        }
        question += L"\n" + path.wstring();
        return true;
    }
    auto& entry = draft.entries.at(index);
    switch (choice) {
    case 1:
        entry.enabled = !entry.enabled;
        question = (entry.enabled ? L"Enable " : L"Disable ") + field.label + L"?";
        break;
    case 2:
        draft.enabled = true;
        for (auto& dir : draft.entries) dir.enabled = &dir == &entry;
        question = L"Use only " + field.label + L" for external mods? Local mods stay available.";
        break;
    case 4:
        question = L"Forget " + field.label + L"? All files and settings will be kept.";
        draft.entries.erase(draft.entries.begin() + index);
        break;
    default: return false;
    }
    return true;
}

bool LibraryPage::Save(Registry& pages, std::wstring& error) {
    if (!profile.empty()) {
        if (!StageProfile(saved, profile, error)) return false;
        profile.clear();
    } else if (!StageLibraries(saved, draft, error, ScheduleLibraries, &pages)) return false;
    if (pages.empty() || !pages.front().framework) Insert(pages);
    else Build(pages.front());
    return true;
}
}
