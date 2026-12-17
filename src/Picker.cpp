#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include "Settings.h"
#include "HostProtocol.h"
#include "Libraries.h"
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

namespace settings::mcm {
namespace {
using Microsoft::WRL::ComPtr;

HRESULT Browse(HWND owner, fs::path& path, bool profiles) {
    ComPtr<IFileOpenDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) return hr;
    FILEOPENDIALOGOPTIONS flags{};
    if (FAILED(dialog->GetOptions(&flags)) ||
        FAILED(dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                                  FOS_NOCHANGEDIR | FOS_DONTADDTORECENT))) return E_FAIL;
    if (profiles) {
        auto root = ProfilesFolder(ReadProfiles(GameBin()), true);
        ComPtr<IShellItem> start;
        hr = SHCreateItemFromParsingName(root.c_str(), nullptr, IID_PPV_ARGS(&start));
        if (FAILED(hr)) return hr;
        hr = dialog->SetFolder(start.Get());
        if (FAILED(hr)) return hr;
        dialog->SetTitle(L"Choose a profile or create a new folder here (1-24 letters, digits, spaces, -, or _)");
        dialog->SetOkButtonLabel(L"Select profile");
    } else dialog->SetTitle(L"Choose an external mod directory");
    hr = dialog->Show(owner);
    if (FAILED(hr)) return hr;
    ComPtr<IShellItem> item;
    PWSTR name{};
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
        return E_FAIL;
    path = name;
    CoTaskMemFree(name);
    return S_OK;
}

#ifdef RF_DLL_ONLY
// Run the shell dialog in its own apartment even if Unreal initialized MTA.
struct Selection {
    fs::path path;
    bool profiles{};
    HRESULT status{E_FAIL};
    static DWORD WINAPI Run(void* context) {
        auto& choice = *static_cast<Selection*>(context);
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
        try { choice.status = Browse(nullptr, choice.path, choice.profiles); }
        catch (...) { choice.status = E_FAIL; }
        CoUninitialize();
        return 0;
    }
};
}

fs::path PickDirectory(std::wstring& error, bool profiles) {
    error = L"Folder picker unavailable";
    Selection selection{{}, profiles};
    auto window = GetActiveWindow();
    auto thread = CreateThread(nullptr, 0, Selection::Run, &selection, 0, nullptr);
    if (!thread) return {};
    const bool restore = window && !EnableWindow(window, FALSE);
    bool quit = false;
    int code = 0;
    while (MsgWaitForMultipleObjects(1, &thread, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { quit = true; code = int(msg.wParam); continue; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    if (restore && IsWindow(window)) {
        EnableWindow(window, TRUE);
        SetForegroundWindow(window);
    }
    if (quit) { PostQuitMessage(code); return {}; }
    if (selection.status == HRESULT_FROM_WIN32(ERROR_CANCELLED)) { error.clear(); return {}; }
    if (selection.status != S_OK || selection.path.empty() || selection.path.native().size() > 1024) return {};
    error.clear();
    return selection.path;
}
#else
struct Handle {
    HANDLE value{};
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

// Wine can launch Unix applications. Keep the command fixed, pass no
// user-controlled arguments, and read just the selected directory on stdout.
bool DesktopChooser(const wchar_t* program, const wchar_t* options, fs::path& result) {
    auto kernel = GetModuleHandleW(L"kernel32.dll");
    auto toDos = reinterpret_cast<wchar_t* (__cdecl*)(const char*)>(
        GetProcAddress(kernel, "wine_get_dos_file_name"));
    if (!toDos || !GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) return false;
    auto convert = [&](const std::string& unixPath) {
        auto name = toDos(unixPath.c_str());
        fs::path path;
        if (name) path = name;
        HeapFree(GetProcessHeap(), 0, name);
        return path;
    };
    auto exe = convert(fs::path(program).u8string());
    if (exe.empty() || !fs::is_regular_file(exe)) return false;
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    Handle output, input, nullFile{CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
                     FILE_SHARE_READ | FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, nullptr)};
    if (nullFile.value == INVALID_HANDLE_VALUE || !CreatePipe(&input.value, &output.value, &security, 0) ||
        !SetHandleInformation(input.value, HANDLE_FLAG_INHERIT, 0)) return false;
    STARTUPINFOEXW start{};
    start.StartupInfo.cb = sizeof(start);
    start.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    start.StartupInfo.hStdInput = start.StartupInfo.hStdError = nullFile.value;
    start.StartupInfo.hStdOutput = output.value;
    SIZE_T size{};
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> storage(size);
    start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &size)) return false;
    HANDLE allowed[] = {output.value, nullFile.value};
    auto command = L"\"" + exe.native() + L"\" " + options;
    PROCESS_INFORMATION child{};
    bool launched = UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                             allowed, sizeof allowed, nullptr, nullptr) &&
        CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                       nullptr, nullptr, &start.StartupInfo, &child);
    DeleteProcThreadAttributeList(start.lpAttributeList);
    if (!launched) return false;
    if (child.hThread) CloseHandle(child.hThread);
    if (child.hProcess) CloseHandle(child.hProcess);
    CloseHandle(output.value);
    output.value = nullptr;
    std::string reply;
    char buffer[1024];
    DWORD n{};
    while (reply.size() <= 4096 && ReadFile(input.value, buffer, sizeof buffer, &n, nullptr) && n) {
        reply.append(buffer, n);
        if (reply.find('\n') != reply.npos) break;
    }
    if (reply.empty()) return true; // Cancel
    if (reply.back() == '\n') reply.pop_back();
    if (reply.empty() || reply[0] != '/' || reply.size() > 4096 ||
        reply.find_first_of("\r\n\0", 0, 3) != reply.npos) return false;
    result = convert(reply);
    return !result.empty();
}
}

