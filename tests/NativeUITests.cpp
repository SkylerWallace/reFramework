#include "../sdk/NativeUI.hpp"
#include "rui_rows.h"
#include "rui_left.h"
#include <cassert>
#include <cstdio>

namespace {
RuiRowCallbacks button;
RuiPageCallbacks events;
int closed, removed, selection, assignments;
}

int main() {
    static_assert(rui::PickerRows(0)==7 && rui::PickerRows(51)==7);
    static_assert(rui::PickerRows(52)==8 && rui::PickerRows(155)==9);
    static_assert(rui::PickerRows(156)==10 && rui::PickerRows(175)==10);
    static_assert(rui::PickerRows(400)==10);
    static_assert(rui::CompactAttributes(rui::StageMemberList));
    static_assert(rui::CompactAttributes(rui::StageCategories));
    static_assert(rui::CompactAttributes(rui::StageItemList));
    // The socket panel and the stat panel use the same layout decision.
    static_assert(rui::CompactAttributes(rui::StageSetMateria) ==
                  rui::CompactAttributes(rui::StageCategories));
    static_assert(!rui::CompactAttributes(rui::StageNone));
    // Stock, shared FITS, and extension order are independent of install order.
    rui::RowRecord records[2]{};
    records[0].used = records[1].used = 1;
    records[0].order = 200;
    records[1].order = 100;
    auto cells = rui::MapCells(records, 2);
    assert(cells.count == 5 && cells.cells[2].vanilla == 2 && cells.cells[3].row == 1);
    static_assert(rui::EquipmentLead(3,false)==3 && rui::EquipmentLead(5,true)==5);
    auto paired = rui::MapCells(records, 1, rui::EquipmentLead(3,true));
    assert(paired.count==5 && paired.cells[3].row==-1 && paired.cells[4].row==0);
    assert(!rui::PlanLayout(paired.count,6).scrolls && rui::PlanLayout(paired.count,4).scrolls);
    assert(!rui::PlanLayout(6, 6).scrolls && rui::PlanLayout(7, 6).scrolls);
    assert(rui::PlanForeign(12, 4).desired_count == 4);
    constexpr auto top=rui::CategoryClip(9,true,false);
    constexpr auto middle=rui::CategoryClip(9,false,false);
    constexpr auto bottom=rui::CategoryClip(9,false,true);
    static_assert(top.top>0 && top.bottom==-4.5f);
    static_assert(middle.top==middle.bottom && middle.top==-4.5f);
    static_assert(bottom.top==-10 && bottom.bottom>0);
    static_assert(!rui::LastCategoryVisible(4,4,49,9,0));
    static_assert(!rui::LastCategoryVisible(5,4,49,9,0));
    static_assert(!rui::LastCategoryVisible(5,4,49,9,32));
    static_assert(rui::LastCategoryVisible(5,4,49,9,40));
    static_assert(rui::LastCategoryVisible(5,4,49,9,49));
    static_assert(!rui::LastCategoryVisible(6,4,49,9,49));
    static_assert(rui::LastCategoryVisible(6,4,49,9,90));
    RuiApi api{};
    api.register_row = [](const RuiRowSpec* spec, RuiRow* row) {
        button = spec->cb;
        *row = 42;
        return RUI_OK;
    };
    api.unregister_row = [](RuiRow handle) { assert(handle == 42); ++removed; return RUI_OK; };
    api.open_page = [](RuiRow handle, uint32_t, const RuiPageCallbacks* cb, RuiPage* page) {
        assert(handle == 42);
        events = *cb;
        *page = 6;
        return RUI_OK;
    };
    api.set_page_rows = [](RuiPage handle, const RuiPageRow*, int count, int cursor) {
        assert(handle == 6 && count == 64 && cursor == 0);
        ++assignments;
        return RUI_OK;
    };
    api.close_page = [](RuiPage handle) { ++closed; events.on_close(events.user, handle); return RUI_OK; };
    RF_UI ui{RF_UI_V1, sizeof(RF_UI), &api};
    rf::EquipmentPage view;
    RuiPageRow rows[64]{};
    assert(!view.Attach(nullptr, "example.ui", L"Test", 200, rows, 64, nullptr));
    assert(!view.Attach(&ui, "example.ui", L"Test", 200, rows, 65, nullptr));
    assert(view.Attach(&ui, "example.ui", L"Test", 200, rows, 64, nullptr,
        [](int member, int row) { assert(member == 3); selection = row; }));
    assert(button.on_press(button.user, 42, 0) == RUI_HANDLED && assignments == 1);
    events.on_member(events.user, 6, 3);
    events.on_press(events.user, 6, 63);
    events.on_press(events.user, 6, 64);
    assert(selection == 63);
    view.Detach();
    view.Detach();
    assert(closed == 1 && removed == 1 && !view.Refresh(0));
    std::puts("Native UI equipment registration, selection, scrolling, and teardown passed");
}
