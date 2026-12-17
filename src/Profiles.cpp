#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Profiles.h"
#include "Libraries.h"
#include "../tools/Cooked.h"
#include <algorithm>
#include <stdexcept>

namespace settings::mcm {
namespace {
thread_local const Profiles* preview{};

void Require(bool ok) {
    if (!ok) throw std::runtime_error("invalid profile storage");
}

bool Regular(const fs::path& path) {
    auto attr = GetFileAttributesW(path.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES) {
        Require(!(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)));
        return true;
    }
    auto error = GetLastError();
    Require(error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND);
    return false;
}

fs::path DataRoot(const fs::path& bin) {
    if (Regular(bin / L"reFramework.portable")) return bin / L"reFramework/Data";
    std::wstring local(GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0), L'\0');
    auto count = GetEnvironmentVariableW(L"LOCALAPPDATA", local.data(), DWORD(std::size(local)));
    Require(count && count < std::size(local));
    local.resize(count);
    fs::path path(local);
    Require(path.is_absolute() && path.lexically_normal() == path);
    return path / L"reFramework/FF7Rebirth";
}

// A different game copy or external library must never inherit a DLL approval.
std::wstring Scope(const fs::path& path) {
    auto name = path.lexically_normal().wstring();
    CharLowerBuffW(name.data(), DWORD(name.size()));
    const auto bytes = fs::path(name).u8string();
    auto hash = cooked::ChunkHash(cooked::Bytes(bytes.begin(), bytes.end()));
    std::wstring result;
    constexpr wchar_t digits[] = L"0123456789abcdef";
    for (size_t i = 0; i < 12; ++i) {
        result += digits[hash.at(i) >> 4];
        result += digits[hash.at(i) & 15];
    }
    return result;
}

fs::path Home(const fs::path& bin) {
    auto root = DataRoot(bin);
    if (root == bin / L"reFramework/Data") return root;
    return root / L"Installations" / Scope(bin);
}

bool ValidName(const std::wstring& name) {
    if (name.empty() || name.size() > 24 || name.front() == L' ' || name.back() == L' ' ||
        name.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-") != name.npos)
        return false;
    auto upper = name;
    CharUpperBuffW(upper.data(), DWORD(upper.size()));
    if (upper == L"CON" || upper == L"NUL" || upper == L"PRN" || upper == L"AUX") return false;
    return !(upper.size() == 4 && (upper.substr(0,3) == L"COM" || upper.substr(0,3) == L"LPT") &&
             upper.back() >= L'0' && upper.back() <= L'9');
}

fs::path File(fs::path folder, const wchar_t* name, bool create) {
    CheckDataPath(folder, create);
    return folder / name;
}

fs::path Profile(const Profiles& book) {
    Require(ValidName(book.current));
    return book.home / L"Profiles" / book.current;
}

}

// Registration only checks for a directory. Do not parse files under loader lock.
bool HasProfileData(const fs::path& bin) noexcept {
    try {
        auto flags = GetFileAttributesW((Home(bin) / L"Profiles").c_str());
        return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
               !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
    } catch (...) { return false; }
}

fs::path ProfileHome(const fs::path& bin) { return Home(bin); }

Profiles ActiveProfiles(const fs::path& bin) {
    return preview ? *preview : ReadProfiles(bin);
}

ProfilePreview::ProfilePreview(const Profiles& target) : prior(preview) { preview = &target; }
ProfilePreview::~ProfilePreview() { preview = prior; }

fs::path ReadPath(const fs::path& target, const fs::path& legacy) {
    return Regular(target) ? target : legacy;
}

Profiles ReadProfiles(const fs::path& bin) {
    Profiles book;
    book.home = Home(bin);
    book.original = ReadConfig(File(book.home, L"profile.txt", false));
    if (!book.original.empty()) {
        const auto& data = book.original;
        auto split = data.find('\n');
        Require(split != data.npos);
        book.current.assign(data.begin(), data.begin() + split);
        book.next.assign(data.begin() + split + 1, data.end());
        Require(ValidName(book.current) && ValidName(book.next));
        Require(fs::is_directory(Profile(book)));
        CheckDataPath(Profile(book), false);
    }
    return book;
}

