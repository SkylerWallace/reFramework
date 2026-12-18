#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "CompilerChain.h"
#include "LegacyAdapter.h"
#include "Management.h"
#include "Profiles.h"
#include "Settings.h"
#include "Startup.h"
#include <atomic>
#include <fstream>

namespace settings::compiler {
namespace {
using namespace mcm;
std::atomic<Disassemble> next{};
Status status{};

bool Approved(const fs::path& bin, const fs::path& file) {
    const auto home = ProfileHome(bin);
    CheckDataPath(home,false);
    const auto pin = home / L"reLink.next.sha256";
    if (GetFileAttributesW(pin.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    std::ifstream input(pin,std::ios::binary);
    char bytes[67]{};
    input.read(bytes,sizeof bytes);
    if (!input.eof() || input.bad()) return false;
    std::string text(bytes,size_t(input.gcount()));
    if (text.size() >= 2 && text.substr(text.size()-2)=="\r\n") text.resize(text.size()-2);
    else if (!text.empty() && text.back()=='\n') text.pop_back();
    if (text.size()!=64 || text.find_first_not_of("0123456789abcdefABCDEF")!=text.npos) return false;
    return !_wcsicmp(Digest(file).c_str(),std::wstring(text.begin(),text.end()).c_str());
}

Status Load(bool safe) {
    const auto bin = GameBin();
    const auto file = bin / L"reLink.next.dll";
    const auto attributes = GetFileAttributesW(file.c_str());
    if (attributes==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND) return {};
    if (safe) return {L"Safe mode",L"reLink skipped the optional compiler loader for this session."};
    if (!bin.is_absolute() || attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return {L"Blocked",L"Use a regular reLink.next.dll beside the game."};
    struct Lock {
        HANDLE handle;
        ~Lock() { if (handle!=INVALID_HANDLE_VALUE) CloseHandle(handle); }
    } lock{CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    if (lock.handle==INVALID_HANDLE_VALUE || !Approved(bin,file))
        return {L"Blocked",L"Check reLink.next.dll and its approved SHA-256 in reLink.next.sha256. Restart after approving a trusted version."};
    if (!legacy::HasCompilerEntry(file))
        return {L"Blocked",L"Expected a native x64 D3DCompiler_43 proxy with its own D3DDisassemble export. Do not chain reLink."};
    if (GetModuleHandleW(file.c_str()))
        return {L"Blocked",L"Another loader already loaded reLink.next.dll. Use only one loader for this file."};
    startup::Note(L"Compiler loader",L"reLink.next.dll");
    // Keep the approved module resident. Never unload another loader's hooks.
    const auto module = LoadLibraryExW(file.c_str(),nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module || GetModuleHandleW(file.c_str())!=module) {
        Trace("Compiler chain load failed error=%lu",GetLastError());
        return {L"Failed",L"Windows could not load reLink.next.dll. Check dependencies and filename requirements."};
    }
    auto entry = reinterpret_cast<Disassemble>(GetProcAddress(module,"D3DDisassemble"));
    if (!entry)
        return {L"Failed",L"Could not resolve the downstream compiler. Using the Windows compiler."};
    next.store(entry);
    return {L"Loaded",L"reLink.next.dll loaded before managed mods. Check the loader's own log for mod status."};
}
}

void Start(bool safe) noexcept {
    static std::atomic_flag attempted = ATOMIC_FLAG_INIT;
    if (attempted.test_and_set()) return;
    try { status = Load(safe); }
    catch (...) { status = {L"Blocked",L"Could not verify reLink.next.dll or its approval file."}; }
    if (status.value) Trace("Compiler chain %ls: %ls",status.value,status.help);
}

Status Current() noexcept { return status; }
Disassemble Next() noexcept { return next.load(); }
}
