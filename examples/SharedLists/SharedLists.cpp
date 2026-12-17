#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../sdk/SharedLists.h"
#include "../../sdk/Plugin.h"
#include <string>

namespace {
const RF_Lists* api{};
uint64_t token{};
int Pick(void*,int,const wchar_t*) {
    // This demo marks the selection without changing the party or save.
    return RF_SELECT_ITEM;
}
}

int RF_Start(const RF_API* host) {
    HMODULE module{};
    if (!host || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(host->read),&module)) return 0;
    auto query=reinterpret_cast<RF_ListsQuery>(GetProcAddress(module,"RF_GetLists"));
    if (!query || !(api=query(RF_LISTS_V1))) return 0;
    std::wstring labels[100];
    RF_ListItem rows[100]{};
    for (int i=0;i<100;++i) {
        labels[i]=L"Guest preset "+std::to_wstring(i+1);
        rows[i]={labels[i].c_str(),labels[i].c_str(),L"",L"Preview a selection. Your party stays unchanged.",0,0};
    }
    RF_ListSpec spec{sizeof spec,RF_PARTY_LIST,rows,100,Pick,nullptr};
    token=api->attach(&spec);
    return token ? 1 : 0;
}

void RF_Stop() {
    if (token) api->detach(token);
    token=0;
    api=nullptr;
}
