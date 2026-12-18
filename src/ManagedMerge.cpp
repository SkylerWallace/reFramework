#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ManagedMerge.h"
#include "Management.h"
#include "Settings.h"
#include "../tools/Cooked.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>

namespace settings::mcm {
namespace {
namespace fs = std::filesystem;
using cooked::Check;
std::mutex failureMutex;
std::wstring lastFailure;

void Record(const std::string& message) {
    std::lock_guard<std::mutex> guard(failureMutex);
    lastFailure.assign(message.begin(),message.end());
}

void Plain(const fs::path& path) {
    auto attr=GetFileAttributesW(path.c_str());
    Check(attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_REPARSE_POINT),
          "Missing or linked Data Object path");
}

std::string Hash(const fs::path& path) {
    Plain(path);
    auto value=Digest(path);
    Check(value.size()==64,"Unable to verify Data Object file");
    std::string hex;
    for (auto c : value) hex+=static_cast<char>(c);
    return hex;
}

constexpr const wchar_t* extensions[]={L".pak",L".utoc",L".ucas"};
struct Group {
    bool primary{};
    std::string build;
    std::vector<std::string> ids;
    std::vector<cooked::Source> inputs;
};

Group Select(const fs::path& path,const ArchiveSources& active) {
    Plain(path);
    Check(fs::file_size(path)<=2048,"Merge profile too large");
    std::ifstream in(path);
    Group group;
    std::set<std::string> listed;
    Check(bool(in>>group.build) && group.build.size()==64,"Expected target game SHA-256");
    bool primary=false;
    for (std::string id; in>>id;) {
        Check(id.size()<=64 && id.front()!='.' && id.back()!='.' &&
              id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==id.npos &&
              listed.insert(id).second && listed.size()<=8,"Invalid merge mod ID");
        auto found=active.find(std::wstring(id.begin(),id.end()));
        if (found==active.end()) continue;
        if (listed.size()==1) primary=true;
        group.ids.push_back(id);
        group.inputs.push_back({path.parent_path()/id,found->second});
    }
    Check(in.eof() && listed.size()>=2,"Expected primary and secondary mod IDs");
    group.primary = primary;
    return group;
}

// Account for the exact baselines and complete archive sets, even PAKs.
// Bump this tag whenever the cooked writer or its acceptance rules change.
std::string Key(const Group& group) {
    std::string material="RF-cooked-1\n"+group.build+"\n";
    for (size_t i=0;i<group.inputs.size();++i) {
        const auto& input=group.inputs[i];
        material+=group.ids[i]+"\n"+input.archive.filename().u8string()+"\n";
        for (auto ext : extensions) material+=Hash(fs::path(input.archive).replace_extension(ext));
        Plain(input.baseline);
        for (auto name : {"BattlePlayerParameter","PlayerParameter","PlayerTable","CharaSpec"}) {
            auto file=input.baseline/(std::string(name)+".uasset");
            if (fs::exists(file)) material+=std::string(name)+Hash(file);
        }
        material+="\n";
    }
    auto bytes=cooked::ChunkHash(cooked::Bytes(material.begin(),material.end()));
    std::string key;
    constexpr char hex[]="0123456789abcdef";
    for (auto b : bytes) { key+=hex[b>>4]; key+=hex[b&15]; }
    return key;
}

std::string Outputs(const Group& group,const fs::path& dir) {
    std::string hashes;
    for (const auto& input : group.inputs)
        for (auto ext : extensions)
            hashes+=Hash(dir/input.archive.filename().replace_extension(ext));
    return hashes;
}

std::string Generate(const fs::path& cache,const Group& group,ArchiveFiles& files) {
    auto key=Key(group);
    auto dir=cache/key;
    const bool reused=fs::exists(dir);
    if (!reused) {
        static std::atomic<unsigned> sequence{};
        auto temp=cache/("new-"+std::to_string(GetCurrentProcessId())+"-"+
                         std::to_string(GetTickCount64())+"-"+std::to_string(++sequence));
        auto names=cooked::MergeArchives(temp,group.inputs);
        Check(key==Key(group),"Merge inputs changed during generation");
        std::ofstream receipt(temp/"verified.txt");
        receipt<<key<<" "<<Outputs(group,temp)<<"\n";
        for (auto& name : names) receipt<<name<<" ";
        receipt.close();
        Check(bool(receipt),"Cannot save merge verification");
        fs::rename(temp,dir);
    }
    Plain(dir);
    Plain(dir/"verified.txt");
    Check(fs::file_size(dir/"verified.txt")<4096,"Invalid merge cache receipt");
    std::ifstream receipt(dir/"verified.txt");
    std::string recorded,hashes,summary;
    Check(bool(receipt>>recorded>>hashes) && recorded==key && hashes==Outputs(group,dir),
          "Changed merge cache. Move the affected cache outside the game");
    for (std::string table;receipt>>table;) summary+=table+" ";
    Check(!summary.empty(),"Empty merge receipt");
    for (size_t i=0;i<group.inputs.size();++i) {
        summary+=(i ? " + " : "")+group.ids[i];
        auto& input=group.inputs[i];
        for (auto ext : extensions) {
            auto source=fs::path(input.archive).replace_extension(ext);
            auto it=std::find_if(files.begin(),files.end(),[&](const auto& e){return e.second==source;});
            Check(it!=files.end(),"Missing staged merge participant");
            it->second=dir/source.filename();
        }
    }
    Trace("MCM Data Object %s %s key=%s",reused ? "reused" : "generated",summary.c_str(),key.c_str());
    return key+" "+summary;
}
}

