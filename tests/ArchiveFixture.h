#pragma once
#include "../tools/Cooked.h"
#include <cassert>
#include <cstring>
#include <fstream>

namespace archive_fixture {
namespace fs = std::filesystem;
using cooked::Bytes;
using cooked::Set;

inline void Write(const fs::path& file, const Bytes& bytes) {
    std::ofstream out(file,std::ios::binary);
    assert(out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
}

// One 44-byte UE4 container header. The fixture uses no game or mod assets.
struct Container {
    Bytes toc = Bytes(144+22+12+32+33);
    Bytes data{120,156,19,100,192,4,28,96,50,229,32,186,56,0,23,177,1,63};

    Container() {
        memcpy(toc.data(), "-==--==--==--==-",16);
        toc[16]=3;
        Set(toc,20,144);
        Set(toc,24,1);
        Set(toc,28,1);
        Set(toc,32,12);
        Set(toc,36,1);
        Set(toc,40,32);
        Set(toc,44,65536);
        Set(toc,52,1);
        Set(toc,56,17,8);
        toc[80]=9;
        Set(toc,144,17,8);
        toc[155]=10;
        Set(toc,161,44,5,true);
        Set(toc,171,data.size(),3);
        Set(toc,174,44,3);
        toc[177]=1;
        memcpy(toc.data()+178,"Zlib",4);
    }
    void Save(fs::path file) const {
        Write(file,{'p'});
        Write(file.replace_extension(".utoc"),toc);
        Write(file.replace_extension(".ucas"),data);
    }
};
}
