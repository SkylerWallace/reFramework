#include "Management.h"
#include "RegisteredPages.h"
#include "BlueprintConfig.h"
#include <algorithm>
#include "Blueprints.h"
#include "PluginContext.h"
#include "Settings.h"
#include "../sdk/reFramework.h"
#include "../sdk/Catalog.h"
#include <map>
#include <cwchar>

namespace settings::mcm {
namespace {
struct Listener {
    std::wstring mod, owner;
    RF_Change notify;
    void* context;
};
struct State {
    Registry mods;
    std::map<uint64_t, Listener> listeners;
    uint64_t sequence{};
    bool ready{};
};
// One game-thread owner. No JSON operations during process attach.
State& Runtime() {
    static State state;
    return state;
}

Mod* Lookup(const wchar_t* id) {
    if (!id) return nullptr;
    for (auto& m : Runtime().mods)
        if (!m.readOnly && !_wcsicmp(m.id.c_str(), id)) return &m;
    return nullptr;
}

RF_Value Value(const Field& f) {
    RF_Value result{};
    if (f.type == Control::Toggle) {
        result.type = RF_BOOL;
        result.number = f.active;
    } else if (f.type == Control::Slider && !f.decimal) {
        result.type = RF_INT;
        result.number = f.command == Command::Order ? f.active : _wtoi(f.choices[f.active].c_str());
    } else {
        result.type = RF_STRING;
        wcscpy_s(result.text, f.choices[f.active].c_str());
    }
    return result;
}

int ReadValue(const wchar_t* id, const wchar_t* key, RF_Value* out) noexcept {
    if (!key || !out) return 0;
    if (!Runtime().ready) DiscoverMods();
    auto mod = Lookup(id);
    if (mod) for (const auto& field : mod->fields) {
        if (field.id == key) {
            *out = Value(field);
            return 1;
        }
    }
    return 0;
}

uint64_t Subscribe(const wchar_t* id, RF_Change notify, void* context) noexcept {
    try {
        if (!Runtime().ready) DiscoverMods();
        auto mod = Lookup(id);
        if (!mod || !mod->live || !notify) return 0;
        auto& state = Runtime();
        const auto token = ++state.sequence;
        state.listeners.emplace(token, Listener{mod->id, startingPlugin ? startingPlugin->id : L"", notify, context});
        return token;
    } catch (...) { return 0; }
}
void Unsubscribe(uint64_t token) { Runtime().listeners.erase(token); }

void Notify(const Mod& mod, const Field& field, uint64_t last) {
    const auto value = Value(field);
    auto& listeners = Runtime().listeners;
    // A listener may unregister itself or another listener during dispatch.
    uint64_t token = 0;
    for (;;) {
        const auto it = listeners.upper_bound(token);
        if (it == listeners.end() || it->first > last) break;
        token = it->first;
        if (it->second.mod != mod.id) continue;
        try { it->second.notify(field.id.c_str(), &value, it->second.context); }
        catch (...) {
            Unsubscribe(token);
            Trace("MCM listener removed after exception");
        }
    }
}
}

// A plugin may listen to another mod. Never purge by the target ID.
void DropStartupListeners(const std::wstring& owner) noexcept {
    if (owner.empty()) return;
    auto& listeners = Runtime().listeners;
    for (auto it = listeners.begin(); it != listeners.end();) {
        if (it->second.owner == owner) it = listeners.erase(it);
        else ++it;
    }
}

int Installed(const wchar_t* id) noexcept {
    return Lookup(id) != nullptr;
}

int Active(const wchar_t* id) noexcept {
    const auto* mod = Lookup(id);
    return mod && mod->Managed() && mod->fields[mod->manager.first].active;
}

uint32_t List(const wchar_t* kind, RF_Contribution* out, uint32_t capacity) noexcept {
    try {
        auto snapshot = Runtime().mods;
        for (auto& mod : snapshot) if (mod.Managed())
            for (auto& field : mod.fields) if (field.command != Command::None) field.saved = field.active;
        const auto plan = Resolve(snapshot);
        uint32_t total{};
        for (auto i : plan.order) {
            const auto& mod = snapshot[i];
            for (const auto& entry : mod.manager.contributions) {
                if (kind && _wcsicmp(entry.kind.c_str(), kind)) continue;
                if (out && total < capacity) {
                    auto& item = out[total];
                    wcscpy_s(item.identity, (mod.id + L":" + entry.id).c_str());
                    wcscpy_s(item.label, entry.label.c_str());
                    wcscpy_s(item.kind, entry.kind.c_str());
                    wcscpy_s(item.reference, entry.reference.c_str());
                }
                ++total;
            }
        }
        return total;
    } catch (...) { return 0; }
}

void CacheManagement(const Mod& mod) {
    if (auto stored = Lookup(mod.id.c_str())) *stored = mod;
}

// The field browser shows the running loadout. Full Options owns disk
// discovery. Providers can join after startup or change values in play.
Registry FieldMods() {
    Registry mods;
    for (const auto& mod : Runtime().mods) {
        if (mod.provider) continue;
        mods.push_back(mod);
        RefreshFieldBlueprint(mods.back());
    }
    const auto first=mods.size();
    pages::Add(mods);
    for (auto i=first;i<mods.size();++i) {
        auto& mod=mods[i];
        const auto* old=Lookup(mod.id.c_str());
        if (!old || old->provider!=mod.provider || old->fields.size()!=mod.fields.size()) continue;
        for (size_t j=0;j<mod.fields.size();++j)
            if (mod.fields[j].apply==Apply::Restart) mod.fields[j].active=old->fields[j].active;
    }
    std::sort(mods.begin(),mods.end(),[](const Mod& a,const Mod& b) {
        const auto order=_wcsicmp(a.name.c_str(),b.name.c_str());
        return order ? order<0 : a.id<b.id;
    });
    Describe(mods);
    return mods;
}

void SyncRuntime(Registry& mods) {
    for (auto& mod : mods) {
        auto old = Lookup(mod.id.c_str());
        if (old && (old->manager.adapterFile != mod.manager.adapterFile ||
                    old->manager.adapterHash != mod.manager.adapterHash)) old = nullptr;
        if (mod.manager.StartupPlugin()) {
            auto& enabled = mod.fields[mod.manager.first];
            if (!old || old->folder != mod.folder) enabled.active = 0;
            // Keep startup evidence across Options scans, but not across package replacements.
            if (old && old->folder == mod.folder && old->manager.type == mod.manager.type &&
                old->manager.digest == mod.manager.digest && old->version == mod.version &&
                old->manager.phase == mod.manager.phase && old->manager.dualBinary == mod.manager.dualBinary &&
                enabled.saved && old->fields[old->manager.first].saved)
                mod.manager.startupIssue = old->manager.startupIssue;
            if (NeedsStartup(mod) || (old && old->folder == mod.folder && old->Managed() &&
                old->fields[old->manager.first].apply == Apply::Restart)) enabled.apply = Apply::Restart;
        }
        for (auto& field : mod.fields) {
            if (field.command == Command::None) field.active = field.saved;
            if (!old || (field.apply != Apply::Restart && field.command == Command::None) || mod.folder != old->folder) continue;
            for (const auto& before : old->fields)
                if (before.id == field.id && before.type == field.type &&
                    before.apply == field.apply) {
                    if (before.choices==field.choices) field.active=before.active;
                    else if (field.presentation==Presentation::Text && before.presentation==Presentation::Text) {
                        const int slot=field.Stage(before.choices[before.active]);
                        if (slot>=0) field.active=slot;
                    }
                }
        }
    }
    Runtime().mods = mods;
    Runtime().ready = true;
}

// Called only after the atomic file replacement. Publish the entire reset
// before the first callback so a reader never sees a partially reset page.
void Publish(Mod& mod, const Mod& next) noexcept {
    auto cached = Lookup(mod.id.c_str());
    bool changed[maxSettings]{};
    bool liveEdit=false;
    for (size_t i = 0; i < mod.fields.size(); ++i) {
        auto& f = mod.fields[i];
        changed[i] = f.apply == Apply::Live && f.saved != next.fields[i].saved;
        if (changed[i] && f.command==Command::None) liveEdit=true;
        f.saved = next.fields[i].saved;
        if (f.apply != Apply::Restart) f.active = f.saved;
        if (cached && cached->folder == mod.folder && i < cached->fields.size()) {
            auto& target = cached->fields[i];
            if (target.id==f.id && f.presentation==Presentation::Text && target.presentation==Presentation::Text) {
                try { target.choices=f.choices; } catch (...) { continue; }
            }
            if (target.id == f.id && target.choices == f.choices) {
                target.saved = f.saved;
                target.active = f.active;
            }
        }
    }
    if (liveEdit && mod.manager.settingsFunction && blueprintSettingsChanged) {
        try { blueprintSettingsChanged(mod); }
        catch (...) { Trace("Blueprint settings notification failed"); }
    }
    const auto last = Runtime().sequence;
    for (size_t i = 0; i < mod.fields.size(); ++i)
        if (changed[i]) Notify(mod, mod.fields[i], last);
}
}

#pragma comment(linker, "/export:RF_RegisterSettingsPage")
extern "C" int RF_RegisterSettingsPage(const RF_SettingsPage* page) {
    return settings::mcm::pages::Register(page);
}

#pragma comment(linker, "/export:RF_GetAPI")
extern "C" const RF_API* RF_GetAPI(uint32_t version) {
    using namespace settings::mcm;
    static const RF_API api{RF_V1, sizeof(RF_API), ReadValue, Subscribe, Unsubscribe};
    return version == RF_V1 ? &api : nullptr;
}

#pragma comment(linker, "/export:RF_GetCatalog")
extern "C" const RF_Catalog* RF_GetCatalog(uint32_t version) {
    using namespace settings::mcm;
    static const RF_Catalog catalog{RF_CATALOG_V1, sizeof(RF_Catalog), Installed, Active, List};
    return version == RF_CATALOG_V1 ? &catalog : nullptr;
}
