// Negative test only. Never ship. Even a copied fixture stays inert unless
// the test runner explicitly identifies this exact child executable.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdlib>
#include "../sdk/Plugin.h"

int RF_Start(const RF_API*) {
    wchar_t expected[MAX_PATH]{}, exe[MAX_PATH]{};
    auto n = GetEnvironmentVariableW(L"RF_TEST_ABORT_EXE", expected, MAX_PATH);
    if (!n || n >= MAX_PATH || GetModuleFileNameW(nullptr, exe, MAX_PATH) != n ||
        _wcsicmp(expected, exe)) return 0;
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::abort();
}
void RF_Stop() {}
