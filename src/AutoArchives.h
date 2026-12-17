#pragma once
#include "Controls.h"
#include "Layouts.h"
#include "Vortex.h"

namespace settings::mcm {
void FindArchives(const fs::path& root, bool loose, std::vector<Source>& results);
bool DescribeArchive(Mod& mod, const Source& source, const Vortex& vortex);
bool SameArchive(const ArchiveSet& archive, const Vortex& vortex);

// Populated once by the verified pre-mount path. Absence leaves native loading intact.
void BeginLooseDiscovery();
void FreezeArchiveChoices(const Registry& mods);
bool AllowArchive(const fs::path& source, unsigned& priority);
}
