#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "SharedLists.h"
#include "PluginContext.h"
#include "Settings.h"
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

namespace settings::ui {
namespace {
struct Item {
    std::wstring id, title, value, help;
    uint32_t flags, members;
    bool Visible(int member) const {
        return !members || (member>=0 && member<32 && (members & (1u<<member)));
    }
};
struct Provider {
    std::wstring owner;
    std::vector<Item> items;
    RF_ListPick pick{};
    void* user{};
    std::map<int,std::wstring> selection;
};
struct Key {
    uint64_t token{};
    std::wstring id;
};

const RuiApi* native{};
DWORD gameThread{};
uint64_t nextToken{};
bool picking{};
bool Writable() { return native && !picking && gameThread==GetCurrentThreadId(); }

std::wstring Label(const wchar_t* s,size_t max,bool required=false) {
    auto n=s ? wcsnlen_s(s,max+1) : 0;
    if (n>max || (required && n==0) || (n && (*s==L'$' || std::wcschr(s,L'<'))))
        throw std::invalid_argument("label");
    return n ? std::wstring(s,n) : std::wstring{};
}

std::vector<Item> Copy(const RF_ListItem* items,uint32_t count) {
    if (!items || !count || count>RF_LIST_MAX) throw std::invalid_argument("count");
    std::vector<Item> result;
    std::set<std::wstring> ids;
    for (uint32_t i=0;i<count;++i) {
        const auto& row=items[i];
        auto id=Label(row.id,64,true);
        if (!ids.insert(id).second || (row.flags & ~7u)) throw std::invalid_argument("item");
        result.push_back({id,Label(row.title,63,true),Label(row.value,31),Label(row.help,767),
                          row.flags,row.members});
    }
    return result;
}

// One category per surface. Only the host retains pointers into a page.
// Provider replacement and member switches rebuild by stable identity.
struct Surface {
    const char* id;
    const wchar_t* label;
    int order;
    RuiRow row{};
    RuiPage page{};
    std::map<uint64_t,Provider> providers;
    std::vector<Key> visible;
    int member{-1}, cursor{};
    std::map<int,Key> remembered;

    void SwitchMember(int next) noexcept {
        if (next==member) return;
        try {
            if (member>=0 && member<32 && cursor>=0 && size_t(cursor)<visible.size())
                remembered[member]=visible[cursor];
            member=next;
            cursor=0;
            visible.clear();
            Refresh();
        } catch (...) { Close(); }
    }

