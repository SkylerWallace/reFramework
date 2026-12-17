// Disposable sibling game exercises the production IPC and normal-close gate.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Libraries.h"
#include "Updates.h"
#include <cstdio>
namespace settings { void Trace(const char*, ...) {} }
int main(int argc,char** argv) {
    using namespace settings::mcm;
    if (argc!=2) return 1;
    const std::string test=argv[1];
    if (test=="absent") return !updates::StartCompanion() && updates::Read().state==updates::None ? 0 : 11;
    if (!updates::StartCompanion()) return 1;
    for (int i=0; i<120; ++i) {
        const auto offer=updates::Read();
        if (offer.state==updates::None) { Sleep(25); continue; }
        if (offer.state==updates::Conflict) return test=="conflict" ? 0 : 2;
        if (offer.state==updates::ManagedOffline) {
            if (test!="offline" || !offer.managed || offer.version!=L"1.0.1") return 3;
            return updates::Read(offer.version).state==updates::ManagedOffline ? 0 : 10;
        }
        if (offer.state!=updates::Available || offer.version!=L"1.0.1") return 4;
        if (test=="decline") return 0;
        if (test=="silent") return 5;
        if (updates::Read(L"1.0.2").state != updates::Available) return 9;
        updates::Read(offer.version);
        if (test=="immediate") return 0;
        for (int tick=0;tick<160;++tick) {
            auto status=updates::Read().state;
            if (status==updates::Failed) return test=="damaged" ? 0 : 6;
            if (status==updates::Staged) return test=="crash" ? 42 : 0;
            Sleep(25);
        }
        return 7;
    }
    return test=="silent" ? 0 : 8;
}
