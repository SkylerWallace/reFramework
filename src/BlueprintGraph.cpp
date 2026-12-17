#include "Blueprints.h"
#include "../tools/Cooked.h"
#include <cstring>
#include <fstream>

namespace settings::mcm {
namespace {
using namespace cooked;
// Narrow compatibility path for one cooked child and one independent
// provider. No external codec runs in the game. The graph is read before
// either asset is requested from Unreal's synchronous loader.
Bytes ReadFile(const fs::path& file) {
    auto size=fs::file_size(file);
    Check(size>0 && size<=256*1024,"Unexpected Blueprint fixture size");
    Bytes bytes(size);
    Check(bool(std::ifstream(file,std::ios::binary).read(
        reinterpret_cast<char*>(bytes.data()),size)),"Cannot read Blueprint");
    return bytes;
}

struct GraphPackage {
    Bytes header, asset;
    uint64_t id{}, bundles{};
    explicit GraphPackage(const fs::path& toc) {
        auto b=ReadFile(toc);
        Bounds(b,0,212);
        Check(!std::memcmp(b.data(),"-==--==--==--==-",16) && Get(b,16)==2 &&
              Get(b,20)==144 && Get(b,24)==2 && Get(b,28)==2 && Get(b,32)==12 &&
              Get(b,44)==65536 && (Get(b,80)==8 || Get(b,80)==9) &&
              Get(b,152,4,true)==10 && Get(b,164,4,true)==2,"Unsupported Blueprint pair");
        auto data=ReadFile(fs::path(toc).replace_extension(".ucas"));
        auto chunk=[&](size_t index) {
            size_t span=168+10*index, block=188+12*index;
            auto length=Get(b,span+5,5,true);
            Check(Get(b,span,5,true)==65536*index && length && length<=65536 &&
                  !Get(b,block+11,1) && Get(b,block+5,3)==length &&
                  Get(b,block+8,3)==length,"Expected raw Blueprint block");
            return Slice(data,Get(b,block,5),length);
        };
        header=chunk(0);
        asset=chunk(1);
        id=Get(header,36,8);
        bundles=Get(header,60);
        Check(id && id==Get(b,156,8) && Get(header,0,8)==Get(b,144,8) &&
              Get(header,8)==1 && Get(header,32)==1 &&
              Get(header,48,8)==asset.size() && bundles && bundles<=256,
              "Mismatched package store");
        auto exports=Get(header,56);
        auto start=Get(asset,48), graph=Get(asset,52);
        Bounds(asset,graph,Get(asset,56));
        Check(exports && graph==start+8*(bundles+2*exports),"Invalid bundle table size");
        uint64_t entries=0;
        for (size_t i=0;i<bundles;++i) {
            Check(Get(asset,start+8*i)==entries,"Invalid bundle start");
            entries+=Get(asset,start+8*i+4);
        }
        Check(entries==2*exports,"Invalid bundle count");
    }
};
}

// Matching class names and object IDs alone cannot satisfy Unreal's
// scheduler. Every requested source and destination bundle must exist.
bool CompatibleGraphs(const std::filesystem::path& child,const std::filesystem::path& parent) {
    try {
        const GraphPackage a(child), b(parent);
        auto graph=cooked::Get(a.asset,52);
        if (a.id==b.id || cooked::Get(b.header,72) ||
            cooked::Get(b.asset,cooked::Get(b.asset,52)) ||
            cooked::Get(a.header,72)!=1 ||
            cooked::Get(a.header,72+cooked::Get(a.header,76),8)!=b.id ||
            cooked::Get(a.asset,graph)!=1 || cooked::Get(a.asset,graph+4,8)!=b.id) return false;
        auto count=cooked::Get(a.asset,graph+12);
        if (!count || 16+8*count!=cooked::Get(a.asset,56)) return false;
        for (size_t i=0;i<count;++i) {
            auto edge=graph+16+8*i;
            if (cooked::Get(a.asset,edge)>=b.bundles ||
                cooked::Get(a.asset,edge+4)>=a.bundles) return false;
        }
        return true;
    } catch (...) { return false; }
}
}
