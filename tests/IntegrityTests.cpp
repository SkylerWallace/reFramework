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
using archives::Verdict;
using Fixture = archive_fixture::Container;

void TestHeaders(const fs::path& file) {
    auto inspect = [&](const Fixture& f) {
        f.Save(file);
        return archives::CheckArchive(file.c_str(),true);
    };
    Fixture valid;
    auto ok = inspect(valid);
    assert(ok.verdict==Verdict::Pass && !ok.reason);
    auto bad = valid;
    bad.data.back() ^= 1;
    assert(inspect(bad).verdict==Verdict::Warn); // Adler-32
    bad = valid;
    bad.data[2] = 7; // reserved DEFLATE block type
    assert(inspect(bad).verdict==Verdict::Warn);
    bad = valid;
    bad.data.pop_back();
    assert(inspect(bad).verdict==Verdict::Block); // physical truncation
    bad = valid;
    Set(bad.toc,156,65536,5,true);
    assert(inspect(bad).verdict==Verdict::Block); // past virtual end
    bad = valid;
    Set(bad.toc,161,16,5,true);
    assert(inspect(bad).verdict==Verdict::Warn);
    bad.data.pop_back();
    assert(inspect(bad).verdict==Verdict::Block);
    bad = valid;
    bad.toc[177]=2;
    assert(inspect(bad).verdict==Verdict::Block); // nonexistent codec slot
    bad = valid;
    bad.toc[174]=45;
    assert(inspect(bad).verdict==Verdict::Warn); // decoded size cannot be verified
    bad = valid;
    bad.toc.resize(150);
    assert(inspect(bad).verdict==Verdict::Block);
    bad = valid;
    bad.toc[16]=9;
    auto unsupported = inspect(bad);
    assert(unsupported.verdict==Verdict::Warn);
    bad = valid;
    memcpy(bad.toc.data()+178,"Oodle",6);
    unsupported = inspect(bad);
    assert(unsupported.verdict==Verdict::Pass && unsupported.reason);
    bad.data.clear();
    assert(inspect(bad).verdict==Verdict::Block);

    // The second block runs off the UCAS even though the first cannot decode.
    bad = valid;
    Set(bad.toc,28,2);
    Set(bad.toc,161,65537,5,true);
    Set(bad.toc,174,65536,3);
    bad.toc.insert(bad.toc.begin()+178,12,0);
    Set(bad.toc,178,bad.data.size(),5);
    Set(bad.toc,183,1,3);
    Set(bad.toc,186,1,3);
    assert(inspect(bad).verdict==Verdict::Block);

    Fixture raw;
    raw.toc[16]=2;
    raw.toc[177]=0;
    raw.toc[171]=44;
    raw.data.assign(44,0);
    raw.data[0]=17;
    raw.data[20]=8;
    ok = inspect(raw);
    assert(ok.verdict==Verdict::Pass && !ok.reason);
    raw.data[0]=18;
    assert(inspect(raw).verdict==Verdict::Block);
    raw.data[0]=17;
    Set(raw.data,8,0xffffffff);
    assert(inspect(raw).verdict==Verdict::Block);
    Set(raw.data,8,0);
    Set(raw.data,16,26); // No room for the next table in this layout.
    assert(inspect(raw).verdict==Verdict::Warn);
    Set(raw.data,16,0xffffffff);
    assert(inspect(raw).verdict==Verdict::Block);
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
    Set(broken.toc,171,broken.data.size()+1,3); // Truncated physical block.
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
        std::puts("FAIL - truncated block reached the native mount callback");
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
    request.source=valid.c_str();
    request.originalName=L"valid.pak";
    assert(!archives::Route(request,Load,nullptr,result) && result==RF_SKIPPED && loads==1);
    Write(bin/"valid.ucas",{'x'});
    assert(!archives::Route(request,Load,nullptr,result) && result==RF_CONFLICT && loads==1);
    const auto summary=archives::ArchiveSummary();
    assert(summary.find("identical copies skipped=1")!=std::string::npos);
    assert(summary.find("Container ID already claimed by retry.pak")!=std::string::npos);
    const auto plain=bin/"plain.pak";
    Write(plain,{'p'});
    request={sizeof(RF_Request),RF_LOOSE_ARCHIVE,3,0,plain.c_str(),L"plain.pak",0};
    assert(archives::Route(request,Load,nullptr,result) && loads==2);
    assert(Digest(source)==Digest(plain));
    assert(fs::file_size(bin/"renamed.ucas")==broken.data.size());
    // A second scan in reverse order must not change the first plugin pass.
    auto plugin = [&](unsigned id, const wchar_t* name) {
        const auto file = bin/name;
        Fixture f;
        Set(f.toc,56,id,8);
        Set(f.toc,144,id,8);
        f.toc[155]=1; // No type 10 header.
        f.Save(file);
        RF_Request pack{sizeof(RF_Request),RF_PLUGIN_ARCHIVE,0,1,file.c_str(),name,id};
        return archives::Route(pack,Load,nullptr,result);
    };
    assert(plugin(18,L"B.pak") && plugin(19,L"A.pak") && loads==4);
    const auto prepared = prepares;
    assert(!plugin(19,L"A.pak") && result==RF_SKIPPED);
    assert(!plugin(18,L"B.pak") && result==RF_SKIPPED);
    assert(loads==4 && prepares==prepared);
    assert(archives::ArchiveSummary().find("repeated plugin requests skipped=2")!=std::string::npos);

    Fixture warning;
    warning.data.back() ^= 1;
    unsigned id=20;
    for (auto origin : {RF_LOOSE_ARCHIVE, RF_MANAGED_ARCHIVE, RF_PLUGIN_ARCHIVE}) {
        const auto trial=bin/(std::to_wstring(id)+L".pak");
        Set(warning.toc,56,id,8);
        Set(warning.toc,144,id,8);
        warning.Save(trial);
        const auto label=trial.filename();
        request={sizeof(RF_Request),uint32_t(origin),3,1,trial.c_str(),label.c_str(),id};
        assert(archives::Route(request,Load,nullptr,result) && result==RF_MOUNTED);
        assert(archives::BlockedArchives().back().warning);
        ++id;
    }
    assert(loads==7);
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
    assert(rows[1].help.find(L"truncated")!=std::wstring::npos);
    assert(rows[2].help.find(L"replacement")!=std::wstring::npos);
    std::puts("Archive integrity, replacement veto, Compatibility, and checkpoint preservation passed");
}
