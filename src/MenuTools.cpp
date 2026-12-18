#include "MenuTools.h"
#include "MenuKeys.h"
#include "rebirth_addr.h"
#include <cstring>
#include <chrono>

namespace settings::mcm {
namespace {
constexpr int keyboardRow = 3;
constexpr int searchRow = 0, dividerRow = 1, filterRow = 2, clearRow = 3;
constexpr int filterCount = int(std::size(Browser::names));
const wchar_t* PackageLabel(const Mod& m) {
    if (m.manager.type == Package::Archive) return L"Archive";
    if (m.manager.type == Package::Blueprint) return L"Blueprint";
    return m.manager.initializeAsi ? L"ASI" : L"DLL";
}
}

int MenuTools::Count() const {
    if (page == Filters) return clearRow + 1;
    if (page == Position) return keyboardRow+1;
    return draft.Count() ? draft.LineCount() : 1;
}

bool MenuTools::Open(Editor& e, const Browser& browser, Page next, int settingsCount) {
    if (page != Closed || e.visible || !e.list || !e.title || settingsCount <= 0 ||
        e.list != ui::Find(e.listPanel,"SettingList")) return false;
    stock = settingsCount;
    list = e.list;
    heading = e.title;
    if (next == Order) draft.Start(e.mods);
    if (next == Filters) {
        // Cache folded text and display order once. Never resolve dependencies per keystroke.
        input=browser.query;
        auto eligible=browser;
        eligible.query.clear();
        eligible.Build(e.mods);
        for (int i=eligible.tools;i<int(eligible.rows.size());++i) {
            const int key=eligible.rows[i];
            if (key>=0) searchKeys.emplace_back(key,Browser::SearchKey(e.mods[key]));
        }
    }
    Trace("MCM tool open page=%d entries=%d", int(next), draft.Count());
    ListenForMouse(e.menu);
    const auto start = std::chrono::steady_clock::now();
    const bool ok = Change(e,next,0);
    Trace("MCM tool ready page=%d us=%lld ok=%d",int(next),static_cast<long long>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()),ok);
    return ok;
}

bool MenuTools::Close(Editor& e) {
    if (!page) return true;
    ui::WidgetBatch draw;
    rebirth_addr::LiveReadBatch reads;
    busy = true;
    ListenForMouse(0);
    e.search.Clear();
    page = Closed;
    if (choosing) ui::Panel(e.popup,false);
    const bool restored = scroll.Restore();
    ui::RestoreActionRows();
    const bool hidden = ui::Panel(e.listPanel,false) && ui::Panel(e.titlePanel,false);
    const bool reset = ui::Count(list,stock);
    *this = {};
    return restored && hidden && reset;
}

bool MenuTools::Change(Editor& e, Page next, int index) {
    visible.clear();
    page = next;
    focus = index;
    return Paint(e, true);
}

void MenuTools::Hints(Editor& e) {
    if (page==Filters && !busy) {
        ui::FocusActionRow(list,focus==searchRow ? searchRow : -1);
        if (e.search.caret) ui::Visibility(e.search.caret,Searching() ? 3 : 2);
    }
    const int index = draft.PackageAt(focus);
    if (page==Filters && focus==searchRow && !choosing)
        return e.shortcut.Actions(e.menu,L"<button=R3>\u00a0Steam Keyboard",nullptr,L"Back");
    if (choosing) return e.shortcut.Actions(e.menu, L"<button=vert>\u00a0Choose");
    if (page != Order || index < 0) return e.shortcut.Actions(e.menu);
    if (draft.Moving()) {
        const auto move = draft.high - draft.low >= 10 ?
            L"<button=vert>\u00a0Move    <button=horz>\u00a0Jump 10    <button=square>\u00a0Position" :
            L"<button=vert>\u00a0Move    <button=square>\u00a0Position";
        return e.shortcut.Actions(e.menu, move, L"Place", L"Undo");
    }
    std::wstring actions;
    if (!draft.Dirty() && !e.mods[index].readOnly)
        actions = EnabledPackage(e.mods[index]) ? L"<button=square>\u00a0Disable" : L"<button=square>\u00a0Enable";
    if (!draft.rows.empty()) {
        if (!actions.empty()) actions += L"    ";
        actions += L"<button=triangle>\u00a0Reset Order";
    }
    e.shortcut.Actions(e.menu, actions.empty() ? nullptr : actions.c_str(),
                       draft.CanPick(focus) ? L"Pick Up" : nullptr, draft.Dirty() ? L"Review" : L"Back");
}

