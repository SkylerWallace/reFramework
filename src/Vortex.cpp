#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Vortex.h"
#include "Libraries.h"
#include "Settings.h"
#include <algorithm>
#include <cwctype>
#include <stdexcept>

namespace settings::mcm {
namespace {
std::wstring Key(fs::path path) {
    path.make_preferred();
    auto key = path.wstring();
    for (auto& c : key) c = wchar_t(towlower(c));
    return key;
}

bool Under(const std::wstring& path, const std::wstring& folder) {
    return path == folder || (path.size() > folder.size() && path[folder.size()] == L'\\' &&
                              !path.compare(0, folder.size(), folder));
}

// Metadata is display-only. Compare link names reported by Windows for the
// discovered file. Never open the receipt's staging path, even to stat it.
bool LinkedTo(const fs::path& file, const std::wstring& expected) {
    if (expected.empty() || file.root_name().wstring().size() != 2) return false;
    auto flags = GetFileAttributesW(file.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES || (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        return false;
    std::vector<wchar_t> buffer(32768);
    DWORD length = DWORD(buffer.size());
    auto search = FindFirstFileNameW(file.c_str(), 0, &length, buffer.data());
    if (search == INVALID_HANDLE_VALUE) return false;
    bool matched = false;
    for (unsigned i = 0; i < 128; ++i) {
        if (CompareStringOrdinal(buffer.data(), -1, expected.c_str(), -1, TRUE) == CSTR_EQUAL) {
            matched = true;
            break;
        }
        length = DWORD(buffer.size());
        if (!FindNextFileNameW(search, &length, buffer.data())) break;
    }
    FindClose(search);
    return matched;
}

bool SafePart(const std::wstring& part) {
    return !part.empty() && part.size() <= 255 && part.back() != L'.' && part.back() != L' ' &&
           part.find_first_of(L"<>:\"/\\|?*$") == part.npos &&
           std::none_of(part.begin(), part.end(), [](wchar_t c) {
               return c < 32 || (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069);
           });
}

bool SafeParts(const fs::path& path) {
    for (const auto& part : path.relative_path()) if (!SafePart(part.wstring())) return false;
    return true;
}

bool Digits(const std::wstring& text) {
    return !text.empty() && text.find_first_not_of(L"0123456789") == text.npos;
}

bool Version(const std::wstring& text) {
    return !text.empty() && text.size() <= 24 && text.front() != L'.' && text.back() != L'.' &&
           text.find(L"..") == text.npos && text.find_first_not_of(L"0123456789.") == text.npos;
}

std::wstring Pop(std::wstring& name, wchar_t separator) {
    auto split = name.rfind(separator);
    if (split == name.npos) return {};
    auto value = name.substr(split + 1);
    name.resize(split);
    return value;
}

// Recognize the two observed Nexus download suffixes. Preserve unfamiliar
// source names verbatim. These hints never select a rule or a persistent ID.
VortexPackage DescribeSource(const std::wstring& source) {
    VortexPackage package{source};
    auto name = source;
    auto token = Pop(name, L' ');
    auto date = Pop(name, L' ');
    auto mask = date;
    for (auto& c : mask) if (c >= L'0' && c <= L'9') c = L'#';
    std::wstring id, version;
    if (mask == L"####-##-##T##-##Z" && token.size() == 9 &&
        token.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") == token.npos) {
        version = Pop(name, L' ');
        id = Pop(name, L' ');
        auto prefix = name;
        if (Pop(prefix, L' ') == version) name = prefix;
    } else {
        name = source;
        auto timestamp = Pop(name, L'-');
        if (timestamp.size() != 10 || !Digits(timestamp) || timestamp.front() != L'1') return package;
        // name-modId-major-minor[-patch]-timestamp
        std::vector<std::wstring> numbers;
        while (numbers.size() < 6) {
            auto prefix = name;
            auto value = Pop(prefix, L'-');
            if (!Digits(value)) break;
            numbers.push_back(value);
            name.swap(prefix);
        }
        if (numbers.size() < 3 || numbers.size() > 5) return package;
        id = numbers.back();
        numbers.pop_back();
        while (!numbers.empty()) {
            if (!version.empty()) version += L'.';
            version += numbers.back();
            numbers.pop_back();
        }
    }
    if (name.empty() || !Digits(id) || id.size() > 9 || id.front() == L'0' || !Version(version)) return package;
    package.name = name;
    package.nexus = id;
    package.version = version;
    return package;
}
}

std::wstring VortexPackage::Description() const {
    auto title = name;
    if (title.size() > 65) {
        title.resize(62);
        if (title.back() >= 0xd800 && title.back() <= 0xdbff) title.pop_back();
        title += L"...";
    }
    auto label = L"Managed by Vortex. " + title;
    if (!nexus.empty()) label += L" (inferred v" + version + L", Nexus #" + nexus + L")";
    return label;
}

void Vortex::Index(const fs::path& root, const Receipt& receipt, const ReceiptFile& row) {
    const auto key = Key(root / row.file);
    auto [it, first] = claims.try_emplace(key);
    if (!first) {
        it->second = {}; // overlapping receipts cannot establish a unique owner
        return;
    }
    if (root.root_name().wstring().size() != 2 || !receipt.hardlinks ||
        !receipt.target.is_absolute() || Key(receipt.target) != Key(root) ||
        !receipt.staging.is_absolute() || Key(receipt.staging.root_name()) != Key(root.root_name()) ||
        !SafeParts(receipt.staging) || !SafePart(row.source) || !SafeParts(row.file) ||
        row.relative.has_root_path() || row.relative.empty()) return;
    auto folder = receipt.staging / row.source;
    auto link = folder / row.relative;
    if (Key(link) == key) return;
    auto package = Key(folder);
    if (!packages.count(package)) packages.emplace(package, DescribeSource(row.source));
    it->second = {link.make_preferred().wstring().substr(2), package};
}

const VortexPackage* Vortex::Identify(const fs::path& file) const {
    auto it = claims.find(Key(file));
    if (it == claims.end() || it->second.link.empty() || Uncertain(file)) return nullptr;
    auto& claim = it->second;
    if (!claim.verified.has_value()) claim.verified = LinkedTo(file, claim.link);
    return *claim.verified ? &packages.at(claim.package) : nullptr;
}

Vortex::Vortex(const fs::path& bin) {
    Scan(bin);
    Scan(bin / L"reFramework");
    Scan(bin / L"reFramework/Mods");
    for (const auto& library : ActiveLibraries(bin)) {
        Scan(library);
        Scan(library / L"Mods");
        Scan(library / L"Settings");
    }
    const auto end = bin.parent_path().parent_path();
    if (Key(end.filename()) != L"end" || Key(bin.parent_path().filename()) != L"binaries") return;
    Scan(end.parent_path());
    Scan(end);
    for (auto sub : {L"Mods", L"Content", L"Content/Paks", L"Content/Paks/~mods", L"Content/Paks/LogicMods"})
        Scan(end / sub);
}

void Vortex::Scan(const fs::path& root) {
    for (auto p = root; p.has_relative_path(); p = p.parent_path()) {
        auto flags = GetFileAttributesW(p.c_str());
        if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT)) return;
    }
    try {
        for (auto& item : fs::directory_iterator(root)) {
            auto name = Key(item.path().filename());
            if (name.find(L"vortex.deployment.") != 0 || Key(item.path().extension()) != L".json") continue;
            auto receipt = ReadReceipt(item.path());
            if (!receipt.staging.empty()) staging.insert(Key(receipt.staging.lexically_normal()));
            for (const auto& row : receipt.files) {
                const auto& file = row.file;
                if (file.empty() || file.has_root_path()) throw std::runtime_error("invalid Vortex path");
                for (auto& part : file)
                    if (part == L".." || part == L".") throw std::runtime_error("invalid Vortex component");
                Index(root, receipt, row);
                auto ext = Key(file.extension());
                if (ext == L".pak" || ext == L".utoc" || ext == L".ucas")
                    archives.emplace(Key(file.stem()), Key(root / file));
            }
        }
    } catch (...) {
        complete = false;
        unknown.insert(Key(root));
        Trace("MCM incomplete Vortex deployment data in %ls", root.filename().c_str());
    }
}

bool Vortex::Staged(const fs::path& path) const {
    auto key = Key(path);
    for (const auto& root : staging) if (Under(key, root)) return true;
    return false;
}

// Vortex can supply a manifest to a dedicated external Mods folder.
// reFramework may write only to the player's separate Settings tree.
bool Vortex::Compatible(const fs::path& folder, const fs::path& data, const fs::path& manifest) const {
    if (data.empty() || Uncertain(folder) || Uncertain(data) || Owns(data)) return false;
    if (!Owns(folder)) return true;
    return data != folder && !Staged(folder) && claims.count(Key(folder / manifest));
}

bool Vortex::Owns(const fs::path& path) const {
    auto key = Key(path);
    for (auto& root : staging) if (Under(key, root)) return true;
    if (claims.count(key)) return true;
    auto it = claims.lower_bound(key + L"\\");
    return it != claims.end() && Under(it->first, key);
}

// A read-only source exception for reviewed content clients. Verify each
// deployed link separately. A matching descriptor alone proves no ownership
// of the archives. Never use this check to authorize a deployment or write.
bool Vortex::VerifiedBlueprintSource(const fs::path& folder) const {
    if (Staged(folder) || Uncertain(folder)) return false;
    const auto plugin=folder.filename().wstring();
    const auto* package=Identify(folder/(plugin+L".uplugin"));
    if (!package) return false;
    const auto base=folder/L"Content/Paks/WindowsNoEditor"/(plugin+L"End-WindowsNoEditor");
    for (auto ext : {L".utoc",L".pak",L".ucas"})
        if (Identify(base.wstring()+ext)!=package) return false;
    return true;
}

bool Vortex::Uncertain(const fs::path& path) const {
    auto key = Key(path);
    for (auto& folder : unknown) if (Under(key, folder)) return true;
    return false;
}

bool Vortex::ClaimsArchive(const fs::path& file, bool packageSource) const {
    auto range = archives.equal_range(Key(file.stem()));
    for (auto it = range.first; it != range.second; ++it) {
        // A Vortex-deployed source trio inside an external package is safe
        // to read. A second deployment of the same stem is a conflict.
        if (!packageSource || Key(fs::path(it->second).parent_path()) != Key(file.parent_path()))
            return true;
    }
    return false;
}
}
