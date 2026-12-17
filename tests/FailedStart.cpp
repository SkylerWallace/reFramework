// Deliberately fail *after* subscribing to another mod. A later notification
// must not reach this partially initialized plugin.
#include "../sdk/Plugin.h"

namespace {
int notifications = -1;
void Changed(const wchar_t*, const RF_Value*, void*) { ++notifications; }
}

int RF_Start(const RF_API* host) {
    if (host->subscribe(L"example.pulse", Changed, nullptr)) notifications = 0;
    return 0;
}

void RF_Stop() {}
extern "C" __declspec(dllexport) int Notifications() { return notifications; }