int MenuTools::ToggleTarget(Editor& e) {
    if (page != Order || busy || draft.Moving()) return -1;
    if (draft.Dirty()) {
        Paint(e,false,L"Finish the current order first");
        return -1;
    }
    return draft.PackageAt(focus);
}

bool MenuTools::AfterToggle(Editor& e, int index, const std::wstring& error) {
    if (!error.empty()) return Paint(e,false,error);
    browserChanged = true;
    draft.Start(e.mods);
    int pos = 0;
    while (pos < draft.Count() && draft.PackageAt(pos) != index) ++pos;
    e.Hints(true);
    return Change(e, Order, pos < draft.Count() ? pos : 0);
}

bool MenuTools::Paint(Editor& e, bool resize, const std::wstring& warning) {
    ui::WidgetBatch draw;
    // The list sets up several cells synchronously during Count and Refresh.
    // Reuse region queries for this paint while still validating every cell.
    rebirth_addr::LiveReadBatch reads;
    busy = true;
    renderFailed = false;
    blocked = !warning.empty();
    std::wstring title;
    if (page == Order) {
        title = draft.Moving() ? L"Moving " + e.mods[draft.rows[draft.current]].DisplayName() :
            draft.Dirty() ? L"Load Order   \u00b7   Unsaved changes" : L"Load Order";
        if (!draft.Moving() && !draft.Dirty() && draft.groups.size() == 1)
            title += std::wstring(L"   \u00b7   ") + GroupName(draft.groups.front().phase);
    } else if (page == Filters) title = e.fieldMode ? L"View Settings" : L"Search & Filter";
    else title=L"Move to position   "+input+L"_";
    Hints(e);
    const bool layout = !resize || (scroll.Restore() &&
        scroll.Fit(list, Count(), 12, ui::ScrollSide::Right) &&
        ui::Panel(e.titlePanel,true) && ui::Panel(e.listPanel,true) && ui::Count(list, Count()));
    bool ok = layout && ui::SetText(heading, warning.empty() ? title.c_str() : warning.c_str());
    if (ok && page==Filters) ok=DrawSearch(e);
    if (ok && page == Order && !resize) {
        // A blocked move only needs to put the cursor back. Pickup and drop
        // change the emphasis of visible cells without recycling the list.
        if (warning.empty()) {
            for (auto& item : visible) if (!OrderRow(e, item)) { ok = false; break; }
        }
    } else if (ok) ok = ui::Refresh(list);
    if (ok) {
        const int line = page == Order ? draft.Line(focus) : focus;
        // After a native confirmation the recycled first button can still
        // advertise Gameplay's guides. Give it a fresh focus transition
        // while callbacks are guarded, without rebuilding the virtual list.
        if (resize && page == Order && line == 0 && draft.Ranked(1))
            ok = ui::Select(list,1);
        if (ok) ok = ui::Select(list,line);
        if (ok) ui::FocusActionRow(list,page==Filters && line!=searchRow ? -1 : line);
    }
    busy = false;
    return ok && !renderFailed;
}

