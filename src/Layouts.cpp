#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Libraries.h"
#include "AutoArchives.h"
#include <cwchar>
#include <stdexcept>
#include <fstream>

namespace settings::mcm {
namespace {
bool Is(const fs::path& path, bool directory) {
    const auto flags = GetFileAttributesW(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(flags & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

// Only derive the shared End roots from an actual End/Binaries/Win64 layout.
fs::path End(const fs::path& bin) {
    const auto root = bin.parent_path().parent_path();
    if (_wcsicmp(bin.filename().c_str(), L"Win64") ||
        _wcsicmp(bin.parent_path().filename().c_str(), L"Binaries") ||
        _wcsicmp(root.filename().c_str(), L"End") || !Is(root, true)) return {};
    return root;
}

bool Dedicated(const fs::path& root) {
    return Is(root.parent_path(), true) && Is(root, true);
}
}

fs::path GameBin() {
    wchar_t file[MAX_PATH]{};
    auto length = GetModuleFileNameW(nullptr, file, MAX_PATH);
    if (!length || length >= MAX_PATH) throw std::runtime_error("game directory");
    return fs::path(file).parent_path();
}

namespace {
bool Inside(fs::path path, const fs::path& parent) {
    if (parent.empty()) return false;
    for (; !path.empty(); path = path.parent_path()) {
        if (!_wcsicmp(path.c_str(), parent.c_str())) return true;
        if (path == path.root_path()) break;
    }
    return false;
}

// No redirection through parent components. Only local drive paths are
// supported. Treat an invalid pointer as an unavailable library.
enum class Tree { Existing, AllowMissing, Create };
bool PlainTree(const fs::path& root, Tree mode = Tree::Existing) {
    if (!root.is_absolute() || root.root_name().wstring().size() != 2 ||
        root == root.root_path() || GetDriveTypeW(root.root_path().c_str()) == DRIVE_REMOTE)
        return false;
    auto part = root.root_path();
    bool missing = false;
    for (auto& name : root.relative_path()) {
        auto s = name.wstring();
        if (s.empty() || s.back() == L'.' || s.back() == L' ' || s.find(L':') != s.npos) return false;
        part /= name;
        if (missing || Is(part, true)) continue;
        if (mode == Tree::Existing || GetFileAttributesW(part.c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        if (mode == Tree::AllowMissing) missing = true;
        else {
            fs::create_directory(part);
            if (!Is(part, true)) return false;
        }
    }
    return true;
}

bool DataDirectory(const fs::path& path, bool create) {
    if (Is(path, true)) return true;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND)
        throw std::runtime_error("unsafe settings directory");
    if (!create) return false;
    fs::create_directory(path);
    if (!Is(path, true)) throw std::runtime_error("unsafe settings directory");
    return true;
}
}

// Read paths may end in missing folders. Validate every existing ancestor.
void CheckDataPath(const fs::path& path, bool create) {
    if (!PlainTree(path, create ? Tree::Create : Tree::AllowMissing))
        throw std::runtime_error("unsafe data folder");
}

bool Overlap(const fs::path& a, const fs::path& b) {
    return Inside(a, b) || Inside(b, a);
}

bool PrepareLibrary(const fs::path& bin, const fs::path& root, bool create) {
    const auto end = End(bin);
    if (!PlainTree(root) || Overlap(root, end.empty() ? bin : end.parent_path())) return false;
    if (!Is(root / L"Mods", true)) {
        if (!create || !fs::is_empty(root)) return false;
        DataDirectory(root / L"Mods", true);
    }
    DataDirectory(root / L"Settings", create);
    return true;
}

bool Available(const fs::path& bin, const fs::path& root) {
    try { return PrepareLibrary(bin, root, false); } catch (...) { return false; }
}

fs::path Library(const fs::path& bin) {
    auto roots = ActiveLibraries(bin);
    return roots.empty() ? fs::path{} : roots.front();
}

bool DedicatedPackage(const fs::path& bin, const fs::path& folder) {
    if (!Is(folder, true)) return false;
    auto root = folder.parent_path();
    if (root == bin / L"reFramework/Mods") return Dedicated(root);
    for (const auto& dir : ActiveLibraries(bin)) if (root == dir / L"Mods") return true;
    return false;
}

// Read only a named data resource. Never execute a DLL during discovery.
// A sidecar, including an invalid one, takes precedence over embedded metadata.
std::string EmbeddedManifest(const fs::path& binary) {
    const auto folder = binary.parent_path();
    if (binary.filename() != embeddedClient || !Is(folder,true) || !Is(binary,false)) return {};
    for (auto name : {L"reFramework.json", L"settings.json"}) {
        if (GetFileAttributesW((folder/name).c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetLastError() != ERROR_FILE_NOT_FOUND) return {};
    }
    struct Mapping {
        HMODULE module;
        ~Mapping() { if (module) FreeLibrary(module); }
    } file{LoadLibraryExW(binary.c_str(),nullptr,LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)};
    if (!file.module) return {};
    auto resource = FindResourceW(file.module,L"REFRAMEWORK_MANIFEST",MAKEINTRESOURCEW(10));
    if (!resource) return {};
    const auto size = SizeofResource(file.module,resource);
    if (!size || size>65536) return {};
    auto data = LoadResource(file.module,resource);
    auto bytes = data ? static_cast<const char*>(LockResource(data)) : nullptr;
    return bytes ? std::string(bytes,size) : std::string{};
}

// Only explicit native manifests may use the shared Unreal Mods root.
// Never extend implicit DLL discovery or archive deployment to this tree.
bool NativeEndPackage(const fs::path& bin, const fs::path& folder) {
    const auto end = End(bin);
    if (end.empty() || folder.parent_path() != end / L"Mods" ||
        !Is(folder.parent_path(), true) || !Is(folder, true) ||
        (!Is(folder / L"reFramework.json", false) && EmbeddedManifest(folder/embeddedClient).empty())) return false;
    for (const auto& entry : fs::directory_iterator(folder))
        if (!_wcsicmp(entry.path().extension().c_str(), L".uplugin")) return false;
    return true;
}

// External packages are immutable. State follows the normalized ID across
// folder renames, updates, and reinstalls. Never inherit packaged enablement.
fs::path DataFolder(const fs::path& bin, const fs::path& folder, const std::wstring& id, bool create) {
    if (!SafeFolder(bin, folder)) throw std::runtime_error("untrusted package directory");
    const auto library = folder.parent_path().parent_path();
    if (library == bin / L"reFramework" || library == End(bin)) return folder;
    if (!DedicatedPackage(bin, folder)) throw std::runtime_error("inactive library");
    if (id.empty() || id.back() == L'.' ||
        id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._-") != id.npos)
        throw std::runtime_error("invalid settings ID");
    auto settings = library / L"Settings";
    auto profile = settings / (L"mod-" + id);
    if (DataDirectory(settings, create)) DataDirectory(profile, create);
    return profile;
}

bool SafeFolder(const fs::path& bin, const fs::path& folder) {
    if (!Is(folder, true)) return false;
    const auto root = folder.parent_path();
    if (DedicatedPackage(bin, folder)) return true;
    const auto end = End(bin);
    return !end.empty() && root == end / L"Mods" && Is(root, true);
}

// Called during registration. Do not parse documents or activate WinRT here.
bool HasSources(const fs::path& bin) {
    const auto end = End(bin);
    if (!end.empty() && (Is(end / L"Mods", true) || Is(end / L"Content/Paks/~mods", true))) return true;
    const auto root = bin / L"reFramework" / L"Mods";
    // Pre-registration runs under loader lock. Defer pointer parsing and
    // external directory reads until game-thread discovery.
    if (Is(bin / L"reFramework.library.txt", false)) return true;
    if (HasProfileData(bin) || Is(bin / L"reFramework/Compatibility",true)) return true;
    if (!Dedicated(root)) return false;
    for (const auto& item : fs::directory_iterator(root)) {
        if (Is(item.path(), true)) {
            if (Is(item.path() / L"reFramework.json", false) || Is(item.path() / L"settings.json", false) ||
                Is(item.path() / embeddedClient, false))
                return true;
            for (const auto& child : fs::directory_iterator(item.path()))
                if (!_wcsicmp(child.path().extension().c_str(), L".pak") && Is(child.path(), false)) return true;
        }
        if (!_wcsicmp(item.path().extension().c_str(), L".pak") && Is(item.path(), false)) return true;
    }
    return false;
}

std::vector<Source> Sources(const fs::path& bin) {
    std::vector<Source> found;
    auto scan = [&](const fs::path& root, bool plugins) {
        std::error_code ec;
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            const auto folder = it->path();
            if (!Is(folder, true)) continue;
            const auto manifest = folder / L"reFramework.json";
            if (Is(manifest, false)) found.push_back({manifest, true});
            else if (!plugins && Is(folder / L"settings.json", false))
                found.push_back({folder / L"settings.json", true});
            else if (!EmbeddedManifest(folder/embeddedClient).empty())
                found.push_back({folder/embeddedClient, true});
            else if (plugins) {
                const auto plugin = folder / (folder.filename().wstring() + L".uplugin");
                if (Is(plugin, false)) found.push_back({plugin, false});
            }
        }
    };
    const auto root = bin / L"reFramework" / L"Mods";
    auto library = [&](const fs::path& mods) {
        scan(mods, false);
        FindArchives(mods, false, found);
    };
    if (Dedicated(root)) library(root);
    for (const auto& dir : ActiveLibraries(bin)) library(dir / L"Mods");
    const auto end = End(bin);
    if (end.empty()) return found;
    if (Is(end / L"Mods", true)) scan(end / L"Mods", true);
    const auto loose = end / L"Content/Paks/~mods";
    if (!Is(end / L"Content", true) || !Is(loose.parent_path(), true) || !Is(loose, true)) return found;
    FindArchives(loose, true, found);
    return found;
}
}
