#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "Startup.h"
#include "Restart.h"
#include "StartupLoadout.h"
#include "Management.h"
#include "Settings.h"
#include <mutex>

namespace settings::mcm::startup {
namespace {
struct Session {
    HANDLE progress{INVALID_HANDLE_VALUE};
    fs::path checkpoint;
    std::string snapshot;
    std::wstring details;
    bool enabled{}, safe{};
    bool failed{}, finished{}, captured{};
    std::mutex io;
};
Session session;

void Start() {
    auto folder = ProfileHome(GameBin()) / L"Recovery";
    CheckDataPath(folder, true);
    session.checkpoint = folder / L"last-good.txt";
    auto marker = folder / L"startup.txt";
    // One live process owns this marker. A killed process automatically
    // releases its handle. Never follow a link or truncate a foreign hardlink.
    HANDLE file = CreateFileW(marker.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) { Trace("Recovery marker unavailable"); return; }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || info.nFileSizeHigh ||
        info.nFileSizeLow > 4096) {
        CloseHandle(file);
        Trace("Recovery marker rejected");
        return;
    }
    session.progress = file;
    if (info.nFileSizeLow) {
        // Suppress managed code immediately, before decoding any diagnostics.
        // The title menu takes over after the engine finishes loading.
        session.safe = true;
        char text[4097]{};
        DWORD read{};
        ReadFile(file, text, sizeof(text)-1, &read, nullptr);
        try { session.details = fs::u8path(text).wstring(); }
        catch (...) { session.details = L"Details unavailable"; }
        try { session.snapshot = ReadConfig(session.checkpoint); } catch (...) {}
        Trace("Recovery automatic safe mode snapshot=%d", CanRestore());
        return;
    }
    Note(L"Stage", L"Discovering mods");
}

bool StageRestore() {
    auto bin = GameBin();
    auto book = ReadLibraries(bin);
    if (!CanRestore() || !book.valid || book.Pending()) return false;
    const auto name = Recover(book.profiles, session.snapshot);
    std::wstring error;
    if (!StageProfile(book, name, error)) {
        Trace("Recovery rejected profile: %ls", error.c_str());
        return false;
    }
    Trace("Recovery scheduled profile=%ls", name.c_str());
    return true;
}

bool ClearMarker() {
    if (SetFilePointer(session.progress, 0, nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
        !SetEndOfFile(session.progress)) return false;
    CloseHandle(session.progress);
    session.progress = INVALID_HANDLE_VALUE;
    session.snapshot.clear();
    return true;
}
}

void Enable() noexcept { session.enabled = true; }

void Begin() noexcept {
    if (!session.enabled) return;
    static std::once_flag first;
    std::call_once(first, [] {
#ifdef RF_DLL_ONLY
        if (!WaitForPreviousGame()) {
            session.safe = true;
            Trace("Restart handoff failed. Managed mods disabled for this session.");
            return;
        }
#endif
        try { Start(); }
        catch (...) { Trace("Recovery tracking unavailable"); }
    });
}

bool Safe() noexcept { return session.safe; }
bool CanRestore() noexcept { return Safe() && session.snapshot.rfind("RFL1 ", 0) == 0; }

std::wstring Diagnostics() {
    return session.details;
}

Result Restart(bool restore, bool automatic) noexcept {
    if (!Safe() || !session.finished || session.progress == INVALID_HANDLE_VALUE) return Result::Failed;
    try {
        if (restore && !StageRestore()) return Result::Failed;
        // The current process stays in Safe Mode until exit. Only an explicit
        // request to retry or restore may admit plugins on the next launch.
        if (!ClearMarker()) return Result::Failed;
        Trace("Recovery restart restore=%d", restore);
        return CloseForRestart(automatic) ? Result::Restarting : Result::ManualRestart;
    } catch (...) {
        Trace("Recovery restart failed");
        return Result::Failed;
    }
}

void Note(const wchar_t* kind, const wchar_t* name) noexcept {
    if (Safe() || !name) return;
    try {
        std::lock_guard lock(session.io);
        if (session.progress == INVALID_HANDLE_VALUE || session.finished) return;
        wchar_t temp[MAX_PATH]{};
        if (GetTempPathW(MAX_PATH, temp) >= MAX_PATH) temp[0] = 0;
        auto pid = std::to_wstring(GetCurrentProcessId());
        auto details = std::wstring(kind) + L": " + std::wstring(name, wcsnlen_s(name, 512)) +
            L"\r\nLog: " + temp + L"reFramework-Settings-" + pid + L".log\r\n";
        auto bytes = fs::path(details).u8string();
        DWORD written{};
        SetFilePointer(session.progress, 0, nullptr, FILE_BEGIN);
        if (WriteFile(session.progress, bytes.data(), DWORD(bytes.size()), &written, nullptr))
            SetEndOfFile(session.progress);
    } catch (...) {}
}

void Failed() noexcept {
    std::lock_guard lock(session.io);
    if (!session.finished) session.failed = true;
}

bool Incomplete() noexcept {
    std::lock_guard lock(session.io);
    return session.enabled && session.finished && !session.safe && session.failed;
}

void Capture(const Registry& mods) noexcept {
    std::lock_guard lock(session.io);
    if (session.progress == INVALID_HANDLE_VALUE || Safe() || session.finished) return;
    session.captured = true;
    if (session.failed) return;
    try {
        const auto bin = GameBin();
        const auto libraries = ReadLibraries(bin);
        // Discovery omits offline roots. Recording that partial inventory
        // would lose the missing library's approvals on restore.
        if (libraries.current.enabled) for (const auto& dir : libraries.current.entries) {
            if (dir.enabled && !Available(bin, dir.path)) {
                session.failed = true;
                Trace("Recovery checkpoint withheld: external directory unavailable");
                return;
            }
        }
        if (!libraries.valid) {
            session.failed = true;
            Trace("Recovery checkpoint withheld: invalid library settings");
            return;
        }
        session.snapshot = Snapshot(libraries, mods);
    } catch (...) { Trace("Recovery snapshot unavailable"); }
}

bool TitleReady() noexcept {
    std::lock_guard lock(session.io);
    if (session.finished || session.progress == INVALID_HANDLE_VALUE || (!Safe() && !session.captured && !session.failed)) return false;
    session.finished = true;
    Trace("Recovery title ready safe=%d", Safe());
    if (Safe()) return true;
    // Reaching the title clears the crash marker even for a degraded launch.
    // Only a fully initialized loadout may replace the last good checkpoint.
    if (session.failed) Trace("Recovery checkpoint withheld: startup incomplete");
    try {
        if (!session.failed && !session.snapshot.empty()) {
            bool saved = session.snapshot == ReadConfig(session.checkpoint) ||
                         WriteConfig(session.checkpoint, session.snapshot);
            Trace("Recovery checkpoint saved=%d", saved);
        }
    } catch (...) { Trace("Recovery checkpoint unavailable"); }
    if (!ClearMarker()) Trace("Recovery marker could not be cleared");
    return false;
}
}