bool StoreProfiles(Profiles& book) {
    Require(ValidName(book.current) && ValidName(book.next));
    auto file = File(book.home, L"profile.txt", true);
    if (ReadConfig(file) != book.original) return false;
    CheckDataPath(Profile(book), true);
    auto text = fs::path(book.current).u8string() + "\n" + fs::path(book.next).u8string();
    if (!WriteConfig(file, text)) return false;
    book.original = std::move(text);
    return true;
}

fs::path ProfilesFolder(const Profiles& book, bool create) {
    auto root = book.home / L"Profiles";
    // Shell parsing requires native separators, even if Win32 file I/O accepts both.
    root.make_preferred();
    CheckDataPath(root, create);
    return root;
}

std::vector<std::wstring> ProfileNames(const Profiles& book) {
    std::vector<std::wstring> names{L"Default", L"Testing"};
    auto root = ProfilesFolder(book, false);
    if (fs::exists(root)) for (const auto& dir : fs::directory_iterator(root)) {
        auto name = dir.path().filename().wstring();
        auto attr = GetFileAttributesW(dir.path().c_str());
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT) || !ValidName(name)) continue;
        if (std::none_of(names.begin(), names.end(), [&](auto& n) { return !_wcsicmp(n.c_str(), name.c_str()); }))
            names.push_back(name);
    }
    std::sort(names.begin() + 2, names.end());
    return names;
}

fs::path LibraryFile(const Profiles& book, bool create) {
    return File(Profile(book), L"reFramework.library.txt", create);
}

fs::path ValuesFile(const fs::path& bin, const std::wstring& id, bool create, bool blueprint) {
    Require(!id.empty() && id.back() != L'.' && id.back() != L' ' &&
            id.find_first_of(L"/\\:") == id.npos);
    const auto folder = fs::path(L"Settings") / ((blueprint ? L"bp-" : L"mod-") + id);
    const auto name = blueprint ? L"reFramework.values" : L"values.json";
    auto local = File(Profile(ActiveProfiles(bin)) / folder, name, false);
    if (Regular(local)) return local;
    return File(DataRoot(bin) / folder, name, create);
}

std::wstring PathKey(const fs::path& path) { return Scope(path); }

fs::path AdapterStateFile(const fs::path& bin, const fs::path& file, const std::wstring& id, bool create) {
    Require(!id.empty() && id.back() != L'.' && id.size() <= 64 &&
            id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") == id.npos);
    return File(Profile(ActiveProfiles(bin)) / L"Adapters" / Scope(file) / id, L"reFramework.state.json", create);
}

fs::path ArchiveStateFile(const fs::path& bin, const fs::path& root, const std::wstring& id, bool create) {
    Require(!id.empty() && id.back() != L'.' && id.size() <= 64 &&
            id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") == id.npos);
    const auto origin = root == bin / L"reFramework/Mods" ? L"Local" :
        root == bin.parent_path().parent_path() / L"Content/Paks/~mods" ? L"Loose" : Scope(root);
    return File(Profile(ActiveProfiles(bin)) / origin / (L"archive-" + id), L"reFramework.state.json", create);
}

fs::path StateFile(const fs::path& bin, const fs::path& folder, const std::wstring& id, bool create, bool native) {
    auto book = ActiveProfiles(bin);
    auto root = folder.parent_path().parent_path();
    // Moving an installed DLL between the two game folders keeps its
    // original Off switch and order. Blueprint and library scopes stay separate.
    const bool inEnd = root == bin.parent_path().parent_path();
    auto origin = root == bin / L"reFramework" || (native && inEnd) ? L"Local" :
        inEnd ? L"End" : Scope(root);
    Require(!id.empty() && id.back() != L'.' &&
            id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") == id.npos);
    auto path = File(Profile(book) / origin / (L"mod-" + id), L"reFramework.state.json", create);
    if (!create && book.current == L"Default" && !Regular(path))
        return DataFolder(bin, folder, id, false) / L"reFramework.state.json";
    return path;
}
}
