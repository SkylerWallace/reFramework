#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "BlueprintConfig.h"
#include "Libraries.h"
#include "Layouts.h"
#include "Profiles.h"
#include "Settings.h"
#include "Vortex.h"
#include "../sdk/BlueprintConfig.h"
#include "../tools/Cooked.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

namespace settings::mcm {
namespace {
using Values = std::vector<RF_BPValue>;
using Fields = std::vector<Field>;

struct Provider {
    HMODULE module{};
    uint64_t token{};
    void* context{};
    decltype(RF_BPProvider::read) read{};
    decltype(RF_BPProvider::apply) apply{};
    std::wstring plugin;
    fs::path folder, preview, profile;
    std::string header, persisted;
    ClientDefaults automatic;
    Fields fields;
    std::vector<Values> choices;
};

// All access, including callbacks, runs synchronously on the game thread.
struct RegistryState {
    bool busy{};
    uint64_t sequence{};
    std::map<std::wstring, Provider> owners;
};

RegistryState& State() {
    static RegistryState state;
    return state;
}

void Check(bool ok) {
    if (!ok) throw std::runtime_error("Blueprint config unavailable");
}

struct Transaction {
    Transaction() { Check(!State().busy); State().busy=true; }
    ~Transaction() { State().busy=false; }
};

template<typename Callback>
HMODULE Owner(Callback fn) {
    HMODULE result{};
    if (fn) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(fn), &result);
    return result;
}

std::wstring Text(const wchar_t* input, size_t limit) {
    Check(input && wcsnlen_s(input,limit+1)<=limit);
    std::wstring text(input);
    Check(!text.empty() && text.front()!=L'$');
    for (auto c : text) Check(c>=32 && c!=L'<' && c!=L'>');
    return text;
}

std::string Utf8(const std::wstring& s) {
    char bytes[256];
    auto count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.c_str(),
        static_cast<int>(s.size()),bytes,sizeof bytes,nullptr,nullptr);
    Check(count>0);
    return std::string(bytes,count);
}

std::wstring Format(const RF_BPValue& v) {
    switch (v.type) {
    case RF_BP_BOOL:
        Check(v.number==0 || v.number==1);
        return v.number ? L"On" : L"Off";
    case RF_BP_INT:
        Check(v.number>=-100000 && v.number<=100000);
        return std::to_wstring(v.number);
    case RF_BP_STRING:
        return Text(v.text,24);
    case RF_BP_FLOAT: {
        Check(std::isfinite(v.decimal));
        char bytes[24];
        const auto end=std::to_chars(bytes,bytes+sizeof bytes,v.decimal);
        Check(end.ec==std::errc{});
        return std::wstring(bytes,end.ptr);
    }
    default: throw std::runtime_error("Unsupported config type");
    }
}

int Index(const Field& f, const std::wstring& text) {
    auto pos=std::find(f.choices.begin(),f.choices.end(),text);
    Check(pos!=f.choices.end());
    return static_cast<int>(pos-f.choices.begin());
}

// Numeric and text defaults carry no range information. The adapter declares
// its supported choices. Reject the entire schema if a reset is impossible.
void Bind(Provider& p, const RF_BPField& declaration, const BlueprintData& data) {
    Field f;
    f.id=Text(declaration.key,40);
    for (const auto& old : p.fields) Check(_wcsicmp(old.id.c_str(),f.id.c_str())!=0);
    const auto option=std::find_if(data.options.begin(),data.options.end(),
        [&](const BlueprintOption& item) { return item.id==f.id; });
    Check(option!=data.options.end());
    f.label=Text(option->label.c_str(),44);
    f.help=L"Applied live by the registered Blueprint provider.";
    f.apply=Apply::Live;
    Values choices;
    const auto type=declaration.type;
    if (type==RF_BP_BOOL) {
        Check(option->kind==BlueprintKind::Boolean && !declaration.choices && !declaration.count);
        f.type=Control::Toggle;
        choices={{RF_BP_BOOL,0},{RF_BP_BOOL,1}};
    } else {
        Check((type==RF_BP_INT && option->kind==BlueprintKind::Integer) ||
              (type==RF_BP_FLOAT && option->kind==BlueprintKind::Float) ||
              (type==RF_BP_STRING && option->kind==BlueprintKind::String));
        f.type=type==RF_BP_INT ? Control::Slider : Control::Dropdown;
        Check(declaration.choices && declaration.count>=2 &&
              declaration.count<=(type==RF_BP_INT ? 11u : 6u));
        choices.assign(declaration.choices,declaration.choices+declaration.count);
    }
    for (const auto& value : choices) {
        Check(value.type==type);
        auto text=Format(value);
        if (type==RF_BP_STRING) Utf8(text); // reject malformed UTF-16 before display
        Check(std::find(f.choices.begin(),f.choices.end(),text)==f.choices.end());
        if (!f.choices.empty() && type==RF_BP_INT)
            Check(value.number>choices[f.choices.size()-1].number);
        f.choices.push_back(std::move(text));
    }
    f.initial=Index(f,option->value);
    p.fields.push_back(std::move(f));
    p.choices.push_back(std::move(choices));
}

