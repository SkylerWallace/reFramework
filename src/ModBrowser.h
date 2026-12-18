#pragma once
#include "Management.h"
#include "Updates.h"
#include <algorithm>
#include <cwctype>

namespace settings::mcm {
inline bool EnabledPackage(const Mod& mod) {
    return mod.Managed() && mod.fields[mod.manager.first].saved != 0;
}

inline bool Pending(const Mod& mod) {
    return mod.libraryPending || std::any_of(mod.fields.begin(), mod.fields.end(),
        [](const Field& field) { return field.Pending(); });
}

// The directory page must remain at registry index zero. Keep synthetic
// navigation rows out of the registry, SDK, and dependency graph entirely.
struct Browser {
    enum Row { Order = -1, Filter = -2, Divider = -3, Empty = -4, Update = -5 };
    enum Mode { All, Enabled, Disabled, Conflicts, Restart, Live };
    static inline constexpr const wchar_t* names[] = {
        L"All Mods", L"Enabled", L"Disabled", L"Conflicts", L"Pending Restart", L"Live Only"
    };
    static inline constexpr const wchar_t* descriptions[] = {
        L"All installed mods, including disabled mods.",
        L"Mods enabled in this loadout, including changes pending restart.",
        L"Mods turned off in this loadout.",
        L"Mods with startup failures, unresolved dependencies, or conflicts.",
        L"Mods with saved changes waiting for the next launch.",
        L"Active mods with settings that apply during gameplay."
    };
    static_assert(std::size(names) == std::size(descriptions));
    std::vector<int> rows;
    Favorites favorites;
    updates::View update;
    Plan plan;
    Mode mode{};
    std::wstring query;
    int tools{},firstMod{};
    bool installed{},field{};

    static std::wstring Fold(std::wstring value) {
        for (auto& c : value) c = wchar_t(std::towlower(c));
        return value;
    }

    bool Favorite(const Mod& m) const {
        return favorites.count(m.id) || (!m.manager.dualBinary.empty() && favorites.count(L"@"+m.id));
    }

    static std::wstring SearchKey(const Mod& m) {
        return Fold(m.DisplayName()+L" "+m.fileStem+L" "+m.name+L" "+m.author+L" "+m.id);
    }

    bool InFilter(const Mod& m, int i, const Mod* page=nullptr) const {
        if (m.internal || m.attachedPage) return false;
        if (mode==Live) {
            if (m.readOnly || (m.Managed() && !m.fields[m.manager.first].active)) return false;
            const auto& fields=page ? page->fields : m.fields;
            if (!std::any_of(fields.begin(),fields.end(),[](const Field& f) {
                return f.apply==Apply::Live && f.command==Command::None && !f.action && !f.blocked;
            })) return false;
        }
        if (mode == Enabled && !EnabledPackage(m)) return false;
        if (mode == Disabled && (!m.Managed() || EnabledPackage(m))) return false;
        if (mode == Conflicts && plan.errors[i].empty() && !m.FailedStartup()) return false;
        if (mode == Restart && !Pending(m) && !(page && Pending(*page))) return false;
        return true;
    }

    template<class Visit>
    void Filtered(const Registry& mods, Visit visit) const {
        for (int i=firstMod;i<int(mods.size());++i) {
            const auto& m=mods[i];
            if (InFilter(m,i,m.menuPage<0 ? nullptr : &mods[m.menuPage])) visit(i);
        }
    }

    void Build(const Registry& mods) {
        rows.clear();
        plan = Resolve(mods);
        int first = 0;
        installed = !mods.empty() && mods.front().id == L"@framework";
        if (field) {
            if (!mods.empty() && mods.front().id==L"@compatibility") ++first;
            rows.push_back(Filter);
            rows.push_back(Divider);
        } else if (installed) {
            rows.push_back(first++);
            // Keep Settings focused on entry. An extra Confirm must not accept an update.
            if (update.state != updates::None) rows.push_back(Update);
            if (std::any_of(mods.begin(), mods.end(), [](const Mod& m) { return m.Managed() && !m.internal; }))
                rows.push_back(Order);
            if (first < int(mods.size()) && mods[first].id == L"@compatibility") rows.push_back(first++);
            if (first < int(mods.size())) {
                rows.push_back(Filter);
                rows.push_back(Divider);
            }
        }
        tools = int(rows.size());
        firstMod=first;
        Filtered(mods,[&](int i) { rows.push_back(i); });
        if (std::any_of(rows.begin() + tools, rows.end(), [&](int i) { return !mods[i].menuName.empty(); }))
            std::stable_sort(rows.begin() + tools, rows.end(), [&](int a, int b) {
                return _wcsicmp(mods[a].DisplayName().c_str(), mods[b].DisplayName().c_str()) < 0;
            });
        // Partition only matching mod rows. Registry indices and startup order stay stable.
        auto others = rows.begin() + tools;
        if (!favorites.empty())
            others = std::stable_partition(others, rows.end(), [&](int i) {
                return Favorite(mods[i]);
            });
        if (mode == All && !field)
            std::stable_partition(others, rows.end(), [&](int i) {
                return mods[i].FailedStartup();
            });
        if (!query.empty()) {
            const auto needle=Fold(query);
            rows.erase(std::remove_if(rows.begin()+tools,rows.end(),[&](int i) {
                return SearchKey(mods[i]).find(needle)==std::wstring::npos;
            }),rows.end());
        }
        if ((field || first < int(mods.size())) && int(rows.size()) == tools) rows.push_back(Empty);
    }

    int At(int row) const {
        return row >= 0 && row < int(rows.size()) ? rows[row] : Empty;
    }

