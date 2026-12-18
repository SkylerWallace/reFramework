#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Startup.h"
#include "ArchiveService.h"
#include "ArchiveFixture.h"
#include "StartupLoadout.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;
namespace {
bool Ready() { return true; }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    startup::Enable();
    std::string mode = argv[1];
    auto bin = GameBin();
    auto folder = bin / "reFramework/Mods/Abort";
    auto recovery = ProfileHome(bin) / "Recovery";
    auto marker = recovery / "startup.txt";
    auto good = recovery / "last-good.txt";
    auto seed = folder / "reFramework.state.json";
    if (mode == "clean") {
        fs::create_directories(folder);
        auto dll = folder / "reFrameworkPlugin.dll";
        fs::copy_file("AbortStartup.dll", dll);
        std::ofstream(folder / "reFramework.json") <<
            R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native"}})";
        std::ofstream(seed) << R"({"id":"test.abort","@enabled":false,"@order":17})";
        settings::archives::Begin();
        // A checksum warning that Unreal accepts must allow the clean checkpoint below.
        const auto pak=bin/"warning.pak";
        archive_fixture::Container warning;
        warning.data.back() ^= 1;
        warning.Save(pak);
        RF_Request request{sizeof(RF_Request),RF_LOOSE_ARCHIVE,3,1,pak.c_str(),L"warning.pak",17};
        int outcome{};
        assert(settings::archives::Route(request,[](void*,const wchar_t*) -> uintptr_t {
            return 1;
        },nullptr,outcome) && outcome==RF_MOUNTED);
        assert(settings::archives::BlockedArchives().back().warning);
        BootMods();
        assert(!startup::Safe() && fs::file_size(marker));
        assert(startup::SaveReport().empty());
        Registry sample(1);
        sample.front().name=L"Example";
        sample.front().id=L"C:\\private\\user";
        sample.front().fields.push_back({L"text",L"",L"",Control::Dropdown,{L"secret"}});
        sample.front().fields.front().presentation=Presentation::Text;
        settings::archives::RecordBlock(L"sample.pak",L"Rejected by loader");
        settings::archives::RecordBlock(L"private/folder",L"Hidden");
        const fs::path report=startup::SupportReport(sample);
        assert(report.parent_path()==recovery.parent_path()/"Reports");
        const auto contents=ReadConfig(report);
        assert(contents.find("warning.pak - Warning - ")!=std::string::npos);
        assert(contents.find("sample.pak - Rejected by loader")!=std::string::npos);
        assert(contents.find("private/folder")==std::string::npos);
        assert(contents.find("Example")!=contents.npos && contents.find("private")==contents.npos &&
               contents.find("secret")==contents.npos && contents.find("text index=")==contents.npos);
        sample.front().fields.assign(3000,Field{L"effect",L"",L"",Control::Dropdown,{L"off",L"on"}});
        Sleep(20); // filenames use the process tick count
        const auto large=ReadConfig(startup::SupportReport(sample));
        assert(large.size()<=65536 && large.find("Report truncated")!=large.npos &&
               large.find("Most recent Rebirth crash")!=large.npos);
        assert(!startup::TitleReady());
        assert(!fs::file_size(marker) && fs::file_size(good));
        fs::copy_file(good, bin / "baseline.txt");
        std::wofstream(seed) << LR"({"id":"test.abort","@enabled":true,"@order":2,"sha256":")"
                            << Digest(dll) << LR"("})";
    } else if (mode == "offline") {
        const auto original=ReadConfig(seed);
        std::ofstream(seed) << R"({"id":"test.abort","@enabled":false,"@order":3})";
        const auto library=bin/"reFramework.library.txt";
        const auto offline=bin.parent_path().parent_path().parent_path().parent_path()/"OfflineLibrary";
        assert(!fs::exists(offline));
        std::ofstream(library) << offline.u8string();
        settings::archives::Begin();
        BootMods();
        assert(!startup::TitleReady() && startup::Incomplete());
        assert(!fs::file_size(marker) && ReadConfig(good)==ReadConfig(bin/"baseline.txt"));
        fs::rename(library,bin/"offline.txt");
        std::ofstream(seed) << original;
    } else if (mode == "skipped" || mode == "blocked") {
        auto manifest = folder / "reFramework.json";
        const auto original = ReadConfig(manifest);
        const auto lastGood = ReadConfig(good);
        std::ofstream(manifest) << (mode == "skipped"
            ? R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native","phase":"preMount"}})"
            : R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native","requires":["test.absent"]}})");
        if (mode == "blocked") settings::archives::Begin();
        BootMods();
        assert(!startup::Safe() && !startup::TitleReady() && startup::Incomplete());
        assert(!fs::file_size(marker) && ReadConfig(good)==lastGood && !GetModuleHandleW(L"reFrameworkPlugin.dll"));
        auto pages=DiscoverMods();
        assert(pages.size()==1 && pages[0].fields.at(pages[0].manager.first).saved);
        AddCompatibilityPage(pages,bin);
        assert(pages.front().fields.front().choices.front()==L"Incomplete");
        std::ofstream(manifest) << original;
    } else if (mode == "abort") {
        auto exe = bin / "StartupTests.exe";
        assert(SetEnvironmentVariableW(L"TMP", bin.c_str()));
        assert(SetEnvironmentVariableW(L"TEMP", bin.c_str()));
        SetEnvironmentVariableW(L"RF_TEST_ABORT_EXE", exe.c_str());
        startup::Begin();
        assert(!startup::Safe());
        BootMods();
        return 10; // Only the fixture's process abort may pass this step.
    } else if (mode == "missing") {
        auto backup = recovery / "held.txt";
        fs::rename(good, backup);
        BootMods();
        assert(startup::Safe() && startup::TitleReady() && !startup::CanRestore());
        assert(startup::Restart(true) == startup::Result::Failed);
        assert(!GetModuleHandleW(L"reFrameworkPlugin.dll") && fs::file_size(marker));
        fs::rename(backup, good);
    } else if (mode == "safe") {
        auto original = ReadConfig(seed);
        BootMods();
        assert(startup::Safe() && startup::CanRestore());
        RF_Request request{sizeof(RF_Request),RF_PLUGIN_ARCHIVE,0,1,L"outfit.pak",L"outfit.pak",17};
        int outcome{};
        assert(!settings::archives::Route(request,[](void*,const wchar_t*) -> uintptr_t {
            assert(false); return 1;
        },nullptr,outcome) && outcome==RF_SKIPPED);
        assert(startup::Restart(false) == startup::Result::Failed);
        assert(startup::TitleReady() && !startup::TitleReady());
        assert(startup::Diagnostics().find(L"test.abort") != std::wstring::npos);
        const fs::path report = startup::SaveReport();
        assert(report.parent_path() == recovery && report.extension() == L".txt");
        auto text = ReadConfig(report);
        assert(text.find("test.abort") != text.npos && text.find("Startup log: ") != text.npos);
        assert(text.find("Startup log: unavailable") != text.npos);
        assert(text.find('\\') == text.npos && text.find('/') == text.npos);
        assert(!GetModuleHandleW(L"reFrameworkPlugin.dll"));
        assert(ReadConfig(seed) == original && fs::file_size(marker));
        assert(ReadConfig(good) == ReadConfig(bin / "baseline.txt"));
    } else {
        assert(mode == "restore");
        auto saved = ReadLibraries(bin);
        auto snapshot = ReadConfig(good);
        bool rejected = false;
        try { startup::Recover(saved.profiles, snapshot.substr(0, snapshot.size()-5)); }
        catch (...) { rejected = true; }
        assert(rejected);
        auto original = ReadConfig(seed);
        auto name = startup::Recover(saved.profiles, snapshot);
        std::wstring reason;
        assert(StageProfile(saved, name, reason, Ready));
        assert(FinishLibraries(false));
        auto mods = DiscoverMods();
        assert(mods.size() == 1 && mods[0].Managed());
        assert(mods[0].fields[0].saved == 0 && mods[0].fields[1].saved == 17);
        assert(ReadConfig(seed) == original);
        BootMods();
        assert(startup::Safe() && startup::TitleReady());
        assert(startup::Restart(false) == startup::Result::ManualRestart);
        assert(startup::Restart(false) == startup::Result::Failed);
        startup::Failed();
        startup::TitleReady();
        assert(!fs::file_size(marker) && ReadConfig(good) == snapshot);
        std::puts("Startup abort, Safe Mode, checkpoint, and profile recovery passed");
    }
}