bool MenuTools::Render(Editor& e, const Browser& browser, const Event& event) {
    // Deferred virtual rows arrive after Paint returns. Give each its own
    // scope. Synchronous rows nest inside the existing paint scope.
    rebirth_addr::LiveReadBatch reads;
    std::wstring name, value, help;
    int row = event.index;
    auto style = ui::RowStyle::Action;
    if (page == Filters) {
        if (row==dividerRow) return ui::ActionRow(event.cell,row,ui::RowStyle::Heading,0,L"\u2014\u2014   View Options   \u2014\u2014");
        if (row==searchRow) return ui::ActionRow(event.cell,row,ui::RowStyle::Action,0,L"Search") &&
            ui::SetHelp(ui::Find(event.cell,"BattleSetting_Btn"),L"Search by mod name, author, or ID.");
        ui::RestoreActionRow(event.cell);
        if (row == filterRow) {
            name = L"Filter";
            value = Browser::names[browser.mode];
            help = Browser::descriptions[browser.mode];
        } else {
            name = L"Clear Search & Filters";
            value = L"Clear";
            help = L"Shows all installed mods without changing their load order.";
        }
        return ui::SetText(ui::Find(event.cell,"Txt_Title"),name.c_str()) &&
               ui::SetText(ui::Find(event.cell,"Txt_AbilityName"),value.c_str()) &&
               ui::SetHelp(ui::Find(event.cell,"BattleSetting_Btn"),help.c_str());
    } else if (page == Position) {
        if (row == 0) name = L"Move Here";
        else if (row == 1) name = L"Backspace";
        else if (row == 2) name = L"Clear";
        else name = L"Steam Keyboard";
        if (row == keyboardRow) help = L"Use Steam or type directly with a physical keyboard.";
        else if (row == 1) help = L"Removes the last character.";
        else if (row == 2) help = L"Clears the current entry.";
        else help = L"Available positions in this phase: " + std::to_wstring(draft.Number(draft.low)) +
                    L" to " + std::to_wstring(draft.Number(draft.high)) + L".";
    } else if (!draft.Count()) {
        name = L"No managed mods";
        help = L"Load order is available for managed mods.";
    } else if ((row = draft.Position(event.index)) < 0) {
        const auto title = event.index == draft.InactiveStart() ? L"Inactive" :
            GroupName(draft.Section(draft.Position(event.index + 1)).phase);
        name = std::wstring(L"\u2014\u2014   ") + title + L"   \u2014\u2014";
        help = L"Only mods in the same phase can swap positions.";
        style = ui::RowStyle::Heading;
    } else {
        auto button = ui::Find(event.cell,"BattleSetting_Btn");
        if (!button) return false;
        visible.push_back({event.index,event.cell,button});
        return OrderRow(e, visible.back());
    }
    return ui::ActionRow(event.cell,event.index,style,0,name) &&
           ui::SetHelp(ui::Find(event.cell,"BattleSetting_Btn"),help.c_str());
}

bool MenuTools::OrderRow(Editor& e, VisibleRow& item) {
    const int pos = draft.Position(item.line);
    if (pos < 0) return false;
    const auto& mod = e.mods[draft.PackageAt(pos)];
    if (!draft.Ranked(pos)) {
        const bool blockedMod = EnabledPackage(mod);
        auto name = mod.DisplayName() + (blockedMod ? L"  [Blocked]" : L"  [Off]");
        if (Pending(mod)) name += L"    [Pending]";
        const auto help = blockedMod ? mod.manager.status : L"Disabled mods have no load order position.";
        return ui::ActionRow(item.cell,item.line,ui::RowStyle::Muted,0,name) &&
               ui::SetHelp(item.button,help.c_str());
    }
    const bool held = draft.Moving() && draft.current == pos;
    const bool locked = draft.Moving() && !draft.Allowed(pos) &&
        GroupOf(mod) == draft.Section(draft.current).phase;
    const auto style = held ? ui::RowStyle::Held :
        draft.Moving() ? ui::RowStyle::Muted : ui::RowStyle::Action;
    auto label = mod.DisplayName();
    if (mod.FailedStartup()) label += L"  [Failed]";
    if (locked) label += L"    Locked";
    else if (GroupOf(mod) == LoadGroup::GameReady)
        label += std::wstring(L"    (") + PackageLabel(mod) + L")";
    if (Pending(mod)) label += L"    [Pending]";
    std::wstring help = mod.FailedStartup() ? mod.manager.startupIssue : GroupName(GroupOf(mod));
    if (held) {
        help += L"   \u00b7   Positions " + std::to_wstring(draft.Number(draft.low)) +
                L" to " + std::to_wstring(draft.Number(draft.high));
    } else if (!draft.CanPick(pos)) help += L"   \u00b7   Only mod in this phase";
    else if (locked) help += L"   \u00b7   Locked by a dependency";
    else if (Pending(mod)) help += L"   \u00b7   Restart pending";
    else if (mod.manager.requiresIds.empty() && !mod.manager.preserveName && !mod.description.empty()) help += L"   \u00b7   " + mod.description;
    for (const auto& id : mod.manager.requiresIds) {
        auto it = std::find_if(e.mods.begin(),e.mods.end(),[&](const Mod& other){ return other.id == id; });
        if (it != e.mods.end() && help.size() < 175) help += L"  Requires " + it->DisplayName() + L".";
    }
    if (mod.manager.preserveName) help += L" Fixed archive name. Asset priority can differ.";
    if (!ui::ActionRow(item.cell,item.line,style,draft.Number(pos),label)) return false;
    if (item.help != help) {
        if (!ui::SetHelp(item.button, help.c_str())) return false;
        item.help = std::move(help);
    }
    return true;
}

