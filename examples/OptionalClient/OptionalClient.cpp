#include "reFramework.hpp"

#ifndef RF_SAMPLE_LOG
#define RF_SAMPLE_LOG OutputDebugStringW
#endif

// An existing DLL can keep its entry point. Call from a game-thread startup
// callback outside DllMain. The mod's own default remains usable without a host.
extern "C" __declspec(dllexport) void InitializeASI() {
    rf::Mod mod("example.optional");
    const int detail = mod.Get("detail", 3);
    wchar_t line[100]{};
    swprintf_s(line, L"Optional Client: provider=%d detail=%d\n", mod.Connected(), detail);
    RF_SAMPLE_LOG(line);
}
