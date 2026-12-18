#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3dcompiler.h>

#pragma comment(linker, "/export:D3DDisassemble")
HRESULT WINAPI D3DDisassemble(LPCVOID bytes, SIZE_T size, UINT flags, LPCSTR comments, ID3DBlob** output) {
    if (output) *output=nullptr;
    if (!bytes && !size && !output) return S_FALSE;
    // Exercise normal forwarding in the isolated game without changing its results.
    static auto disassemble = []() -> decltype(&D3DDisassemble) {
        wchar_t path[MAX_PATH]{};
        auto length = GetSystemDirectoryW(path,MAX_PATH);
        if (!length || length>=MAX_PATH || wcscat_s(path,L"\\D3DCompiler_43.dll")) return nullptr;
        auto dll = LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        return dll ? reinterpret_cast<decltype(&D3DDisassemble)>(GetProcAddress(dll,"D3DDisassemble")) : nullptr;
    }();
    return disassemble ? disassemble(bytes,size,flags,comments,output) : E_FAIL;
}
