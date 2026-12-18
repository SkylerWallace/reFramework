#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "AutoArchives.h"
#include "ArchiveService.h"
#include "ManagedMerge.h"
#include "Layouts.h"
#include "Vortex.h"
#include "Settings.h"
#include <fstream>
#include <map>
#include <set>
#include <cwctype>
#include <algorithm>
#include <iomanip>
#include <atomic>

namespace settings::mcm {
namespace {

#ifdef RF_DLL_ONLY
std::string mountedMerges;
#endif
constexpr auto receipt = L"deployment.txt";

void Require(bool condition, const wchar_t* reason = L"Invalid archive package") {
    if (!condition) throw reason;
}

void Plain(const fs::path& path) {
    Require(!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT), L"Missing or linked archive path");
}
std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = wchar_t(towlower(c));
    return s;
}

uint64_t Container(const fs::path& file) {
    char header[64]{};
    std::ifstream in(file, std::ios::binary);
    Require(in.read(header, sizeof header) && !memcmp(header, "-==--==--==--==-", 16), L"Invalid IoStore header");
    uint64_t id;
    memcpy(&id, header + 56, sizeof id);
    return id;
}

fs::path Root(const fs::path& bin) {
    auto end = bin.parent_path().parent_path();
    Require(Lower(end.filename()) == L"end" && Lower(bin.parent_path().filename()) == L"binaries" &&
            Lower(bin.filename()) == L"win64");
    auto paks = end / L"Content/Paks";
    Plain(end);
    Plain(paks.parent_path());
    Plain(paks);
    return paks / L"~reFramework";
}

// The source package remains in its library. Link only to a new, unique
// staging directory, never to an existing game or Vortex file. A filesystem
// that cannot link (including a different volume) gets a verified copy.
std::wstring StageFile(const fs::path& file, const fs::path& target, bool link) {
    Plain(file);
    if (link && CreateHardLinkW(target.c_str(), file.c_str(), nullptr)) {
        Require(fs::equivalent(file, target), L"Hardlink verification failed");
        Trace("MCM archive hardlink %ls", target.filename().c_str());
        return Digest(target);
    }
    const DWORD error = GetLastError();
    Require(!link || error == ERROR_NOT_SAME_DEVICE || error == ERROR_NOT_SUPPORTED ||
            error == ERROR_INVALID_FUNCTION || error == ERROR_TOO_MANY_LINKS ||
            error == ERROR_ACCESS_DENIED, L"Cannot link archive");
    Require(fs::copy_file(file, target), L"Cannot copy archive");
    auto hash = Digest(target);
    Require(fs::file_size(file) == fs::file_size(target) && Digest(file) == hash,
            L"Archive copy verification failed");
    Trace("MCM archive copy %ls", target.filename().c_str());
    return hash;
}

struct Deployment {
    ArchiveFiles files;
    std::vector<std::pair<std::wstring,fs::path>> mounts;
    ArchiveSources sources;
    std::string merged;
    std::map<fs::path, std::vector<std::wstring>> patchInputs;
    std::set<std::wstring> rejected;
    std::set<fs::path> rejectedPatches;
    MergeGroups groups;
    bool incomplete{};
    std::set<std::wstring> stems;
    std::set<uint64_t> containers;
    std::map<fs::path,uint64_t> identities;
    std::map<std::wstring, std::pair<int, int>> state;

