#pragma once
// One bounded IoStore reader for the offline exporter and the approved
// client host. Each caller supplies its own decoder. No DLL loading here.
#include <windows.h>
#include <bcrypt.h>
#include "../tools/Cooked.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#pragma comment(lib,"bcrypt.lib")

namespace settings::blueprint_archive {
using namespace cooked;
using Entries=std::map<std::string,size_t>;
constexpr size_t Block=65536;

inline Bytes Read(const fs::path& path) {
    auto size=fs::file_size(path);
    Check(size && size<=16*1024*1024,"Unsupported file size");
    Bytes bytes(size);
    std::ifstream file(path,std::ios::binary);
    Check(bool(file.read(reinterpret_cast<char*>(bytes.data()),size)),"Truncated file");
    return bytes;
}

// The directory index is data only. Its paths never determine output paths.
// Resolve metadata and optionally one reviewed actor by exact name.
inline Entries Metadata(const Bytes& index,const std::string& actor={}) {
    size_t pos{};
    auto take=[&](size_t count) {
        Bounds(index,pos,count);
        pos+=count;
        return pos-count;
    };
    auto count=[&](){
        auto value=Get(index,take(4));
        Check(value<=131072,"Directory index too large");
        return value;
    };
    auto text=[&]() {
        auto n=static_cast<int32_t>(Get(index,take(4)));
        Check(n>=-4096 && n<=4096,"Invalid index string");
        if (n<=0) {
            take(size_t(-n)*2); // supported filenames are ASCII
            return std::string{};
        }
        auto start=take(n);
        Check(!index[start+n-1],"Unterminated name");
        return std::string(reinterpret_cast<const char*>(index.data()+start),n-1);
    };
    text(); // mount
    take(count()*16);
    auto files=count();
    auto first=take(files*12);
    auto names=count();
    std::vector<std::string> strings;
    for (size_t i=0;i<names;++i) strings.push_back(text());
    Entries entries;
    for (size_t i=0;i<files;++i) {
        auto name=strings.at(Get(index,first+i*12));
        if (name!="DA_ModConfig.uasset" && name!="DA_ModMetaData.uasset" && (actor.empty() || name!=actor)) continue;
        Check(entries.emplace(name,Get(index,first+i*12+8)).second,"Ambiguous metadata file");
    }
    Check(!entries.empty(),"No supported metadata in this container");
    return entries;
}

// Rebirth Zen package graph. A filename or a string inside a Blueprint is
// insufficient. Walk every imported package and its bundle arcs, requiring
// an exact graph boundary. This ID names /FF7RML/Classes/BP_ModActor in
// the independent provider. It identifies an asset, not executable code.
inline bool ImportsModActor(const Bytes& actor) {
    constexpr uint64_t parent=0x99ac055ead9c7a4cULL;
    if (actor.size()<64) return false;
    size_t pos=Get(actor,52), length=Get(actor,56);
    if (pos<64 || length<4 || pos>actor.size() || length>actor.size()-pos) return false;
    const auto end=pos+length;
    auto imports=Get(actor,pos);
    pos+=4;
    bool found=false;
    for (size_t i=0;i<imports;++i) {
        if (end-pos<12) return false;
        const auto id=Get(actor,pos,8), arcs=Get(actor,pos+8);
        pos+=12;
        if (arcs>(end-pos)/8) return false;
        pos+=8*arcs;
        if (id==parent) found=true;
    }
    return found && pos==end;
}

struct Toc {
    Bytes b;
    size_t chunks{},blocks{},blockStart{},metadata{},methods{};
    Entries entries;
    explicit Toc(const fs::path& path,const std::string& actor={}) : b(Read(path)) {
        Bounds(b,0,144);
        auto flags=Get(b,80);
        Check(!std::memcmp(b.data(),"-==--==--==--==-",16) && Get(b,16)==2 &&
              Get(b,20)==144 && Get(b,32)==12 && Get(b,44)==Block && Get(b,52)<=1 &&
              (flags==8 || flags==9),"Expected unsigned, unencrypted, single-part v2 IoStore");
        chunks=Get(b,24);
        blocks=Get(b,28);
        methods=Get(b,36);
        Check(chunks && blocks && methods<=1,"Invalid chunk counts or unsupported codec");
        blockStart=144+22*chunks;
        auto codec=blockStart+12*blocks;
        auto directory=codec+methods*Get(b,40);
        metadata=directory+Get(b,48);
        Check(metadata+chunks*33==b.size(),"Invalid IoStore sections");
        if (methods) {
            Bounds(b,codec,32);
            Check(Get(b,40)==32 && !_strnicmp(reinterpret_cast<const char*>(b.data()+codec),
                                              "oodle",6),"Expected Oodle codec");
        }
        entries=Metadata(Slice(b,directory,metadata-directory),actor);
    }

    template<class Decoder>
    Bytes Extract(size_t i,std::ifstream& file,Decoder& decoder) const {
        Check(i<chunks && Get(b,152+12*i,4,true)==2,"Expected export bundle");
        const auto span=144+12*chunks+10*i;
        auto offset=Get(b,span,5,true), length=Get(b,span+5,5,true);
        Check(length && length<=1024*1024 && !(offset%Block) &&
              offset+length<=blocks*Block,"Invalid metadata range");
        Bytes output(length);
        for (size_t at=0;at<length;at+=Block) {
            auto pos=blockStart+12*((offset+at)/Block);
            auto physical=Get(b,pos,5), packed=Get(b,pos+5,3);
            auto size=Get(b,pos+8,3), method=Get(b,pos+11,1);
            Check(packed && packed<=Block*2 && size==std::min(Block,length-at) &&
                  method<=methods,"Invalid block");
            Bytes buffer(packed);
            file.seekg(physical);
            Check(bool(file.read(reinterpret_cast<char*>(buffer.data()),packed)),"Truncated UCAS");
            if (method) decoder.Expand(buffer,output.data()+at,size);
            else {
                Check(packed==size,"Mismatched raw block");
                std::copy(buffer.begin(),buffer.end(),output.begin()+at);
            }
        }
        auto expected=Slice(b,metadata+33*i,20);
        Bytes sha1(20);
        Check(!BCryptHash(BCRYPT_SHA1_ALG_HANDLE,nullptr,0,output.data(),ULONG(length),
                          sha1.data(),ULONG(sha1.size())),"Cannot verify chunk");
        Check(sha1==expected || ChunkHash(output)==expected,"Metadata hash mismatch");
        return output;
    }
};

}