// The virtual list reports the current line whenever it recycles a widget.
// Repaint just the insertion range. Offscreen rows render on their next setup.
bool MenuTools::PaintMove(Editor& e, int previous, bool select) {
    ui::WidgetBatch draw;
    rebirth_addr::LiveReadBatch reads;
    const auto start = std::chrono::steady_clock::now();
    busy = true;
    const int first = draft.Line(std::min(previous,focus));
    const int last = draft.Line(std::max(previous,focus));
    int painted = 0;
    bool ok = true;
    for (auto& item : visible) {
        if (item.line < first || item.line > last) continue;
        if (!OrderRow(e,item)) { ok = false; break; }
        ++painted;
    }
    if (ok && select) ok = ui::Select(list, draft.Line(focus));
    if (ok) ui::FocusActionRow(list,draft.Line(focus));
    busy = false;
    const auto elapsed = std::chrono::steady_clock::now() - start;
    Trace("MCM order move rows=%d us=%lld",painted,
        static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()));
    return ok || Paint(e,true);
}

bool MenuTools::Select(Editor& e, int index, bool select) {
    if (index < 0 || index >= (page == Order ? draft.Count() : Count()) || index == focus) return true;
    if (page != Order || !draft.Moving()) {
        focus = index;
        if (page == Order || page == Filters) Hints(e);
        return true;
    }
    if (!draft.Move(index)) {
        Trace("MCM order blocked from=%d to=%d", focus, index);
        if (!draft.Ranked(index) || draft.Section(index).phase != draft.Section(focus).phase)
            return Paint(e, false, L"Stay within this phase");
        return Paint(e, false, index < draft.low ? draft.earlier : draft.later);
    }
    const int previous = focus;
    focus = index;
    if (blocked) {
        blocked = false;
        ui::SetText(heading,(L"Moving " + e.mods[draft.rows[focus]].DisplayName()).c_str());
    }
    return PaintMove(e, previous, select);
}

MenuTools::Result MenuTools::Press(Editor& e, Browser& browser, int index) {
    if (page == Filters) {
        if (index==dividerRow) return Stay;
        if (index==searchRow) {
            focus=searchRow;
            Hints(e);
            return ui::Select(list,searchRow) ? Stay : Failed;
        }
        if (index == clearRow) {
            browserChanged = browser.mode != Browser::All || !browser.query.empty();
            browser.query.clear();
            browser.mode = Browser::All;
            return Leave;
        }
        choosing = busy = true;
        Hints(e);
        const bool ok = ui::Panel(e.popup,true,-280.f+52.f*filterRow) && ui::Count(e.choices,filterCount-int(!browser.field)) &&
            ui::Refresh(e.choices) && ui::Select(e.choices,int(browser.mode));
        busy = false;
        return ok && !renderFailed ? Stay : Failed;
    }
    if (page == Position) {
        if (index == 0) {
            int pos = 0;
            for (wchar_t c : input) pos = 10 * pos + (c - L'0');
            if (!draft.Move(draft.Section(draft.current).first + pos - 1))
                return Paint(e, false, L"Valid positions: " + std::to_wstring(draft.Number(draft.low)) +
                    L" to " + std::to_wstring(draft.Number(draft.high))) ? Stay : Failed;
            return Change(e, Order, draft.current) ? Stay : Failed;
        }
        if (index == keyboardRow) {
            if (!OpenSteamKeyboard(heading,page==Position))
                ui::SetText(heading,L"Steam keyboard unavailable");
            return Stay;
        }
        if (index == 2) input.clear();
        else return Text(e,L'\b') ? Stay : Failed;
    } else if (!draft.Count()) return Leave;
    else if (!draft.Ranked(index)) return Stay;
    else {
        if (draft.Moving()) {
            if (!draft.Move(index)) return Select(e, index) ? Stay : Failed;
            draft.Drop(false);
        } else {
            if (!draft.CanPick(index)) return Stay;
            draft.Pick(e.mods, index);
        }
        focus = index;
        Trace("MCM order held=%d index=%d", draft.Moving(), index);
    }
    return Paint(e) ? Stay : Failed;
}

