#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ArchiveService.h"
#include "Management.h"
#include "Libraries.h"
#include "ArchiveIntegrity.h"
#include "Startup.h"
#include "ArchiveFixture.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings;
using namespace settings::mcm;

namespace {
using archive_fixture::Write;
using cooked::Set;
using Fixture = archive_fixture::Container;

void TestHeaders(const fs::path& file) {
    auto inspect = [&](const Fixture& f) {
        f.Save(file);
        return archives::CheckArchive(file.c_str(),true);
    };
    Fixture valid;
    auto ok = inspect(valid);
    assert(!ok.error && !ok.limited);
    auto bad = valid;
    bad.data.back() ^= 1;
    assert(inspect(bad).error); // Adler-32
    bad = valid;
    bad.data[2] = 7; // reserved DEFLATE block type
    assert(inspect(bad).error);
    bad = valid;
    bad.data.pop_back();
    assert(inspect(bad).error); // physical truncation
    bad = valid;
    Set(bad.toc,156,65536,5,true);
    assert(inspect(bad).error); // past virtual end
    bad = valid;
    bad.toc[177]=2;
    assert(inspect(bad).error); // nonexistent codec slot
    bad = valid;
    bad.toc[174]=45;
    assert(inspect(bad).error); // wrong decoded size
    bad = valid;
    bad.toc.resize(150);
    assert(inspect(bad).error);
    bad = valid;
    bad.toc[16]=9;
    auto unsupported = inspect(bad);
    assert(!unsupported.error && unsupported.limited);
    bad = valid;
    memcpy(bad.toc.data()+178,"Oodle",6);
    unsupported = inspect(bad);
    assert(!unsupported.error && unsupported.limited);
    bad.data.clear();
    assert(inspect(bad).error);

    Fixture raw;
    raw.toc[16]=2;
    raw.toc[177]=0;
    raw.toc[171]=44;
    raw.data.assign(44,0);
    raw.data[0]=17;
    raw.data[20]=8;
    ok = inspect(raw);
    assert(!ok.error && !ok.limited);
    raw.data[0]=18;
    assert(inspect(raw).error);
    raw.data[0]=17;
    Set(raw.data,8,0xffffffff);
    assert(inspect(raw).error);
    Set(raw.data,8,0);
    Set(raw.data,16,0xffffffff);
    assert(inspect(raw).error);
}

int loads{}, prepares{}, completed{};
std::wstring replacement;
int Prepare(void*,const RF_Request*,RF_Choice* choice) {
    ++prepares;
    if (replacement.empty()) return RF_PASS;
    choice->replacement = replacement.c_str();
    return RF_REPLACE;
}
void Complete(void*,const RF_Request*,void*,int outcome,const wchar_t* path) {
    assert(!path && outcome==(completed==0 ? RF_INVALID : RF_REJECTED));
    ++completed;
}
uintptr_t Load(void*,const wchar_t*) { ++loads; return 1; }
}

int main() {
    const auto bin=GameBin();
    const auto source=bin/"renamed.pak";
    Fixture broken;
    broken.data.assign(26,0);
    broken.data[0]=0x8c;
    broken.data[1]=6;
    Set(broken.toc,171,26,3);
    broken.Save(source);
    TestHeaders(bin/"fixture.pak");
    startup::Enable();
    const auto recovery = ProfileHome(bin)/"Recovery";
    fs::create_directories(recovery);
    std::ofstream(recovery/"last-good.txt") << "previous";
    RF_Handler handler{sizeof(RF_Handler),"test.validator",0,1,nullptr,Prepare,Complete,nullptr};
    assert(RF_GetArchives(1)->add(&handler));
    RF_Request request{sizeof(RF_Request),RF_LOOSE_ARCHIVE,3,1,source.c_str(),L"renamed.pak",17};
    int result{};
    if (archives::Route(request,Load,nullptr,result) || loads) {
        std::puts("FAIL - invalid Zlib header reached the native mount callback");
        return 1;
    }
    assert(result==RF_INVALID && !prepares);
    for (auto origin : {RF_PLUGIN_ARCHIVE,RF_MANAGED_ARCHIVE}) {
        request.origin=origin;
        assert(!archives::Route(request,Load,nullptr,result) && result==RF_INVALID);
    }
    assert(archives::BlockedArchives().size()==1 && !prepares);
    // A failed claim cannot poison the next archive with this container ID.
    const auto valid=bin/"valid.pak";
    Fixture{}.Save(valid);
    request.source=valid.c_str();
    request.originalName=L"valid.pak";
    // A missing replacement sibling must still be rejected when the source is valid.
    const auto missing=bin/"missing.pak";
    Write(missing,{'p'});
    replacement=missing;
    assert(!archives::Route(request,Load,nullptr,result) && result==RF_INVALID);
    assert(!loads && prepares==1 && completed==1);
    replacement=source;
    assert(!archives::Route(request,Load,nullptr,result) && result==RF_INVALID);
    assert(!loads && prepares==2 && completed==2);
    replacement.clear();
    const auto retry=bin/"retry.pak";
    Fixture{}.Save(retry);
    request.source=retry.c_str();
    request.originalName=L"retry.pak";
    assert(archives::Route(request,Load,nullptr,result) && result==RF_MOUNTED && loads==1);
    const auto plain=bin/"plain.pak";
    Write(plain,{'p'});
    request={sizeof(RF_Request),RF_LOOSE_ARCHIVE,3,0,plain.c_str(),L"plain.pak",0};
    assert(archives::Route(request,Load,nullptr,result) && loads==2);
    assert(Digest(source)==Digest(plain));
    assert(fs::file_size(bin/"renamed.ucas")==26);
    BootMods();
    assert(!startup::TitleReady() && startup::Incomplete());
    assert(!fs::file_size(recovery/"startup.txt"));
    assert(ReadConfig(recovery/"last-good.txt")=="previous");
    Registry pages;
    AddCompatibilityPage(pages,bin);
    assert(!pages.empty() && pages[0].id==L"@compatibility");
    const auto& rows = pages[0].fields;
    assert(rows.size()>=3 && rows[0].choices[0]==L"Incomplete");
    assert(rows[1].label==L"renamed" && rows[1].choices[0]==L"Blocked");
    assert(rows[1].help.find(L"Zlib")!=std::wstring::npos);
    assert(rows[2].help.find(L"replacement")!=std::wstring::npos);
    std::puts("Archive integrity, replacement veto, Compatibility, and checkpoint preservation passed");
}
