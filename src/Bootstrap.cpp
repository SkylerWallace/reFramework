#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3dcompiler.h>
#include "Settings.h"
#ifdef RF_DLL_ONLY
#include "CompilerChain.h"
#endif

namespace settings {
void Start();
void Stop();
}

// Rebirth imports D3DDisassemble by name on both tested builds. Resolve the
// actual compiler only when the game asks for it, outside process attach.
#pragma comment(linker, "/export:D3DDisassemble")
HRESULT WINAPI D3DDisassemble(
    LPCVOID bytes, SIZE_T size, UINT flags, LPCSTR comments, ID3DBlob** output) {
#ifdef RF_DLL_ONLY
    // A proxy that calls the public export again must reach Windows.
    static thread_local bool forwarding{};
    if (!forwarding) if (auto proxy = settings::compiler::Next()) {
        struct Reset { bool& flag; ~Reset() { flag=false; } } reset{forwarding};
        forwarding=true;
        return proxy(bytes,size,flags,comments,output);
    }
#endif
    using Disassemble = HRESULT (WINAPI*)(LPCVOID, SIZE_T, UINT, LPCSTR, ID3DBlob**);
    static Disassemble disassemble = []() -> Disassemble {
        wchar_t path[MAX_PATH]{};
        const auto n = GetSystemDirectoryW(path, MAX_PATH);
        if (!n || n >= MAX_PATH || wcscat_s(path, L"\\D3DCompiler_43.dll")) return nullptr;
        auto dll = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return dll ? reinterpret_cast<Disassemble>(GetProcAddress(dll, "D3DDisassemble"))
                   : nullptr;
    }();
    if (disassemble) return disassemble(bytes, size, flags, comments, output);
    if (output) *output = nullptr;
    return E_FAIL;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        // The registration tables must be observed before Unreal creates its
        // classes. No game calls, module loading, worker threads, or waits here.
        try { settings::Start(); }
        catch (...) { settings::Trace("startup failed"); }
    } else if (reason == DLL_PROCESS_DETACH) {
        settings::Stop();
    }
    return TRUE;
}
