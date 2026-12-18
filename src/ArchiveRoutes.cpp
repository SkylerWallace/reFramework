#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "ArchiveBindings.h"
#include "CallSite.h"
#include "ArchiveService.h"
#include "ArchiveIntegrity.h"
#include "Layouts.h"
#include "Management.h"
#include "Startup.h"
#include "AutoArchives.h"
#include "Settings.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <fstream>

namespace settings::archives {
namespace {
namespace fs = std::filesystem;
struct NativePath { const wchar_t* data; int length, capacity; };
using Loose = bool(*)(void*, const wchar_t*, unsigned, const wchar_t*, bool);
using Plugin = void*(*)(void*, const NativePath*, unsigned);
Loose looseMount{};

// Accept relative Unreal paths as well as absolute game paths. Never use
// untrusted path components to discover a different installation.
struct Input {
    fs::path source;
    std::wstring display;
    RF_Request request{};

    bool Identify(const wchar_t* path, bool plugin, unsigned priority, bool io) {
        if (!path || wcsnlen_s(path, 32768) == 32768) return false;
        std::wstring text(path);
        std::replace(text.begin(), text.end(), L'\\', L'/');
        std::wstring folded(text);
        CharLowerBuffW(folded.data(), static_cast<DWORD>(folded.size()));
        const auto marker = plugin ? L"/end/mods/" : L"/end/content/paks/";
        auto at = folded.rfind(marker);
        if (at == std::wstring::npos) return false;
        auto relative = fs::path(text.substr(at + 5));
        for (const auto& part : relative) if (part == L".." || part == L".") return false;
        if (relative.has_root_path() || _wcsicmp(relative.extension().c_str(), L".pak")) return false;
        auto type = RF_PLUGIN_ARCHIVE;
        if (!plugin) {
            auto folder = folded.substr(at + wcslen(marker));
            if (!folder.compare(0, 6, L"~mods/")) type = RF_LOOSE_ARCHIVE;
            else if (!folder.compare(0, 13, L"~reframework/")) type = RF_MANAGED_ARCHIVE;
            else return false;
        }
        source = mcm::GameBin().parent_path().parent_path() / relative;
        if (fs::path(text).is_absolute() && _wcsicmp(fs::path(text).lexically_normal().c_str(),
                                                      source.lexically_normal().c_str())) return false;
        auto toc = fs::path(source).replace_extension(L".utoc");
        uint64_t id{};
        if (io) {
            char header[64]{};
            std::ifstream input(toc, std::ios::binary);
            if (input.read(header, sizeof header) && !memcmp(header, "-==--==--==--==-", 16))
                std::memcpy(&id, header + 56, sizeof id);
        }
        display = source.filename().wstring();
        if (type == RF_MANAGED_ARCHIVE) display = mcm::OriginalArchiveName(display);
        request = {sizeof(RF_Request), uint32_t(type), priority, uint32_t(io && id != 0),
                   source.c_str(), display.c_str(), id};
        return true;
    }
};

bool LooseRoute(void* platform, const wchar_t* path, unsigned priority, const wchar_t* point, bool io) {
    struct Call { void* platform; const wchar_t* path; unsigned priority; const wchar_t* point; bool io; };
    Call call{platform,path,priority,point,io};
    try {
        Begin();
        // Use the first verified platform instance after preMount registration.
        // Nested loader calls must not start another pass.
        static std::atomic_flag scanned = ATOMIC_FLAG_INIT;
        if (!scanned.test_and_set()) {
            mcm::MountStartupArchives([&](const fs::path& pak, unsigned rank, uint64_t container) {
                const auto name = pak.filename().wstring();
                RF_Request request{sizeof(RF_Request),RF_MANAGED_ARCHIVE,rank,uint32_t(container!=0),
                                   pak.c_str(),name.c_str(),container};
                Call extra{platform,pak.c_str(),rank,nullptr,container!=0};
                int result{};
                return Route(request, [](void* p, const wchar_t* alt) -> uintptr_t {
                    auto& c = *static_cast<Call*>(p);
                    return looseMount(c.platform, alt ? alt : c.path, c.priority, c.point, c.io);
                }, &extra, result) != 0;
            });
        }
        Input input;
        if (input.Identify(path, false, priority, io)) {
            if (mcm::startup::Safe()) {
                Trace("Recovery skipped archive file=%.240ls", input.request.originalName);
                return true;
            }
            if (!mcm::AllowArchive(input.source, call.priority)) return true;
            input.request.priority = call.priority;
            int outcome{};
            Route(input.request, [](void* p, const wchar_t* alt) -> uintptr_t {
                auto& c = *static_cast<Call*>(p);
                return looseMount(c.platform, alt ? alt : c.path, c.priority, c.point, c.io);
            }, &call, outcome);
            // A skipped optional pack must not abort the engine's scan.
            // Route records native rejection and releases the container claim.
            return true;
        }
    } catch (...) { Trace("Archive loose route failed"); return false; }
    return looseMount(platform, path, priority, point, io);
}

void* PluginRoute(void* platform, const NativePath* path, unsigned priority) {
    // The verified native call shape selects this interface method.
    const auto load = (*static_cast<const Plugin* const*>(platform))[9];
    if (!path || !path->data || path->length < 2 || path->length > path->capacity ||
        path->length > 32768 || path->data[path->length-1]) return load(platform,path,priority);
    struct Call { Plugin load; void* platform; const NativePath* path; unsigned priority; };
    Call call{load,platform,path,priority};
    try {
        Begin();
        Input input;
        if (input.Identify(path->data, true, priority, true)) {
            if (!mcm::AllowArchive(input.source,call.priority)) return nullptr;
            NativePath canonical{};
            const auto preferred=mcm::PreferredPluginArchive(input.source,input.request.container);
            if (!preferred.empty() && !mcm::startup::Safe() &&
                CheckArchive(preferred.c_str(),true).verdict!=Verdict::Block) {
                unsigned rank=priority;
                if (mcm::AllowArchive(preferred,rank)) {
                    Trace("Archive duplicate plugin preferred=%.370ls alternate=%.370ls",
                          preferred.c_str(),input.source.c_str());
                    const auto folder=input.source.parent_path().parent_path().parent_path().parent_path();
                    RecordBlock(folder.filename().wstring(),L"Duplicate plugin. Using the matching plugin folder.",true);
                    const auto size=static_cast<int>(preferred.native().size()+1);
                    canonical={preferred.c_str(),size,size};
                    call.path=&canonical;
                    call.priority=rank;
                    input.request.source=preferred.c_str();
                }
            }
            input.request.priority=call.priority;
            int outcome{};
            return reinterpret_cast<void*>(Route(input.request, [](void* p, const wchar_t* alt) -> uintptr_t {
                auto& c = *static_cast<Call*>(p);
                const int length = alt ? static_cast<int>(wcslen(alt)+1) : 0;
                const NativePath replacement{alt,length,length};
                return reinterpret_cast<uintptr_t>(c.load(c.platform, alt ? &replacement : c.path, c.priority));
            }, &call, outcome));
        }
    } catch (...) { Trace("Archive plugin route failed"); return nullptr; }
    return load(platform, path, priority);
}

}

bool Install() {
    static bool installed{};
    if (installed) return true;
    auto routes = ResolveRoutes();
    if (!routes) { Trace("Archive routes unavailable: native layout did not verify"); return false; }
    auto page=AllocateRelay();
    if (!page) return false;
    CallSite plugin{routes.plugin.address,6}, loose{routes.loose.address,5};
    if (plugin.Prepare(page,reinterpret_cast<uintptr_t>(PluginRoute)) &&
        loose.Prepare(page+16,reinterpret_cast<uintptr_t>(LooseRoute))) {
        DWORD old;
        if (VirtualProtect(page,4096,PAGE_EXECUTE_READ,&old) &&
            FlushInstructionCache(GetCurrentProcess(),page,32) && plugin.Open()) {
            if (loose.Open()) {
                int32_t offset{};
                std::memcpy(&offset, loose.before+1, sizeof offset);
                if (loose.site+5+offset == routes.loader.address &&
                    rebirth_addr::pattern_at(plugin.site,pluginShape) &&
                    rebirth_addr::pattern_at(loose.site,looseShape) &&
                    rebirth_addr::pattern_at(routes.loader.address,loaderShape)) {
                    looseMount = reinterpret_cast<Loose>(routes.loader.address);
                    plugin.Publish();
                    loose.Publish();
                    installed = true;
                    Trace("Archive routes installed");
                }
                loose.Close();
            }
            plugin.Close();
        }
    }
    if (!installed) VirtualFree(page,0,MEM_RELEASE);
    return installed;
}
}
