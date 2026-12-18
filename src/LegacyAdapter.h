#pragma once
#include "LegacyDiscovery.h"

namespace settings::mcm::legacy {
// A compatibility rule establishes an ABI, never player consent.
struct Adapter {
    fs::path binary;
    Rule rule;
};

std::vector<Adapter> Adapters(const fs::path& bin);
bool HasCompilerEntry(const fs::path& file);
bool HasAsiEntry(const fs::path& file);
bool IsProxy(const std::wstring& name);
}