void Plain(const fs::path& path, bool directory=true) {
    auto flags=GetFileAttributesW(path.c_str());
    Check(flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT) &&
          bool(flags&FILE_ATTRIBUTE_DIRECTORY)==directory);
}

// A provider binds only to an installed inventory plugin with a matching
// inspected snapshot. No adapter path can redirect writes into the plugin.
std::string Inspect(const Provider& p, BlueprintData* data=nullptr) {
    const auto bin=GameBin();
    Plain(p.folder.parent_path());
    Plain(p.folder);
    Plain(p.folder/(p.plugin+L".uplugin"),false);
    Check(!fs::exists(p.folder/L"reFramework.json"));
    const Vortex ownership(bin);
    const bool automatic=!p.automatic.material.empty();
    if (automatic) {
        CheckDataPath(p.preview,false);
        Check(ClientMaterial(p.plugin,ownership)==p.automatic.material);
    } else {
        Plain(bin/L"reFramework");
        Plain(p.preview.parent_path());
        Plain(p.preview);
    }
    Check(!ownership.Uncertain(p.preview) && !ownership.Owns(p.preview));
    Check(!ownership.Uncertain(p.folder));
    if (ownership.Owns(p.folder))
        Check(automatic && ownership.VerifiedBlueprintSource(p.folder));
    cooked::Bytes bytes;
    if (automatic) {
        bytes=p.automatic.config;
        Check(!bytes.empty() && bytes.size()<=1024*1024);
    } else {
        const auto file=p.preview/L"DA_ModConfig.uasset";
        Plain(file,false);
        auto size=fs::file_size(file);
        Check(size>0 && size<=1024*1024);
        bytes.resize(size);
        std::ifstream input(file,std::ios::binary);
        Check(bool(input.read(reinterpret_cast<char*>(bytes.data()),size)));
    }
    if (data) Check(ReadBlueprintData(bytes,*data) && data->configPlugin==p.plugin);
    constexpr char digits[]="0123456789abcdef";
    auto header="RF_BP1\t"+Utf8(p.plugin)+"\t";
    for (auto byte : cooked::ChunkHash(bytes)) {
        header+=digits[byte>>4];
        header+=digits[byte&15];
    }
    return header+'\n';
}

// Store the key, type, and value, never a choice index. A reordered list
// cannot silently reinterpret a persisted choice. The format is exact.
std::string Record(const Provider& p, size_t i, const std::wstring& value) {
    return Utf8(p.fields[i].id)+'\t'+std::to_string(p.choices[i].front().type)+'\t'+Utf8(value)+'\n';
}

std::string Encode(const Provider& p, const Fields& fields) {
    std::string bytes=p.header;
    for (size_t i=0;i<fields.size();++i)
        bytes+=Record(p,i,fields[i].choices.at(fields[i].saved));
    return bytes;
}

Fields Decode(const Provider& p) {
    auto fields=p.fields;
    Check(p.persisted.compare(0,p.header.size(),p.header)==0);
    auto offset=p.header.size();
    for (size_t i=0;i<fields.size();++i) {
        auto& field=fields[i];
        bool found=false;
        for (const auto& choice : field.choices) {
            auto row=Record(p,i,choice);
            if (p.persisted.compare(offset,row.size(),row)!=0) continue;
            field.saved=field.active=Index(field,choice);
            offset+=row.size();
            found=true;
            break;
        }
        Check(found);
    }
    Check(offset==p.persisted.size());
    return fields;
}

Values ValuesFor(const Provider& p, const Fields& fields) {
    Values result;
    for (size_t i=0;i<fields.size();++i)
        result.push_back(p.choices[i].at(fields[i].saved));
    return result;
}

Fields ReadLive(const Provider& p) {
    auto fields=p.fields;
    Values values(fields.size());
    Check(p.module && Owner(p.read)==p.module && Owner(p.apply)==p.module);
    Check(p.read(p.context,values.data(),static_cast<uint32_t>(values.size()))==1 && p.module);
    for (size_t i=0;i<values.size();++i) {
        Check(values[i].type==p.choices[i].front().type);
        fields[i].saved=fields[i].active=Index(fields[i],Format(values[i]));
    }
    return fields;
}

bool Matches(const Fields& a, const Fields& b) {
    if (a.size()!=b.size()) return false;
    for (size_t i=0;i<a.size();++i) {
        const auto& x=a[i];
        const auto& y=b[i];
        if (x.id!=y.id || x.type!=y.type || x.apply!=y.apply || x.choices!=y.choices ||
            x.initial!=y.initial || x.saved!=y.saved || x.active!=y.active) return false;
    }
    return true;
}

