#pragma once
#include "Controls.h"
#include <filesystem>
#include <map>
#include <string>

namespace settings::mcm {
using ArchiveFiles = std::map<std::filesystem::path,std::filesystem::path>;
using ArchiveSources = std::map<std::wstring,std::filesystem::path>;

// Called only after archive, Vortex, and external ownership checks.
// Returns a summary for the new receipt. No mounted file is modified.
std::string PrepareMerges(const std::filesystem::path& bin,
                          const ArchiveSources& sources, ArchiveFiles& files);
std::wstring LastMergeError();
bool RefreshMerges(const std::filesystem::path& bin,const Registry& mods,std::wstring& error);
}
