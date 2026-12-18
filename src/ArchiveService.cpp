#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "ArchiveService.h"
#include "ArchiveIntegrity.h"
#include "../sdk/ArchiveCore.hpp"
#include "Management.h"
#include "Startup.h"
#include "Settings.h"
#include <algorithm>
#include <array>
#include <map>
#include <filesystem>
#include <sstream>
#include <mutex>
#include <string>
#include <cstring>

namespace settings::archives {
namespace {
struct Service {
    std::recursive_mutex mutex;
    RF_ArchiveEngine selected = rf::archives::engine;
    std::array<RF_Handler, rf::archives::capacity> handlers{};
    uint32_t count{}, phase{};
    bool starting{}, sealed{};
    struct Owner { std::wstring path; uint32_t origin, priority; bool pending; };
    std::map<uint64_t, Owner> owners;
    std::vector<BlockedArchive> blocked;
    unsigned identical{}, repeated{}, accepted{}, omitted{};
};
Service& State() {
    static Service service;
    return service;
}
int Offer(const RF_ArchiveEngine* candidate) {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    if (s.phase || s.sealed || !candidate || candidate->abi != RF_ARCHIVES_V1 ||
        candidate->size < sizeof(*candidate) || !candidate->dispatch || (candidate->version >> 16) != 1)
        return 0;
    if (candidate->version > s.selected.version) s.selected = *candidate;
    return 1;
}
int Register(const RF_Handler* h) {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    if (!h || h->size < sizeof(*h) || !h->id || !*h->id || strnlen_s(h->id, 129) > 128 ||
        (!h->prepare && !h->phase) || s.sealed || s.count >= s.handlers.size()) return 0;
    for (uint32_t i = 0; i < s.count; ++i)
        if (!_stricmp(s.handlers[i].id, h->id)) return 0;
    s.handlers[s.count++] = *h;
    return 1;
}
void Report(const char* event, const char* id, const wchar_t* path) {
    Trace("Archive %s handler=%s source=%.500ls", event, id, path);
}
// One launch, one exact loose trio. No filename wildcard or global bypass.
bool TryLooseZlib(const RF_Request& request) {
    wchar_t token[196]{};
    if (request.origin != RF_LOOSE_ARCHIVE || !request.ioStore || mcm::startup::Safe() ||
        GetEnvironmentVariableW(L"REFRAMEWORK_TRY_LOOSE_ZLIB",token,196) != 194) return false;
    std::wstring expected;
    for (auto ext : {L".pak", L".utoc", L".ucas"}) {
        auto hash = mcm::Digest(std::filesystem::path(request.source).replace_extension(ext));
        if (hash.size() != 64) return false;
        if (!expected.empty()) expected += L":";
        expected += hash;
    }
    return !_wcsicmp(expected.c_str(),token);
}

bool Allowed(const RF_Request& request, const wchar_t* replacement) {
    auto result = CheckArchive(replacement ? replacement : request.source, request.ioStore!=0);
    if (result.limited)
        Trace("Archive partial check reason=%ls file=%.240ls",result.limited,request.originalName);
    if (!result.error) return true;
    mcm::startup::Failed();
    if (!replacement && result.zlibFailure && TryLooseZlib(request)) {
        Trace("Archive loose Zlib warning override file=%.240ls",request.originalName);
        RecordBlock(request.originalName,
            L"Zlib header unreadable. Explicit override allows a native attempt. This can crash the game.", true);
        return true;
    }
    Trace("Archive integrity blocked replacement=%d reason=%ls file=%.240ls",
          replacement!=nullptr,result.error,request.originalName);
    RecordBlock(request.originalName, std::wstring(replacement ? L"Prepared replacement. " : L"") + result.error);
    return false;
}

// The elected dispatcher can come from another DLL. Keep the last check
// in the host so every replacement is checked before reaching Unreal.
struct Mount {
    const RF_Request& request;
    RF_LoadArchive load;
    void* user;
    bool blocked{};
    static uintptr_t Checked(void* context, const wchar_t* path) {
        auto& mount = *static_cast<Mount*>(context);
        if (path && !Allowed(mount.request,path)) {
            mount.blocked = true;
            return 0;
        }
        return mount.load(mount.user,path);
    }
};

void Notify(Service& s) {
    for (uint32_t i = 0; i < s.count; ++i) {
        const auto& entry = s.handlers[i];
        if (!entry.phase) continue;
        try { entry.phase(entry.user, s.phase); }
        catch (...) {
            mcm::startup::Failed();
            Trace("Archive phase callback failed id=%s", entry.id);
        }
    }
}
}

// Compare only on an ID collision. A matching PAK alone can hide different assets.
static bool SameFiles(const std::filesystem::path& a, const std::filesystem::path& b) {
    namespace fs = std::filesystem;
    for (auto ext : {L".utoc", L".pak", L".ucas"}) {
        auto left = fs::path(a).replace_extension(ext), right = fs::path(b).replace_extension(ext);
        std::error_code ec;
        if (fs::equivalent(left, right, ec)) continue;
        if (ec) return false;
        const auto hash = mcm::Digest(left);
        if (hash.empty() || hash != mcm::Digest(right)) return false;
    }
    return true;
}

void RecordBlock(const std::wstring& name, const std::wstring& reason, bool warning) {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    for (const auto& item : s.blocked)
        if (!_wcsicmp(item.name.c_str(), name.c_str()) && item.reason == reason) return;
    if (s.blocked.size() < 128) s.blocked.push_back({name,reason,warning});
    else ++s.omitted;
}

std::string ArchiveSummary() {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    std::ostringstream out;
    out << "\r\nCurrent archive decisions\r\nAccepted=" << s.accepted
        << " repeated plugin requests skipped=" << s.repeated
        << " identical copies skipped=" << s.identical << " issues=" << s.blocked.size()
        << " omitted=" << s.omitted << "\r\n";
    for (const auto& item : s.blocked) {
        if (out.tellp() > 16384) {
            out << "[Additional archive issues omitted]\r\n";
            break;
        }
        auto line = item.name + (item.warning ? L" - Warning - " : L" - ") + item.reason;
        if (line.find_first_of(L"/\\:\t\r\n") != line.npos) line = L"[omitted]";
        if (line.size() > 320) line = line.substr(0,317) + L"...";
        try { out << std::filesystem::path(line).u8string() << "\r\n"; }
        catch (...) { out << "[omitted]\r\n"; }
    }
    return out.str();
}

std::vector<BlockedArchive> BlockedArchives() {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    return s.blocked;
}

uint32_t Count() { return State().count; }
void Rollback(uint32_t count) {
    auto& s = State();
    if (!s.sealed && s.count >= count) s.count = count;
}

void Begin() {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    if (s.phase || s.starting) return;
    s.starting = true;
    s.phase = RF_PRE_MOUNT;
    mcm::StartPhase(RF_PRE_MOUNT);
    s.sealed = true;
    s.starting = false;
    std::sort(s.handlers.begin(), s.handlers.begin() + s.count, [](const auto& a, const auto& b) {
        return a.priority == b.priority ? _stricmp(a.id, b.id) < 0 : a.priority < b.priority;
    });
    Trace("Archive pre-mount engine=%u handlers=%u", s.selected.version, s.count);
    Notify(s);
}

void Advance(uint32_t phase) {
    auto& s = State();
    std::lock_guard lock(s.mutex);
    if (s.starting || phase <= s.phase || phase > RF_RUNTIME) return;
    if (!s.phase) {
        // No verified mount route ran. Never claim a late handler ran early.
        mcm::startup::Failed();
        Trace("Recovery checkpoint withheld: pre-mount phase skipped");
        s.sealed = true;
        s.phase = RF_PRE_MOUNT;
    }
    while (s.phase < phase) {
        ++s.phase;
        mcm::StartPhase(s.phase);
        Notify(s);
    }
}

uintptr_t Route(const RF_Request& request, RF_LoadArchive load, void* user, int& outcome) {
    auto& s = State();
    std::unique_lock lock(s.mutex);
    static thread_local bool visiting;
    if (visiting || s.starting) {
        outcome = RF_CONFLICT;
        Trace("Archive recursion blocked source=%.500ls", request.source);
        return 0;
    }
    struct Guard {
        bool& flag;
        explicit Guard(bool& v): flag(v) { flag = true; }
        ~Guard() { flag = false; }
    } guard(visiting);
    Begin();
    // Safe Mode suppresses the pre-mount converters too. Do not forward
    // plugin IoStore packs unconverted during recovery.
    if (mcm::startup::Safe() && request.origin == RF_PLUGIN_ARCHIVE && request.ioStore) {
        outcome = RF_SKIPPED;
        Trace("Recovery skipped plugin archive file=%.240ls", request.originalName);
        return 0;
    }
    const bool tracked = request.container && request.container != UINT64_MAX;
    bool reserved = false;
    if (tracked) {
        const auto path = std::filesystem::path(request.source).lexically_normal().wstring();
        auto [it, inserted] = s.owners.emplace(request.container,
            Service::Owner{path, request.origin, request.priority, true});
        reserved = inserted;
        const auto& claim = it->second;
        const bool samePath = !inserted && !_wcsicmp(claim.path.c_str(), path.c_str());
        // Unreal can scan the same plugins twice in a different order. Keep the
        // first successful pass. Never retain a borrowed native mount pointer.
        if (samePath && !claim.pending && s.phase < RF_GAME_READY &&
            request.origin == RF_PLUGIN_ARCHIVE && claim.origin == request.origin &&
            claim.priority == request.priority) {
            ++s.repeated;
            outcome = RF_SKIPPED;
            Trace("Archive repeated plugin skipped file=%.240ls", request.originalName);
            return 0;
        }
        if (!inserted && (claim.pending || !samePath)) {
            const auto owner = it->second;
            lock.unlock();
            if (!owner.pending && SameFiles(owner.path, request.source)) {
                std::lock_guard count(s.mutex);
                Trace("Archive identical copy skipped file=%.240ls", request.originalName);
                ++s.identical;
                outcome = RF_SKIPPED;
            } else {
                mcm::startup::Failed();
                Trace("Archive duplicate container first=%.370ls blocked=%.370ls", owner.path.c_str(), request.source);
                auto label = [](std::filesystem::path path) {
                    auto dir = path.parent_path();
                    if (dir.filename() == L"WindowsNoEditor")
                        dir = dir.parent_path().parent_path().parent_path();
                    auto folder = dir.filename().wstring();
                    auto file = path.filename().wstring();
                    return folder.empty() ? file : file + L" (" + folder + L")";
                };
                RecordBlock(label(request.source), L"Container ID already claimed by " +
                            label(owner.path) + L". Enable only one version.");
                outcome = RF_CONFLICT;
            }
            return 0;
        }
    }
    // Begin seals the handler list. Never hold the registry lock across native IO.
    lock.unlock();
    mcm::startup::Note(L"Archive", request.originalName);
    uintptr_t accepted{};
    outcome = RF_INVALID;
    if (Allowed(request,nullptr)) {
        Mount mount{request,load,user};
        accepted = s.selected.dispatch(&request,s.handlers.data(),s.count,Mount::Checked,&mount,Report,&outcome);
        // The handler saw a rejected load and released its ticket. Let the
        // loose route continue scanning other packs after our local veto.
        if (mount.blocked) outcome = RF_INVALID;
    }
    if (accepted) {
        std::lock_guard count(s.mutex);
        ++s.accepted;
    } else {
        mcm::startup::Failed();
        if (outcome == RF_REJECTED) RecordBlock(request.originalName, L"Native mount rejected.");
        if (outcome == RF_CONFLICT) RecordBlock(request.originalName, L"Conflicting archive handlers.");
        if (outcome == RF_SKIPPED) RecordBlock(request.originalName, L"Skipped by an archive handler.");
    }
    if (reserved) {
        std::lock_guard finish(s.mutex);
        if (accepted) s.owners.at(request.container).pending = false;
        else s.owners.erase(request.container);
    }
    Trace("Archive origin=%u priority=%u outcome=%d file=%.460ls", request.origin, request.priority,
          outcome, request.originalName);
    return accepted;
}
}

#pragma comment(linker, "/export:RF_GetArchives")
extern "C" const RF_Archives* RF_GetArchives(uint32_t abi) {
    using namespace settings::archives;
    static const RF_Archives port{RF_ARCHIVES_V1, sizeof(RF_Archives), Offer, Register,
        [] { auto& s = State(); std::lock_guard lock(s.mutex); return s.phase; },
        [] { auto& s = State(); std::lock_guard lock(s.mutex); return s.selected.version; }};
    return abi == RF_ARCHIVES_V1 ? &port : nullptr;
}
