#pragma once
#include "NativeUI.h"
#include <array>

namespace rf {
// One long-lived object per equipment entry. Strings and callbacks must
// outlive the row. Detach from RF_Stop, never from a loader callback.
class EquipmentPage {
    const RuiApi* api{};
    RuiRow row{};
    RuiPage page{};
    const RuiPageRow* items{};
    int count{};
    const wchar_t* heading{};
    const wchar_t* help{};
    using Pick = void (*)(int member, int index);
    Pick pick{};
    int member{};

    static RuiReply Open(void* context, RuiRow, int member) {
        auto& self = *static_cast<EquipmentPage*>(context);
        self.member = member;
        RuiPageCallbacks events{};
        events.size = sizeof events;
        events.user = context;
        events.on_member = [](void* p, RuiPage, int m) { static_cast<EquipmentPage*>(p)->member = m; };
        events.on_close = [](void* p, RuiPage) { static_cast<EquipmentPage*>(p)->page = 0; };
        events.on_press = [](void* p, RuiPage, int index) {
            auto& view = *static_cast<EquipmentPage*>(p);
            if (view.pick && index >= 0 && index < view.count) view.pick(view.member, index);
            return RUI_HANDLED;
        };
        if (self.api->open_page(self.row, 0, &events, &self.page) == RUI_OK) {
            if (self.api->set_page_rows(self.page, self.items, self.count, 0) != RUI_OK)
                self.api->close_page(self.page);
            else if (self.help)
                self.api->set_page_info(self.page, self.heading, self.help);
        }
        return RUI_HANDLED;
    }
public:
    EquipmentPage() = default;
    EquipmentPage(const EquipmentPage&) = delete;
    EquipmentPage& operator=(const EquipmentPage&) = delete;

    bool Attach(const RF_UI* ui, const char* id, const wchar_t* label, int order,
                const RuiPageRow* rows, int size, const wchar_t* info, Pick action = nullptr) {
        if (row || !ui || ui->version != RF_UI_V1 || ui->size < sizeof(RF_UI) ||
            !ui->equipment || !id || !label || !rows || size < 1 || size > 64) return false;
        api = ui->equipment;
        items = rows;
        count = size;
        heading = label;
        help = info;
        pick = action;
        RuiRowSpec spec{};
        spec.size = sizeof spec;
        spec.id = id;
        spec.header = label;
        spec.order = order;
        spec.cb.size = sizeof spec.cb;
        spec.cb.user = this;
        spec.cb.on_press = Open;
        return api->register_row(&spec, &row) == RUI_OK;
    }
    bool Refresh(int cursor) {
        return page && api->set_page_rows(page, items, count, cursor) == RUI_OK;
    }
    void Detach() {
        if (page) api->close_page(page);
        if (row) api->unregister_row(row);
        page = row = 0;
        api = nullptr;
    }
};
}
