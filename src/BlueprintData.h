#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace settings::mcm {
enum class BlueprintKind { Unknown, Boolean, Integer, Float, String };
struct BlueprintOption {
    std::wstring id, label, value;
    BlueprintKind kind{};
};

struct BlueprintData {
    std::wstring name, version, description, author;
    std::vector<BlueprintOption> options;
    std::wstring configPlugin;
};

// Read one tagged Zen export. Metadata and options are independent. No
// UObject is constructed. A failed read leaves the entire result unchanged.
bool ReadBlueprintData(const std::vector<uint8_t>& asset, BlueprintData& data) noexcept;
}