    void Add(const Mod& mod, size_t rank, const ArchivePatch* patch = nullptr) {
        const auto& last = mod.fields.back();
        const int variant = !patch && last.command == Command::Variant ? last.saved : -1;
        fs::path pak;
        int count = 0;
        if (mod.manager.automatic.Present()) {
            Require(!patch && variant < 0 && !mod.manager.automatic.loose);
            pak = mod.manager.automatic.pak;
            count = fs::exists(fs::path(pak).replace_extension(L".utoc")) ? 3 : 1;
        } else {
            auto source = fs::path(mod.folder) / (patch ? L"Patches" : L"Packages");
            Plain(source);
            if (patch) source /= patch->folder;
            if (variant >= 0) source /= last.choices[variant];
            Plain(source);
            for (const auto& entry : fs::directory_iterator(source)) {
                Plain(entry.path());
                Require(entry.is_regular_file());
                ++count;
                if (Lower(entry.path().extension()) == L".pak") pak = entry.path();
            }
        }
        Require(!pak.empty() && (count == 1 || count == 3), L"Expected one PAK or IoStore trio");
        auto stem = Lower(pak.stem());
        Require(stems.emplace(stem).second, L"Duplicate archive name");
        auto name = L"rf_" + std::to_wstring(10000 + rank) + L"_" + (patch ? L"patch." + patch->id : mod.id) + L"_P";
        if (!patch && mod.manager.preserveName) {
            name = pak.stem().wstring();
            Require(name.size() <= 160 && name.find_first_not_of(
                L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.- ") == std::wstring::npos,
                L"Invalid fixed archive name");
        } else if (Lower(name) != stem) Require(stems.emplace(Lower(name)).second);
        for (auto ext : {L".pak", L".ucas", L".utoc"}) {
            auto file = fs::path(pak).replace_extension(ext);
            Plain(file);
            Require(fs::is_regular_file(file) && fs::file_size(file));
            if (file.extension() == L".utoc") {
                const auto id = Container(file);
                identities.emplace(name + L".pak",id);
                containers.insert(id);
            }
            Require(files.emplace(name + ext, file).second, L"Duplicate staged filename");
            if (count == 1) break;
        }
        mounts.emplace_back(mod.id, name + L".pak");
        if (patch) patchInputs.emplace(mounts.back().second, patch->requiresIds);
        if (!patch) sources.emplace(mod.id,fs::path(pak).replace_extension(".utoc"));
        if (!patch) state.emplace(mod.id, std::make_pair(mod.fields[mod.manager.first + 1].saved, variant));
    }

    // Validate before transferring any ownership. A failed candidate must
    // leave no staged files or claims behind for the next package.
    void Include(Deployment& candidate, bool startup) {
        for (const auto& [name,file] : candidate.files)
            Require(!files.count(name), L"Duplicate staged filename");
        const auto& [owner,name] = candidate.mounts.front();
        const auto id = candidate.identities.empty() ? 0 : candidate.identities.at(name);
        // Startup resolves collisions after the first successful mount.
        // Staged deployment still requires an unambiguous complete plan.
        if (!startup && !candidate.identities.empty())
            Require(!containers.count(id), L"Duplicate IoStore container");
        for (const auto& stem : candidate.stems) {
            if (!stems.count(stem)) continue;
            for (const auto& entry : mounts) {
                const auto& prior = entry.second;
                if (Lower(prior.stem())!=stem && Lower(files.at(prior).stem())!=stem) continue;
                Require(id && id!=UINT64_MAX && identities.count(prior) &&
                        identities.at(prior) && identities.at(prior)!=UINT64_MAX, L"Duplicate archive name");
                if (startup && identities.at(prior)!=id)
                    archives::RecordBlock(owner,L"Shared archive name with a different container ID.",true);
            }
        }
        identities.merge(candidate.identities);
        stems.merge(candidate.stems);
        containers.merge(candidate.containers);
        files.merge(candidate.files);
        sources.merge(candidate.sources);
        state.merge(candidate.state);
        patchInputs.merge(candidate.patchInputs);
        mounts.push_back(std::move(candidate.mounts.front()));
    }

    void CheckOther(const fs::path& root, const fs::path& owned, bool isolate) {
        if (!fs::exists(root) || files.empty()) return;
        Plain(root);
        const auto options = isolate ? fs::directory_options::skip_permission_denied : fs::directory_options::none;
        for (auto it = fs::recursive_directory_iterator(root,options); it != fs::recursive_directory_iterator(); ++it) {
            const auto& file = it->path();
            if (file == owned) { it.disable_recursion_pending(); continue; }
            const auto attributes = GetFileAttributesW(file.c_str());
            if (attributes==INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                it.disable_recursion_pending();
                if (isolate) archives::RecordBlock(file.filename().wstring(),L"Cannot inspect external path.",true);
                else Plain(file);
                continue;
            }
            if (attributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            const auto ext = Lower(file.extension());
            if (ext!=L".pak" && ext!=L".utoc" && ext!=L".ucas") continue;
            const auto stem = Lower(file.stem());
            if (!stems.count(stem) && (ext!=L".utoc" || containers.empty())) continue;
            uint64_t other{};
            try {
                auto toc = fs::path(file).replace_extension(L".utoc");
                if (ext==L".utoc" || fs::exists(toc)) {
                    Plain(toc);
                    other = Container(toc);
                }
            } catch (const wchar_t* error) {
                if (isolate) archives::RecordBlock(file.filename().wstring(),error,true);
                continue;
            } catch (const fs::filesystem_error&) {
                if (isolate) archives::RecordBlock(file.filename().wstring(),L"Cannot inspect external index.",true);
                continue;
            }
            if (!stems.count(stem) && !containers.count(other)) continue;
            for (const auto& [owner,name] : mounts) {
                const bool sameName = Lower(files.at(name).stem())==stem || Lower(name.stem())==stem;
                const auto id = identities.count(name) ? identities.at(name) : 0;
                const bool known = id && id!=UINT64_MAX && other && other!=UINT64_MAX;
                if (known && other!=id) {
                    if (isolate && sameName) archives::RecordBlock(owner,
                        L"Shared archive name with a different container ID.",true);
                    continue;
                }
                if (!sameName && !known) continue;
                const auto reason = sameName ? L"Archive already owned elsewhere" :
                                               L"Container already owned elsewhere";
                Require(isolate,reason);
                if (patchInputs.count(name)) {
                    incomplete = true;
                    rejectedPatches.insert(name);
                } else rejected.insert(owner);
                archives::RecordBlock(owner,reason);
            }
        }
    }

    void Read(const fs::path& dir, bool verify) {
        if (!fs::exists(dir)) return;
        Plain(dir);
        Plain(dir / receipt);
        std::wifstream in(dir / receipt);
        std::wstring id;
        size_t count{};
        Require(in >> id >> count && id == L"RF1" && count <= 4096, L"Unrecognized deployment folder");
        for (size_t i = 0; i < count; ++i) {
            int order, variant;
            Require(bool(in >> id >> order >> variant));
            state[id] = {order, variant};
        }
        if (!verify) return;
        // Only move a previous deployment when all its files still match.
        std::map<std::wstring, std::wstring> expected;
        std::wstring digest;
        while (in >> std::quoted(id)) {
            Require(bool(in >> digest) && !digest.empty());
            expected.emplace(id, digest);
        }
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (entry.path().filename() == receipt) continue;
            Plain(entry.path());
            auto it = expected.find(entry.path().filename());
            Require(it != expected.end() && Digest(entry.path()) == it->second, L"Deployment contains changed files");
            expected.erase(it);
        }
        Require(expected.empty(), L"Incomplete deployment");
    }

    void Write(const fs::path& dir) const {
        std::wofstream out(dir / receipt);
        out << L"RF1 " << state.size() << '\n';
        for (const auto& [id, value] : state)
            out << id << ' ' << value.first << ' ' << value.second << '\n';
        for (const auto& [name, file] : files) {
            // Keep generated archives independent from a replaceable cache.
            auto cache=dir.parent_path() / L"reFramework-merge-cache";
            bool generated=file.parent_path().parent_path()==cache;
            auto hash = StageFile(file, dir / name, !generated);
            Require(!hash.empty());
            const auto fileName = name.wstring();
            if (fileName.find(L' ') == fileName.npos) out << fileName;
            else out << std::quoted(fileName);
            out << ' ' << hash << '\n';
        }
        if (!merged.empty()) {
            auto info=dir/"merged.txt";
            std::ofstream report(info);
            report<<merged;
            report.close();
            auto hash=Digest(info);
            Require(bool(report) && !hash.empty());
            out<<L"merged.txt "<<hash<<'\n';
        }
        out.close();
        Require(bool(out));
    }
};

Deployment Prepare(const fs::path& bin, const Registry& mods, bool startup = false) {
    auto owned = Root(bin);
    const Vortex vortex(bin);
    Require(vortex.complete, L"Cannot verify Vortex ownership");
    Require(!vortex.Owns(owned), L"Deployment folder claimed by Vortex");
    Deployment previous, next;
#ifdef RF_DLL_ONLY
    Require(!fs::exists(owned), L"Move ~reFramework outside Paks with the game closed");
#endif
    previous.Read(owned, true);
    auto plan = Resolve(mods);
    for (size_t i = 0; i < mods.size(); ++i) if (mods[i].manager.type == Package::Archive) {
        if (!plan.errors[i].empty()) {
            Require(startup, L"Archive dependencies unresolved");
            next.rejected.insert(mods[i].id);
            archives::RecordBlock(mods[i].id, plan.errors[i]);
        }
        previous.state.erase(mods[i].id);
    }
    Require(previous.state.empty(), L"Missing previously deployed manifest");
    for (size_t i = 0; i < plan.order.size(); ++i) {
        auto& m = mods[plan.order[i]];
        if (m.manager.type != Package::Archive) continue;
        if (m.manager.automatic.loose) continue; // Never deploy a second copy of a native source.
        // Validate each source before adding it to the shared ownership sets.
        Deployment candidate;
        try {
            if (m.manager.automatic.Present()) {
                Require(SameArchive(m.manager.automatic, vortex), L"Archive changed or claimed by Vortex");
            } else {
                Require(SafeFolder(bin, m.folder));
                Require(vortex.Compatible(m.folder, m.dataFolder, m.manifest), L"Package managed by Vortex");
            }
            candidate.Add(m, i);
            for (const auto& [name, file] : candidate.files)
                Require(!vortex.ClaimsArchive(file, true) && !vortex.ClaimsArchive(name), L"Archive managed by Vortex");
            next.Include(candidate, startup);
        } catch (const wchar_t* reason) {
            if (!startup) throw;
            next.rejected.insert(m.id);
            archives::RecordBlock(m.id, reason);
            continue;
        } catch (const fs::filesystem_error&) {
            if (!startup) throw;
            next.rejected.insert(m.id);
            archives::RecordBlock(m.id, L"Archive files unavailable");
            continue;
        }
    }
    auto rank = plan.order.size();
    std::vector<SelectedPatch> patches;
    try { patches = SelectPatches(mods, plan); }
    catch (const wchar_t* reason) {
        if (!startup) throw;
        next.incomplete = true;
        archives::RecordBlock(L"Compatibility patches",reason);
    }
    for (const auto& patch : patches) {
        const auto& owner = mods[patch.owner];
        if (next.rejected.count(owner.id)) continue;
        try {
            Deployment candidate;
            candidate.Add(owner, rank++, &patch.rule);
            for (const auto& [name,file] : candidate.files)
                Require(!vortex.ClaimsArchive(file,true) && !vortex.ClaimsArchive(name), L"Archive managed by Vortex");
            next.Include(candidate, startup);
        } catch (const wchar_t* reason) {
            if (!startup) throw;
            next.incomplete = true;
            archives::RecordBlock(patch.rule.id,reason);
        } catch (const fs::filesystem_error&) {
            if (!startup) throw;
            next.incomplete = true;
            archives::RecordBlock(patch.rule.id,L"Patch files unavailable");
        }
    }
    next.CheckOther(bin.parent_path().parent_path() / L"Mods", owned, startup);
    next.CheckOther(owned.parent_path(), owned, startup);
    next.merged=PrepareMerges(bin,next.sources,next.files,startup ? &next.groups : nullptr);
    for (const auto& [id,group] : next.groups) {
        if (group.failed || std::any_of(group.members.begin(),group.members.end(),
                [&](const auto& member){ return next.rejected.count(member); })) {
            next.incomplete = true;
            next.rejected.insert(id);
            archives::RecordBlock(id,L"Data Object merge unavailable.");
        }
    }
    return next;
}
}

