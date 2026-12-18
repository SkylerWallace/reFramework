#include "Management.h"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace settings::mcm {
namespace {
bool Enabled(const Mod& mod) {
    return mod.Managed() && mod.fields[mod.manager.first].saved != 0;
}
}

// Stable Kahn ordering. Incoming edges outrank user priority. Never run
// the unresolved tail (cycles and their dependants) or break ties by path.
Plan Resolve(const Registry& mods) {
    Plan out;
    out.errors.resize(mods.size());
    std::map<std::wstring, size_t> ids;
    std::vector<std::vector<size_t>> dependants(mods.size());
    std::vector<size_t> degree(mods.size());
    for (size_t i = 0; i < mods.size(); ++i)
        if (mods[i].Managed()) ids.emplace(mods[i].id, i);
    for (size_t i = 0; i < mods.size(); ++i) {
        const auto& mod = mods[i];
        if (!Enabled(mod)) continue;
        for (const auto& id : mod.manager.requiresIds) {
            auto it = ids.find(id);
            if (it == ids.end() || !Enabled(mods[it->second])) {
                out.errors[i] = L"Requires enabled mod " + id;
                continue;
            }
            const auto& versions = mod.manager.requiredVersions;
            const auto pin = std::find_if(versions.begin(), versions.end(),
                [&](const auto& pair) { return pair.first == id; });
            if (pin != versions.end() && pin->second != mods[it->second].version) {
                const auto& installed = mods[it->second].version;
                out.errors[i] = L"Requires " + id + L" " + pin->second +
                    (installed.empty() ? L" (version missing)" : L" (found " + installed + L")");
                continue;
            }
            // Assets mount before title-screen DLL activation. A later
            // native initializer cannot be an archive prerequisite.
            if (mod.manager.type == Package::Archive && mods[it->second].manager.StartupPlugin()) {
                out.errors[i] = L"Archive requires a later native plugin";
                continue;
            }
            const auto& dependency = mods[it->second].manager;
            if (mod.manager.StartupPlugin() &&
                ((dependency.StartupPlugin() && dependency.phase > mod.manager.phase) ||
                 (mod.manager.phase == RF_PRE_MOUNT && dependency.type == Package::Archive))) {
                out.errors[i] = L"Requires a later startup phase";
                continue;
            }
            dependants[it->second].push_back(i);
            ++degree[i];
        }
        for (const auto& id : mod.manager.conflicts) {
            auto it = ids.find(id);
            if (it != ids.end() && Enabled(mods[it->second])) {
                out.errors[i] = L"Conflicts with " + id;
                out.errors[it->second] = L"Conflicts with " + mod.id;
            }
        }
    }
    std::set<std::tuple<int, std::wstring, size_t>> ready;
    auto queue = [&](size_t i) {
        const auto& mod = mods[i];
        if (Enabled(mod) && !degree[i] && out.errors[i].empty())
            ready.emplace(mod.fields[mod.manager.first + 1].saved, mod.id, i);
    };
    for (size_t i = 0; i < mods.size(); ++i) queue(i);
    while (!ready.empty()) {
        const auto idx = std::get<2>(*ready.begin());
        ready.erase(ready.begin());
        out.order.push_back(idx);
        for (auto next : dependants[idx]) {
            --degree[next];
            queue(next);
        }
    }
    for (size_t i = 0; i < mods.size(); ++i) {
        if (!Enabled(mods[i]) || !degree[i] || !out.errors[i].empty()) continue;
        out.errors[i] = L"Dependency cycle or blocked prerequisite";
    }
    return out;
}

LoadGroup GroupOf(const Mod& mod) {
    if (mod.manager.type == Package::Archive) return LoadGroup::Archives;
    switch (mod.manager.phase) {
        case RF_PRE_MOUNT: return LoadGroup::BeforeArchives;
        case RF_POST_MOUNT: return LoadGroup::AfterArchives;
        case RF_UI_READY: return LoadGroup::UIReady;
        default: return LoadGroup::GameReady;
    }
}

const wchar_t* GroupName(LoadGroup group) {
    switch (group) {
        case LoadGroup::BeforeArchives: return L"Before Archives";
        case LoadGroup::Archives: return L"Archives";
        case LoadGroup::AfterArchives: return L"After Archives";
        case LoadGroup::UIReady: return L"UI Ready";
        default: return L"Game Ready";
    }
}

