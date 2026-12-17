#pragma once
#include "Libraries.h"

namespace settings::mcm::startup {
std::string Snapshot(const Libraries& source, const Registry& mods);
std::wstring Recover(const Profiles& active, const std::string& snapshot);
}
