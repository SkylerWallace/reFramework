// Run as ff7rebirth_.exe in a private fixture folder. Only the discovery
// boundary is stubbed. Exercise the same bootstrap as the diagnostic DLL.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <string>

namespace settings {
void Start();
void Stop();
static unsigned attempts{};
const char* Discover(Group, Sites&) {
    ++attempts;
    return "fixture: no native table";
}
bool Register(Group, const Sites&, const Callbacks&) {
    assert(false);
    return false;
}
}

int main() {
    namespace fs=std::filesystem;
    const auto missing=fs::current_path()/L"missing-temp-for-observer";
    assert(!fs::exists(missing));
    for (const auto& temp : {missing.native(), missing.native()+std::wstring(300,L'x')}) {
        assert(SetEnvironmentVariableW(L"TMP",temp.c_str()));
        assert(SetEnvironmentVariableW(L"TEMP",temp.c_str()));
        settings::attempts=0;
        settings::Start();
        assert(settings::attempts>0);
        settings::Stop();
    }
    std::puts("Menu discovery survived unavailable and oversized temporary directories");
}
