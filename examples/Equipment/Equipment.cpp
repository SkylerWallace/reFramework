#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include "../../sdk/Plugin.h"
#include "../../sdk/NativeUI.hpp"

namespace {
rf::EquipmentPage page;
std::array<RuiPageRow, 24> rows{};
std::array<std::wstring, 24> names;
void Choose(int, int index) {
    for (auto& row : rows) row.value = L"";
    rows[index].value = L"Selected";
    page.Refresh(index);
}
}

int RF_Start(const RF_API* host) {
    HMODULE framework{};
    if (!host || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(host->read), &framework)) return 0;
    auto query = reinterpret_cast<RF_UIQuery>(GetProcAddress(framework, "RF_GetUI"));
    if (!query) return 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        names[i] = L"Preset " + std::to_wstring(i + 1);
        rows[i].title = names[i].c_str();
        rows[i].value = L"";
    }
    return page.Attach(query(RF_UI_V1), "example.equipment.presets", L"Preset Preview", 200,
        rows.data(), int(rows.size()), L"Choose a preset to preview selection. Your equipment stays unchanged.", Choose);
}

void RF_Stop() { page.Detach(); }
