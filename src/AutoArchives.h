#pragma once
#include "Controls.h"
#include "Layouts.h"
#include "Vortex.h"
#include <map>

namespace settings::mcm {
void FindArchives(const fs::path& root, bool loose, std::vector<Source>& results);
bool DescribeArchive(Mod& mod, const Source& source, const Vortex& vortex);
void GroupLooseCopies(Registry& mods, std::map<std::wstring,int>& counts);
bool SameArchive(const ArchiveSet& archive, const Vortex& vortex);

// Populated once by the verified pre-mount path. Absence leaves native loading intact.
void BeginLooseDiscovery();
std::filesystem::path PreferredPluginArchive(const std::filesystem::path& pak, uint64_t container);
void FreezeArchiveChoices(const Registry& mods);
bool AllowArchive(const fs::path& source, unsigned& priority);
}
