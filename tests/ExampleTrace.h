#pragma once
// Forced include for the test builds only. Keep the samples usable without
// a debugger and confine the trace to the test process's temporary directory.
#include <windows.h>
#include <cstdio>
#include <cwchar>
inline void RecordSample(const wchar_t* text) {
    wchar_t file[MAX_PATH]{};
    auto length = GetTempPathW(MAX_PATH, file);
    if (!length || length >= MAX_PATH || wcscat_s(file, L"rf-sdk-example.log")) return;
    FILE* log{};
    if (!_wfopen_s(&log, file, L"a")) {
        std::fwprintf(log, L"%ls", text);
        std::fclose(log);
    }
}
#define RF_SAMPLE_LOG RecordSample
