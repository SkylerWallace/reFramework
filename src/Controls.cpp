#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "JsonApartment.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <filesystem>
#include <stdexcept>
#include "Controls.h"
#include "AuthorReview.h"
#include "AuthorKeys.h"
#include "NativeIcons.h"
#include "RegisteredPages.h"
#include "Ini.h"
#include "ManifestDefaults.h"
#include "MenuNames.h"
#include "Libraries.h"
#include "Profiles.h"
#include "Vortex.h"
#include "Management.h"
#include "AutoArchives.h"
#include "LegacyAdapter.h"
#include "LegacyDiscovery.h"
#include "Blueprints.h"
#include "BlueprintSettings.h"
#include "BlueprintConfig.h"
#include "Settings.h"

namespace settings::mcm {
namespace {
using namespace winrt::Windows::Data::Json;
using Path = std::filesystem::path;

struct File {
    HANDLE handle;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

std::string Bytes(const Path& path, bool optional, int limit) {
    File file{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    if (optional && file.handle == INVALID_HANDLE_VALUE) {
        auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
        throw std::runtime_error("unsafe document");
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.handle, &size) || size.QuadPart <= 0 || size.QuadPart > limit)
        throw std::runtime_error("unreadable or oversized document");
    std::string bytes(size.LowPart, '\0');
    DWORD read{};
    if (!ReadFile(file.handle, bytes.data(), size.LowPart, &read, nullptr) || read != size.LowPart)
        throw std::runtime_error("incomplete document");
    return bytes;
}

JsonObject Read(const Path& path, bool optional = false) {
    auto bytes = Bytes(path, optional, 65536);
    if (bytes.empty()) return JsonObject{};
    // Some Unreal plugin descriptors are UTF-16LE with a BOM.
    if (path.extension()==L".uplugin" && bytes.compare(0,2,"\xff\xfe")==0) {
        if (bytes.size()%2) throw std::runtime_error("incomplete UTF-16 plugin descriptor");
        std::wstring text((bytes.size()-2)/2,L'\0');
        std::memcpy(text.data(),bytes.data()+2,bytes.size()-2);
        return JsonObject::Parse(text);
    }
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
    return JsonObject::Parse(winrt::to_hstring(bytes));
}

std::wstring Text(const winrt::hstring& value, size_t limit) {
    if (value.empty() || value.size() > limit || value[0] == L'$' ||
        std::any_of(value.begin(), value.end(), [](wchar_t c) { return c < 32 || c == L'<'; }))
        throw std::runtime_error("invalid UI text");
    return std::wstring(value.c_str(), value.size());
}

int Number(double value) {
    if (!std::isfinite(value) || std::trunc(value) != value || std::abs(value) > 100000)
        throw std::runtime_error("expected a bounded integer");
    return static_cast<int>(value);
}

// Integral ticks avoid accumulation errors and locale-dependent JSON/INI formatting.
constexpr int64_t scale = 10000;
int64_t Ticks(double value) {
    const double ticks=value*scale;
    if (!std::isfinite(value) || std::abs(value)>100000 || std::abs(ticks-std::round(ticks))>0.000001)
        throw std::runtime_error("number outside supported precision");
    return int64_t(std::round(ticks));
}

std::wstring DisplayNumber(int64_t ticks) {
    const auto magnitude=std::abs(ticks);
    auto result=(ticks<0 ? L"-" : L"")+std::to_wstring(magnitude/scale);
    if (magnitude%scale) {
        result+=L"."+std::to_wstring(scale+magnitude%scale).substr(1);
        while (result.back()==L'0') result.pop_back();
    }
    return result;
}

int IndexOf(Field& field, const IJsonValue& value) {
    if (field.command == Command::Order) return Number(value.GetNumber());
    if (field.type == Control::Toggle) return value.GetBoolean() ? 1 : 0;
    if (field.presentation==Presentation::Text) {
        const auto index=field.Stage(std::wstring(value.GetString()));
        if (index<0) throw std::runtime_error("invalid text value");
        return index;
    }
    const auto name = field.type == Control::Slider ? DisplayNumber(Ticks(value.GetNumber()))
                                                    : Text(value.GetString(), 24);
    const auto found = std::find(field.choices.begin(), field.choices.end(), name);
    if (found == field.choices.end()) throw std::runtime_error("value outside choices");
    return static_cast<int>(found - field.choices.begin());
}

bool ArtworkName(const std::wstring& file) {
    if (file.size()<5 || file.size()>48 || file.compare(file.size()-4,4,L".png") ||
        file.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=file.size()-4)
        return false;
    const auto stem=file.substr(0,file.size()-4);
    return _wcsicmp(stem.c_str(),L"con") && _wcsicmp(stem.c_str(),L"nul") &&
        _wcsicmp(stem.c_str(),L"prn") && _wcsicmp(stem.c_str(),L"aux") &&
        !(stem.size()==4 && stem[3]>=L'0' && stem[3]<=L'9' &&
          (!_wcsnicmp(stem.c_str(),L"com",3) || !_wcsnicmp(stem.c_str(),L"lpt",3)));
}

Field ParseField(const JsonObject& item) {
    Field field;
    field.id = Text(item.GetNamedString(L"id"), 40);
    field.label = Text(item.GetNamedString(L"label"), 32);
    field.help = Text(item.GetNamedString(L"help"), 128);
    const auto type = item.GetNamedString(L"type");
    const auto control=item.GetNamedString(L"control",L"");
    if (item.HasKey(L"page")) {
        field.page=Text(item.GetNamedString(L"page"),160);
        size_t start=0;
        for (int depth=1;;++depth) {
            auto end=field.page.find(L'/',start);
            auto segment=field.page.substr(start,end-start);
            if (depth>6 || segment.empty() || segment.size()>32 || segment.front()==L' ' ||
                segment.back()==L' ' || segment==L"." || segment==L"..")
                throw std::runtime_error("invalid settings page path");
            if (end==std::wstring::npos) break;
            start=end+1;
        }
    }
    if (item.HasKey(L"group")) field.group=Text(item.GetNamedString(L"group"),32);
    if (item.HasKey(L"preview")) {
        field.preview=Text(item.GetNamedString(L"preview"),48);
        if (!ArtworkName(field.preview))
            throw std::runtime_error("expected a sibling preview PNG");
    }
    if (type == L"toggle") {
        if (control==L"checkbox") field.presentation=Presentation::Checkbox;
        else if (control==L"switch") field.presentation=Presentation::Switch;
        else if (!control.empty() && control!=L"toggle") throw std::runtime_error("expected boolean control");
        field.type = Control::Toggle;
        field.choices = {L"Off", L"On"};
    } else if (type == L"slider") {
        field.type = Control::Slider;
        if (control==L"number") field.presentation=Presentation::Number;
        else if (!control.empty() && control!=L"slider") throw std::runtime_error("expected numeric control");
        const auto low=Ticks(item.GetNamedNumber(L"min"));
        const auto high=Ticks(item.GetNamedNumber(L"max"));
        const auto step=Ticks(item.GetNamedNumber(L"step"));
        field.decimal=(low%scale || step%scale);
        const int limit=control.empty() && !field.decimal ? 10 : 1000;
        if (step<=0 || high<=low || (high-low)%step || (high-low)/step>limit)
            throw std::runtime_error("unsupported gauge range");
        for (auto tick=low;tick<=high;tick+=step) field.choices.push_back(DisplayNumber(tick));
    } else if (type==L"dropdown" && control==L"text") {
        if (item.HasKey(L"choices")) throw std::runtime_error("text cannot have choices");
        field.type=Control::Dropdown;
        field.presentation=Presentation::Text;
    } else if (type == L"dropdown") {
        field.type = Control::Dropdown;
        if (control==L"radio") field.presentation=Presentation::Radio;
        else if (control==L"search") field.presentation=Presentation::Search;
        else if (!control.empty() && control!=L"dropdown") throw std::runtime_error("expected choice control");
        const auto choices = item.GetNamedArray(L"choices");
        if (choices.Size() < 2 || choices.Size() > (control==L"radio" ? 6u : 128u))
            throw std::runtime_error("choice count");
        for (auto value : choices) {
            auto choice = Text(value.GetString(), 24);
            if (std::find(field.choices.begin(), field.choices.end(), choice) != field.choices.end())
                throw std::runtime_error("duplicate choice");
            field.choices.push_back(choice);
        }
    } else throw std::runtime_error("unknown control");
    field.saved = field.initial = IndexOf(field, item.GetNamedValue(L"default"));
    return field;
}

// Publish only a fully written file. An interrupted write never truncates
// the previous settings. Never follow a pre-existing temporary file.
bool Write(const Path& path, const std::string& bytes) {
    const auto suffix = L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    auto temp = path.wstring() + suffix;
    // Deep portable profiles may fit the state file but not its suffix.
    // Keep the exclusive temporary file on the same volume for atomic rename.
    if (temp.size() >= MAX_PATH) temp = (path.parent_path() / (L"rf" + suffix)).wstring();
    bool complete = false;
    {
        File file{CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (file.handle == INVALID_HANDLE_VALUE) return false;
        DWORD n{};
        complete = WriteFile(file.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) &&
                   n == bytes.size() && FlushFileBuffers(file.handle);
    }
    if (complete && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

std::wstring Identifier(const winrt::hstring& value) {
    auto id = Text(value, 64);
    for (auto& c : id) {
        if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
        if (!(c >= L'a' && c <= L'z') && !(c >= L'0' && c <= L'9') && c != L'_' && c != L'-' && c != L'.')
            throw std::runtime_error("invalid mod ID");
    }
    if (id.front() == L'.') throw std::runtime_error("invalid mod ID");
    return id;
}

bool Same(const std::wstring& a, const std::wstring& b) {
    return !_wcsicmp(a.c_str(), b.c_str());
}

void ParseBinding(Field& f, const JsonObject& item, bool legacy) {
    auto& b = f.binding;
    b.file = L"values.json";
    b.key = f.id;
    if (legacy) return;
    if (item.HasKey(L"variants")) throw std::runtime_error("variants require a mount provider");
    const auto apply = item.GetNamedString(L"apply", L"restart");
    if (apply == L"live") f.apply = Apply::Live;
    else if (apply == L"restart") f.apply = Apply::Restart;
    else throw std::runtime_error("unknown apply policy");
    if (!item.HasKey(L"binding")) return;
    b.explicitFile = true;
    const auto target = item.GetNamedObject(L"binding");
    const auto format = target.GetNamedString(L"format");
    b.ini = format == L"ini";
    if (!b.ini && format != L"json") throw std::runtime_error("unsupported binding");
    b.file = Text(target.GetNamedString(L"file"), 80);
    const Path file(b.file);
    if (b.file.front() == L'.' || b.file.find_first_of(L"/\\:*?\"<>|") != std::wstring::npos ||
        !Same(file.extension().wstring(), b.ini ? L".ini" : L".json") ||
        Same(b.file, L"reFramework.state.json") || Same(b.file, L"settings.json") || Same(b.file, L"reFramework.json"))
        throw std::runtime_error("expected a sibling configuration file");
    // A Windows device name can have a normal-looking extension.
    const auto stem = b.file.substr(0, b.file.find_first_of(L". "));
    if (stem.empty() || Same(stem,L"con") || Same(stem,L"prn") || Same(stem,L"nul") ||
        Same(stem,L"aux") || (stem.size() == 4 && stem[3] >= L'0' && stem[3] <= L'9' && (Same(stem.substr(0,3),L"com") ||
                                                  Same(stem.substr(0,3),L"lpt"))))
        throw std::runtime_error("invalid configuration name");
    b.key = Text(target.GetNamedString(L"key"), 80);
    if (b.ini || target.HasKey(L"section")) b.section = Text(target.GetNamedString(L"section"), 80);
    if (b.ini) {
        for (const auto* name : {&b.section, &b.key})
            if (name->find_first_of(L"[];#=") != std::wstring::npos ||
                name->front() == L' ' || name->back() == L' ')
                throw std::runtime_error("invalid INI name");
        for (const auto& choice : f.choices)
            if (!choice.empty() && (choice.find_first_of(L";#") != std::wstring::npos || choice.front() == L' ' ||
                choice.back() == L' ')) throw std::runtime_error("ambiguous INI choice");
    }
}

// One document per page preserves atomic Restore All and prevents split saves.
void CheckMapping(const Field& f, const Field& previous) {
    const auto& a = f.binding;
    const auto& b = previous.binding;
    if (a.file != b.file) throw std::runtime_error("use one config file per mod");
    const bool duplicate = a.ini ? Same(a.section, b.section) && Same(a.key, b.key)
        : (a.section == b.section && a.key == b.key) ||
          (a.section.empty() && a.key == b.section) || (b.section.empty() && b.key == a.section);
    if (f.id == previous.id || duplicate) throw std::runtime_error("duplicate setting or binding");
}

struct Document {
    JsonObject json;
    Ini ini{L""};
    bool bom{}, custom{};

    JsonObject Section(const Binding& b) {
        if (b.section.empty()) return json;
        if (!json.HasKey(b.section)) json.SetNamedValue(b.section, JsonObject{});
        return json.GetNamedObject(b.section);
    }

    void Load(Mod& mod, bool offline) {
        const auto& first = mod.fields.front().binding;
        const auto legacy = Path(mod.dataFolder) / first.file;
        custom = std::any_of(mod.fields.begin(), mod.fields.end(), [](auto& f) { return f.binding.explicitFile; });
        mod.valuesPath = (offline || custom ? legacy : ValuesFile(GameBin(), mod.id, false)).wstring();
        auto bytes = Bytes(offline ? legacy : ReadPath(mod.valuesPath, legacy), true, 65536);
        // A shipped config is a seed only. All subsequent edits stay with the player.
        if (bytes.empty() && mod.dataFolder != mod.folder)
            bytes = Bytes(Path(mod.folder) / first.file, true, 65536);
        bom = bytes.compare(0, 3, "\xef\xbb\xbf") == 0;
        if (bom) bytes.erase(0, 3);
        if (!bytes.empty()) {
            const auto text = winrt::to_hstring(bytes);
            if (winrt::to_string(text) != bytes || bytes.find('\0') != std::string::npos)
                throw std::runtime_error("expected UTF-8 configuration");
            if (first.ini) ini = Ini(std::wstring(text.c_str(), text.size()));
            else json = JsonObject::Parse(text);
        }
        for (auto& f : mod.fields) {
            const auto& b = f.binding;
            if (b.ini) f.saved = ini.Read(f);
            else {
                auto section = Section(b);
                if (section.HasKey(b.key)) f.saved = IndexOf(f, section.GetNamedValue(b.key));
            }
        }
    }

    bool Store(const Mod& mod, const Field* selected, const std::wstring& scope) {
        for (const auto& f : mod.fields) {
            if (f.command != Command::None) continue;
            if (!f.Within(scope)) continue;
            if (selected && !Same(f.binding.file, L"values.json") && f.id != selected->id) continue;
            const auto& b = f.binding;
            if (b.ini) { ini.Set(f); continue; }
            auto section = Section(b);
            if (f.type == Control::Toggle)
                section.SetNamedValue(b.key, JsonValue::CreateBooleanValue(f.saved != 0));
            else if (f.type == Control::Slider)
                section.SetNamedValue(b.key, JsonValue::CreateNumberValue(f.Numeric(f.saved)));
            else section.SetNamedValue(b.key, JsonValue::CreateStringValue(f.choices[f.saved]));
        }
        const auto& first = mod.fields.front().binding;
        std::string bytes = bom ? "\xef\xbb\xbf" : "";
        bytes += first.ini ? winrt::to_string(ini.Text()) : winrt::to_string(json.Stringify());
        const auto output = custom ? DataFolder(GameBin(), mod.folder, mod.id, true) / first.file
                                   : ValuesFile(GameBin(), mod.id, true);
        return output == mod.valuesPath && WriteConfig(output, bytes);
    }
};

// Accept only one child below Patches. A rule can never select an
// arbitrary path, executable, or the contents of a sibling package.
ArchivePatch ParsePatch(const JsonObject& rule) {
    ArchivePatch patch;
    patch.id = Identifier(rule.GetNamedString(L"id"));
    auto path = Text(rule.GetNamedString(L"path"), 72);
    if (path.compare(0, 8, L"Patches/") != 0) throw std::runtime_error("invalid patch root");
    patch.folder = path.substr(8);
    Identifier(winrt::hstring(patch.folder));
    if (patch.folder.back() == L'.') throw std::runtime_error("invalid patch folder");
    auto refs = [&](const wchar_t* key, auto& list) {
        for (auto item : rule.GetNamedArray(key)) {
            auto id = Identifier(item.GetString());
            if (list.size() >= 32 || std::find(list.begin(), list.end(), id) != list.end())
                throw std::runtime_error("invalid patch reference");
            list.push_back(id);
        }
    };
    refs(L"requires", patch.requiresIds);
    if (patch.requiresIds.empty()) throw std::runtime_error("missing patch targets");
    if (rule.HasKey(L"supersedes")) refs(L"supersedes", patch.supersedes);
    if (rule.HasKey(L"versions")) for (auto item : rule.GetNamedObject(L"versions")) {
        auto id = Identifier(item.Key());
        if (std::find(patch.requiresIds.begin(), patch.requiresIds.end(), id) == patch.requiresIds.end())
            throw std::runtime_error("version without target");
        patch.versions.emplace_back(id, Text(item.Value().GetString(), 64));
    }
    return patch;
}

Path ManagementFile(const Mod& mod, bool create) {
    if (!mod.manager.reunion.empty())
        return AdapterStateFile(GameBin(),Path(mod.folder)/L"FF7RML.uplugin",mod.id,create);
    if (!mod.manager.adapterFile.empty())
        return AdapterStateFile(GameBin(),Path(mod.folder)/mod.manager.adapterFile,mod.id,create);
    const auto& set = mod.manager.automatic;
    return set.Present() ? ArchiveStateFile(GameBin(), set.root, mod.id, create)
                         : StateFile(GameBin(), mod.folder, mod.id, create, mod.manager.type == Package::Native);
}

void AddManagementFields(Mod& mod, const JsonObject& setup, bool offline=false);

void ManagementFields(Mod& mod, const JsonObject& data, AuthorReview* offline) {
    if (!data.HasKey(L"management")) return;
    auto& m = mod.manager;
    const auto setup = data.GetNamedObject(L"management");
    const auto kind = setup.GetNamedString(L"type");
    if (kind != L"blueprint" && setup.HasKey(L"settingsFunction"))
        throw std::runtime_error("settingsFunction requires a Blueprint actor");
    if (!offline && kind != L"blueprint" && !DedicatedPackage(GameBin(), mod.folder) &&
        !(kind == L"native" && NativeEndPackage(GameBin(), mod.folder)))
        throw std::runtime_error("unsupported package location for this loader");
    if (kind == L"native") m.type = Package::Native;
    else if (kind == L"archive") m.type = Package::Archive;
    else if (kind == L"legacyParty") {
        if (offline || Path(mod.folder).parent_path()!=GameBin()/L"reFramework/Mods" ||
            mod.id!=L"reframework.party" || setup.Size()!=1)
            throw std::runtime_error("invalid legacy party group");
        m.type=Package::Blueprint;
        m.actor=L"BP_ModToolsAPISingleton";
        m.legacyParty=true;
        m.followWorld=true;
    }
    else if (kind == L"blueprint") {
        m.type=Package::Blueprint;
        m.actor=Text(setup.GetNamedString(L"actor"),64);
        if (setup.HasKey(L"settingsFunction")) m.settingsFunction=setup.GetNamedBoolean(L"settingsFunction");
        if (m.settingsFunction && !blueprint::ValidInputs(mod.fields))
            throw std::runtime_error("expected distinct Blueprint input names");
        m.followWorld=setup.GetNamedBoolean(L"followWorld",false);
        if (setup.HasKey(L"callbacks")) for (auto value : setup.GetNamedArray(L"callbacks")) {
            if (!blueprint::Add(m.events,Text(value.GetString(),32)))
                throw std::runtime_error("unknown or duplicate Blueprint callback");
        }
        const Path folder(mod.folder);
        if (offline) {
            if (!BlueprintName(m.actor) || (offline->package && !BlueprintName(folder.filename().wstring())))
                throw std::runtime_error("invalid Blueprint actor or plugin name");
            if (setup.HasKey(L"provider") && !BlueprintName(setup.GetNamedString(L"provider").c_str()))
                throw std::runtime_error("invalid Blueprint provider name");
        } else if (!BlueprintEntry(folder,m.actor)) throw std::runtime_error("invalid Blueprint actor or root");
        const bool templateOnly=offline && !offline->package;
        const auto descriptor=templateOnly ? JsonObject{} : Read(folder/(folder.filename().wstring()+L".uplugin"));
        if (descriptor.HasKey(L"Modules")) throw std::runtime_error("expected a content plugin");
        if (descriptor.HasKey(L"Plugins")) for (auto entry : descriptor.GetNamedArray(L"Plugins")) {
            auto dep=entry.GetObject();
            if (!dep.GetNamedBoolean(L"Enabled",true)) continue;
            if (!m.provider.empty()) throw std::runtime_error("multiple Blueprint providers");
            m.provider=Text(dep.GetNamedString(L"Name"),64);
        }
        if (!templateOnly && setup.GetNamedString(L"provider",L"")!=m.provider)
            throw std::runtime_error("declare the Blueprint provider explicitly");
    }
    else throw std::runtime_error("unknown package type");
    if (setup.HasKey(L"contributions")) {
        for (auto value : setup.GetNamedArray(L"contributions")) {
            const auto item = value.GetObject();
            Contribution entry{Identifier(item.GetNamedString(L"id")), Identifier(item.GetNamedString(L"kind")),
                Text(item.GetNamedString(L"label"), 28), Text(item.GetNamedString(L"reference"), 192)};
            if (entry.kind != L"ui" && entry.kind != L"party" && entry.kind != L"equipment" &&
                entry.kind != L"appearance" && entry.kind != L"ability" && entry.kind != L"dataobject" &&
                entry.kind != L"blueprint") throw std::runtime_error("unknown contribution kind");
            for (const auto& old : m.contributions)
                if (old.id == entry.id) throw std::runtime_error("duplicate contribution identity");
            if (m.contributions.size() == maxSettings) throw std::runtime_error("too many contributions");
            m.contributions.push_back(std::move(entry));
        }
    }
    if (setup.HasKey(L"autoStart") && m.type == Package::Archive)
        throw std::runtime_error("autoStart requires a native or Blueprint plugin");
    const bool automatic = setup.GetNamedBoolean(L"autoStart", true);
    m.automaticStartup = !offline && automatic && m.type != Package::Archive;
    if (setup.HasKey(L"binary")) {
        if (m.type != Package::Native || setup.GetNamedString(L"adapter",L"") != L"dualMode" ||
            setup.GetNamedString(L"phase",L"") != L"preMount" || setup.GetNamedBoolean(L"hot",false))
            throw std::runtime_error("binary requires a preMount dualMode plugin");
        const auto raw=setup.GetNamedString(L"binary");
        const std::wstring file(raw.c_str(),raw.size());
        auto stem=Path(file).stem().wstring();
        if (file.size()>68 || file.size()<5 || _wcsicmp(file.c_str()+file.size()-4,L".dll") ||
            file.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.",0)!=std::wstring::npos ||
            file.front()==L'.' || file.find(L"..")!=std::wstring::npos || stem.empty() ||
            stem.find(L'.')!=std::wstring::npos || !_wcsicmp(stem.c_str(),L"CON") ||
            !_wcsicmp(stem.c_str(),L"AUX") || !_wcsicmp(stem.c_str(),L"NUL") || !_wcsicmp(stem.c_str(),L"PRN") ||
            (stem.size()==4 && stem[3]>=L'0' && stem[3]<=L'9' &&
             (!_wcsnicmp(stem.c_str(),L"COM",3) || !_wcsnicmp(stem.c_str(),L"LPT",3))))
            throw std::runtime_error("expected a plain DLL filename");
        m.dualBinary=file;
    } else if (setup.HasKey(L"adapter")) {
        if (m.type != Package::Native || setup.GetNamedString(L"adapter") != L"initializeASI" ||
            setup.HasKey(L"phase") || setup.GetNamedBoolean(L"hot", false))
            throw std::runtime_error("unsupported adapter or phase");
        m.initializeAsi = true;
    }
    if (setup.HasKey(L"patches")) {
        if (m.type != Package::Archive) throw std::runtime_error("expected patch archive");
        for (auto item : setup.GetNamedArray(L"patches")) {
            if (m.patches.size() >= 32) throw std::runtime_error("too many patches");
            m.patches.push_back(ParsePatch(item.GetObject()));
        }
    }
    if (setup.HasKey(L"phase")) {
        if (m.type != Package::Native) throw std::runtime_error("phase requires a native plugin");
        const auto phase = setup.GetNamedString(L"phase");
        if (phase == L"preMount") m.phase = RF_PRE_MOUNT;
        else if (phase == L"postMount") m.phase = RF_POST_MOUNT;
        else if (phase == L"gameReady") m.phase = RF_GAME_READY;
        else if (phase == L"uiReady") m.phase = RF_UI_READY;
        else throw std::runtime_error("unknown startup phase");
    }
    m.preserveName = setup.GetNamedBoolean(L"preserveName", false);
    if (m.preserveName && m.type != Package::Archive) throw std::runtime_error("expected archive");
    m.hot = setup.GetNamedBoolean(L"hot", false);
    // A request for live activation cannot override an elapsed boot phase.
    if (m.phase <= RF_POST_MOUNT) m.hot = false;
    if (m.hot && m.type != Package::Native) throw std::runtime_error("archive hot loading unsupported");
    auto ids = [&](const wchar_t* name, std::vector<std::wstring>& list) {
        if (!setup.HasKey(name)) return;
        for (auto item : setup.GetNamedArray(name)) {
            auto id = Identifier(item.GetString());
            if (id == mod.id || list.size() == 128 || std::find(list.begin(), list.end(), id) != list.end())
                throw std::runtime_error("invalid package reference");
            list.push_back(id);
        }
    };
    ids(L"requires", m.requiresIds);
    ids(L"conflicts", m.conflicts);
    if (setup.HasKey(L"versions")) for (auto item : setup.GetNamedObject(L"versions")) {
        const auto id = Identifier(item.Key());
        if (std::find(m.requiresIds.begin(), m.requiresIds.end(), id) == m.requiresIds.end() ||
            std::any_of(m.requiredVersions.begin(), m.requiredVersions.end(),
                [&](const auto& pair) { return pair.first == id; }))
            throw std::runtime_error("expected one version per required mod");
        m.requiredVersions.emplace_back(id, Text(item.Value().GetString(), 24));
    }
    AddManagementFields(mod, setup, offline!=nullptr);
}

void AddManagementFields(Mod& mod, const JsonObject& setup, bool offline) {
    auto& m = mod.manager;
    m.first = mod.fields.size();
    const auto profiles = offline ? Profiles{} : ActiveProfiles(GameBin());
    if (!offline) mod.profilePath = (profiles.home / L"Profiles" / profiles.current).wstring();
    const auto state = offline || !m.reunion.empty() ? JsonObject{} : Read(ManagementFile(mod, false), true);
    if (state.Size() && state.GetNamedString(L"id") != mod.id) throw std::runtime_error("state ID mismatch");
    if (state.HasKey(L"sha256")) m.digest = state.GetNamedString(L"sha256");
    auto add = [&](Field field, Command command, int fallback) {
        for (const auto& prior : mod.fields)
            if (prior.id == field.id) throw std::runtime_error("reserved management key");
        field.command = command;
        if (command==Command::Enabled) field.presentation=Presentation::Switch;
        field.apply = command == Command::Enabled && m.hot ? Apply::Live : Apply::Restart;
        field.saved = field.initial = fallback;
        if (state.HasKey(field.id)) field.saved = IndexOf(field, state.GetNamedValue(field.id));
        if (!field.Contains(field.saved) || !field.Contains(fallback)) throw std::runtime_error("invalid state");
        mod.fields.push_back(std::move(field));
    };
    // An installed update replaces the previous build. Keep the player's
    // choice, and snapshot today's bytes for the locked check at activation.
    if (m.automaticStartup)
        m.digest = m.type == Package::Blueprint ? BlueprintDigest(mod) : Digest(NativeBinary(mod));
    else if (!m.adapterHash.empty())
        m.digest = m.adapterHash;
    const bool installed = (m.automaticStartup || !m.adapterHash.empty()) && !m.digest.empty();
    add({L"@enabled", L"Enabled", L"", Control::Toggle, {L"Off",L"On"}}, Command::Enabled,
        !m.reunion.empty() || ((installed || m.type == Package::Archive) && profiles.current == L"Default") ? 1 : 0);
    // Persist the priority for old installations and the deployment host.
    // Only the global editor exposes it, as a position in the resolved plan.
    add({L"@order", L"Load Order", L"", Control::Slider, {}}, Command::Order, Number(setup.GetNamedNumber(L"order", 5)));
    if (setup.HasKey(L"variants")) {
        if (m.type != Package::Archive) throw std::runtime_error("expected archive variants");
        Field variants{L"@variant", L"Variant", L"Choose one archive set.", Control::Dropdown};
        for (auto item : setup.GetNamedArray(L"variants")) {
            auto id = Identifier(item.GetString());
            if (id.size() > 24 || id.find(L'.') != std::wstring::npos ||
                std::find(variants.choices.begin(), variants.choices.end(), id) != variants.choices.end())
                throw std::runtime_error("invalid variant");
            variants.choices.push_back(id);
        }
        if (variants.choices.size() < 2 || variants.choices.size() > 6) throw std::runtime_error("variant count");
        add(std::move(variants), Command::Variant, 0);
    }
}

void ReadMetadata(Mod& mod, const JsonObject& data) {
    if (data.HasKey(L"name")) mod.name = Text(data.GetNamedString(L"name"), 28);
    if (data.HasKey(L"description")) mod.description = Text(data.GetNamedString(L"description"), 128);
    if (data.HasKey(L"version")) mod.version = Text(data.GetNamedString(L"version"), 24);
    if (data.HasKey(L"author")) mod.author = Text(data.GetNamedString(L"author"), 40);
    if (data.HasKey(L"icon")) {
        const auto value=data.GetNamedString(L"icon");
        mod.icon=Text(value,std::wstring_view(value.c_str(),value.size()).substr(0,7)==L"native:" ? 64 : 32);
    }
}

void CheckMetadataKeys(const JsonObject& data) {
    for (const auto& entry : data) {
        const auto key = entry.Key();
        if (key != L"name" && key != L"description" && key != L"version" &&
            key != L"author" && key != L"icon") throw std::runtime_error("unsupported archive metadata");
    }
}

// A bad optional sidecar must never remove an archive or forget a disabled
// choice. Reject partial overrides and keep its generated identity and paths.
void ArchiveMetadata(Mod& mod) {
    auto file = Path(mod.manager.automatic.pak).replace_extension(L".reFramework.json");
    try {
        const auto data = Read(file, true);
        if (!data.Size()) return;
        CheckMetadataKeys(data);
        Mod updated;
        updated.name = mod.name;
        updated.description = mod.description;
        updated.icon = mod.icon;
        ReadMetadata(updated, data);
        if (data.HasKey(L"name")) mod.menuName.clear();
        mod.name.swap(updated.name);
        mod.description.swap(updated.description);
        mod.icon.swap(updated.icon);
        mod.author.swap(updated.author);
        mod.version.swap(updated.version);
        Trace("MCM archive metadata id=%ls", mod.id.c_str());
    } catch (...) { Trace("MCM ignored archive metadata id=%ls", mod.id.c_str()); }
}

Mod LoadFrom(const Path& manifest, Document& document, AuthorReview* offline=nullptr) {
    const bool embedded = manifest.filename() == embeddedClient;
    const auto data = embedded ? JsonObject::Parse(winrt::to_hstring(EmbeddedManifest(manifest))) : Read(manifest);
    if (embedded) {
        // Only a self-describing dual-mode loader can use this path. It cannot
        // redirect activation to a sibling binary or bind local settings files.
        const auto setup = data.GetNamedObject(L"management");
        if (data.HasKey(L"settings") || setup.GetNamedString(L"type") != L"native" ||
            setup.GetNamedString(L"adapter") != L"dualMode" || setup.GetNamedString(L"binary") != embeddedClient)
            throw std::runtime_error("invalid embedded client manifest");
    }
    const auto folder = manifest.parent_path();
    const bool legacy = manifest.filename() == L"settings.json";
    if (offline) author::CheckKeys(data,legacy,offline->section);
    if (legacy ? data.GetNamedNumber(L"schema") != 1 : data.GetNamedNumber(L"schema", 2) != 2)
        throw std::runtime_error("unsupported schema");
    Mod next;
    next.manifest = manifest.filename().wstring();
    next.folder = folder.wstring();
    next.id = Identifier(data.GetNamedString(L"id"));
    next.dataFolder = offline ? next.folder : DataFolder(GameBin(), folder, next.id, false).wstring();
    if (!legacy) manifest::Expand(data, offline ? &offline->section : nullptr);
    if (offline) offline->section="metadata";
    ReadMetadata(next, data);
    if (next.name.empty() || next.description.empty()) throw std::runtime_error("missing metadata");
    // The only artwork source is a fixed sibling file. Never interpret paths or URLs.
    next.banner = data.GetNamedBoolean(L"banner", false);
    const bool managed = !legacy && data.HasKey(L"management");
    const auto fields = data.HasKey(L"settings") ? data.GetNamedArray(L"settings") : JsonArray{};
    if ((!managed && !fields.Size()) || fields.Size() > maxSettings) throw std::runtime_error("invalid field count");
    for (auto item : fields) {
        if (offline) offline->section="settings[" + std::to_string(next.fields.size()) + "]";
        auto field = ParseField(item.GetObject());
        const auto spec=item.GetObject();
        ParseBinding(field, spec, legacy);
        if (spec.HasKey(L"visibleWhen")) {
            const auto condition=spec.GetNamedObject(L"visibleWhen");
            if (condition.Size()!=1) throw std::runtime_error("expected one visibility condition");
            for (auto entry:condition) {
                for (auto& parent:next.fields) {
                    if (parent.id!=std::wstring(entry.Key()) || parent.presentation==Presentation::Text) continue;
                    field.parent=int(&parent-next.fields.data());
                    field.required=IndexOf(parent,entry.Value());
                }
            }
            if (field.parent<0) throw std::runtime_error("visibleWhen needs an earlier fixed setting");
        }
        for (const auto& previous : next.fields) CheckMapping(field, previous);
        next.live |= field.apply == Apply::Live;
        next.restart |= field.apply == Apply::Restart;
        next.fields.push_back(std::move(field));
    }
    if (offline) offline->section="capabilities";
    if (!legacy && data.HasKey(L"capabilities")) {
        bool live = false, restart = false;
        for (auto cap : data.GetNamedArray(L"capabilities")) {
            if (cap.GetString() == L"live") live = true;
            else if (cap.GetString() == L"restart") restart = true;
            else throw std::runtime_error("unknown capability");
        }
        if (live != next.live || restart != next.restart)
            throw std::runtime_error("capabilities disagree with settings");
    }
    if (!next.fields.empty()) {
        if (offline) offline->section="configuration " + winrt::to_string(next.fields.front().binding.file);
        document.Load(next, offline!=nullptr);
    }
    if (offline) offline->section="management";
    if (managed) ManagementFields(next, data, offline);
    if (next.fields.size() > maxSettings) throw std::runtime_error("too many rows");
    return next;
}

// No manifest and no state fallback in the source folder. Only the
// selected profile may approve this exact module at this exact path.
Mod Adapted(const legacy::Adapter& adapter) {
    const auto& rule = adapter.rule;
    Mod mod;
    mod.id = L"legacy." + rule.id;
    mod.folder = adapter.binary.parent_path().wstring();
    mod.name = rule.name;
    mod.version = rule.version;
    mod.description = L"Legacy InitializeASI. Runs at startup until game exit. Disable to skip on next launch.";
    mod.manager.type = Package::Native;
    mod.manager.initializeAsi = true;
    mod.manager.adapterFile = adapter.binary.filename().wstring();
    mod.manager.adapterHash = rule.sha256;
    AddManagementFields(mod,JsonObject{});
    return mod;
}

bool RefreshAdapter(const Mod& before, Mod& current) {
    bool matched{};
    for (const auto& adapter : legacy::Adapters(GameBin())) {
        if (L"legacy." + adapter.rule.id != before.id) continue;
        if (matched || adapter.binary != Path(before.folder)/before.manager.adapterFile ||
            adapter.rule.sha256 != before.manager.adapterHash) return false;
        current = Adapted(adapter);
        matched = true;
    }
    return matched;
}

// The provider and all its clients share one registration transaction.
// Do not read enablement from the installation or a client plugin.
Mod ReunionGroup(const ReunionPlan& plan) {
    Mod mod;
    mod.id=L"reframework.reunion";
    mod.internal=true;
    mod.folder=(GameBin().parent_path().parent_path()/L"Mods/FF7RML").wstring();
    mod.name=L"Blueprint Compatibility";
    mod.description=L"Verified Blueprint clients start automatically.";
    auto& m=mod.manager;
    m.type=Package::Blueprint;
    m.legacyParty=true;
    m.followWorld=true;
    m.reunion=plan.clients;
    m.actor=m.reunion.front().actor;
    m.adapterHash=plan.digest;
    AddManagementFields(mod,JsonObject{});
    return mod;
}

Mod Inventory(const Path& file) {
    const bool pack = Same(file.extension().wstring(), L".pak");
    Mod mod;
    mod.readOnly = true;
    mod.name = Text(winrt::hstring(file.stem().wstring()), 255);
    mod.id = (pack ? L"@pak/" : L"@plugin/") + mod.name;
    mod.fileStem = mod.name;
    mod.name = labels::Fit(mod.fileStem);
    mod.description = pack ? L"Detected in ~mods. The game controls loading."
                           : L"Detected in End/Mods. The installed loader controls loading.";
    mod.fields.push_back({L"", L"Package type", mod.description, Control::Dropdown,
                          {pack ? L"PAK archive" : L"Unreal plugin"}});
    if (!pack) {
        try {
            auto plugin=Read(file);
            auto label=plugin.GetNamedString(L"FriendlyName",L"");
            if (!label.empty() && label.size()<=28) mod.name=Text(label,28);
            bool needsReunion=false, needsCommands=false;
            if (plugin.HasKey(L"Plugins")) for (auto v : plugin.GetNamedArray(L"Plugins")) {
                auto entry=v.GetObject();
                if (!entry.GetNamedBoolean(L"Enabled",true)) continue;
                auto name=entry.GetNamedString(L"Name");
                if (Same(name.c_str(),L"FF7RML")) needsReunion=true;
                if (Same(name.c_str(),L"FF7RModToolsAPI")) needsCommands=true;
            }
            if (needsReunion || needsCommands) {
                mod.description=L"Reunion Blueprint client. Unrecognized builds stay under the original loader.";
                mod.fields.front().choices.front()=L"Reunion client";
                mod.fields.front().help=mod.description;
                Trace("Blueprint discovered plugin=%ls reunion=%d commands=%d",
                      file.stem().c_str(),needsReunion,needsCommands);
            }
            auto mods=file.parent_path().parent_path();
            auto dependency=[&](const wchar_t* labelText,const wchar_t* path) {
                bool present=std::filesystem::is_regular_file(mods/path);
                mod.fields.push_back({L"",labelText,
                    L"Descriptor only. A file on disk does not establish that a loader is running.",
                    Control::Dropdown,{present ? L"Installed" : L"Missing"}});
            };
            if (needsReunion) {
                constexpr auto provider=L"FF7RML/FF7RML.uplugin";
                bool independent=false;
                try {
                    independent=Read(mods/provider).GetNamedString(L"FriendlyName",L"")==
                        L"reFramework experimental legacy provider";
                } catch (...) {}
                dependency(independent ? L"Independent provider" : L"Reunion",provider);
            }
            if (needsCommands) dependency(L"Modded Command Menu",L"FF7RModToolsAPI/FF7RModToolsAPI.uplugin");
        } catch (...) { Trace("Blueprint descriptor unavailable"); }
        // Dresscode imports Reunion's data library and uses a custom UI.
        // Never infer editable controls or a startup actor for that package.
        if (Same(mod.fileStem,L"Dresscode") && std::filesystem::file_size(file)<=65536 &&
            Digest(file)==legacy::dresscodeHash) {
            mod.reunionWardrobe=true;
            mod.description=L"Use original Reunion for Dresscode. The independent provider lacks its data library.";
            mod.fields={{L"",L"Requires",mod.description,Control::Dropdown,{L"Reunion Mod Loader"}}};
        } else DescribeBlueprint(mod,file);
    }
    if (mod.name == labels::Fit(mod.fileStem)) mod.menuName = labels::Words(mod.fileStem, pack);
    return mod;
}
}

Receipt ReadReceipt(const fs::path& file) {
    JsonApartment apartment;
    auto bytes = Bytes(file, false, 8 * 1024 * 1024);
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
    auto data = JsonObject::Parse(winrt::to_hstring(bytes));
    Receipt receipt;
    auto stringValue = [](const JsonObject& object, const wchar_t* key) {
        const auto value = object.GetNamedString(key, L"");
        return std::wstring(value.c_str(), value.size());
    };
    receipt.staging = stringValue(data, L"stagingPath");
    receipt.target = stringValue(data, L"targetPath");
    receipt.hardlinks = data.GetNamedNumber(L"version", 0) == 1 &&
                       stringValue(data, L"gameId") == L"finalfantasy7rebirth" &&
                       stringValue(data, L"deploymentMethod") == L"hardlink_activator";
    for (auto row : data.GetNamedArray(L"files")) {
        auto entry = row.GetObject();
        Path fileName(stringValue(entry, L"relPath"));
        Path target(stringValue(entry, L"target"));
        if (fileName.empty() || fileName.has_root_path() || fileName.native().find(L'\0') != std::wstring::npos ||
            target.native().find(L'\0') != std::wstring::npos) throw std::runtime_error("invalid Vortex path");
        receipt.files.push_back({target / fileName, fileName, stringValue(entry, L"source")});
    }
    return receipt;
}

std::string ReadConfig(const fs::path& file) { return Bytes(file, true, 65536); }
bool WriteConfig(const fs::path& file, const std::string& bytes) {
    return bytes.size() <= 65536 && Write(file, bytes);
}

namespace {
Favorites ParseFavorites(const std::string& bytes) {
    Favorites ids;
    if (!bytes.empty()) {
        for (auto value : JsonArray::Parse(winrt::to_hstring(bytes)))
            ids.insert(Text(value.GetString(), 512));
    }
    return ids;
}
}

Favorites ReadFavorites() noexcept {
    try {
        JsonApartment apartment;
        const auto home = ProfileHome(GameBin());
        CheckDataPath(home, false);
        return ParseFavorites(ReadConfig(home / L"favorites.json"));
    } catch (...) {
        Trace("MCM favorites unavailable");
        return {};
    }
}

bool SaveFavorites(const Favorites& before, const Favorites& next) noexcept {
    try {
        JsonApartment apartment;
        const auto home = ProfileHome(GameBin());
        CheckDataPath(home, true);
        const auto path = home / L"favorites.json";
        // Preserve invalid files and changes made since opening the browser.
        if (ParseFavorites(ReadConfig(path)) != before) return false;
        JsonArray values;
        for (const auto& id : next)
            values.Append(JsonValue::CreateStringValue(Text(winrt::hstring(id), 512)));
        return WriteConfig(path, winrt::to_string(values.Stringify()));
    } catch (...) { return false; }
}

static std::vector<unsigned char> BannerBytes(const Path& folder,const std::wstring& name=L"banner.png") {
    const auto bytes=Bytes(folder/name,false,524288);
    constexpr unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,'I','H','D','R'};
    if (bytes.size()<45 || std::memcmp(bytes.data(),png,sizeof png) ||
        bytes[24]!=8 || (bytes[25]!=2 && bytes[25]!=6)) return {};
    auto dimension=[&](int offset) {
        unsigned n=0;
        for (int i=0;i<4;++i) n=n*256+static_cast<unsigned char>(bytes[offset+i]);
        return n;
    };
    auto w=dimension(16),h=dimension(20);
    if ((w==512 && h==160) || (w==1024 && h==320) || (w==h && w>=64 && w<=512))
        return {bytes.begin(),bytes.end()};
    return {};
}

Mod AuthorReview::Inspect(const Path& path, bool metadata) {
    JsonApartment apartment;
    const auto checkIcon=[](const Mod& mod) {
        if (mod.icon.compare(0,7,L"native:")==0 && !NativeIconPath(mod.icon))
            throw std::runtime_error("unknown native icon (see docs/NativeIcons.md)");
    };
    if (metadata) {
        section="archive metadata";
        const auto data=Read(path);
        if (!data.Size()) throw std::runtime_error("empty archive metadata");
        CheckMetadataKeys(data);
        Mod mod;
        ReadMetadata(mod,data);
        checkIcon(mod);
        return mod;
    }
    Document document;
    auto mod=LoadFrom(path,document,this);
    checkIcon(mod);
    if (package) for (const auto& f:mod.fields) if (!f.preview.empty()) {
        section=winrt::to_string(f.preview);
        if (BannerBytes(path.parent_path(),f.preview).empty()) throw std::runtime_error("unsupported preview PNG");
    }
    if (package && mod.banner) {
        section="banner.png";
        if (BannerBytes(path.parent_path()).empty()) throw std::runtime_error("expected 512x160, 1024x320, or square 64-512 RGB or RGBA PNG");
    }
    return mod;
}

bool HasManifest() noexcept {
    try { return HasSources(GameBin()); } catch (...) { return false; }
}

namespace {
thread_local DiscoveryReport lastDiscovery;

// Management-only packages store their switches in the player profile.
// Content-only plugins can be skipped at the same mount boundary as loose
// PAKs. A loader or a client with its own startup protocol is not a skin.
bool ContentArchive(Mod& mod, const Path& descriptor, const Vortex& vortex) {
    if (!mod.readOnly || mod.reunionWardrobe || mod.fields.size()!=1) return false;
    const auto folder = descriptor.parent_path();
    const auto name = descriptor.stem().wstring();
    if (Same(name,L"Dresscode") || Same(name,L"FF7RML") || Same(name,L"GetLeid") ||
        Same(name,L"FF7RModToolsAPI") ||
        Same(name,L"PartyModMenu") || Same(name,L"FF7RModMenu") ||
        fs::exists(folder/L"Binaries") || fs::exists(folder/L"Scripts")) return false;
    try {
        auto info=Read(descriptor);
        if (!info.GetNamedBoolean(L"CanContainContent",false) || info.HasKey(L"Modules") ||
            info.HasKey(L"Plugins")) return false;
        const auto pak=folder/L"Content/Paks/WindowsNoEditor"/(name+L"End-WindowsNoEditor.pak");
        return DescribeArchive(mod,{pak,false,folder.parent_path(),true},vortex);
    } catch (...) { return false; }
}

// Allow reading a deployed pair without granting writes to Vortex files.
bool CompatibleSource(const Mod& mod, const Vortex& vortex) {
    const Path folder(mod.folder);
    if (vortex.Compatible(folder, mod.dataFolder, mod.manifest)) return true;
    if (mod.manager.type != Package::Native || !mod.manager.automaticStartup || mod.manager.first || mod.dataFolder != mod.folder ||
        vortex.Staged(folder) || vortex.Uncertain(folder)) return false;
    const auto* owner = vortex.Identify(folder / mod.manifest);
    return owner && vortex.Identify(NativeBinary(mod)) == owner;
}
}

const DiscoveryReport& CurrentDiscovery() { return lastDiscovery; }
void PublishDiscovery(DiscoveryReport report) { lastDiscovery = std::move(report); }

Registry ScanRoots(DiscoveryReport& report) {
    JsonApartment apartment;
    Registry mods;
    std::map<std::wstring, int> counts;
    const auto bin = GameBin();
    const Vortex vortex(bin);
    if (!Library(bin).empty()) Trace("MCM external library available=1");
    for (const auto& source : Sources(bin)) {
        if (vortex.Staged(source.path)) continue;
        const auto& folder = source.manifest ? source.path.parent_path() : source.path;
        auto skipped = [&] {
            if (!source.manifest && source.archiveRoot.empty()) return;
            auto label = folder.filename().wstring();
            for (auto& c : label) if (c < 32 || c == L'<' || c == L'>' || c == L'$') c = L' ';
            report.skipped.push_back(std::move(label));
        };
        try {
            Document document;
            auto mod = source.manifest ? LoadFrom(source.path, document) : Inventory(source.path);
            if (!source.archiveRoot.empty() && DescribeArchive(mod, source, vortex)) {
                ArchiveMetadata(mod);
                AddManagementFields(mod, JsonObject{});
                Trace("MCM detected archive id=%ls loose=%d", mod.id.c_str(), int(source.loose));
            }
            if (!source.manifest && source.archiveRoot.empty() && ContentArchive(mod,source.path,vortex))
            {
                AddManagementFields(mod, JsonObject{});
                Trace("MCM content mount control id=%ls file=%ls", mod.id.c_str(),source.path.filename().c_str());
            }
            const bool unknown = vortex.Uncertain(folder) || vortex.Uncertain(mod.dataFolder);
            // An approved live Blueprint edits profile values only. Its
            // plugin still belongs to Vortex, including on reset.
            const bool clientSettings=!source.manifest && !mod.readOnly && mod.live &&
                IsBlueprintConfig(mod) && !vortex.Owns(mod.dataFolder) &&
                vortex.VerifiedBlueprintSource(mod.folder);
            const auto* package = unknown ? nullptr : vortex.Identify(source.path);
            if (package && !mod.menuName.empty() && package->name != mod.fileStem &&
                labels::UsefulTitle(package->name))
                mod.menuName = package->name.find(L'_') == std::wstring::npos ?
                    package->name : labels::Words(package->name, false);
            if (clientSettings && !unknown) {
                mod.description=L"Deployed by Vortex. Live settings are saved by reFramework.";
            } else if (!unknown && mod.manager.automatic.loose && package) {
                mod.description=L"Deployed by Vortex. Changes apply on restart without moving files.";
                Trace("MCM Vortex mount control id=%ls file=%ls", mod.id.c_str(),source.path.filename().c_str());
            } else if (unknown || (source.manifest ? !CompatibleSource(mod, vortex) : vortex.Owns(folder))) {
                mod.description = unknown ? L"Cannot verify Vortex deployment. Check the receipt." :
                                            L"Managed by Vortex. Change deployment in Vortex.";
                if (package) {
                    mod.description = package->Description();
                    Trace("MCM Vortex package id=%ls name=%ls", mod.id.c_str(), package->name.c_str());
                }
                mod.readOnly = true;
                mod.manager = {};
                mod.live = mod.restart = false;
                mod.fields = {{L"", L"Managed by", mod.description, Control::Dropdown, {L"Vortex"}}};
                Trace("MCM Vortex ownership id=%ls", mod.id.c_str());
            } else if (source.manifest && mod.folder != mod.dataFolder)
                Trace("MCM external package id=%ls", mod.id.c_str());
            ++counts[mod.id];
            mods.push_back(std::move(mod));
        } catch (const std::exception& error) {
            skipped();
            Trace("MCM skipped %ls (%s)", folder.filename().c_str(), error.what());
        } catch (...) {
            skipped();
            Trace("MCM skipped %ls (invalid manifest or values)", folder.filename().c_str());
        }
    }
    for (const auto& adapter : legacy::Adapters(bin)) {
        try {
            auto mod = Adapted(adapter);
            ++counts[mod.id];
            Trace("MCM adapter id=%ls approved=%d",mod.id.c_str(),mod.fields.front().saved);
            mods.push_back(std::move(mod));
        } catch (...) {
            report.skipped.push_back(adapter.rule.name);
            Trace("MCM adapter unavailable id=%ls",adapter.rule.id.c_str());
        }
    }
    const auto group=InspectReunion(bin);
    if (!group.status.empty()) Trace("Blueprint automatic group status=%ls clients=%zu",group.status.c_str(),group.clients.size());
    if (!group.clients.empty() && !counts.count(L"reframework.party")) {
        try {
            auto mod=ReunionGroup(group);
            for (auto& page : mods) {
                if (!page.readOnly) continue;
                if (page.id==L"@plugin/FF7RML") page.internal=true;
                for (const auto& client : group.clients) {
                    if (page.id!=L"@plugin/"+client.plugin) continue;
                    page.description=L"Starts automatically with reFramework.";
                    page.fields.front().help=page.description;
                }
            }
            ++counts[mod.id];
            mods.push_back(std::move(mod));
        } catch (...) {
            report.skipped.push_back(L"Blueprint Compatibility");
            Trace("Blueprint group profile unavailable");
        }
    }
    GroupLooseCopies(mods, counts);
    // Ignore every conflicting definition. Filesystem order must never pick a winner.
    mods.erase(std::remove_if(mods.begin(), mods.end(), [&](const Mod& mod) {
        if (counts.at(mod.id) == 1) return false;
        if (counts[mod.id] > 1) {
            report.duplicates.push_back(mod.id);
            counts[mod.id] = 0;
        }
        Trace("MCM skipped %ls (duplicate ID %ls)", Path(mod.folder).filename().c_str(), mod.id.c_str());
        return true;
    }), mods.end());
    pages::Add(mods);
    labels::Distinguish(mods);
    std::sort(mods.begin(), mods.end(), [](const Mod& a, const Mod& b) {
        const int order = CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE);
        return order == CSTR_EQUAL ? a.id < b.id : order == CSTR_LESS_THAN;
    });
    for (auto& mod : mods) for (auto& field : mod.fields) field.active = field.saved;
    ActiveArchives(mods, GameBin());
    if (report.legacyFiles) report.legacyFiles = legacy::Inspect(bin, &vortex);
    return mods;
}

Registry DiscoverMods(bool includeLegacy) noexcept {
    try {
        DiscoveryReport report;
        if (includeLegacy) report.legacyFiles.emplace();
        auto mods = ScanPackages(report);
        PublishDiscovery(std::move(report));
        SyncRuntime(mods);
        Describe(mods);
        return mods;
    } catch (...) { lastDiscovery = {}; lastDiscovery.failed = true; Trace("MCM discovery unavailable"); }
    return {};
}

std::vector<unsigned char> ReadBanner(const Mod& mod) noexcept {
    return mod.banner ? ReadArtwork(mod,L"banner.png") : std::vector<unsigned char>{};
}

std::vector<unsigned char> ReadArtwork(const Mod& mod,const std::wstring& file) noexcept {
    try {
        if (mod.readOnly || !ArtworkName(file) || !SafeFolder(GameBin(),mod.folder)) return {};
        return BannerBytes(mod.folder,file);
    } catch (...) {}
    return {};
}

namespace {
// Stage a complete snapshot, including any unknown JSON keys. The editor
// sees the new indices only once a single replace of the configuration file succeeds.
bool Save(Mod& mod, const Field* changed, int index,const std::wstring& scope={}) noexcept {
    try {
        JsonApartment apartment;
        if (mod.readOnly || !SafeFolder(GameBin(), mod.folder)) return false;
        const Path folder(mod.folder);
        const auto file = folder / L"reFramework.json";
        const auto path = std::filesystem::exists(file) ? file : folder / L"settings.json";
        if (path.filename() != mod.manifest) return false;
        Document document;
        auto next = LoadFrom(path, document);
        const Vortex vortex(GameBin());
        if (vortex.Uncertain(folder) || vortex.Uncertain(mod.dataFolder)) return false;
        if (next.valuesPath != mod.valuesPath || next.dataFolder != mod.dataFolder || !vortex.Compatible(folder, mod.dataFolder, mod.manifest)) return false;
        if (next.manager.settingsFunction != mod.manager.settingsFunction ||
            (mod.manager.settingsFunction && (next.manager.actor != mod.manager.actor ||
             next.manager.digest != mod.manager.digest))) return false;
        if (next.id != mod.id || next.fields.size() != mod.fields.size()) return false;
        for (size_t i = 0; i < next.fields.size(); ++i) {
            const auto& previous = mod.fields[i];
            auto& field = next.fields[i];
            if (field.presentation!=previous.presentation || field.decimal!=previous.decimal ||
                field.page!=previous.page || field.parent!=previous.parent || field.required!=previous.required) return false;
            if (field.presentation==Presentation::Text) {
                if (field.choices[field.saved]!=previous.choices[previous.saved] ||
                    field.choices[field.initial]!=previous.choices[previous.initial]) return false;
                field.choices=previous.choices;
                field.saved=previous.saved;
            }
            if (field.id != previous.id || field.type != previous.type ||
                field.choices != previous.choices || field.initial != previous.initial ||
                field.saved != previous.saved || field.apply != previous.apply ||
                !(field.binding == previous.binding)) return false;
            if (field.command != Command::None) continue;
            if (!changed && field.Within(scope)) field.saved = field.initial;
            else if (changed == &previous) field.saved = index;
        }
        if (!document.Store(next, changed, scope)) return false;
        Publish(mod, next);
        return true;
    } catch (...) { return false; }
}
}

static bool WriteManagement(const Mod& after) {
    JsonObject state;
    if (!after.manager.digest.empty())
        state.SetNamedValue(L"sha256", JsonValue::CreateStringValue(after.manager.digest));
    state.SetNamedValue(L"id", JsonValue::CreateStringValue(after.id));
    for (size_t i = after.manager.first; i < after.fields.size(); ++i) {
        const auto& f = after.fields[i];
        if (f.command == Command::Enabled) state.SetNamedValue(f.id, JsonValue::CreateBooleanValue(f.saved != 0));
        if (f.command == Command::Order) state.SetNamedValue(f.id, JsonValue::CreateNumberValue(f.saved));
        if (f.command == Command::Variant) state.SetNamedValue(f.id, JsonValue::CreateStringValue(f.choices[f.saved]));
    }
    auto output = ManagementFile(after, true);
    return WriteConfig(output, winrt::to_string(state.Stringify()));
}

// Only used in a new, unpublished profile with already validated fields.
bool WriteRecoveryState(const Mod& mod) {
    JsonApartment apartment;
    return WriteManagement(mod);
}

bool SaveManagement(const Mod& before, const Mod& after, bool validateOnly) {
    try {
        JsonApartment apartment;
        if (!before.Managed()) return false;
        const auto& archive = before.manager.automatic;
        if (!archive.Present() && !SafeFolder(GameBin(), before.folder)) return false;
        const Path folder(before.folder);
        Document document;
        const Vortex vortex(GameBin());
        Mod current;
        if (!before.manager.reunion.empty()) {
            const auto group=InspectReunion(GameBin());
            if (group.clients!=before.manager.reunion || group.digest!=before.manager.adapterHash) return false;
            current=ReunionGroup(group);
            if (current.folder!=before.folder || (!after.manager.digest.empty() &&
                after.manager.digest!=group.digest)) return false;
        } else if (!before.manager.adapterFile.empty()) {
            if (!RefreshAdapter(before,current)) return false;
            if (after.fields.at(before.manager.first).saved &&
                !after.manager.digest.empty() && after.manager.digest != before.manager.adapterHash) return false;
        } else if (archive.Present()) {
            const Source source{archive.pak, false, archive.root, archive.loose};
            if (source.loose && source.archiveRoot==GameBin().parent_path().parent_path()/L"Mods") {
                const auto plugin=folder.parent_path().parent_path().parent_path();
                const auto descriptor=plugin/(plugin.filename().wstring()+L".uplugin");
                current=Inventory(descriptor);
                if (!ContentArchive(current,descriptor,vortex)) return false;
            } else {
                current = Inventory(source.path);
                if (!DescribeArchive(current, source, vortex)) return false;
                ArchiveMetadata(current);
            }
            if (!archive.copies.empty() && !SameArchive(archive, vortex)) return false;
            if (current.manager.automatic.stamp != archive.stamp || current.folder != before.folder) return false;
            AddManagementFields(current, JsonObject{});
        } else {
            const auto name = before.manifest == embeddedClient ? embeddedClient : L"reFramework.json";
            current = LoadFrom(folder / name, document);
            if (vortex.Uncertain(folder) || vortex.Uncertain(current.dataFolder)) return false;
            if (current.dataFolder != before.dataFolder || !CompatibleSource(current, vortex)) return false;
        }
        if (current.profilePath != before.profilePath) return false;
        if (before.manager.digest != current.manager.digest || before.id != current.id || before.manager.type != current.manager.type ||
            before.manager.first != current.manager.first || before.fields.size() != current.fields.size() ||
            before.manager.contributions != current.manager.contributions ||
            before.manager.actor != current.manager.actor || before.manager.provider != current.manager.provider ||
            before.manager.settingsFunction != current.manager.settingsFunction ||
            before.manager.legacyParty != current.manager.legacyParty || before.manager.events != current.manager.events || before.manager.followWorld != current.manager.followWorld ||
            before.manager.automaticStartup != current.manager.automaticStartup ||
            before.manager.dualBinary != current.manager.dualBinary ||
            before.manager.initializeAsi != current.manager.initializeAsi || before.manager.patches != current.manager.patches ||
            before.manager.phase != current.manager.phase || before.manager.preserveName != current.manager.preserveName ||
            before.manager.hot != current.manager.hot || before.manager.requiresIds != current.manager.requiresIds ||
            before.version != current.version || before.manager.requiredVersions != current.manager.requiredVersions ||
            before.manager.conflicts != current.manager.conflicts) return false;
        for (size_t i = before.manager.first; i < before.fields.size(); ++i) {
            if (current.fields[i].saved != before.fields[i].saved ||
                current.fields[i].choices != before.fields[i].choices ||
                current.fields[i].initial != before.fields[i].initial) return false;
        }
        return validateOnly || WriteManagement(after);
    } catch (...) { return false; }
}

bool Commit(Mod& mod, int row, int index) noexcept {
    if (mod.provider) return row>=0 && pages::Save(mod,row,index,
        [](std::wstring& error){ return PickDirectory(error); });
    if (IsBlueprintConfig(mod)) return CommitBlueprintConfig(mod,row,index);
    return mod.Contains(row) && mod.fields[row].command == Command::None && mod.fields[row].Contains(index) && Save(mod, &mod.fields[row], index);
}

bool RestoreAllDefaults(Mod& mod,const std::wstring& scope) noexcept {
    if (!scope.empty() && (mod.provider || IsBlueprintConfig(mod))) return false;
    if (mod.provider) return pages::Save(mod,-1,0,[](std::wstring&){ return std::wstring{}; });
    if (IsBlueprintConfig(mod)) return ResetBlueprintConfig(mod);
    return (!mod.Managed() || mod.manager.first) && Save(mod, nullptr, 0,scope);
}
}