namespace {
constexpr DWORD pathCapacity = 1025;
constexpr DWORD mappingBytes = pathCapacity * sizeof(wchar_t);
struct View {
    wchar_t* data;
    ~View() { if (data) UnmapViewOfFile(data); }
};

int Choose(fs::path& path, bool profiles) {
    if (!profiles && (DesktopChooser(L"/usr/bin/kdialog", L"--getexistingdirectory", path) ||
        DesktopChooser(L"/usr/bin/zenity", L"--file-selection --directory", path)))
        return path.empty() ? ERROR_CANCELLED : 0;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return ERROR_NOT_SUPPORTED;
    auto hr = Browse(nullptr, path, profiles);
    CoUninitialize();
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return ERROR_CANCELLED;
    return hr == S_OK ? 0 : static_cast<int>(hr);
}

struct Modal {
    HWND game = GetActiveWindow();
    Modal() { if (game) EnableWindow(game, FALSE); }
    ~Modal() {
        if (game && IsWindow(game)) {
            EnableWindow(game, TRUE);
            SetForegroundWindow(game);
        }
    }
};
}

// Run on the companion's main thread. Giving the shell its own top-level
// window keeps game input capture and the shell's modal loop separate.
int RunDirectoryPicker(const std::wstring& prefix, bool profiles) {
    Handle shared{OpenFileMappingW(FILE_MAP_WRITE, FALSE, (prefix + L"-folder").c_str())};
    if (!shared.value) return ERROR_INVALID_HANDLE;
    View view{static_cast<wchar_t*>(MapViewOfFile(shared.value, FILE_MAP_WRITE, 0, 0, mappingBytes))};
    if (!view.data) return ERROR_INVALID_HANDLE;
    fs::path path;
    int code = Choose(path, profiles);
    if (code) return code;
    if (path.empty() || path.native().size() >= pathCapacity) return ERROR_BAD_PATHNAME;
    return wcscpy_s(view.data, pathCapacity, path.c_str());
}

fs::path PickDirectory(std::wstring& error, bool profiles) {
    error = L"Folder picker unavailable";
    const auto bin = GameBin();
    const auto host = bin / L"reFrameworkHost.exe";
    if (GetFileAttributesW(host.c_str()) & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) {
        error = L"Install reFrameworkHost.exe";
        return {};
    }
    auto pid = std::to_wstring(GetCurrentProcessId());
    auto name = HostPrefix(GetCurrentProcessId()) + L"-folder";
    Handle shared{CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, mappingBytes, name.c_str())};
    if (!shared.value || GetLastError() == ERROR_ALREADY_EXISTS) return {};
    View view{static_cast<wchar_t*>(MapViewOfFile(shared.value, FILE_MAP_READ, 0, 0, mappingBytes))};
    if (!view.data) return {};
    auto cmd = L"\"" + host.native() + L"\" " + pid + (profiles ? L" --pick-profile" : L" --pick-directory");
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(host.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        bin.c_str(), &startup, &info)) return {};
    CloseHandle(info.hThread);
    Handle picker{info.hProcess};
    Modal modal;
    // Pump messages while the game is disabled. No nested game inputs.
    while (MsgWaitForMultipleObjects(1, &picker.value, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { PostQuitMessage(static_cast<int>(msg.wParam)); return {}; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DWORD result{};
    if (!GetExitCodeProcess(picker.value, &result)) return {};
    Trace("MCM folder picker result=%lu", result);
    if (result == ERROR_CANCELLED) { error.clear(); return {}; }
    if (result || !*view.data || wcsnlen_s(view.data, pathCapacity) >= pathCapacity) return {};
    fs::path path(view.data);
    error.clear();
    return path;
}
#endif
}