std::wstring LastMergeError() {
    std::lock_guard<std::mutex> guard(failureMutex);
    return lastFailure;
}

std::string PrepareMerges(const fs::path& bin,const ArchiveSources& sources,ArchiveFiles& files,MergeGroups* startup) {
    Record({});
    try {
        auto profiles=bin/"reFramework/Merges";
        if (!fs::exists(profiles)) return {};
        Plain(bin/"reFramework");
        Plain(profiles);
        auto cache=bin.parent_path().parent_path()/"reFramework-merge-cache";
        std::string build,report;
        std::set<std::string> members;
        size_t count{};
        std::set<fs::path> rules;
        for (auto& entry : fs::directory_iterator(profiles)) {
            if (entry.path().extension()!=".txt") continue;
            Check(++count<=32,"Too many merge profiles");
            rules.insert(entry.path());
        }
        for (auto& rule : rules) {
            auto group=Select(rule,sources);
            if (group.inputs.size()<2) continue;
            std::set<std::wstring> ids;
            for (const auto& id : group.ids) ids.emplace(id.begin(),id.end());
            if (startup)
                for (const auto& id : ids) (*startup)[id].members.insert(ids.begin(),ids.end());
            try {
                Check(group.primary,"Enable the merge primary first");
                for (auto& id : group.ids)
                    Check(members.insert(id).second,"Archive participates in two active merges");
                if (build.empty()) build=Hash(bin/"ff7rebirth_.exe");
                Check(group.build==build,"Game build changed. Verify the target Data Object baseline");
                fs::create_directory(cache);
                Plain(cache);
                auto staged=files;
                report+=Generate(cache,group,staged)+"\n";
                files.swap(staged);
            } catch (const std::exception& error) {
                if (!startup) throw;
                Record(error.what());
                Trace("MCM Data Object group rejected %.240s",error.what());
                for (const auto& id : ids) (*startup)[id].failed = true;
            }
        }
        // Overlapping profiles must never leave a partial group active.
        if (startup) {
            bool changed;
            do {
                changed=false;
                for (auto& [id,group] : *startup) {
                    if (!group.failed) continue;
                    for (const auto& member : group.members) {
                        auto& other=startup->at(member);
                        if (!other.failed) { other.failed=true; changed=true; }
                    }
                }
            } while (changed);
        }
        return report;
    } catch (const std::exception& error) {
        Record(error.what());
        Trace("MCM Data Object blocked %.240s",error.what());
        throw;
    }
}
}
