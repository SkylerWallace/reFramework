#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../sdk/Plugin.h"

namespace {
const RF_API* api;
uint64_t token;
void Changed(const wchar_t* key, const RF_Value* value, void*) {
    if (!wcscmp(key, L"trace") && value->number) OutputDebugStringW(L"Pulse diagnostics enabled\n");
}
}
int RF_Start(const RF_API* host) {
    if (!host || host->version != RF_V1 || host->size < sizeof(RF_API) || token) return 0;
    RF_Value initial{};
    if (!host->read(L"example.pulse", L"trace", &initial)) return 0;
    api = host;
    token = api->subscribe(L"example.pulse", Changed, nullptr);
    if (token) Changed(L"trace", &initial, nullptr);
    return token != 0;
}
void RF_Stop() {
    if (token) api->unsubscribe(token);
    token = 0;
    api = nullptr;
}