// Preserve the relative order used by each pass of StartPhase. Do not
// change Resolve itself: deployment filenames can depend on its raw ranks.
std::vector<size_t> GroupedOrder(const Registry& mods, const Plan& plan) {
    auto rows = plan.order;
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](size_t i){return mods[i].internal;}),rows.end());
    std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) {
        return GroupOf(mods[a]) < GroupOf(mods[b]);
    });
    return rows;
}

void Describe(Registry& mods) {
    const auto plan = Resolve(mods);
    std::map<LoadGroup, int> counts;
    std::vector<int> positions(mods.size());
    for (auto i : plan.order) if (!mods[i].internal) positions[i] = ++counts[GroupOf(mods[i])];
    for (size_t i = 0; i < mods.size(); ++i) {
        auto& m = mods[i];
        if (!m.Managed()) continue;
        auto& enabled = m.fields[m.manager.first];
        auto& order = m.fields[m.manager.first + 1];
        m.manager.status = plan.errors[i];
        if (m.manager.status.empty() && m.FailedStartup()) m.manager.status = m.manager.startupIssue;
        const bool blocked = enabled.saved && !enabled.active && !plan.errors[i].empty();
        for (size_t j = m.manager.first; j < m.fields.size(); ++j)
            m.fields[j].blocked = blocked;
        // A failed activation is not a staged edit. Independent order changes still count.
        if (m.FailedStartup()) enabled.blocked = true;
        if (m.manager.status.empty()) {
            if (!positions[i]) m.manager.status = L"Disabled";
            else m.manager.status = std::wstring(GroupName(GroupOf(m))) + L"  #" + std::to_wstring(positions[i]);
        }
        if (enabled.apply == Apply::Live && enabled.saved && !enabled.active && !enabled.blocked)
            m.manager.status = L"Inactive. Check the DLL, disable the mod, and re-enable it";
        if (m.manager.type==Package::Blueprint && enabled.saved && !enabled.active && !enabled.blocked)
            m.manager.status=L"Blueprint inactive. Check the trace or restart";
        enabled.help = m.manager.status + (enabled.apply == Apply::Live ? L". Supports live activation." : L". Changes apply on restart.");
        if (!m.manager.adapterFile.empty()) {
            auto name = m.manager.adapterFile;
            for (auto& c : name) if (c < 32 || c==L'<' || c==L'>' || c==L'$') c=L'_';
            enabled.help = m.manager.status + L". " + name + L"  SHA-256 " + m.manager.adapterHash.substr(0,12);
        }
        order.help = m.manager.status + L". Use Mods > Load Order to change position.";
    }
}

bool Manage(Registry& mods, int selected, int row, int index, std::wstring& reason) {
    if (selected < 0 || size_t(selected) >= mods.size()) return false;
    auto& mod = mods[selected];
    if (mod.internal || !mod.Managed() || !mod.Contains(row) || mod.fields[row].command == Command::None ||
        !mod.fields[row].Contains(index)) return false;
    if (mod.fields[row].saved == index) return true;
    for (const auto& page : mods) if (page.libraryPending) {
        reason = L"Restart to switch directories first";
        return false;
    }
    auto proposed = mods;
    auto& candidate = proposed[selected];
    candidate.fields[row].saved = index;
    auto oldPlan = Resolve(mods);
    auto newPlan = Resolve(proposed);
    for (size_t i = 0; i < mods.size(); ++i) {
        if (!newPlan.errors[i].empty() && (i == size_t(selected) || oldPlan.errors[i].empty())) {
            reason = mods[i].name + L" - " + newPlan.errors[i];
            return false;
        }
    }
    if (!Reconcile(mods, proposed, selected, reason)) return false;
    // Keep the native editor's references stable through the callback.
    for (size_t i = mod.manager.first; i < mod.fields.size(); ++i) {
        mod.fields[i].saved = candidate.fields[i].saved;
        mod.fields[i].active = candidate.fields[i].active;
    }
    if (mod.fields[row].command == Command::Enabled) mod.manager.startupIssue.clear();
    mod.manager.digest = candidate.manager.digest;
    Describe(mods);
    CacheManagement(mod);
    return true;
}
}
