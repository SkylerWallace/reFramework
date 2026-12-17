#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../sdk/DualMode.h"

namespace {
int standalone{}, starts{};
int Read(int* values,uint32_t count) {
    if (count!=1) return 0;
    values[0]=starts;
    return 1;
}
int Save(const int*,const int*,uint32_t) { return 0; }
const wchar_t* const choices[]={L"Off",L"On"};
const RF_PageField fields[]={{L"started",L"Started",L"Test.",RF_PAGE_TOGGLE,choices,2,0}};
const RF_SettingsPage page{sizeof(page),RF_SETTINGS_PAGE_V1,L"test.dual",L"Z Settings",
    L"Test.",L"Tester",L"1",L"tools",fields,1,1,Read,Save};
}

BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,LPVOID) {
    if (reason==DLL_PROCESS_ATTACH) standalone=RF_IsStandalone(self);
    return TRUE;
}
extern "C" __declspec(dllexport) int Mode() { return standalone ? -1 : starts; }
extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) {
    if (standalone || starts || !host || host->version!=RF_DUAL_V1 || host->size<sizeof(*host) ||
        !host->module || !host->archives || host->archives->phase()!=RF_PRE_MOUNT) return 0;
    ++starts;
    static RF_SettingsPage wrong=page;
    wrong.id=L"unrelated";
    if (host->registerPage(&wrong)) return 0;
    if (host->registerPage(&page)) return !host->registerPage(&page);
    static RF_SettingsPage rejected=page;
    rejected.id=L"test.rejected";
    host->registerPage(&rejected);
    return 0;
}
