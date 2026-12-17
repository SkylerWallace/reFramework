#pragma once
#include "../sdk/SettingsPage.h"
#include "Controls.h"
#include <cwchar>
#include <iterator>
#include <string_view>

namespace settings::mcm::pages {
// Like the archive handler registry, process attach only stores static data.
// Discovery and edits are serialized on the game thread.
inline const RF_SettingsPage* providers[64]{};
inline unsigned used{};
inline bool sealed{};

inline bool Text(const wchar_t* s, unsigned limit) {
    if (!s || !*s) return false;
    for (unsigned i=0; s[i]; ++i)
        if (i>=limit || s[i]<32 || s[i]==L'<') return false;
    return true;
}

inline bool Identifier(const wchar_t* s, unsigned limit=40) {
    if (!Text(s,limit)) return false;
    for (; *s; ++s)
        if (!((*s>=L'a' && *s<=L'z') || (*s>=L'A' && *s<=L'Z') ||
              (*s>=L'0' && *s<=L'9') || *s==L'_' || *s==L'-' || *s==L'.')) return false;
    return true;
}

inline bool Descriptor(const RF_SettingsPage* p) {
    if (!p) return false;
    if (p->version==RF_SETTINGS_PAGE_V1) return p->size==sizeof(*p);
    if (p->version!=RF_SETTINGS_PAGE_V2) return false;
    if (p->size==sizeof(RF_StyledSettingsPage)) {
        if (!reinterpret_cast<const RF_StyledSettingsPage*>(p)->style) return false;
    } else if (p->size!=sizeof(RF_SettingsPageV2)) return false;
    const auto tree=reinterpret_cast<const RF_SettingsPageV2*>(p);
    return Text(tree->treeLabel,32) && tree->describe && tree->change;
}

inline bool Register(const RF_SettingsPage* p, bool duringStartup=false) {
    if ((sealed && !duringStartup) || used>=std::size(providers) || !Descriptor(p) || !Identifier(p->id) ||
        !_wcsicmp(p->id,L"framework") || !_wcsicmp(p->id,L"compatibility") ||
        !Text(p->name,40) || !Text(p->description,160) || !Text(p->author,40) ||
        !Text(p->productVersion,32) || !Text(p->icon,64) || !p->fields || !p->read ||
        !p->save || !p->preferences || p->preferences>p->count || p->count>maxSettings) return false;
    for (unsigned i=0;i<used;++i) if (!_wcsicmp(providers[i]->id,p->id)) return false;
    for (unsigned i=0;i<p->count;++i) {
        const auto& f=p->fields[i];
        const bool toggle=(f.flags&RF_PAGE_TOGGLE)!=0;
        const auto style=f.flags&~(15u|RF_PAGE_CONFIRM_NONDEFAULT);
        if ((f.flags&RF_PAGE_CONFIRM_NONDEFAULT) && f.action) return false;
        const bool button=style==RF_PAGE_BUTTON;
        if (style && !(toggle && (style==RF_PAGE_CHECKBOX || style==RF_PAGE_SWITCH)) &&
            !(style==RF_PAGE_RADIO && !toggle && !f.action && f.count<=6) &&
            !(button && f.action && f.count==1 && !(f.flags&RF_PAGE_TITLE_LAST))) return false;
        if (!Identifier(f.id) || !Text(f.label,32) || !Text(f.help,160) ||
            toggle==bool(f.flags&RF_PAGE_DROPDOWN) ||
            bool(f.action)!=(i>=p->preferences) ||
            (!f.action && (f.folderMask || f.immediateMask || (f.flags&RF_PAGE_TITLE_LAST))) ||
            (toggle && (f.action || f.count!=2)) || !f.choices || (!button && f.count<2) || f.count>16 ||
            ((f.folderMask|f.immediateMask)>>f.count) ||
            f.initial>=f.count-unsigned(bool(f.flags&RF_PAGE_TITLE_LAST))) return false;
        for (unsigned j=0;j<i;++j) if (!_wcsicmp(p->fields[j].id,f.id)) return false;
        for (unsigned j=0;j<f.count;++j) if (!Text(f.choices[j],24)) return false;
    }
    providers[used++]=p;
    return true;
}

inline Field MakeField(const RF_PageField& spec, bool title) {
    Field field;
    field.id=spec.id;
    field.label=spec.label;
    field.help=spec.help;
    field.type=(spec.flags&RF_PAGE_TOGGLE) ? Control::Toggle : Control::Dropdown;
    field.apply=(spec.flags&RF_PAGE_RESTART) ? Apply::Restart : Apply::Live;
    field.initial=static_cast<int>(spec.initial);
    field.action=spec.action!=nullptr;
    if (spec.flags&RF_PAGE_CHECKBOX) field.presentation=Presentation::Checkbox;
    if (spec.flags&RF_PAGE_SWITCH) field.presentation=Presentation::Switch;
    if (spec.flags&RF_PAGE_RADIO) field.presentation=Presentation::Radio;
    if (spec.flags&RF_PAGE_BUTTON) field.presentation=Presentation::Button;
    field.confirmNondefault=(spec.flags&RF_PAGE_CONFIRM_NONDEFAULT)!=0;
    field.immediateMask=spec.immediateMask;
    const auto count=spec.count-unsigned(!title && (spec.flags&RF_PAGE_TITLE_LAST));
    field.choices.assign(spec.choices,spec.choices+count);
    return field;
}

inline void Add(Registry& mods) {
    sealed=true;
    for (unsigned i=0;i<used;++i) {
        const auto& p=*providers[i];
        Mod mod;
        mod.id=std::wstring(L"@")+p.id;
        bool duplicate=false;
        for (const auto& other:mods) if (!_wcsicmp(other.id.c_str(),mod.id.c_str())) duplicate=true;
        int values[maxSettings]{};
        if (duplicate || !p.read(values,p.preferences)) continue;
        mod.provider=&p;
        mod.name=p.name;
        mod.description=p.description;
        mod.author=p.author;
        mod.version=p.productVersion;
        mod.icon=p.icon;
        for (unsigned j=0;j<p.preferences;++j) {
            auto field=MakeField(p.fields[j],true);
            if (!field.Contains(values[j])) break;
            field.saved=field.active=values[j];
            mod.restart|=field.apply==Apply::Restart;
            mod.live|=field.apply==Apply::Live;
            mod.fields.push_back(std::move(field));
        }
        if (mod.fields.size()==p.preferences) mods.push_back(std::move(mod));
    }
}

inline bool Action(Field& field, const RF_PageField& spec, int choice, const wchar_t* folder) {
    wchar_t help[256]{};
    const auto result=spec.action(choice,folder,help,256);
    if (!field.Contains(result)) return false;
    help[255]=0;
    if (*help) field.help=help;
    field.saved=result;
    if (field.apply==Apply::Live) field.active=result;
    return true;
}

// Actions are visible only in the editor, never in RF_API read/subscribe.
inline void Actions(Registry& mods, bool title) {
    for (auto& mod:mods) if (mod.provider) {
        const auto& p=*mod.provider;
        if (mod.fields.size()!=p.preferences) continue;
        for (unsigned j=p.preferences;j<p.count;++j) {
            auto field=MakeField(p.fields[j],title);
            field.saved=field.initial;
            field.active=field.initial;
            Action(field,p.fields[j],-1,nullptr);
            mod.restart|=field.apply==Apply::Restart;
            mod.fields.push_back(std::move(field));
        }
    }
}

// A dual-mode plugin registers its page synchronously under its package
// ID. Keep both SDK records intact. Only the browser and editor join them.
inline void LinkMenuPages(Registry& mods) {
    for (auto& m:mods) {
        m.menuPage=-1;
        m.attachedPage=false;
    }
    for (auto& package:mods) {
        if (package.manager.dualBinary.empty() || package.manager.first || package.readOnly) continue;
        constexpr std::wstring_view suffix=L" Loader";
        if (package.name.size()>suffix.size() && package.name.compare(package.name.size()-suffix.size(),suffix.size(),suffix)==0)
            package.menuName=package.name.substr(0,package.name.size()-suffix.size());
        for (int i=0;i<int(mods.size());++i) {
            auto& page=mods[i];
            if (!page.provider || page.attachedPage || _wcsicmp(page.provider->id,package.id.c_str())) continue;
            package.menuPage=i;
            page.attachedPage=true;
            package.menuName=page.name;
            package.description=page.description;
            if (package.icon.empty()) package.icon=page.icon;
            break;
        }
    }
}

// Keep the provider's field numbers unchanged. Management has its own
// persisted snapshot and only receives indices relative to its own fields.
inline Mod JoinedView(const Mod& package,const Mod& page) {
    Mod view=page;
    view.manager=package.manager;
    view.manager.first=view.fields.size();
    view.fields.insert(view.fields.end(),package.fields.begin(),package.fields.end());
    return view;
}

template<class Picker>
bool Save(Mod& mod,int row,int value,Picker pick) noexcept {
    try {
        if (!mod.provider || mod.readOnly || mod.Managed() || row< -1 ||
            (row>=0 && (!mod.Contains(row) || !mod.fields[row].Contains(value)))) return false;
        const auto& p=*mod.provider;
        if (mod.fields.size()<p.preferences || mod.fields.size()>p.count) return false;
        for (size_t i=0;i<mod.fields.size();++i)
            if (mod.fields[i].id!=p.fields[i].id) return false;
        if (row>=int(p.preferences)) {
            const auto& spec=p.fields[row];
            std::wstring folder,error;
            if (spec.folderMask & (1u<<value)) {
                folder=pick(error);
                if (folder.empty()) return error.empty();
            }
            return Action(mod.fields[row],spec,value,folder.empty()?nullptr:folder.c_str());
        }
        auto next=mod;
        int before[maxSettings]{},after[maxSettings]{};
        for (unsigned j=0;j<p.preferences;++j) {
            auto& f=next.fields[j];
            before[j]=f.saved;
            if (row==-1) f.saved=f.initial;
            else if (row==int(j)) f.saved=value;
            after[j]=f.saved;
        }
        if (!p.save(before,after,p.preferences)) return false;
        Publish(mod,next);
        return true;
    } catch (...) { return false; }
}
}