bool Deliver(const Provider& p, const Values& values, const Fields& expected) noexcept {
    try {
        if (!p.module || Owner(p.apply)!=p.module) return false;
        auto result=p.apply(p.context,values.data(),static_cast<uint32_t>(values.size()));
        return result==1 && Matches(expected,ReadLive(p));
    } catch (...) { return false; }
}

std::string Preferences(const Provider& p) {
    Check(ValuesFile(GameBin(),p.plugin,false,true)==p.profile);
    return ReadConfig(ReadPath(p.profile,p.preview/L"reFramework.values"));
}

bool Unchanged(const Provider& p) {
    return Inspect(p)==p.header && Preferences(p)==p.persisted;
}

bool Persist(Provider& p, std::string& bytes) noexcept {
    try {
        if (!Unchanged(p) || ValuesFile(GameBin(),p.plugin,true,true)!=p.profile || !WriteConfig(p.profile,bytes)) return false;
        p.persisted.swap(bytes);
        return true;
    } catch (...) { return false; }
}

// Confirm the complete snapshot before publishing a change. A failed write,
// including an adapter that accepted but ignored a change, never updates
// the cache or the profile. An unconfirmed rollback retires the binding.
bool Change(Provider& p, const Fields& before, const Fields& after, bool persist) {
    if (Matches(before,after)) {
        // A plugin can change itself while the page is closed. Reset All
        // must also clear an older persisted override in that situation.
        if (!persist || p.persisted.empty()) return true;
        auto current=Encode(p,after);
        return p.persisted==current || Persist(p,current);
    }
    const auto previous=ValuesFor(p,before);
    const auto desired=ValuesFor(p,after);
    auto bytes=Encode(p,after);
    if (Deliver(p,desired,after) && (!persist || Persist(p,bytes))) return true;
    try { if (Matches(before,ReadLive(p))) return false; } catch (...) {}
    if (!Deliver(p,previous,before)) {
        p.module=nullptr;
        Trace("Blueprint config retired after rollback failure plugin=%ls",p.plugin.c_str());
    }
    return false;
}

uint64_t Register(const RF_BPProvider* api,const ClientDefaults* defaults) noexcept {
    try {
        Transaction transaction;
        Check(api && api->size>=sizeof(RF_BPProvider) && api->fields &&
              api->count && api->count<=maxSettings);
        Provider p;
        p.plugin=Text(api->plugin,64);
        Check(p.plugin.find_first_not_of(
            L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==p.plugin.npos);
        auto& state=State();
        for (const auto& entry : state.owners)
            Check(_wcsicmp(entry.second.plugin.c_str(),p.plugin.c_str())!=0);
        p.read=api->read;
        p.apply=api->apply;
        p.context=api->context;
        p.module=Owner(p.read);
        Check(p.module && p.module==Owner(p.apply));
        const auto bin=GameBin();
        p.folder=bin.parent_path().parent_path()/L"Mods"/p.plugin;
        p.preview=bin/L"reFramework/Blueprints"/p.plugin;
        p.profile=ValuesFile(bin,p.plugin,false,true);
        BlueprintData data;
        if (defaults) {
            Check(!defaults->material.empty() && defaults->data.configPlugin==p.plugin);
            p.automatic=*defaults;
        }
        p.header=Inspect(p,&data);
        for (uint32_t i=0;i<api->count;++i) Bind(p,api->fields[i],data);
        p.persisted=Preferences(p);
        p.token=++state.sequence;
        auto id=L"@plugin/"+p.plugin;
        auto entry=state.owners.emplace(id,std::move(p)).first;
        auto& stored=entry->second;
        try {
            auto live=ReadLive(stored);
            if (!stored.persisted.empty()) Check(Change(stored,live,Decode(stored),false));
            return stored.token;
        } catch (...) {
            state.owners.erase(entry);
            throw;
        }
    } catch (...) {
        Trace("Blueprint config registration rejected");
        return 0;
    }
}

uint64_t RegisterProvider(const RF_BPProvider* api) noexcept {
    return Register(api,nullptr);
}

int UnregisterProvider(uint64_t token) noexcept {
    auto& state=State();
    if (state.busy || !token) return 0;
    for (auto it=state.owners.begin();it!=state.owners.end();++it) {
        if (it->second.token!=token) continue;
        state.owners.erase(it);
        return 1;
    }
    return 0;
}

bool Save(Mod& mod, int row, int index, bool reset) noexcept {
    try {
        Transaction transaction;
        if (mod.readOnly || !mod.live || mod.Managed() || !IsBlueprintConfig(mod)) return false;
        auto& p=State().owners.at(mod.id);
        if (mod.manifest!=std::to_wstring(p.token) || mod.folder!=p.folder ||
            mod.dataFolder!=p.preview || !Unchanged(p) || !Matches(mod.fields,ReadLive(p))) return false;
        Mod next=mod;
        if (reset) {
            for (auto& f : next.fields) f.active=f.saved=f.initial;
        } else {
            if (!mod.Contains(row) || !mod.fields[row].Contains(index)) return false;
            auto& f=next.fields[row];
            f.active=f.saved=index;
        }
        if (!Change(p,mod.fields,next.fields,true)) return false;
        Publish(mod,next);
        return true;
    } catch (...) {
        Trace("Blueprint config write rejected");
        return false;
    }
}
}

