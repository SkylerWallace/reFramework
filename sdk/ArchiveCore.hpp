#pragma once
#include "Archives.h"
#include <array>
#include <filesystem>
#include <cwchar>

namespace rf::archives {
inline constexpr uint32_t capacity = 128;
inline constexpr uint32_t revision = 0x010000;

inline bool Usable(const wchar_t* path, bool trio) noexcept {
    namespace fs = std::filesystem;
    try {
        if (!path || !*path) return false;
        fs::path file(path);
        if (!file.is_absolute() || _wcsicmp(file.extension().c_str(), L".pak")) return false;
        auto present = [](const fs::path& p) {
            return fs::is_regular_file(p) && !fs::is_symlink(p) && fs::file_size(p) > 0;
        };
        return present(file) && (!trio || (present(file.replace_extension(L".utoc")) &&
                                           present(file.replace_extension(L".ucas"))));
    } catch (...) { return false; }
}

// One vote per handler, one native call at most. Collect all votes before
// invoking the loader so an exclusive claim cannot silently win a conflict.
inline uintptr_t Dispatch(const RF_Request* request, const RF_Handler* handlers, uint32_t count,
                          RF_LoadArchive load, void* user, RF_Report report, int* outcome) noexcept {
    if (!request || !outcome || !load || count > capacity || (count && !handlers)) return 0;
    struct Vote { RF_Choice choice{}; int action = RF_PASS; };
    std::array<Vote, capacity> votes{};
    const wchar_t* path = nullptr;
    int owner = -1;
    int result = RF_MOUNTED;
    for (uint32_t i = 0; i < count; ++i) {
        const auto& h = handlers[i];
        auto& v = votes[i];
        if (!h.prepare) continue;
        try { v.action = h.prepare(h.user, request, &v.choice); }
        catch (...) { v.action = RF_ERROR; }
        if (v.action == RF_PASS || v.action == RF_OBSERVE) continue;
        if (v.action != RF_SKIP && v.action != RF_REPLACE) {
            report("error", h.id, request->source);
            if (h.required) result = RF_INVALID;
            continue;
        }
        if (owner >= 0) {
            result = RF_CONFLICT;
            report("conflict", handlers[owner].id, request->source);
            report("conflict", h.id, request->source);
            continue;
        }
        owner = static_cast<int>(i);
        if (v.action == RF_SKIP) result = RF_SKIPPED;
        else if (!Usable(v.choice.replacement, request->ioStore != 0)) {
            result = RF_INVALID;
            report("invalid replacement", h.id, request->source);
        } else path = v.choice.replacement;
    }
    uintptr_t accepted = 0;
    if (result == RF_MOUNTED) {
        try { accepted = load(user, path); } catch (...) {}
        if (!accepted) result = RF_REJECTED;
    }
    *outcome = result;
    // The owner may release the selected path in completed(). Notify it last.
    for (uint32_t step = 0; step <= count; ++step) {
        if (int(step) == owner || (step == count && owner < 0)) continue;
        const auto i = step == count ? uint32_t(owner) : step;
        const auto& h = handlers[i];
        auto& v = votes[i];
        if (h.completed && (v.action != RF_PASS || v.choice.ticket)) {
            try { h.completed(h.user, request, v.choice.ticket, result,
                              accepted ? (path ? path : request->source) : nullptr); }
            catch (...) { report("completion failed", h.id, request->source); }
        }
    }
    return accepted;
}

inline constexpr RF_ArchiveEngine engine{RF_ARCHIVES_V1, sizeof(RF_ArchiveEngine), revision, Dispatch};
}