// Unreal already enumerated Paks before its first mount callback. Supply
// newly installed packages to that same loader without touching the scan
// directory. Existing deployed sets keep their single native mount.
void MountInstalledArchives(Registry& mods, const MountSource& mount) {
    const auto bin = GameBin();
    std::map<std::wstring,Mod*> pending;
    for (auto& mod : mods) {
        const auto& m = mod.manager;
        if (m.type != Package::Archive || m.automatic.loose) continue;
        const auto& enabled = mod.fields[m.first];
        if (enabled.saved && !enabled.active) pending.emplace(mod.id, &mod);
    }
    if (pending.empty()) return;
#ifdef RF_DLL_ONLY
    const auto plan = Prepare(bin, mods, true);
    std::map<std::wstring,unsigned> ranks;
    unsigned priority = 3;
    for (auto index : Resolve(mods).order) {
        const auto& mod = mods[index];
        if (mod.manager.type == Package::Archive) ranks.emplace(mod.id, ++priority);
    }
    std::map<uint64_t,fs::path> mounted;
    auto failed = plan.rejected;
    bool incomplete = plan.incomplete || !failed.empty();
    for (const auto& [id, name] : plan.mounts) {
        if (!pending.count(id) || failed.count(id) || plan.rejectedPatches.count(name)) continue;
        auto& mod = *pending.at(id);
        const auto patch = plan.patchInputs.find(name);
        const bool base = patch == plan.patchInputs.end();
        const auto& inputs = base ? mod.manager.requiresIds : patch->second;
        const auto missing = std::find_if(inputs.begin(),inputs.end(),
            [&](const auto& input) { return failed.count(input); });
        const auto& pak = plan.files.at(name);
        std::wstring reason;
        if (missing != inputs.end()) reason = L"Unavailable prerequisite " + *missing;
        else try {
            const auto toc = plan.files.find(fs::path(name).replace_extension(L".utoc"));
            const auto container = toc == plan.files.end() ? 0 : Container(toc->second);
            if (mounted.count(container)) {
                if (!archives::SameFiles(mounted.at(container),pak))
                    reason = L"Duplicate IoStore container";
            } else if (!mount(pak, base ? ranks.at(id) : ++priority, container)) {
                reason = L"Managed archive or patch rejected";
            } else if (container && container!=UINT64_MAX) mounted.emplace(container,pak);
        } catch (const wchar_t* error) { reason = error; }
        catch (...) { reason = L"Archive mount failed"; }
        if (!reason.empty()) {
            incomplete = true;
            if (base) failed.insert(id);
            archives::RecordBlock(pak.filename().wstring(), reason);
            Trace("Installed archive rejected id=%ls reason=%ls", id.c_str(), reason.c_str());
            if (base && plan.groups.count(id)) {
                for (const auto& member : plan.groups.at(id).members) {
                    failed.insert(member);
                    if (member!=id) archives::RecordBlock(member,L"Data Object merge interrupted.");
                }
            }
            continue;
        }
        // A successful native mount cannot be rolled back by a later failure.
        if (base) {
            for (auto& field : mod.fields) if (field.command != Command::None) field.active = field.saved;
            CacheManagement(mod);
        }
    }
    Require(!incomplete, L"One or more managed archives could not start");
    mountedMerges = plan.merged;
#else
    const auto plan = Prepare(bin, mods);
    unsigned priority = 3;
    for (const auto& [id, name] : plan.mounts) {
        ++priority;
        const auto found = pending.find(id);
        if (found == pending.end()) continue;
        auto& mod = *found->second;
        const auto& pak = plan.files.at(name);
        const auto toc = plan.files.find(fs::path(name).replace_extension(L".utoc"));
        const auto container = toc == plan.files.end() ? 0 : Container(toc->second);
        if (!mount(pak, priority, container)) {
            Trace("Installed archive rejected id=%ls", id.c_str());
            pending.erase(found);
            continue;
        }
        for (auto& field : mod.fields) if (field.command != Command::None) field.active = field.saved;
        CacheManagement(mod);
        Trace("Installed archive mounted id=%ls", id.c_str());
    }
#endif
}

