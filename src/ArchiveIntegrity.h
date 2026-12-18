#pragma once

namespace settings::archives {
enum class Verdict { Pass, Warn, Block };
struct Integrity {
    Verdict verdict{Verdict::Pass};
    const wchar_t* reason{};
};

Integrity CheckArchive(const wchar_t* pak, bool required) noexcept;
}