MenuTools::Result MenuTools::FilterChoice(Editor& e, Browser& browser, const Event& event) {
    if (event.index < 0 || event.index >= filterCount-int(!browser.field)) return Stay;
    if (event.kind == SetupChoice) {
        if (!ui::SetText(ui::Find(event.cell,"Txt_Name"),Browser::names[event.index]) ||
            !ui::SetHelp(ui::Find(event.cell,"SelectBtn"),Browser::descriptions[event.index]))
            renderFailed = true;
        return !busy && renderFailed ? Failed : Stay;
    }
    if (busy || event.kind != PressChoice) return Stay;
    if (!ui::Panel(e.popup,false)) return Failed;
    choosing = false;
    browserChanged = browser.mode != Browser::Mode(event.index);
    browser.mode = Browser::Mode(event.index);
    Trace("MCM filter mode=%d",int(browser.mode));
    return Leave;
}

MenuTools::Result MenuTools::Handle(Editor& e, Browser& browser, const Event& event) {
    if (choosing) return FilterChoice(e,browser,event);
    if (event.index < 0 || event.index >= Count()) return Stay;
    if (event.kind == SetupOption) {
        if (page == Order) {
            visible.erase(std::remove_if(visible.begin(), visible.end(), [&](const VisibleRow& old) {
                return old.line == event.index || old.cell == event.cell;
            }), visible.end());
        }
        // Refresh can synchronously recycle rows. Finish it before closing a failed page.
        if (!Render(e, browser, event)) renderFailed = true;
        return !busy && renderFailed ? Failed : Stay;
    }
    if (busy || (event.kind != SelectOption && event.kind != PressOption)) return Stay;
    int pos = event.index;
    if (page==Filters && pos==dividerRow) {
        if (event.kind!=SelectOption) return Stay;
        focus=focus<pos ? filterRow : searchRow;
        busy=true;
        const bool ok=ui::Select(list,focus);
        busy=false;
        Hints(e);
        return ok ? Stay : Failed;
    }
    if (page == Order && draft.Count()) {
        pos = draft.Position(event.index);
        if (pos < 0) {
            if (event.kind != SelectOption) return Stay;
            // Skip headings in either direction, including wrapping through line 0.
            if (draft.Moving()) return Paint(e, false, L"Stay within this phase") ? Stay : Failed;
            int line = event.index + (event.index > draft.Line(focus) ? 1 : -1);
            if (event.index == 0) line = focus == 0 ? Count()-1 : 1;
            focus = draft.Position(line);
            if (focus < 0) return Failed;
            busy = true;
            const bool ok = ui::Select(list, line);
            if (ok) { ui::FocusActionRow(list,line); Hints(e); }
            busy = false;
            return ok ? Stay : Failed;
        }
    }
    if (event.kind == SelectOption) {
        if (page != Order) scroll.Report(event.index);
        if (!Select(e, pos, false)) return Failed;
        if (page != Filters) ui::FocusActionRow(list,page == Order ? draft.Line(focus) : focus);
    }
    if (event.kind == PressOption) return Press(e, browser, pos);
    return Stay;
}

MenuTools::Result MenuTools::Back(Editor& e) {
    if (choosing) {
        choosing = false;
        Hints(e);
        return ui::Panel(e.popup,false) && ui::Select(list,filterRow) ? Stay : Failed;
    }
    if (page == Position) return Change(e, Order, draft.current) ? Stay : Failed;
    if (draft.Moving()) {
        draft.Drop(true);
        focus = draft.current;
        return Paint(e) ? Stay : Failed;
    }
    return draft.Dirty() ? Confirm : Leave;
}

