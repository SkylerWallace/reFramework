#include "Cooked.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>

namespace cooked {
namespace {
constexpr size_t Block=65536;
constexpr size_t MaxBytes=256*1024*1024;
// IoStore package IDs of /Game/DataObject/Resident/<name>. The export
// reader also checks the package name and the object name independently.
const std::map<uint64_t,std::string> supported{
    {0x37b3802b79f5ad6aULL,"BattlePlayerParameter"},
    {0x35d1508ea572e86bULL,"PlayerParameter"},
    {0x94721320a00d5825ULL,"PlayerTable"},
    {0x726ef95c69149a89ULL,"CharaSpec"}
};

Bytes Read(const fs::path& p, size_t limit) {
    auto n=fs::file_size(p);
    Check(n && n<=limit,"Invalid or oversized file");
    Bytes b(n);
    std::ifstream in(p,std::ios::binary);
    Check(bool(in.read(reinterpret_cast<char*>(b.data()),n)),"Cannot read complete file");
    return b;
}

struct Chunk { size_t span, first, length, hash; };

class Archive {
    size_t blocks{};
    Bytes toc, data;

    size_t Position(const Chunk& c) const { return Get(toc,c.first,5); }
public:
    fs::path source;
    uint64_t container;
    std::map<uint64_t,Chunk> exports;
    Archive(fs::path p) : source(p) {
        Check(p.extension()==L".utoc","Expected .utoc input");
        toc=Read(p,16<<20);
        data=Read(p.replace_extension(".ucas"),MaxBytes);
        Check(fs::is_regular_file(p.replace_extension(".pak")),"Missing companion pak");
        constexpr char magic[]="-==--==--==--==-";
        Bounds(toc,0,144);
        Check(std::equal(magic,magic+16,toc.begin()) && Get(toc,16)==2 && Get(toc,20)==144 &&
              Get(toc,32)==12 && !Get(toc,36) && Get(toc,44)==Block && Get(toc,52)==1 &&
              Get(toc,80)==8,"Requires raw, unsigned, single-part IoStore v2");
        container=Get(toc,56,8);
        auto n=Get(toc,24), count=Get(toc,28);
        blocks=144+22*n;
        auto meta=blocks+count*12+Get(toc,48);
        Check(n && count && meta+n*33==toc.size(),"Invalid IoStore layout");
        std::vector<bool> claimed(count);
        bool header=false;
        for (size_t i=0; i<n; ++i) {
            auto id=Get(toc,144+12*i,8), type=Get(toc,152+12*i,4,true);
            auto span=144+12*n+10*i, offset=Get(toc,span,5,true), len=Get(toc,span+5,5,true);
            Check(!(offset%Block) && len && offset+len<=count*Block,"Invalid virtual chunk");
            for (size_t j=0; j<len; j+=Block) {
                auto index=(offset+j)/Block;
                Check(!claimed[index] && Get(toc,blocks+index*12+8)==std::min(Block,len-j),
                      "Overlapping or compressed blocks");
                claimed[index]=true;
            }
            Chunk chunk{span,blocks+12*(offset/Block),len,meta+33*i};
            if (type==10 && !header && id==container) header=true;
            else Check(type==2 && exports.emplace(id,chunk).second,"Unsupported chunk ID");
        }
        size_t end{};
        for (size_t i=0; i<count; ++i) {
            auto at=blocks+12*i;
            auto length=Get(toc,at+5,3);
            Check(claimed[i] && Get(toc,at,5)==end && length==Get(toc,at+8),
                  "Expected packed raw blocks");
            end+=length;
        }
        Check(header && end==data.size(),"Incomplete archive");
    }
    Bytes Extract(uint64_t id) const {
        auto& c=exports.at(id);
        auto bytes=Slice(data,Position(c),c.length);
        Check(ChunkHash(bytes)==Slice(toc,c.hash,20),"Data Object hash mismatch");
        return bytes;
    }
    void Replace(uint64_t id, const Bytes& bytes) {
        auto& c=exports.at(id);
        Check(!bytes.empty() && (bytes.size()-1)/Block==(c.length-1)/Block,
              "Merge changes block count. Repack manually");
        const size_t begin=Position(c);
        // Keep the directory index and all virtual block indices stable.
        data.erase(data.begin()+begin,data.begin()+begin+c.length);
        data.insert(data.begin()+begin,bytes.begin(),bytes.end());
        c.length=bytes.size();
        Set(toc,c.span+5,c.length,5,true);
        auto last=c.first+12*((c.length-1)/Block);
        auto size=(c.length-1)%Block+1;
        Set(toc,last+5,size,3);
        Set(toc,last+8,size,3);
        for (size_t at=last+12; at<blocks+12*Get(toc,28); at+=12)
            Set(toc,at,Get(toc,at-12,5)+Get(toc,at-7,3),5);
        auto digest=ChunkHash(bytes);
        std::copy(digest.begin(),digest.end(),toc.begin()+c.hash);
    }
    void Save(const fs::path& directory) const {
        auto path=directory/source.filename();
        auto write=[&](const Bytes& bytes) {
            Check(!fs::exists(path),"Duplicate output filename");
            std::ofstream out(path,std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
            out.close();
            Check(out && Read(path,MaxBytes)==bytes,"Output readback failed");
        };
        write(toc);
        path.replace_extension(".ucas");
        write(data);
        auto pak=source;
        fs::copy_file(pak.replace_extension(".pak"),path.replace_extension(".pak"));
    }
};

Bytes Baseline(fs::path root,const std::string& name) {
    return Read(fs::is_directory(root) ? root/(name+".uasset") : root,40<<20);
}
}

int Run(int argc, wchar_t** argv) {
    Check(argc>=7 && argc%2 && argc<=19,
          "Usage: reFrameworkMerge --cooked target-base new-folder primary.utoc author-base mod.utoc [...]");
    std::vector<Source> sources;
    for (int i=4; i<argc; i+=2)
        sources.push_back({argv[i==4 ? 2 : i-1],argv[i]});
    MergeArchives(fs::absolute(argv[3]),sources);
    return 0;
}

std::vector<std::string> MergeArchives(const fs::path& output, const std::vector<Source>& sources) {
    Check(sources.size()>=2 && sources.size()<=8,"Expected two to eight archive sets");
    Check(!fs::exists(output) && !output.filename().empty(),"Choose a new output directory");
    std::vector<Archive> mods;
    std::set<uint64_t> containers,seen;
    size_t total{};
    for (const auto& input : sources) {
        fs::path p=input.archive;
        total+=fs::file_size(fs::path(p).replace_extension(".ucas"));
        Check(total<=MaxBytes,"Input archives exceed 256 MiB");
        for (auto& mod : mods)
            Check(_wcsicmp(p.filename().c_str(),mod.source.filename().c_str())!=0,"Duplicate archive name");
        mods.emplace_back(p);
        auto& current=mods.back();
        Check(containers.insert(current.container).second,"Duplicate container ID");
        for (auto& [id,c] : current.exports)
            Check(seen.insert(id).second || (supported.count(id) && mods.front().exports.count(id)),
                  "Additional overlapping package needs a manual patch");
    }
    std::map<uint64_t,Bytes> merged;
    std::set<size_t> matched;
    for (auto& [id,name] : supported) {
        if (!mods.front().exports.count(id)) continue;
        std::vector<Layer> layers;
        for (size_t i=1; i<mods.size(); ++i) if (mods[i].exports.count(id)) {
            layers.push_back({Baseline(sources[i].baseline,name),mods[i].Extract(id)});
            matched.insert(i);
        }
        auto result=MergeTable(name,Baseline(sources.front().baseline,name),mods.front().Extract(id),layers);
        if (layers.empty()) continue;
        for (auto& mod : mods) if (mod.exports.count(id)) mod.Replace(id,result);
        merged.emplace(id,std::move(result));
    }
    Check(matched.size()+1==mods.size(),"Each additional mod must share a supported primary table");
    auto temp=output;
    temp+=L".partial";
    Check(fs::create_directory(temp),"Choose a fresh staging directory");
    for (auto& mod : mods) {
        mod.Save(temp);
        Archive check(temp/mod.source.filename());
        for (auto& [id,bytes] : merged) if (mod.exports.count(id))
            Check(check.Extract(id)==bytes,"Written archive failed verification");
    }
    fs::rename(temp,output);
    std::cout<<"Verified "<<merged.size()<<" shared tables in "<<mods.size()<<" new archive sets.\n";
    std::vector<std::string> names;
    for (const auto& item : merged) names.push_back(supported.at(item.first));
    return names;
}
}