// Called when Options builds its snapshot. Revalidate even if the user
// updated the managed packages outside the game without toggling a mod.
bool RefreshMerges(const fs::path& bin,const Registry& mods,std::wstring& error) {
    try {
#ifdef RF_DLL_ONLY
        if (mountedMerges.empty() && !fs::exists(bin/"reFramework/Merges")) return false;
        return Prepare(bin,mods).merged != mountedMerges;
#else
        auto report=Root(bin)/"merged.txt";
        if (!fs::exists(report) && !fs::exists(bin/"reFramework/Merges")) return false;
        auto next=Prepare(bin,mods);
        std::string previous;
        if (fs::exists(report)) {
            Plain(report);
            Require(fs::file_size(report)<32768,L"Invalid merge report");
            std::ifstream in(report);
            for (std::string line;std::getline(in,line);) previous+=line+"\n";
            Require(in.eof(),L"Cannot read merge report");
        }
        return previous!=next.merged;
#endif
    } catch (const wchar_t* message) { error=message; }
    catch (...) {
        error=LastMergeError();
        if (error.empty()) error=L"Cannot validate the Data Object deployment";
    }
    return false;
}

void ActiveArchives(Registry& mods, const fs::path& bin) {
    Deployment current;
    if (std::none_of(mods.begin(), mods.end(), [](const Mod& m) { return m.manager.type == Package::Archive; })) return;
    try { current.Read(Root(bin), false); } catch (...) { current.state.clear(); }
    for (auto& m : mods) if (m.manager.type == Package::Archive) {
        if (m.manager.automatic.loose) continue;
        auto it = current.state.find(m.id);
        auto first = m.manager.first;
        m.fields[first].active = it != current.state.end();
        if (it == current.state.end()) continue;
        auto& order = m.fields[first + 1];
        if (order.Contains(it->second.first)) order.active = it->second.first;
        auto& last = m.fields.back();
        if (last.command == Command::Variant && last.Contains(it->second.second)) last.active = it->second.second;
    }
}