uint64_t RegisterClientConfig(const RF_BPProvider* api,const ClientDefaults& defaults) noexcept {
    return Register(api,&defaults);
}

bool AutomaticPreview(const Mod& mod,BlueprintData& out) {
    const auto& state=State();
    const auto it=state.owners.find(mod.id);
    if (state.busy || it==state.owners.end() || !it->second.module ||
        it->second.automatic.material.empty()) return false;
    out=it->second.automatic.data;
    return true;
}

bool IsBlueprintConfig(const Mod& mod) noexcept {
    return mod.id.compare(0,8,L"@plugin/")==0;
}

namespace {
void BindPage(Mod& mod,const Provider& p) {
    Mod next=mod;
    next.fields=ReadLive(p);
    next.thumbnail=p.automatic.thumbnail;
    next.textureName=p.automatic.textureName;
    for (size_t i=0;i<next.fields.size();++i) {
        auto& f=next.fields[i];
        const auto kind=p.choices[i].front().type;
        if (kind==RF_BP_BOOL) f.presentation=Presentation::Checkbox;
        if (kind==RF_BP_INT || kind==RF_BP_FLOAT) f.presentation=Presentation::Number;
    }
    next.folder=p.folder.wstring();
    next.dataFolder=p.preview.wstring();
    next.manifest=std::to_wstring(p.token);
    next.readOnly=false;
    next.live=true;
    mod=std::move(next);
}
}

// Registration verified the source and schema. Read the current actor on
// the game thread. Save still verifies disk, token, and values before apply.
void RefreshFieldBlueprint(Mod& mod) {
    if (!IsBlueprintConfig(mod) || mod.Managed()) return;
    if (!mod.readOnly) {
        mod.readOnly=true;
        mod.live=false;
        mod.fields={{L"",L"Package type",L"No live provider connected.",
                     Control::Dropdown,{L"Unreal plugin"}}};
    }
    auto entry=State().owners.find(mod.id);
    if (State().busy || entry==State().owners.end()) return;
    try {
        Transaction transaction;
        const auto& provider=entry->second;
        BindPage(mod,provider);
        mod.description=L"Live settings are saved by reFramework.";
        BlueprintSummary(mod,provider.automatic.data);
    } catch (...) { Trace("Blueprint field read unavailable"); }
}

bool OpenBlueprintConfig(Mod& mod, const fs::path& preview, const BlueprintData& data) noexcept {
    try {
        if (State().busy || !mod.readOnly || !IsBlueprintConfig(mod)) return false;
        auto entry=State().owners.find(mod.id);
        if (entry==State().owners.end()) return false;
        Transaction transaction;
        const auto& p=entry->second;
        Check(data.configPlugin==p.plugin && p.preview==preview && Unchanged(p));
        BindPage(mod,p);
        return true;
    } catch (...) {
        Trace("Blueprint config read unavailable");
        return false;
    }
}

bool CommitBlueprintConfig(Mod& mod, int row, int index) noexcept {
    return Save(mod,row,index,false);
}

bool ResetBlueprintConfig(Mod& mod) noexcept {
    return Save(mod,0,0,true);
}

void DropBlueprintConfigs(void* module) noexcept {
    if (!module) return;
    auto& s=State();
    for (auto it=s.owners.begin();it!=s.owners.end();) {
        // A failed rollback also retires the callbacks. Remove these
        // inactive entries even when the plugin omitted unregistration.
        if (it->second.module && it->second.module!=module) { ++it; continue; }
        if (s.busy) { it->second.module=nullptr; ++it; }
        else it=s.owners.erase(it);
    }
}
}

#pragma comment(linker, "/export:RF_GetBlueprintConfig")
extern "C" const RF_BlueprintConfig* RF_GetBlueprintConfig(uint32_t version) {
    using namespace settings::mcm;
    static const RF_BlueprintConfig api{
        RF_BLUEPRINT_CONFIG_V1, sizeof(RF_BlueprintConfig), RegisterProvider, UnregisterProvider};
    return version==RF_BLUEPRINT_CONFIG_V1 ? &api : nullptr;
}
