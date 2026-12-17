#pragma once
#include <filesystem>
#include <vector>

namespace settings::mcm {
namespace fs = std::filesystem;
struct Source {
    fs::path path;
    bool manifest{};
    fs::path archiveRoot{};
    bool loose{};
};
fs::path GameBin();
inline constexpr wchar_t embeddedClient[] = L"D3DCompiler_43.dll";
std::string EmbeddedManifest(const fs::path& binary);
void CheckDataPath(const fs::path& path, bool create);
fs::path Library(const fs::path& bin);
bool NativeEndPackage(const fs::path& bin, const fs::path& folder);
bool DedicatedPackage(const fs::path& bin, const fs::path& folder);
fs::path DataFolder(const fs::path& bin, const fs::path& folder, const std::wstring& id, bool create);
bool SafeFolder(const fs::path& bin, const fs::path& folder);
bool HasSources(const fs::path& bin);
std::vector<Source> Sources(const fs::path& bin);
}
