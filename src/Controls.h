#pragma once
#include <string>
#include <set>
#include "../sdk/Archives.h"
#include "../sdk/SettingsPage.h"
#include <vector>
#include "BlueprintEvents.h"
#include "ReunionClients.h"

namespace settings::mcm {
// Bound registration work independently of the native viewport size.
inline constexpr unsigned maxSettings = 128;
enum class Control { Toggle, Slider, Dropdown };

enum class Presentation { Native, Checkbox, Switch, Radio, Number, Text, Search, Button };

enum class Apply { Stored, Live, Restart };
struct Binding {
    std::wstring file, section, key;
    bool ini{}, explicitFile{};
    bool operator==(const Binding& b) const {
        return file == b.file && section == b.section && key == b.key && ini == b.ini && explicitFile == b.explicitFile;
    }
};

enum class Command { None, Enabled, Order, Variant, Library };
struct Field {
    std::wstring id, label, help;
    Control type{};
    // The UI works exclusively in indices. A slider's displayed numbers
    // and a dropdown's persisted names are independent of those indices.
    std::vector<std::wstring> choices;
    int initial{}, saved{};
    Apply apply{};
    Binding binding{};
    int active{};
    Command command{};
    int directory{-1};
    // A saved enable request cannot take effect until its blockers are fixed.
    bool blocked{};
    bool action{};
    uint32_t immediateMask{};
    Presentation presentation{};
    bool decimal{};
    std::wstring group, preview, page;
    bool Within(const std::wstring& scope) const {
        return scope.empty() || page==scope || page.compare(0,scope.size()+1,scope+L"/")==0;
    }
    int parent{-1}, required{};
    bool confirmNondefault{};
    std::vector<std::wstring> choiceIcons;
    std::wstring labelIcon;
    bool dividerBefore{};
    // Free text keeps only default, saved, effective, and at most one draft.
    int Stage(const std::wstring& value) {
        if (presentation != Presentation::Text || value.size()>24 ||
            (!value.empty() && (value.front()==L'$' || (binding.ini &&
                (value.front()==L' ' || value.back()==L' ' || value.find_first_of(L";#")!=value.npos))))) return -1;
        for (auto c:value) if (c<32 || c==L'<' || (c>=0xd800 && c<=0xdfff)) return -1;
        int spare=-1;
        for (int i=0; Contains(i); ++i) {
            if (choices[i]==value) return i;
            if (i!=initial && i!=saved && i!=active) spare=i;
        }
        if (spare>=0) { choices[spare]=value; return spare; }
        choices.push_back(value);
        return int(choices.size())-1;
    }
    // Compare decimal spellings exactly, without locale or floating-point rounding.
    int NumberIndex(std::wstring value) const {
        if (type!=Control::Slider || command!=Command::None || value.empty()) return -1;
        const auto first=(value.front()==L'-' || value.front()==L'+') ? 1u : 0u;
        auto dot=value.find(L'.');
        if (value.find_first_not_of(L"0123456789.",first)!=value.npos ||
            (dot!=value.npos && value.find(L'.',dot+1)!=value.npos) ||
            value.size()==first+(dot!=value.npos)) return -1;
        const bool negative=value.front()==L'-';
        value.erase(0,first);
        if (dot!=value.npos) {
            while (value.back()==L'0') value.pop_back();
            if (value.back()==L'.') value.pop_back();
        }
        value.erase(0,value.find_first_not_of(L'0'));
        if (value.empty() || value.front()==L'.') value.insert(0,1,L'0');
        if (negative && value!=L"0") value.insert(0,1,L'-');
        for (size_t i=0;i<choices.size();++i) if (choices[i]==value) return int(i);
        return -1;
    }
    // Numeric values use the parser's canonical dot-decimal spelling.
    double Numeric(int index) const {
        const auto& value=choices[index];
        const auto point=value.find(L'.');
        if (point==value.npos) return std::stoi(value);
        double fraction=0;
        for (size_t i=value.size()-1;i>point;--i) fraction=(fraction+value[i]-L'0')/10;
        return std::stoi(value)+(value.front()==L'-' ? -fraction : fraction);
    }
    bool Immediate(int choice) const {
        return choice>=0 && choice<32 && (immediateMask & (1u<<choice));
    }
    bool Pending() const { return !blocked && apply == Apply::Restart && saved != active; }

