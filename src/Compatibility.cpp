#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "LegacyDiscovery.h"
#include "Blueprints.h"
#include "Libraries.h"
#include "PackageIds.h"
#include "ManagedMerge.h"
#include "Settings.h"
#include "Startup.h"
#ifdef RF_DLL_ONLY
#include "CompilerChain.h"
#endif
#include "ArchiveService.h"
#include "../sdk/Catalog.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <set>

namespace settings::mcm {
namespace fs = std::filesystem;

// Only opt-in archive packages participate. A dependency on a native DLL
// cannot be satisfied by an archive before that DLL has successfully started.
std::vector<SelectedPatch> SelectPatches(const Registry& mods, const Plan& plan) {
    std::map<std::wstring, std::wstring> active;
    for (auto i : plan.order) if (mods[i].manager.type == Package::Archive)
        active.emplace(mods[i].id, mods[i].version);

    std::vector<SelectedPatch> eligible;
    std::set<std::wstring> ids;
    for (auto i : plan.order) {
        for (const auto& rule : mods[i].manager.patches) {
            if (active.count(L"patch." + rule.id)) throw L"Patch ID conflicts with a mod";
            if (!ids.insert(rule.id).second) throw L"Duplicate compatibility patch ID";
            if (!std::all_of(rule.requiresIds.begin(), rule.requiresIds.end(),
                    [&](const auto& id) { return active.count(id); })) continue;
            if (!std::all_of(rule.versions.begin(), rule.versions.end(),
                    [&](const auto& v) { return active.at(v.first) == v.second; })) continue;
            eligible.push_back({i, rule});
        }
    }

    // Walk the entire eligible graph. A combined patch can transitively
    // replace smaller ones. Reject cycles instead of choosing by directory.
    std::map<std::wstring, unsigned> incoming;
    std::map<std::wstring, const ArchivePatch*> byId;
    for (const auto& entry : eligible) {
        byId.emplace(entry.rule.id, &entry.rule);
        incoming.emplace(entry.rule.id, 0);
    }
    for (const auto& entry : eligible)
        for (const auto& id : entry.rule.supersedes)
            if (byId.count(id)) ++incoming.at(id);

    std::vector<SelectedPatch> selected;
    std::vector<const ArchivePatch*> ready;
    for (const auto& entry : eligible) if (!incoming.at(entry.rule.id)) {
        selected.push_back(entry);
        ready.push_back(&entry.rule);
    }
    for (size_t i = 0; i < ready.size(); ++i)
        for (const auto& id : ready[i]->supersedes)
            if (byId.count(id) && !--incoming.at(id)) ready.push_back(byId.at(id));
    if (ready.size() != eligible.size()) throw L"Compatibility patch cycle";
    return selected;
}

namespace {
using Owners = std::map<uint64_t, std::set<std::wstring>>;
bool Plain(const fs::path& file) {
    const auto attributes = GetFileAttributesW(file.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

// UE4 IoStore v2/v3: export-bundle chunk IDs identify cooked packages.
// A shared package is evidence of overlap, never a proof of incompatibility.
bool ReadExports(const fs::path& toc, Owners& owners, size_t& budget) {
    // Keep the path as identity even when multiple mods use Main.utoc.
    const auto label=toc.lexically_normal().wstring();
    return packages::Exports(toc,budget,[&](uint64_t id) {
        owners[id].insert(label);
        return true;
    });
}

struct Scan {
    Owners owners;
    size_t scanned{}, skipped{}, remaining = 200000, entries = 20000;
    void Directory(const fs::path& root, unsigned depth = 0) {
        std::error_code error;
        if (!fs::exists(root,error)) { if (error) ++skipped; return; }
        if (depth > 12 || !Plain(root)) { ++skipped; return; }
        fs::directory_iterator it(root,error), end;
        for (; !error && it != end; it.increment(error)) {
            const auto& file = *it;
            if (!entries) { ++skipped; return; }
            --entries;
            const auto& path = file.path();
            if (!Plain(path)) { ++skipped; continue; }
            std::error_code entryError;
            const bool directory = file.is_directory(entryError);
            if (entryError) { ++skipped; continue; }
            if (directory) {
                if (path.filename().wstring().front() != L'.') Directory(path, depth+1);
            } else if (!_wcsicmp(path.extension().c_str(), L".utoc")) {
                if (ReadExports(path, owners, remaining)) ++scanned;
                else ++skipped;
            } else if (!_wcsicmp(path.extension().c_str(), L".pak") &&
                       !fs::exists(fs::path(path).replace_extension(L".utoc"),entryError)) ++skipped;
        }
        if (error) ++skipped;
    }
};
}

void AddCompatibilityPage(Registry& mods, const fs::path& bin) noexcept {
    try {
        Scan scan;
        auto end = bin.parent_path().parent_path();
        if (!Plain(end)) return;
        scan.Directory(end / "Mods");
        if (Plain(end / "Content") && Plain(end / "Content/Paks")) {
            scan.Directory(end / "Content/Paks/~mods");
            scan.Directory(end / "Content/Paks/~reFramework");
        }
        Mod page;
        page.id = L"@compatibility";
        page.name = L"Compatibility";
        page.description = L"Installed IoStore packages and saved patch plan. A shared package may be intentional.";
        page.readOnly = true;
        size_t issues{}, totalRows{};
        auto row = [&](std::wstring label, std::wstring value, std::wstring help) {
            ++totalRows;
            if (value == L"Failed" || value == L"Blocked" || value == L"Skipped" ||
                value == L"Warning" || value == L"Incomplete" || value == L"Host unavailable" ||
                value == L"Proxy name clash" || value == L"Adapter blocked" || value == L"Multiple copies") ++issues;
            if (page.fields.size() == maxSettings) return;
            if (help.size() > 240) help = help.substr(0,237) + L"...";
            page.fields.push_back({L"", label, help, Control::Dropdown, {value}});
        };
        size_t overlaps{};
        for (const auto& [id, files] : scan.owners) if (files.size() > 1) ++overlaps;
#ifdef RF_DLL_ONLY
        if (auto chain = compiler::Current(); chain.value)
            row(L"Compiler loader",chain.value,chain.help);
        std::error_code deploymentError;
        if (fs::exists(end/"Content/Paks/~reFramework",deploymentError))
            row(L"Old deployment", L"Blocked", L"Close Rebirth and move End/Content/Paks/~reFramework outside Paks before using direct mounts.");
#endif
        if (startup::Incomplete())
            row(L"Startup", L"Incomplete", L"Some mods or startup phases could not be verified. The recovery checkpoint was not updated.");
        const auto plan = Resolve(mods);
        for (size_t i=0; i<mods.size(); ++i)
            if (mods[i].FailedStartup() && plan.errors[i].empty())
                row(mods[i].DisplayName(), L"Failed", mods[i].manager.startupIssue);
        for (const auto& issue : archives::BlockedArchives()) {
            auto name = issue.name;
            for (auto& c : name) if (c<32 || c==L'<' || c==L'>' || c==L'$') c=L' ';
            auto label = fs::path(name).stem().wstring();
            if (label.size()>30) label = label.substr(0,27)+L"...";
            if (issue.warning) {
                row(label, L"Warning", issue.reason + L" " + name);
                continue;
            }
            row(label, L"Blocked", issue.reason + L" Update or disable the mod and restart. " + name);
            Trace("MCM compatibility blocked archive=%.240ls",issue.name.c_str());
        }
        row(L"Archives scanned", std::to_wstring(scan.scanned), L"Installed mod folders only. Generated outfit caches are excluded.");
        row(L"Unscanned", std::to_wstring(scan.skipped), L"PAK-only, linked, unsupported, or unreadable entries need manual review.");
        row(L"Shared packages", std::to_wstring(overlaps), L"Multiple source archives contain the same package ID. This does not identify the winning asset.");
        try {
            auto selected = SelectPatches(mods, plan);
            row(L"Planned patches", std::to_wstring(selected.size()), L"Based on saved choices when Options opened. Changes apply on the next launch.");
            for (const auto& patch : selected) row(L"Compatibility patch", L"Selected", patch.rule.id);
        } catch (const wchar_t* error) { row(L"Patch plan", L"Blocked", error); }
        auto rejected=LastMergeError();
        std::wstring failure;
        if (RefreshMerges(bin,mods,failure)) {
            page.libraryPending=ScheduleExit(false);
            row(L"Data Object merge",page.libraryPending ? L"Pending restart" : L"Host unavailable",
                L"Merge inputs changed. Restart to apply the new merge.");
        }
        if (failure.empty() && !rejected.empty())
            row(L"Last rejected edit",L"Blocked",rejected);
        if (!failure.empty()) row(L"Data Object merge", L"Blocked",failure);
        auto report=end/"Content/Paks/~reFramework/merged.txt";
        std::error_code reportError;
        if (Plain(report.parent_path()) && Plain(report) && fs::file_size(report,reportError)<32768) {
            std::wifstream info(report);
            for (std::wstring line;std::getline(info,line);) {
                if (line.size()<42 || line[40]!=L' ') continue;
                line.erase(0,41);
                Trace("MCM merged Data Object %.240ls",line.c_str());
                row(L"Data Object merge",L"Deployed",line);
            }
        }
        // Keep deployment and merge status above individual issues on long lists.
        const auto& discovery = CurrentDiscovery();
        if (discovery.failed)
            row(L"Mod discovery", L"Failed", L"Check access to the mod directories and reopen Options.");
        for (const auto& id : discovery.duplicates)
            row(L"Duplicate mod ID", L"Skipped", id + L". Keep only one source enabled.");
        for (const auto& folder : discovery.skipped)
            row(L"Invalid package", L"Skipped", L"Check the manifest and saved settings in " + folder);
        for (size_t i = 0; i < mods.size(); ++i)
            if (!plan.errors[i].empty()) row(mods[i].name, L"Blocked", plan.errors[i]);
        const auto group=InspectReunion(bin);
        if (!group.status.empty()) row(L"Reunion clients",group.status,group.detail);
        for (size_t i=0;i<group.clients.size();++i) {
            const auto& client=group.clients[i];
            const auto label=client.plugin.size()>28 ? client.plugin.substr(0,25)+L"..." : client.plugin;
            row(label,L"Client "+std::to_wstring(i+1),client.plugin+L" / "+client.actor+
                L". Verified clients start automatically.");
        }
        const auto legacyFiles = discovery.legacyFiles ? *discovery.legacyFiles : legacy::Inspect(bin);
        const auto* catalog = RF_GetCatalog(RF_CATALOG_V1);
        const auto count = catalog->list(nullptr, nullptr, 0);
        if (legacyFiles.empty() && !scan.scanned && !scan.skipped && !count &&
            page.fields.size() == 4 && page.fields.back().choices.front() == L"0") return;
        if (count) row(L"Registered content", std::to_wstring(count), L"Declarations from active mods. The relevant game integration must support each kind.");
        Trace("MCM compatibility scanned=%zu skipped=%zu shared=%zu", scan.scanned, scan.skipped, overlaps);
        for (const auto& [id, files] : scan.owners) if (files.size() > 1) {
            wchar_t hex[20]{};
            swprintf_s(hex,L"%016llX", static_cast<unsigned long long>(id));
            std::wstring names;
            for (const auto& name : files) {
                if (!names.empty()) names += L", ";
                auto relative=fs::path(name).lexically_relative(end);
                auto label=relative.generic_wstring();
                for (auto& c : label) if (c<32 || c==L'<' || c==L'>' || c==L'$') c=L' ';
                names += label;
            }
            Trace("MCM shared package %ls sources=%.320ls", hex, names.c_str());
            row(hex, L"Shared", names);
        }
        if (count) {
            std::vector<RF_Contribution> items((std::min)(count, maxSettings));
            catalog->list(nullptr, items.data(), static_cast<uint32_t>(items.size()));
            for (const auto& item : items)
                row(item.label, item.kind, std::wstring(item.identity) + L"  " + item.reference);
        }
        // Existing patch, merge, and conflict rows have priority in the bounded list.
        if (!legacyFiles.empty()) {
            page.description = L"Legacy files, archive overlaps, and patch status. File matches do not confirm activation.";
            const bool clipped = page.fields.size() + 1 + legacyFiles.size() > maxSettings;
            row(L"Legacy findings", std::to_wstring(legacyFiles.size()), clipped ?
                L"Only some findings fit. See the reFramework-Settings log for the complete inventory." :
                L"Read-only. Check the original loader. A descriptor or index match covers only that file.");
            for (const auto& item : legacyFiles) {
                Trace("MCM legacy label=%ls status=%ls detail=%.240ls", item.label.c_str(),
                    item.status.c_str(),item.detail.c_str());
                row(item.label, item.status, item.detail);
            }
        }
        if (issues) {
            page.menuName = page.name + L"  [" + std::to_wstring(issues) + L"]";
            page.description = std::to_wstring(issues) + (issues == 1 ? L" issue" : L" issues") +
                L" at last scan. Highlight an entry for details. Reopen Options to refresh.";
        }
        if (totalRows > page.fields.size())
            page.description += L" Showing the first " + std::to_wstring(page.fields.size()) +
                L" of " + std::to_wstring(totalRows) + L" entries.";
        mods.insert(mods.begin(), std::move(page));
    } catch (...) { Trace("MCM compatibility unavailable"); }
}
}
