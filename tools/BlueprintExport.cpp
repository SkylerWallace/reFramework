// Offline exporter for Rebirth v2 plugin metadata. Never link the codec
// or this program into the game. Source mod files are opened read-only.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "BlueprintData.h"
#include "BlueprintArchive.h"
#include "Cooked.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#pragma comment(lib,"bcrypt.lib")

namespace {
using namespace cooked;
using namespace settings::mcm;
using settings::blueprint_archive::Toc;
using settings::blueprint_archive::Read;

struct Decoder {
    fs::path dll;
    HMODULE handle{};
    ~Decoder() { if (handle) FreeLibrary(handle); }

    void Expand(const Bytes& compressed,uint8_t* dest,size_t size) {
        if (!handle) {
            auto name=dll.filename().wstring();
            Check(dll.is_absolute() && dll.has_root_name() &&
                  name.rfind(L"oo2core_",0)==0 && dll.extension()==L".dll" &&
                  fs::is_regular_file(dll),"Provide an absolute path to a trusted oo2core DLL");
            handle=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            Check(handle!=nullptr,"Cannot load the specified codec");
        }
        using Decompress=intptr_t(*)(const void*,intptr_t,void*,intptr_t,int,int,int,
            void*,intptr_t,void*,void*,void*,intptr_t,int);
        auto symbol=GetProcAddress(handle,"OodleLZ_Decompress");
        Check(symbol!=nullptr,"Missing Oodle decompressor");
        Decompress decompress;
        static_assert(sizeof(symbol)==sizeof(decompress));
        std::memcpy(&decompress,&symbol,sizeof symbol);
        Check(decompress(compressed.data(),compressed.size(),dest,size,
                         1,1,0,nullptr,0,nullptr,nullptr,nullptr,0,3)==intptr_t(size),
              "Oodle metadata read failed");
    }
};

void Save(const fs::path& output,const Tables& files) {
    auto stage=output;
    stage+=L".partial";
    Check(fs::create_directory(stage),"Output staging name is in use");
    for (const auto& [name,bytes] : files) {
        auto path=stage/name;
        std::ofstream out(path,std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        out.close();
        Check(out && Read(path)==bytes,"Cannot verify written metadata");
    }
    fs::rename(stage,output);
}

std::wstring Line(std::wstring value) {
    for (auto& c : value) if (c<32 || c==127) c=L' ';
    return value;
}
}

int wmain(int argc,wchar_t** argv) {
    try {
        Check(argc==4,"Usage: reFrameworkBlueprintExport source.utoc trusted-oo2core.dll|- new-directory");
        fs::path source=argv[1], output=fs::absolute(argv[3]);
        Check(source.extension()==L".utoc" && fs::is_regular_file(fs::path(source).replace_extension(".pak")),
              "Expected .utoc with matching .pak");
        Check(!output.filename().empty() && !fs::exists(output),"Choose a new output directory");
        Toc toc(source);
        std::ifstream file(source.replace_extension(".ucas"),std::ios::binary);
        Check(file.is_open(),"Missing companion UCAS");
        Decoder decoder{argv[2]};
        BlueprintData data;
        Tables files;
        for (auto& [name,index] : toc.entries) {
            auto bytes=toc.Extract(index,file,decoder);
            Check(ReadBlueprintData(bytes,data),"Invalid or unsupported Blueprint data");
            files.emplace(name,std::move(bytes));
        }
        Save(output,files);
        std::wcout<<L"Verified exports "<<files.size()<<L"\nName "<<Line(data.name)
                  <<L"\nVersion "<<Line(data.version)<<L"\nAuthor "<<Line(data.author)<<L'\n';
        for (const auto& option : data.options)
            std::wcout<<Line(option.id)<<L" | "<<Line(option.label)<<L" = "<<Line(option.value)<<L'\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
