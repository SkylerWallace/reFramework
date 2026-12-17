#pragma once
#include "Layouts.h"
#include <string>
#include <vector>

namespace settings::mcm { struct Vortex; }

namespace settings::mcm::legacy {
inline constexpr wchar_t originalReunionHash[]=L"fc27f45e7a46c5f2db2229114a00a60b0ab210de0b29471682165a306fcfc2d2";
inline constexpr wchar_t dresscodeHash[]=L"ab1b2e87936261a38d004449c01e16cd6b8680cb6f061408ea2f20c23b1373bd";

// A match identifies one file. Rules never authorize activation or deployment.
struct Rule {
    std::wstring id, name, file, sha256, note;
    std::vector<std::wstring> dependencies{}, conflicts{};
    std::wstring version{};
    std::vector<std::wstring> oneOf{};
    // A companion must match in this file's folder, even in an external library.
    std::wstring sibling{};
    bool initializeAsi{};
    std::wstring actor, bundle;
};

struct Finding {
    std::wstring label, status, detail;
};

// Only a pinned client may defer dependency proof until its cooked graph is checked.
bool StandardClient(const fs::path& descriptor, bool* needsGraph = nullptr);
std::vector<Rule> Database(const fs::path& bin, std::vector<Finding>& warnings);
std::vector<Finding> Inspect(const fs::path& bin, const Vortex* receipts = nullptr) noexcept;
}
