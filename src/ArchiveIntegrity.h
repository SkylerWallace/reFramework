#pragma once

namespace settings::archives {
struct Integrity {
    const wchar_t* error{};
    const wchar_t* limited{};
    bool zlibFailure{};
};

// Unsupported codecs and layouts are not evidence of corruption.
Integrity CheckArchive(const wchar_t* pak, bool required) noexcept;
}