void MenuTools::ApplySearch(Browser& browser) const {
    browser.query=input;
    browser.rows.resize(browser.tools);
    browser.rows.insert(browser.rows.end(),matches.begin(),matches.end());
    if (matches.empty()) browser.rows.push_back(Browser::Empty);
}

bool MenuTools::DrawSearch(Editor& e) {
    const auto needle=Browser::Fold(input);
    matches.clear();
    for (const auto& [i,key]:searchKeys)
        if (key.find(needle)!=std::wstring::npos) matches.push_back(i);
    return e.search.Show(e.menu,1176.f,168.f,L"Name, author, or ID...",input,int(matches.size()),int(searchKeys.size())) ||
        ui::SetText(heading,(L"Search: "+input+L"_").c_str());
}

bool MenuTools::Text(Editor& e, wchar_t c) {
    if (busy || (!Searching() && page != Position)) return false;
    if (c == L'\b') { if (!input.empty()) input.pop_back(); }
    else if (page == Position) {
        if (c >= L'0' && c <= L'9' && input.size() < 6) input += c;
    } else if (input.size() < 32 && c >= 32 && c != L'<' && c != L'>' && c != L'$' &&
               !(c >= 0xd800 && c <= 0xdfff)) input += c;
    if (Searching()) return DrawSearch(e);
    return ui::SetText(heading,(L"Move to position   "+input+L"_").c_str());
}

bool MenuTools::Key(Editor& e, Browser&, const char* key, bool repeat) {
    if (Searching()) {
        if (!std::strcmp(key,"Gamepad_RightThumbstick") || !std::strcmp(key,"F2"))
            return repeat || OpenSteamKeyboard(e.search.panel ? e.search.panel : heading,false) ||
                ui::SetText(heading,L"Steam keyboard unavailable");
        if (!std::strcmp(key,"Delete") || !std::strcmp(key,"Gamepad_FaceButton_Left")) {
            input.clear();
            return DrawSearch(e);
        }
    }
    if (page != Order || busy || draft.rows.empty()) return false;
    auto is = [&](const char* k) { return !std::strcmp(k, key); };
    if (!draft.Moving() && (is("R") || is("Gamepad_FaceButton_Top"))) {
        if (!repeat) {
            draft.Reset(e.mods);
            focus = 0;
            Paint(e, true, L"Default order   \u00b7   Unsaved changes");
        }
        return true;
    }
    if (!draft.Moving()) return false;
    if (is("G") || is("Gamepad_FaceButton_Left")) {
        if (!repeat) { input.clear(); Change(e, Position, 0); }
        return true;
    }
    const bool left = is("Left") || is("Gamepad_DPad_Left") || is("Gamepad_LeftStick_Left");
    const bool right = is("Right") || is("Gamepad_DPad_Right") || is("Gamepad_LeftStick_Right");
    if (left || right) {
        const int target = focus + (left ? -10 : 10);
        Select(e, std::clamp(target, draft.low, draft.high));
        return true;
    }
    return false;
}

int MenuTools::Hit(float x, float y, ui::Bounds& row) const {
    for (const auto& item : visible)
        if (ui::PaintedBounds(item.cell, row) && row.Contains(x,y)) return item.line;
    return -1;
}

bool MenuTools::Drag(Editor& e, int from, int to, bool release) {
    if (busy || page != Order || draft.rows.empty() || from < 0 || from >= Count()) return false;
    int source = draft.Position(from);
    if (!draft.Ranked(source)) return false;
    const bool moving = draft.Moving();
    const int previous = focus;
    if (!moving) draft.Pick(e.mods, source);
    if (!draft.Moving()) return false;
    const auto target = std::clamp(to, draft.Line(draft.low), draft.Line(draft.high));
    focus = draft.Position(target);
    draft.Move(focus);
    if (moving && !release) return PaintMove(e, previous, true);
    if (release) {
        Trace("MCM order drag from=%d to=%d", from, target);
        draft.Drop(false);
    }
    return Paint(e);
}
}
