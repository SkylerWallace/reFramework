#pragma once
#include "reFramework.h"

// Implement these named exports in a trusted Windows x64 plugin. RF_Start
// returns 1 after initialization and 0 after rolling back a failure.
// RF_Stop must remove listeners and release resources before returning.
// Hot disable leaves code mapped so outstanding return addresses stay valid.
#ifdef __cplusplus
extern "C" {
#endif
__declspec(dllexport) int RF_Start(const RF_API* api);
__declspec(dllexport) void RF_Stop(void);
#ifdef __cplusplus
}
#endif
