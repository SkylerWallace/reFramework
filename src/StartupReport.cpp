#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include "Startup.h"
#include "ArchiveService.h"
#include "Management.h"
#include "Libraries.h"
#include <fstream>
#include <algorithm>
#include <chrono>
#include <sstream>

namespace settings::mcm::startup {
namespace {
fs::path CrashFolder() {
    int count{};
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    fs::path user;
    if (args) {
        for (int i = 1; i < count; ++i)
            if (!_wcsnicmp(args[i], L"-UserDir=", 9)) user = args[i] + 9;
        LocalFree(args);
    }
    if (user.empty()) {
        wchar_t documents[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, documents))) return {};
        user = fs::path(documents) / L"My Games/FINAL FANTASY VII REBIRTH";
    }
    if (!user.is_absolute() || user.lexically_normal() != user) return {};
    return user / L"Saved/Crashes";
}

// Include only a matching game's error and stack fingerprint. Never copy
// its command line, machine identifiers, environment, or crash dump.
std::string CrashSummary(const std::string& pid, const fs::path& marker, std::string* latest=nullptr) {
    try {
        auto root = CrashFolder();
        if (root.empty() || (!latest && pid.empty())) return {};
        CheckDataPath(root, false);
        auto when=latest ? fs::file_time_type::clock::now()-std::chrono::hours(24*14) : fs::last_write_time(marker);
        std::string summary;
        for (const auto& folder : fs::directory_iterator(root)) {
            if (!folder.is_directory() || folder.path().filename().wstring().find(L"UE4CC-") != 0) continue;
            CheckDataPath(folder.path(), false);
            auto file = folder.path() / L"CrashContext.runtime-xml";
            if (GetFileAttributesW(file.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            const auto stamp=fs::last_write_time(file);
            if (latest ? stamp<=when || stamp>fs::file_time_type::clock::now() :
                std::chrono::abs(stamp-when)>std::chrono::minutes(5)) continue;
            const auto xml = ReadConfig(file);
            auto field = [&](std::string tag) {
                const auto start = xml.find("<" + tag + ">");
                if (start == xml.npos) return std::string{};
                const auto value = start + tag.size() + 2;
                const auto end = xml.find("</" + tag + ">", value);
                if (end == xml.npos || end - value > 300) return std::string{};
                auto s = xml.substr(value, end - value);
                return s.find_first_of("<>/\\\r\n") == s.npos ? s : std::string{};
            };
            const auto process=field("ProcessId");
            if (field("ExecutableName")!="ff7rebirth_" || (!latest && process!=pid) ||
                process.empty() || process.size()>10 || process.find_first_not_of("0123456789")!=process.npos) continue;
            if (latest) {
                *latest=process;
                when=stamp;
            }
            const auto error = field("ErrorMessage"), hash = field("PCallStackHash");
            summary="Rebirth crash report matched\r\nError: " + (error.empty() ? "omitted" : error) +
                   "\r\nStack hash: " + (hash.empty() ? "unavailable" : hash) + "\r\n";
            if (!latest) return summary;
            const auto version=field("BuildVersion");
            summary+="Build: "+version+"\r\n";
        }
        if (latest && !latest->empty()) {
            std::error_code ec;
            const auto temp=fs::temp_directory_path(ec);
            const auto log=temp/("reFramework-Settings-"+*latest+".log");
            if (ec || !fs::is_regular_file(log,ec)) latest->clear();
            else if (const auto stamp=fs::last_write_time(log,ec);
                     ec || std::chrono::abs(stamp-when)>std::chrono::minutes(5))
                latest->clear();
        }
        return summary;
    } catch (...) { if (latest) latest->clear(); } // A forced close or missing crash context is also recoverable.
    return {};
}

// Read a bounded tail as text. Never execute or shell-open a marker path.
std::wstring DiagnosticText(const std::wstring& details, std::string& pid, bool& hasLog) {
    try {
        auto pos = details.rfind(L"\r\nLog: ");
        if (pos == details.npos) return details;
        fs::path path(details.substr(pos + 7, details.size() - pos - 9));
        const auto name = path.filename().u8string();
        const std::string prefix = "reFramework-Settings-";
        if (name.compare(0, prefix.size(), prefix) || name.size() <= prefix.size() + 4 ||
            name.find_first_not_of("0123456789", prefix.size()) != name.size() - 4 ||
            path.extension() != L".log" || !path.is_absolute() || path.lexically_normal() != path)
            return details;
        pid = name.substr(prefix.size(), name.size() - prefix.size() - 4);
        CheckDataPath(path.parent_path(), false);
        if (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            return details;
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream) return details;
        hasLog = true;
        const auto count = std::min<std::streamoff>(12000, stream.tellg());
        if (count <= 0) return details;
        std::string bytes(size_t(count), '\0');
        const bool partial = stream.tellg() > count;
        stream.seekg(-count, std::ios::end);
        if (!stream.read(bytes.data(), count)) return details;
        if (partial) {
            auto newline = bytes.find('\n');
            if (newline == bytes.npos) return details;
            bytes.erase(0, newline + 1);
        }
        std::wstring tail(bytes.size(), L'\0');
        tail.resize(MultiByteToWideChar(CP_ACP, 0, bytes.data(), int(bytes.size()), tail.data(), int(tail.size())));
        return details + L"\r\nLast log entries\r\n" + tail;
    } catch (...) { return details; }
}

}

// Build one reviewable attachment. Never include raw XML, save data,
// user-entered text, DLLs, dumps, absolute paths, or arbitrary file contents.
std::wstring SupportReport(const Registry& mods) noexcept {
    try {
        auto folder=ProfileHome(GameBin())/L"Reports";
        CheckDataPath(folder,true);
        std::ostringstream out;
        out << "\xef\xbb\xbf" "reLink | FINAL FANTASY VII REBIRTH\r\n"
               "Review before sharing. Nothing is uploaded.\r\n"
               "Chapter and location: \r\nWhat happened: \r\nSteps to reproduce: \r\n"
               "Does this happen every time? \r\n\r\n";
        auto clean=[](const std::wstring& s) {
            if (s.size()>128 || s.find_first_of(L"/\\:\t\r\n")!=s.npos) return std::string("[omitted]");
            return fs::path(s).u8string();
        };
#ifdef RF_DLL_ONLY
        for (const auto* file:{L"ff7rebirth_.exe",L"D3DCompiler_43.dll"}) {
#else
        for (const auto* file:{L"ff7rebirth_.exe",L"D3DCompiler_43.dll",L"reFrameworkHost.exe"}) {
#endif
            const auto path=GameBin()/file;
            std::error_code ec;
            const auto size=fs::file_size(path,ec);
            if (!ec) out << clean(file) << " bytes=" << size << "\r\n";
        }
        out << "Safe Mode=" << Safe() << " incomplete startup=" << Incomplete() << "\r\n";
        out << archives::ArchiveSummary();
        const auto plan=Resolve(mods);
        std::ostringstream inventory;
        inventory << "\r\nCurrent profile (may differ from the crashed session)\r\n";
        auto order=GroupedOrder(mods,plan);
        for (size_t i=0;i<mods.size();++i) {
            const auto& m=mods[i];
            if (m.framework || m.id==L"@compatibility") continue;
            inventory << clean(m.DisplayName()) << " " << clean(m.version) << " [" << clean(m.id) << "]";
            if (m.Managed()) {
                const auto& flag=m.fields.at(m.manager.first);
                inventory << " enabled=" << flag.saved << " active=" << flag.active << " blocked=" << flag.blocked;
                auto it=std::find(order.begin(),order.end(),i);
                if (it!=order.end()) inventory << " order=" << 1+(it-order.begin());
                if (m.FailedStartup()) inventory << " startupFailed=1 " << clean(m.manager.startupIssue);
                if (!plan.errors[i].empty()) inventory << " " << clean(plan.errors[i]);
            }
            inventory << "\r\n";
            for (const auto& f:m.fields) {
                if (m.readOnly || f.action || f.id.empty() || f.command!=Command::None ||
                    f.presentation==Presentation::Text || f.presentation==Presentation::Search) continue;
                inventory << "  " << clean(f.id) << " index=" << f.saved << " active=" << f.active << "\r\n";
            }
        }
        out << "\r\nMost recent Rebirth crash within 14 days (may be unrelated)\r\n";
        std::string crashed;
        auto crash=CrashSummary("",{},&crashed);
        out << (crash.empty() ? "No matching crash record found.\r\n" : crash);
        auto trace=[&](const std::string& pid, const char* label) {
            wchar_t temp[MAX_PATH]{};
            auto length=GetTempPathW(MAX_PATH,temp);
            if (!length || length>=MAX_PATH || pid.empty()) return;
            const auto path=fs::path(temp)/("reFramework-Settings-"+pid+".log");
            std::string checked;
            bool present=false;
            const auto tail=DiagnosticText(L"\r\nLog: "+path.wstring()+L"\r\n",checked,present);
            out << "\r\n" << label << " (selected events)\r\n";
            if (!present) { out << "Unavailable\r\n"; return; }
            std::wistringstream lines(tail);
            std::wstring line;
            while (std::getline(lines,line)) {
                if (!line.empty() && line.back()==L'\r') line.pop_back();
                auto start=line.find(L" t=");
                if (start==line.npos || line.size()>300 || line.find_first_of(L"\\/:<>@")!=line.npos) continue;
                start=line.find(L' ',start+1);
                if (start==line.npos) continue;
                for (auto prefix:{L"Archive ",L"Blueprint registered ",L"Blueprint field ",L"Recovery ",
                                  L"MCM commit ",L"MCM save-error ",L"MCM focus ",L"UI equipment ",L"MCM restart "})
                    if (line.find(prefix,start+1)==start+1) { out << fs::path(line).u8string() << "\r\n"; break; }
            }
        };
        trace(crashed,"Crash session");
        trace(std::to_string(GetCurrentProcessId()),"Current session");
        auto file=folder/(L"reFramework-report-"+std::to_wstring(GetCurrentProcessId())+L"-"+
                          std::to_wstring(GetTickCount64())+L".txt");
        auto bytes=out.str()+inventory.str();
        // Keep crash evidence even on very large profiles. End at a complete UTF-8 line.
        if (bytes.size()>65536) {
            bytes.resize(bytes.rfind("\r\n",65450));
            bytes+="\r\n[Report truncated at 64 KiB]\r\n";
        }
        if (!fs::exists(file) && WriteConfig(file,bytes)) return file.wstring();
    } catch (...) {}
    return {};
}

bool OpenSupportReport(const Registry& mods) noexcept {
    const auto path=SupportReport(mods);
    if (path.empty()) return false;
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_ASYNCOK;
    open.lpVerb=L"open";
    open.lpFile=path.c_str();
    open.nShow=SW_SHOWNORMAL;
    return ShellExecuteExW(&open)!=FALSE;
}
std::wstring SaveReport() noexcept {
    try {
        if (!Safe()) return {};
        const auto folder = ProfileHome(GameBin()) / L"Recovery";
        CheckDataPath(folder, true);
        std::string pid;
        bool hasLog = false;
        const auto details = DiagnosticText(Diagnostics(), pid, hasLog);
        const auto crash = CrashSummary(pid, folder / L"startup.txt");
        std::string report = "\xef\xbb\xbf" "reLink startup report - FINAL FANTASY VII REBIRTH\r\n"
            "Review before sharing. This report may contain mod names and messages.\r\n"
            "Startup was interrupted before the title menu was ready.\r\n"
            "The last recorded step may be unrelated to the failure.\r\n\r\n";
        report += crash.empty() ? "No matching Rebirth crash report found.\r\n" : crash;
        if (hasLog) report += "Startup log: reFramework-Settings-" + pid + ".log\r\n";
        else report += "Startup log: unavailable\r\n";
        report += CanRestore() ? "Checkpoint available\r\n\r\n" : "No checkpoint\r\n\r\n";
        std::wistringstream lines(details);
        std::wstring line;
        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            if (line.rfind(L"Log: ", 0) == 0) continue;
            if (line.find_first_of(L"/\\") != line.npos) line = L"[path omitted]";
            report += fs::path(line).u8string() + "\r\n";
        }
        const auto file = folder / (L"Startup-" + std::to_wstring(GetCurrentProcessId()) +
                                    L"-" + std::to_wstring(GetTickCount64()) + L".txt");
        if (!fs::exists(file) && WriteConfig(file, report)) return file.wstring();
    } catch (...) {}
    return {};
}
}