    // Count selectable entries, even when a filter changes the divider position.
    int Jump(int row, int direction) const {
        for (int remaining = 10; remaining > 0; ) {
            const int next = row + direction;
            if (next < 0 || next >= int(rows.size())) break;
            row = next;
            if (At(row) != Divider) --remaining;
        }
        return At(row) == Divider ? row - direction : row;
    }

    int Find(int id) const {
        auto it = std::find(rows.begin(), rows.end(), id);
        return it == rows.end() ? 0 : int(it - rows.begin());
    }
};

struct OrderDraft {
    std::vector<size_t> original, rows, defaults;
    // Disabled and blocked entries can be toggled but never get a rank
    // or enter the active order sent to SaveOrder.
    std::vector<size_t> inactive;
    int Count() const { return int(rows.size() + inactive.size()); }
    bool Ranked(int pos) const { return pos >= 0 && pos < int(rows.size()); }
    int PackageAt(int pos) const {
        if (pos < 0 || pos >= Count()) return -1;
        return int(Ranked(pos) ? rows[pos] : inactive[pos - rows.size()]);
    }

    // Only the native list has divider rows. The draft, saved order, and
    // dependency checks always address packages by zero-based position.
    struct Group {
        LoadGroup phase;
        int first, end;  // half-open range of package positions
    };
    std::vector<Group> groups;
    int InactiveStart() const {
        return int(rows.size()) + (groups.size() > 1 ? int(groups.size()) : 0);
    }
    int LineCount() const { return InactiveStart() + (inactive.empty() ? 0 : 1 + int(inactive.size())); }
    int Line(int pos) const {
        if (!Ranked(pos)) return inactive.empty() ? 0 : InactiveStart() + 1 + pos - int(rows.size());
        if (groups.size() <= 1) return pos;
        int line = pos;
        for (const auto& g : groups) if (g.first <= pos) ++line;
        return line;
    }
    int Position(int line) const {
        if (line < 0 || line >= LineCount()) return -1;
        if (line >= InactiveStart())
            return line == InactiveStart() ? -1 : int(rows.size()) + line - InactiveStart() - 1;
        if (groups.size() == 1) return line;
        for (const auto& g : groups) {
            if (line == g.first) return -1;
            if (--line < g.end) return line;
        }
        return -1;
    }
    const Group& Section(int pos) const {
        for (const auto& g : groups) if (pos < g.end) return g;
        return groups.back();
    }
    bool CanPick(int pos) const {
        if (!Ranked(pos)) return false;
        const auto& phase = Section(pos);
        return phase.end - phase.first > 1;
    }
    int Number(int pos) const { return pos - Section(pos).first + 1; }
    int picked{-1}, current{}, low{}, high{};
    bool reset{}, priorReset{};
    std::wstring earlier, later;

    void Start(const Registry& mods) {
        *this = {};
        const auto plan = Resolve(mods);
        rows = original = GroupedOrder(mods, plan);
        for (size_t i = 0; i < mods.size(); ++i)
            if (!mods[i].internal && mods[i].Managed() && (!EnabledPackage(mods[i]) || !plan.errors[i].empty()))
                inactive.push_back(i);
        for (int i = 0; i < int(rows.size()); ++i) {
            auto phase = GroupOf(mods[rows[i]]);
            if (groups.empty() || groups.back().phase != phase) groups.push_back({phase, i, i});
            groups.back().end = i + 1;
        }
        auto initial = mods;
        for (auto i : rows) {
            auto& m = initial[i];
            auto& field = m.fields[m.manager.first + 1];
            field.saved = field.initial;
        }
        defaults = GroupedOrder(initial, Resolve(initial));
    }

    bool Dirty() const { return reset || rows != original; }
    bool Moving() const { return picked >= 0; }
    bool Allowed(int pos) const { return pos >= low && pos <= high; }

    // A single insertion leaves every other pair in the same order.
    // Immediate prerequisites and dependants therefore bound every legal drop.
    void Pick(const Registry& mods, int pos) {
        if (Moving() || !CanPick(pos)) return;
        current = picked = pos;
        priorReset = reset;
        const auto& group = Section(pos);
        low = group.first;
        high = group.end - 1;
        earlier.clear();
        later.clear();
        const auto& moving = mods[rows[pos]];
        auto needs = [](const Mod& item, const Mod& other) {
            const auto& deps = item.manager.requiresIds;
            return std::find(deps.begin(), deps.end(), other.id) != deps.end();
        };
        for (int i = low; i < pos; ++i) if (needs(moving, mods[rows[i]])) {
            low = i + 1;
            earlier = L"Must load after " + mods[rows[i]].DisplayName();
        }
        for (int i = pos + 1; i <= high; ++i) if (needs(mods[rows[i]], moving)) {
            high = i - 1;
            later = L"Must load before " + mods[rows[i]].DisplayName();
            break;
        }
    }

    bool Move(int pos) {
        if (!Moving() || !Allowed(pos)) return false;
        auto index = rows[current];
        rows.erase(rows.begin() + current);
        rows.insert(rows.begin() + pos, index);
        current = pos;
        reset = priorReset && pos == picked;
        return true;
    }

    void Drop(bool cancel) {
        if (cancel && Moving()) Move(picked);
        picked = -1;
    }

    void Reset(const Registry& mods) {
        Drop(true);
        rows = defaults;
        reset = false;
        for (auto i : rows) {
            const auto& field = mods[i].fields[mods[i].manager.first + 1];
            if (field.initial != field.saved) reset = true;
        }
    }

    bool ArchiveOrderChanges(const Registry& mods) const {
        auto archives = [&](const std::vector<size_t>& source) {
            std::vector<size_t> ids;
            for (auto i : source) if (mods[i].manager.type == Package::Archive) ids.push_back(i);
            return ids;
        };
        return archives(rows) != archives(original);
    }
};
}
