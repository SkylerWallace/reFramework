#pragma once
#include "Layouts.h"
#include <set>
#include <map>
#include <optional>

namespace settings::mcm {
struct ReceiptFile {
    fs::path file, relative;
    std::wstring source;
};

struct Receipt {
    fs::path staging, target;
    bool hardlinks{};
    std::vector<ReceiptFile> files;
};

struct VortexPackage {
    std::wstring name, nexus, version;
    std::wstring Description() const;
};

// Read only the receipts in recognized deployment roots. Never open files
// from a path supplied by the receipt, or edit a Vortex profile.
struct Vortex {
    explicit Vortex(const fs::path& bin);
    bool Staged(const fs::path& path) const;
    bool Compatible(const fs::path& folder, const fs::path& data, const fs::path& manifest) const;
    bool Owns(const fs::path& path) const;
    bool Uncertain(const fs::path& path) const;
    bool VerifiedBlueprintSource(const fs::path& folder) const;
    bool ClaimsArchive(const fs::path& file, bool packageSource = false) const;
    // Only pass independently discovered paths. Cached for this scan only.
    const VortexPackage* Identify(const fs::path& file) const;
    bool complete{true};

private:
    void Scan(const fs::path& root);
    void Index(const fs::path& root, const Receipt& receipt, const ReceiptFile& row);
    struct Claim {
        std::wstring link, package;
        mutable std::optional<bool> verified;
    };
    std::map<std::wstring, Claim> claims;
    std::map<std::wstring, VortexPackage> packages;
    std::set<std::wstring> staging, unknown;
    std::multimap<std::wstring, std::wstring> archives;
};

Receipt ReadReceipt(const fs::path& file);
}
