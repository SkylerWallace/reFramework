#pragma once
#include "Controls.h"
#include <filesystem>

namespace settings::mcm {
// Offline review has no installed package root, player profile, or loadout.
// The CLI owns this context and discards the parsed page after inspection.
struct AuthorReview {
    bool package{};
    std::string section{"manifest"};
    Mod Inspect(const std::filesystem::path& path, bool metadata);
};
}