    bool Contains(int index) const {
        if (command == Command::Order) return index >= 0 && index <= 100000;
        return index >= 0 && index < static_cast<int>(choices.size());
    }
};

enum class Package { External, Native, Archive, Blueprint };
struct ArchivePatch {
    std::wstring id, folder;
    std::vector<std::wstring> requiresIds, supersedes;
    std::vector<std::pair<std::wstring, std::wstring>> versions;
    bool operator==(const ArchivePatch& p) const {
        return id == p.id && folder == p.folder && requiresIds == p.requiresIds &&
               supersedes == p.supersedes && versions == p.versions;
    }
};

struct Contribution {
    std::wstring id, kind, label, reference;
    bool operator==(const Contribution& other) const {
        return id == other.id && kind == other.kind && label == other.label && reference == other.reference;
    }
};

// Manifest-free sets keep a precise source, never a wildcard over the parent.
struct ArchiveSet {
    std::wstring root, pak, stamp;
    bool loose{};
    std::vector<std::pair<std::wstring,std::wstring>> copies; // PAK path and inspected stamp
    bool Present() const { return !pak.empty(); }
};

struct Management {
    ArchiveSet automatic;
    Package type{};
    bool hot{};
    uint32_t phase = RF_GAME_READY;
    bool preserveName{}, initializeAsi{};
    bool automaticStartup{};
    std::wstring dualBinary;
    std::wstring adapterFile, adapterHash; // Manifest-free module or Blueprint group
    blueprint::Clients reunion;
    std::vector<ArchivePatch> patches;
    std::vector<Contribution> contributions;
    std::vector<std::wstring> requiresIds, conflicts;
    std::vector<std::pair<std::wstring, std::wstring>> requiredVersions;
    std::wstring status, digest, actor, provider;
    std::wstring startupIssue; // Session only. Never persisted as a loadout choice.
    blueprint::Events events;
    bool followWorld{}, legacyParty{}, settingsFunction{};
    bool StartupPlugin() const { return type==Package::Native || type==Package::Blueprint; }
    size_t first{};
};

struct Mod {
    std::wstring folder, id, name, description, version, author, icon;
    uintptr_t thumbnail{}; // Weak texture, revalidated at render time.
    std::string textureName;
    bool banner{}, readOnly{}, live{}, restart{};
    std::wstring manifest, dataFolder;
    std::vector<Field> fields;
    Management manager;
    bool framework{}, libraryPending{};
    std::wstring valuesPath, profilePath;
    const RF_SettingsPage* provider{};
    // Purely presentational. Keep IDs, filenames, and SDK metadata stable.
    std::wstring fileStem, menuName;
    // Indices belong only to the current editor snapshot.
    int menuPage{-1};
    bool attachedPage{};
    bool reunionWardrobe{}; // Recognized read-only Dresscode client.
    bool internal{}; // Verified runtime services stay out of player-facing lists.
    const std::wstring& DisplayName() const { return menuName.empty() ? name : menuName; }
    bool Managed() const { return manager.type != Package::External; }
    bool FailedStartup() const {
        if (!manager.StartupPlugin() || manager.startupIssue.empty()) return false;
        const auto& enabled = fields[manager.first];
        return enabled.saved && !enabled.active;
    }
    bool Contains(int index) const {
        return index >= 0 && index < static_cast<int>(fields.size());
    }
};

struct Edit {
    int row{-1}, draft{};
    bool Active() const { return row >= 0; }
    void Begin(int index, const Field& field) { row = index; draft = field.saved; }
    void Cancel() { row = -1; }
    bool Move(const Field& field, int direction) {
        if (!Active() || (direction != 1 && direction != -1) ||
            !field.Contains(draft + direction)) return false;
        draft += direction;
        return true;
    }
};

// Only data crosses this boundary. Discover once on the menu thread and
// keep the ordered snapshot stable while native callbacks reference it.
using Registry = std::vector<Mod>;
inline bool PendingRestart(const Registry& mods) {
    for (const auto& mod : mods) {
        if (mod.provider && mod.provider->version==RF_SETTINGS_PAGE_V2) {
            const auto tree=reinterpret_cast<const RF_SettingsPageV2*>(mod.provider);
            if (tree->pending && tree->pending()) return true;
        }
        if (mod.libraryPending) return true;
        for (const auto& field : mod.fields) if (field.Pending()) return true;
    }
    return false;
}
// A browser preference shared by the loadouts of one installation.
using Favorites = std::set<std::wstring>;
Favorites ReadFavorites() noexcept;
bool SaveFavorites(const Favorites& before, const Favorites& next) noexcept;
bool HasManifest() noexcept;
std::vector<unsigned char> ReadBanner(const Mod& mod) noexcept;
std::vector<unsigned char> ReadArtwork(const Mod& mod,const std::wstring& file) noexcept;
Registry DiscoverMods(bool includeLegacy = false) noexcept;
Registry FieldMods();
// Preserve process-effective values across Options visits.
void SyncRuntime(Registry& mods);
void Publish(Mod& mod, const Mod& next) noexcept;
bool RestoreAllDefaults(Mod& mod,const std::wstring& scope = {}) noexcept;
bool Commit(Mod& mod, int row, int index) noexcept;
}
