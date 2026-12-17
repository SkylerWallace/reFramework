#pragma once
#include "Layouts.h"
#include <string>

namespace settings::mcm {
struct Profiles {
    fs::path home;
    std::wstring current{L"Default"}, next{L"Default"};
    std::string original;
    bool Pending() const { return next != current; }
};

bool HasProfileData(const fs::path& bin) noexcept;
fs::path ProfileHome(const fs::path& bin);
Profiles ActiveProfiles(const fs::path& bin);
Profiles ReadProfiles(const fs::path& bin);
bool StoreProfiles(Profiles& saved);
std::vector<std::wstring> ProfileNames(const Profiles& saved);
fs::path ProfilesFolder(const Profiles& saved, bool create);
fs::path LibraryFile(const Profiles& saved, bool create);
fs::path ValuesFile(const fs::path& bin, const std::wstring& id, bool create, bool blueprint = false);
fs::path ArchiveStateFile(const fs::path& bin, const fs::path& root, const std::wstring& id, bool create);
fs::path AdapterStateFile(const fs::path& bin, const fs::path& file, const std::wstring& id, bool create);
std::wstring PathKey(const fs::path& path);
fs::path StateFile(const fs::path& bin, const fs::path& folder, const std::wstring& id, bool create, bool native = false);
fs::path ReadPath(const fs::path& target, const fs::path& legacy);

// Only the thread validating a proposed loadout should see its state.
class ProfilePreview {
    const Profiles* prior;
public:
    explicit ProfilePreview(const Profiles& target);
    ~ProfilePreview();
    ProfilePreview(const ProfilePreview&) = delete;
    ProfilePreview& operator=(const ProfilePreview&) = delete;
};
}
