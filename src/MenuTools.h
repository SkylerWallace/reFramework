#pragma once
#include "Editor.h"
#include "ModBrowser.h"

namespace settings::mcm {
struct MenuTools {
    enum Page { Closed, Order, Filters, Position };
    enum Result { Stay, Leave, Confirm, Failed };
    Page page{};
    int focus{}, stock{};
    bool choosing{}, browserChanged{};
    int ToggleTarget(Editor&);
    bool AfterToggle(Editor&, int index, const std::wstring& error);
    ui::Obj list{}, heading{};
    ui::ScrollRegion scroll;
    OrderDraft draft;
    std::wstring input;
    bool busy{}, renderFailed{}, blocked{};

    bool Open(Editor&, const Browser&, Page, int settingsCount);
    bool Close(Editor&);
    Result Handle(Editor&, Browser&, const Event&);
    Result Back(Editor&);
    bool Key(Editor&, Browser&, const char*, bool repeat);
    bool Searching() const { return page==Filters && focus==0 && !choosing && !busy; }
    void ApplySearch(Browser&) const;
    bool Text(Editor&, wchar_t c);
    int Hit(float x, float y, ui::Bounds& row) const;
    bool Drag(Editor&, int from, int to, bool release);
    bool Paint(Editor&, bool resize = false, const std::wstring& warning = {});
    int Count() const;
private:
    void Hints(Editor&);
    std::vector<std::pair<int,std::wstring>> searchKeys;
    std::vector<int> matches;
    bool DrawSearch(Editor&);
    Result FilterChoice(Editor&, Browser&, const Event&);
    bool Render(Editor&, const Browser&, const Event&);
    struct VisibleRow {
        int line{};
        ui::Obj cell{}, button{};
        std::wstring help;
    };
    bool OrderRow(Editor&, VisibleRow&);
    std::vector<VisibleRow> visible;
    bool PaintMove(Editor&, int previous, bool select);
    bool Select(Editor&, int index, bool select = true);
    bool Change(Editor&, Page next, int index);
    Result Press(Editor&, Browser&, int index);
};
}