bool CheckArchives(const fs::path& bin, const Registry& mods, std::wstring& reason) {
    try { Prepare(bin, mods); return true; }
    catch (const wchar_t* error) { reason = error; }
    catch (...) {
        reason=LastMergeError();
        if (reason.empty()) reason=L"Cannot validate archives";
    }
    return false;
}

// Called by the companion only after the game has exited. Stage on the
// same volume outside Paks. Keep previous data outside the game's scan.
bool ApplyArchives(const fs::path& bin, const Registry& mods, const std::function<bool()>& commit) {
    try {
        auto next = Prepare(bin, mods);
        auto owned = Root(bin);
        auto end = bin.parent_path().parent_path();
        static std::atomic<unsigned> sequence{};
        auto suffix = std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(GetCurrentProcessId()) +
                      L"-" + std::to_wstring(++sequence);
        auto stage = end / (L"reFramework-stage-" + suffix);
        auto backup = end / (L"reFramework-backup-" + suffix);
        Require(fs::create_directory(stage));
        next.Write(stage);
        const bool replace = fs::exists(owned);
        if (replace) fs::rename(owned, backup);
        try {
            fs::rename(stage, owned);
            // A directory switch and its archives must advance together.
            if (commit && !commit()) {
                fs::rename(owned, stage);
                throw std::runtime_error("library commit failed");
            }
        } catch (...) {
            if (replace) fs::rename(backup, owned);
            throw;
        }
        return true;
    } catch (...) { return false; }
}
}
