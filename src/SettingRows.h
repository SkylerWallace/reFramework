#pragma once
#include "Controls.h"
#include <algorithm>
#include <set>
#include <cwctype>

namespace settings::mcm {
// Nonnegative indices reference settings. A complemented index is a heading
// tied to the first visible setting in its run. Neither changes storage.
struct SettingRows {
    // Links are view rows. They never enter a mod's settings or ABI indices.
    static constexpr int linkBase=-10000;
    static constexpr int divider=linkBase+1;
    std::wstring scope;
    std::vector<std::wstring> links;
    bool Link(int key) const { return key<=linkBase && size_t(linkBase-key)<links.size(); }
    const std::wstring& Label(int key) const { return links[linkBase-key]; }
    void AddLink(const std::wstring& label) {
        if (std::find(links.begin(),links.end(),label)!=links.end()) return;
        items.push_back(linkBase-int(links.size()));
        links.push_back(label);
    }
    std::set<std::wstring> folded;
    std::vector<int> items;

    void Build(const Mod& mod) {
        items.clear();
        links.clear();
        const int enabled=mod.Managed() && scope.empty() ? int(mod.manager.first) : -1;
        if (enabled>=0) items.push_back(enabled);
        std::wstring last;
        std::vector<bool> eligible(mod.fields.size());
        for (int i=0;mod.Contains(i);++i) {
            const auto& f=mod.fields[i];
            if (i==enabled || (mod.Managed() && size_t(i)==mod.manager.first+1)) continue;
            if (f.parent>=0 && (f.parent>=i || !eligible[f.parent] ||
                mod.fields[f.parent].saved!=f.required)) continue;
            eligible[i]=true;
            if (!f.Within(scope)) continue;
            if (scope!=f.page) {
                size_t start=scope.empty() ? 0 : scope.size()+1;
                AddLink(f.page.substr(start,f.page.find(L'/',start)-start));
                last.clear();
                continue;
            }
            if (f.group!=last) {
                last=f.group;
                if (!last.empty()) items.push_back(~i);
            }
            if (!folded.count(f.group)) {
                const size_t count=f.presentation==Presentation::Radio ? f.choices.size() : 1;
                items.insert(items.end(),count,i);
            }
        }
        if (mod.provider && mod.provider->version==RF_SETTINGS_PAGE_V2)
            AddLink(reinterpret_cast<const RF_SettingsPageV2*>(mod.provider)->treeLabel);
        if (enabled>=0 && items.size()>1) items.insert(items.begin()+1,divider);
    }
    int Count() const { return int(items.size()); }
    int Position(int key) const {
        const auto it=std::find(items.begin(),items.end(),key);
        return it==items.end() ? 0 : int(it-items.begin());
    }
};

// Filter without renumbering the underlying choices. Negative values are commands.
struct ValuePopup {
    Field view;
    std::wstring buffer;
    std::vector<int> map;
    bool replace{};
    enum { Empty=-1, Accept=-2, Clear=-3, Less=-4, More=-5, Keyboard=-6 };

    void Open(const Field& target) {
        *this={};
        view.type=Control::Dropdown;
        view.help=target.help;
        if (target.presentation!=Presentation::Search) {
            buffer=target.choices[target.saved];
            replace=true;
        }
        Build(target);
    }
    void Build(const Field& target) {
        auto& labels=view.choices;
        labels.clear();
        map.clear();
        view.saved=0;
        auto add=[&](int key,std::wstring name) {
            map.push_back(key);
            labels.push_back(std::move(name));
        };
        if (target.presentation!=Presentation::Search) {
            add(Accept,L"Save   "+(buffer.empty()? L"(empty)" : buffer));
            if (target.presentation==Presentation::Number) {
                add(Less,L"Decrease");
                add(More,L"Increase");
            } else add(Clear,L"Clear");
            add(Keyboard,L"Steam Keyboard");
            return;
        }
        for (int i=0;target.Contains(i);++i) {
            const auto& text=target.choices[i];
            if (!buffer.empty() && std::search(text.begin(),text.end(),buffer.begin(),buffer.end(),
                [](wchar_t a,wchar_t b){return towlower(a)==towlower(b);})==text.end()) continue;
            if (i==target.saved) view.saved=int(labels.size());
            add(i,text);
        }
        // Searchable dropdowns contain only results. The keyboard is a footer action.
        if (map.empty()) add(Empty,L"No matches");
    }
    int NumberIndex(const Field& target) const {
        return target.NumberIndex(buffer);
    }
};

inline int GaugeCells(const Field& field) {
    return (std::min)(10,int(field.choices.size())-1);
}
inline float GaugePosition(const Field& field,int index) {
    return float(index)*GaugeCells(field)/float(field.choices.size()-1);
}
}