    size_t Total(uint64_t exclude=0) const {
        size_t total=0;
        for (const auto& entry : providers) if (entry.first!=exclude) total+=entry.second.items.size();
        return total;
    }
    const Item* Get(int index) const {
        if (index<0 || size_t(index)>=visible.size()) return nullptr;
        const auto& key=visible[index];
        auto at=providers.find(key.token);
        if (at!=providers.end())
            for (const auto& item : at->second.items) if (item.id==key.id) return &item;
        return nullptr;
    }
    void Focus(int index) {
        if (auto item=Get(index)) {
            cursor=index;
            native->set_page_info(page,item->title.c_str(),item->help.c_str());
        }
    }
    void Close() {
        if (page) native->close_page(page);
        page=0;
        visible.clear();
    }
    bool Paint() {
        if (!page) return true;
        std::vector<RuiPageRow> rows;
        std::vector<Key> keys;
        int focus=-1;
        Key old;
        if (cursor>=0 && size_t(cursor)<visible.size()) old=visible[cursor];
        else if (auto at=remembered.find(member); at!=remembered.end()) old=at->second;
        for (const auto& entry : providers) {
            const auto& provider=entry.second;
            auto selected=provider.selection.find(member);
            for (const auto& item : provider.items) {
                if (!item.Visible(member)) continue;
                if (old.token==entry.first && item.id==old.id) focus=int(keys.size());
                auto flags=item.flags;
                if (selected!=provider.selection.end()) {
                    flags &= ~RUI_ROW_EQUIPPED;
                    if (selected->second==item.id) flags |= RUI_ROW_EQUIPPED;
                }
                keys.push_back({entry.first,item.id});
                rows.push_back({item.title.c_str(),item.value.c_str(),{},flags});
            }
        }
        if (rows.empty()) rows.push_back({L"No entries for this member",L"",{},RUI_ROW_DIMMED});
        if (focus<0) focus=std::clamp(cursor,0,int(rows.size())-1);
        visible.swap(keys);
        if (native->set_page_rows(page,rows.data(),int(rows.size()),focus)!=RUI_OK) {
            Close();
            return false;
        }
        if (visible.empty()) native->set_page_info(page,label,L"");
        else Focus(focus);
        return true;
    }
    void Refresh() noexcept {
        try { Paint(); } catch (...) { Close(); }
    }
    RuiReply Pick(int index) {
        auto item=Get(index);
        if (picking || !item || (item->flags & RF_ITEM_DISABLED)) return RUI_HANDLED;
        auto key=visible[index];
        auto& source=providers.at(key.token);
        Trace("Shared list pick surface=%s owner=%ls index=%d member=%d",
              id,source.owner.c_str(),index,member);
        if (!source.pick) return RUI_HANDLED;
        int result=RF_KEEP_OPEN;
        picking=true;
        try { result=source.pick(source.user,member,key.id.c_str()); }
        catch (...) { Trace("Shared list action failed"); }
        picking=false;
        if (result==RF_CLOSE_LIST) return RUI_CLOSE;
        if (result==RF_SELECT_ITEM && page && providers.count(key.token)) {
            providers.at(key.token).selection[member]=key.id;
            cursor=index;
            Refresh();
        }
        return RUI_HANDLED;
    }
    static RuiReply Open(void* p,RuiRow handle,int current) {
        auto& view=*static_cast<Surface*>(p);
        if (view.row!=handle || view.page || view.providers.empty()) return RUI_HANDLED;
        RuiPageCallbacks cb{};
        cb.size=sizeof cb;
        cb.user=p;
        cb.on_select=[](void* context,RuiPage page,int index) {
            auto& s=*static_cast<Surface*>(context);
            if (page==s.page) s.Focus(index);
        };
        cb.on_press=[](void* context,RuiPage page,int index) {
            auto& s=*static_cast<Surface*>(context);
            try { if (page==s.page) return s.Pick(index); } catch (...) {}
            return RUI_HANDLED;
        };
        cb.on_member=[](void* context,RuiPage page,int next) {
            auto& s=*static_cast<Surface*>(context);
            if (page==s.page) s.SwitchMember(next);
        };
        cb.on_close=[](void* context,RuiPage page) {
            auto& s=*static_cast<Surface*>(context);
            if (page==s.page) { s.page=0; s.visible.clear(); }
        };
        view.remembered.clear();
        view.member=current;
        view.cursor=0;
        if (native->open_page(handle,0,&cb,&view.page)==RUI_OK) {
            view.Refresh();
            Trace("Shared list open surface=%s member=%d rows=%zu",view.id,current,view.visible.size());
        }
        else view.page=0;
        return RUI_HANDLED;
    }
    bool Install() {
        if (row) return true;
        RuiRowSpec spec{};
        spec.size=sizeof spec;
        spec.id=id;
        spec.order=order;
        spec.header=label;
        spec.cb.size=sizeof spec.cb;
        spec.cb.user=this;
        spec.cb.on_press=Open;
        if (native->register_row(&spec,&row)!=RUI_OK) { row=0; return false; }
        return true;
    }
    void Remove(uint64_t token) {
        if (!providers.erase(token)) return;
        if (providers.empty()) {
            Close();
            if (row) native->unregister_row(row);
            row=0;
        } else Refresh();
    }
};

Surface surfaces[] = {
    {"reframework.equipment",L"Equipment Mods",300},
    {"reframework.party",L"Party Members",400},
    {"reframework.appearance",L"Appearance",500}
};
void Drop(const std::wstring& owner) noexcept {
    for (auto& s : surfaces) {
        for (auto it=s.providers.begin();it!=s.providers.end();)
            if (it->second.owner==owner) s.Remove((it++)->first);
            else ++it;
    }
}

uint64_t Attach(const RF_ListSpec* spec) noexcept {
    const auto* mod=mcm::startingPlugin;
    if (!Writable() || !mod || !spec || spec->size<sizeof *spec ||
        !spec->surface || spec->surface>std::size(surfaces)) return 0;
    auto& s=surfaces[spec->surface-1];
    if (s.Total()+spec->count>RF_LIST_MAX) return 0;
    for (const auto& entry : s.providers) if (entry.second.owner==mod->id) return 0;
    const auto token=++nextToken;
    try {
        Provider provider{mod->id,Copy(spec->items,spec->count),spec->pick,spec->user,{}};
        s.providers.emplace(token,std::move(provider));
        if (!s.Install() || !s.Paint()) { s.Remove(token); return 0; }
        Trace("Shared list surface=%s owner=%ls items=%u total=%zu",s.id,mod->id.c_str(),spec->count,s.Total());
        return token;
    } catch (...) { s.Remove(token); return 0; }
}
int Replace(uint64_t token,const RF_ListItem* items,uint32_t count) noexcept {
    if (!Writable()) return 0;
    try {
        for (auto& s : surfaces) if (s.providers.count(token)) {
            if (s.Total(token)+count>RF_LIST_MAX) return 0;
            auto& provider=s.providers.at(token);
            auto rows=Copy(items,count);
            provider.items.swap(rows);
            try {
                if (!s.Paint()) { provider.items.swap(rows); return 0; }
            } catch (...) {
                provider.items.swap(rows);
                s.Close();
                return 0;
            }
            for (auto it=provider.selection.begin();it!=provider.selection.end();) {
                bool keep=false;
                for (auto& item : provider.items) if (item.id==it->second) keep=true;
                if (keep) ++it;
                else it=provider.selection.erase(it);
            }
            return 1;
        }
    } catch (...) {}
    return 0;
}
int Detach(uint64_t token) noexcept {
    if (!Writable()) return 0;
    for (auto& s : surfaces) if (s.providers.count(token)) { s.Remove(token); return 1; }
    return 0;
}
}

void ConnectLists(const RuiApi* api) noexcept {
    if (!api || !api->register_row || !api->unregister_row || !api->open_page ||
        !api->set_page_rows || !api->set_page_info || !api->close_page) return;
    native=api;
    gameThread=GetCurrentThreadId();
    mcm::removeActions=Drop;
}
}

#pragma comment(linker, "/export:RF_GetLists")
extern "C" const RF_Lists* RF_GetLists(uint32_t version) {
    using namespace settings::ui;
    static const RF_Lists api{RF_LISTS_V1,sizeof(RF_Lists),Attach,Replace,Detach};
    return version==RF_LISTS_V1 && native ? &api : nullptr;
}
