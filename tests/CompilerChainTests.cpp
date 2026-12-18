#include "CompilerChain.h"
#include "Management.h"
#include "Profiles.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings {
void Trace(const char*, ...) {}
void Start() {}
void Stop() {}
}

int main(int argc, char** argv) {
    using namespace settings::mcm;
    namespace chain = settings::compiler;
    assert(argc==2);
    const std::string mode = argv[1];
    const auto bin = GameBin();
    std::ofstream(bin/"reFramework.portable");
    const auto file = bin/"reLink.next.dll";
    const auto home = ProfileHome(bin);
    fs::create_directories(home);
    if (mode!="absent") {
        fs::copy_file(mode=="wrong" ? "LegacyExample.asi" : mode=="self" ?
            "DllOnly/D3DCompiler_43.dll" : "CompilerProxy.dll",file);
        if (mode!="unapproved") {
            const auto digest=Digest(file);
            assert(digest.size()==64);
            std::ofstream(home/"reLink.next.sha256") << (mode=="changed" ? std::string(64,'0') :
                fs::path(digest).u8string()) << (mode=="extra" ? "!" : "") << "\n";
        }
    }
    if (mode=="preloaded") assert(LoadLibraryW(file.c_str()));
    assert(!chain::Next());
    chain::Start(mode=="safe");
    chain::Start(false);
    const auto status=chain::Current();
    if (status.value) {
        Registry pages;
        AddCompatibilityPage(pages,bin);
        assert(!pages.empty() && !pages.front().fields.empty());
        const auto& row=pages.front().fields.front();
        assert(row.label==L"Compiler loader" && row.choices.front()==status.value);
    }
    if (mode=="valid") {
        assert(chain::Next() && !wcscmp(status.value,L"Loaded"));
        assert(D3DDisassemble(nullptr,0,0,nullptr,nullptr)==S_FALSE);
    } else {
        assert(!chain::Next());
        assert((GetModuleHandleW(file.c_str())!=nullptr)==(mode=="preloaded"));
        if (mode=="absent") assert(!status.value);
        else assert(!wcscmp(status.value,mode=="safe" ? L"Safe mode" : L"Blocked"));
    }
    printf("Compiler chain %s passed\n",argv[1]);
}
