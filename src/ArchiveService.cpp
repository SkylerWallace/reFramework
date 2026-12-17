#include "ArchiveService.h"
#include "ArchiveIntegrity.h"
#include "../sdk/ArchiveCore.hpp"
#include "Management.h"
#include "Startup.h"
#include "Settings.h"
#include <algorithm>
#include <array>
#include <map>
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
    struct Owner { std::wstring path; bool pending; };
    std::map<uint64_t, Owner> owners;
    std::vector<BlockedArchive> blocked;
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
bool Allowed(const RF_Request& request, const wchar_t* replacement) {
    auto result = CheckArchive(replacement ? replacement : request.source, request.ioStore!=0);
    if (result.limited)
        Trace("Archive partial check reason=%ls file=%.240ls",result.limited,request.originalName);
    if (!result.error) return true;
    mcm::startup::Failed();
    Trace("Archive integrity blocked replacement=%d reason=%ls file=%.240ls",
          replacement!=nullptr,result.error,request.originalName);
    auto& s = State();
    std::lock_guard lock(s.mutex);
    if (s.blocked.size()<128 && std::none_of(s.blocked.begin(),s.blocked.end(),
        [&](const BlockedArchive& b){ return !_wcsicmp(b.name.c_str(),request.originalName); })) {
        std::wstring reason = replacement ? L"Prepared replacement. " : L"";
        s.blocked.push_back({request.originalName,reason+result.error});
    }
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
        auto [it, inserted] = s.owners.emplace(request.container, Service::Owner{request.source, true});
        reserved = inserted;
        if (!inserted && (it->second.pending || _wcsicmp(it->second.path.c_str(), request.source))) {
            Trace("Archive duplicate container first=%.370ls blocked=%.370ls", it->second.path.c_str(), request.source);
            outcome = RF_CONFLICT;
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
    if (!accepted) mcm::startup::Failed();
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
