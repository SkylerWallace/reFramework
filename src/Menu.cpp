#include "Menu.h"
#include "Restart.h"
#include "MenuNames.h"
#include "LiveSettings.h"
#include "MenuTools.h"
#include <cstring>
#include "Management.h"
#include "Icons.h"
#include "NativeIcons.h"
#include "Editor.h"
#include "MenuKeys.h"
#include "Widgets.h"

namespace settings::mcm {
namespace {
using ui::Obj;
constexpr wchar_t label[] = L"Mods";

// All operations are synchronous on the native callback thread. The screen
// owns no Unreal objects. Revalidate the bindings before a page transition.
struct Screen {
    Obj menu{}, categories{}, heading{};
    View view{};
    ui::ScrollRegion scroll{};
    wchar_t original[256]{};
    bool updating{}, renderFailed{}, prompt{};
    bool pendingOptionRefresh{}, automaticRestart{};
    bool nexusOpenFailed{};
    int focus{}, utility{}, toggle{};
    int fieldCount{},choice{};
    std::vector<std::pair<int,Obj>> categoriesInUse;
};
thread_local Screen screen;
thread_local Event prepared;
thread_local Editor editor;
thread_local Browser browser;
thread_local MenuTools tools;
void RootHints();
void Rebuild(int item, bool search = false);
void LeaveSettings() {
    screen.pendingOptionRefresh = true;
    if (!editor.Close()) Trace("MCM failed to restore options");
    if (browser.installed || browser.field) return Rebuild(editor.selected);
    const int row = editor.selected;
    screen.scroll.Report(row);
    Trace("MCM return row=%d selected=%d", row, ui::Select(screen.categories, row));
}
thread_local Obj verifiedMenu;
thread_local int gear = -1;
thread_local Obj hiddenCell;
// Restore only category cells actually dimmed by the mod browser.
thread_local std::vector<Obj> dimmedCells;

Obj Heading(Obj menu) {
    return ui::Find(ui::Find(menu, "CategoryTitle"), "Txt_MainTitle");
}

bool CellReady(Obj cell) {
    return ui::IsA(ui::Find(cell, "Txt_Title"), "EndTextBlock") &&
           ui::IsA(ui::Find(cell, "MainMenu_Btn"), "EndButton") &&
           ui::Find(cell, "Icon_SystemCategory");
}

bool Current() {
    return screen.menu && ui::IsA(screen.menu, "EndMainOptionsMenu") &&
           screen.heading == Heading(screen.menu) &&
           screen.categories == ui::Find(ui::Find(screen.menu, "LeftMenu"), "LeftMenu_ScrollBox");
}

void RestoreStock() {
    ui::TrackTitle();
    Trace("MCM disabled after a widget failure");
    if (tools.page) screen.pendingOptionRefresh = true;
    tools.Close(editor);
    if (editor.visible) screen.pendingOptionRefresh = true;
    editor.Close();
    ListenForMouse(0);
    editor.Hints(false);
    const auto saved = screen;
    screen.scroll.Restore();
    screen = {};
    verifiedMenu = 0;
    if (saved.pendingOptionRefresh) ui::Refresh(editor.list);
    ui::SetText(saved.heading, saved.original);
    ui::Count(saved.categories, saved.view.stock);
    ui::Refresh(saved.categories);
    ui::Select(saved.categories, 0);
}

void Show(bool open) {
    if (screen.view.open == open || screen.updating || !Current()) return;
    // SetItemCount can synchronously recycle cells and select index zero.
    // Route those callbacks against the new view before rebuilding.
    screen.updating = true;
    screen.view.open = open;
    ui::TrackTitle();
    screen.categoriesInUse.clear();
    screen.focus = 0;
    if (!open) ListenForMouse(0);
    if (!open) editor.Hints(false);
    if (open && browser.installed) {
        screen.nexusOpenFailed = false;
        browser.update = updates::Read();
        if ((browser.update.state != updates::None) != (browser.At(1) == Browser::Update))
            browser.Build(editor.mods);
        screen.view.total = int(browser.rows.size());
    }
    // Fourteen category rows fit between the title and the help strip.
    const bool layout = open
        ? screen.scroll.Fit(screen.categories, screen.view.Count(), 14, ui::ScrollSide::Left)
        : screen.scroll.Restore();
    const bool optionsReady = open || !screen.pendingOptionRefresh || ui::Refresh(editor.list);
    if (optionsReady && !open) screen.pendingOptionRefresh = false;
    const bool ok = layout && optionsReady && ui::SetText(screen.heading, open ? label : screen.original) &&
                    ui::Count(screen.categories, screen.view.Count()) &&
                    ui::Refresh(screen.categories) &&
                    ui::Select(screen.categories, screen.view.Focus());
    screen.updating = false;
    if (!ok || screen.renderFailed) return RestoreStock();
    if (open) RootHints();
    Trace("MCM %s count=%d focus=%d", open ? "open" : "back", screen.view.Count(), screen.view.Focus());
}

bool CanFavorite(int index) {
    return screen.focus >= browser.tools && index >= 0 && !editor.mods[index].id.empty();
}

void RootHints() {
    if (!screen.view.open || editor.visible || tools.page || screen.prompt) return;
    editor.Hints(true);
    const int index = browser.At(screen.focus);
    Obj selected{};
    for (const auto& [line,cell] : screen.categoriesInUse) if (line==screen.focus) selected=cell;
    std::wstring full;
    if (selected && index>=0) {
        const auto& mod=editor.mods[index];
        full=labels::Expanded(mod);
        if (!full.empty()) {
            if (browser.Favorite(mod)) full.insert(0,L"\u2605 ");
            if (mod.Managed() && !EnabledPackage(mod)) full+=L"  [Off]";
            if (!browser.plan.errors[index].empty()) full+=L"  [Blocked]";
            else if (mod.FailedStartup()) full+=L"  [Failed]";
            if (Pending(mod)) full+=L"  [Pending]";
        }
    }
    ui::TrackTitle(selected,full);
    std::wstring hint;
    if (screen.fieldCount) hint = browser.mode == Browser::Live ?
        L"<button=triangle>\u00a0All Mods" : L"<button=triangle>\u00a0Live Only";
    else if (index >= 0 && editor.mods[index].Managed() && !editor.mods[index].readOnly)
        hint = EnabledPackage(editor.mods[index]) ? L"<button=triangle>\u00a0Disable" : L"<button=triangle>\u00a0Enable";
    if (CanFavorite(index)) {
        if (!hint.empty()) hint += L"    ";
        hint += browser.Favorite(editor.mods[index]) ?
            L"<button=square>\u00a0Unfavorite" : L"<button=square>\u00a0Favorite";
    }
    const bool jump = screen.view.Count() > 14;
    if (jump) hint = std::wstring(L"<button=horz>\u00a0Jump 10") + (hint.empty() ? L"" : L"    ") + hint;
    const wchar_t* confirm = L"Confirm";
    if (index == Browser::Update && browser.update.state == updates::Available) confirm = L"Update on Exit";
    if (index == Browser::Update && browser.update.state == updates::ManagedOffline) confirm = L"Open Nexus Mods";
    if (index == Browser::Empty && screen.view.total) confirm = L"Clear Filters";
    editor.shortcut.Actions(editor.menu, hint.empty() ? nullptr : hint.c_str(), confirm);
    if (browser.installed) ListenForMouse(editor.menu, jump && !screen.fieldCount);
}

void Rebuild(int item, bool search) {
    ui::WidgetBatch draw;
    screen.updating = true;
    ui::TrackTitle();
    screen.categoriesInUse.clear();
    if (search) tools.ApplySearch(browser);
    else browser.Build(editor.mods);
    screen.view.total = int(browser.rows.size());
    screen.focus = browser.Find(item);
    const bool ok = screen.scroll.Restore() &&
        screen.scroll.Fit(screen.categories, screen.view.Count(), 14, ui::ScrollSide::Left) &&
        ui::Count(screen.categories, screen.view.Count()) && ui::Refresh(screen.categories) &&
        ui::Select(screen.categories, screen.focus);
    screen.updating = false;
    if (!ok || screen.renderFailed) return RestoreStock();
    if (!search) RootHints();
    Trace("MCM browser rows=%d mode=%d focus=%d",screen.view.total,int(browser.mode),screen.focus);
}

bool ToggleFavorite(bool repeat) {
    const int index = browser.At(screen.focus);
    if (!CanFavorite(index)) return false;
    if (repeat) return true;
    const auto& id = editor.mods[index].id;
    auto next = browser.favorites;
    if (browser.Favorite(editor.mods[index])) {
        next.erase(id);
        if (!editor.mods[index].manager.dualBinary.empty()) next.erase(L"@"+id);
    } else next.insert(id);
    if (!SaveFavorites(browser.favorites, next)) {
        ui::Notice(editor.menu, editor.notice, L"Could not save favorites. Reopen Options and try again.", editor.lightBackground);
        return true;
    }
    browser.favorites = std::move(next);
    Trace("MCM favorite id=%ls pinned=%d", id.c_str(), int(browser.favorites.count(id)));
    Rebuild(index);
    return true;
}

void LeaveTool(bool applied = false) {
    const int item = tools.page == MenuTools::Order ? Browser::Order : Browser::Filter;
    const bool changed = applied || tools.browserChanged;
    Trace("MCM tool closing page=%d rebuild=%d",int(tools.page),changed);
    // Rebuilding Gameplay beneath Mods rebinds its button guides to recycled
    // cells. Restore the count now and populate those cells on exit to Options.
    screen.pendingOptionRefresh = true;
    if (!tools.Close(editor)) return RestoreStock();
    if (changed) Rebuild(item);
    else {
        screen.focus = browser.Find(item);
        if (!ui::Select(screen.categories,screen.focus)) return RestoreStock();
        RootHints();
    }
    Trace("MCM tool closed");
}

void Toggle(int index) {
    auto& m = editor.mods[index];
    std::wstring reason;
    const bool ok = Manage(editor.mods, index, int(m.manager.first), !EnabledPackage(m), reason);
    if (tools.page == MenuTools::Order) {
        if (!ok && reason.empty()) reason = L"Could not change this mod";
        if (!tools.AfterToggle(editor,index,reason)) LeaveTool();
        return;
    }
    Rebuild(index);
    if (!ok && screen.view.open)
        ui::Notice(editor.menu, editor.notice, reason.empty() ? L"Could not change this mod" : reason.c_str(), editor.lightBackground);
}

void UtilityAnswer(Obj menu, int index) {
    if (menu != screen.menu || !Current() || !screen.utility) return;
    const bool order = screen.utility == 1;
    screen.utility = 0;
    ui::Panel(editor.popup, false);
    if (order) {
        if (index == 0) return LeaveTool();
        if (index == 1) {
            std::wstring error;
            if (SaveOrder(editor.mods, tools.draft.rows, tools.draft.reset, error)) return LeaveTool(true);
            tools.Paint(editor,false,error);
        } else tools.Paint(editor);
    } else if (index == 1) Toggle(screen.toggle);
    else if (tools.page == MenuTools::Order) tools.Paint(editor);
    else RootHints();
}

void UtilityQuestion(bool order, const std::wstring& question) {
    screen.utility = order ? 1 : 2;
    editor.shortcut.Actions(editor.menu);
    screen.updating = true;
    const bool shown = ui::Question(screen.menu, question.c_str(), order ? L"Discard" : L"Cancel",
                                    order ? L"Apply Order" : L"Confirm", UtilityAnswer);
    if (!shown) {
        ui::Notice(editor.menu, editor.notice, question.c_str(), editor.lightBackground);
        if (!ui::Panel(editor.popup,true,-40.f) || !ui::Count(editor.choices,order ? 3 : 2) ||
            !ui::Refresh(editor.choices) || !ui::Select(editor.choices,order ? 2 : 0)) {
            screen.utility = 0;
            ui::Panel(editor.popup,false);
            ui::Notice(editor.menu, editor.notice, L"Confirmation unavailable", editor.lightBackground);
        }
    }
    screen.updating = false;
}

bool QuickToggle() {
    const int index = tools.page == MenuTools::Order ? tools.ToggleTarget(editor) : browser.At(screen.focus);
    if (index < 0 || !editor.mods[index].Managed() || editor.mods[index].readOnly) return false;
    const auto& m = editor.mods[index];
    const auto& f = m.fields[m.manager.first];
    screen.toggle = index;
    if (f.apply == Apply::Restart && f.saved == f.active)
        UtilityQuestion(false, (f.saved ? L"Disable " : L"Enable ") + m.DisplayName() + L" on next launch?");
    else Toggle(index);
    return true;
}

void ToolResult(MenuTools::Result result) {
    if (result == MenuTools::Confirm) {
        std::wstring question = L"Apply this load order on next launch?";
        if (tools.draft.ArchiveOrderChanges(editor.mods))
            question += L"\nArchive order changed. Shared assets may be overridden. Review Compatibility.";
        UtilityQuestion(true,question);
    } else if (result == MenuTools::Leave || result == MenuTools::Failed) LeaveTool();
}

Action UtilityChoice(const Event& event) {
    if (event.kind == SetupCategory && !tools.page) return screen.view.Route(event.kind, event.index);
    if (event.index < 0 || event.index >= (screen.utility == 1 ? 3 : 2)) return Action::Consume;
    if (event.kind == SetupChoice) {
        static const wchar_t* names[]{L"Discard",L"Apply Order",L"Cancel"};
        ui::SetText(ui::Find(event.cell,"Txt_Name"), screen.utility == 1 ? names[event.index] :
                    event.index ? L"Confirm" : L"Cancel");
    } else if (event.kind == PressChoice && !screen.updating) UtilityAnswer(event.owner,event.index);
    return Action::Consume;
}

void ClosePrompt(bool leave) {
    ui::Panel(editor.popup, false);
    screen.prompt = false;
    if (leave) Show(false);
    else {
        ui::Select(screen.categories, screen.focus);
        RootHints();
    }
}

void RestartAnswer(Obj owner, int index) {
    if (owner != screen.menu || !screen.prompt || !Current()) return;
    Trace("MCM restart on exit now=%d", index == 1);
    if (index == 1 && !CloseForRestart(screen.automaticRestart)) {
        ClosePrompt(false);
        ui::Notice(editor.menu, editor.notice, L"Restart manually to apply changes", editor.lightBackground);
    } else ClosePrompt(index == 0 || index == 1);
}

void AskRestart() {
    screen.prompt = true;
    editor.shortcut.Actions(editor.menu);
    screen.updating = true;
    // A replacement game would lock the DLL before the companion can swap it.
    const auto state = updates::Read().state;
    const bool installing = state == updates::Requested || state == updates::Downloading || state == updates::Staged;
    const bool restart = screen.automaticRestart = !installing && RestartAvailable();
    const auto prompt = restart ? L"Restart the game to apply pending changes?\nUnsaved progress will be lost." :
        L"Close the game now? Reopen it manually to apply changes.\nUnsaved progress will be lost.";
    if (ui::Question(screen.menu, prompt, L"Later", restart ? L"Restart Game Now" : L"Exit Game", RestartAnswer)) {
        screen.updating = false;
        return;
    }
    ui::Notice(editor.menu, editor.notice, L"Restart the game to apply changes?", editor.lightBackground);
    const bool ok = ui::Panel(editor.popup, true, -40.f) && ui::Count(editor.choices, 2) &&
                    ui::Refresh(editor.choices) && ui::Select(editor.choices, 0);
    screen.updating = false;
    Trace("MCM restart on exit prompt=%d", ok);
    if (!ok) ClosePrompt(true);
}

Action RestartChoice(const Event& e) {
    if (e.kind == SetupCategory) return screen.view.Route(e.kind, e.index);
    if (e.index != 0 && e.index != 1) return Action::Consume;
    if (e.kind == SetupChoice) {
        ui::SetText(ui::Find(e.cell, "Txt_Name"), e.index ? (screen.automaticRestart ? L"Restart Game Now" : L"Exit Game") : L"Later");
        ui::SetHelp(ui::Find(e.cell, "SelectBtn"), e.index ?
            (screen.automaticRestart ? L"Close and reopen Rebirth. Unsaved progress will be lost." :
             L"Exit and relaunch manually. Unsaved progress will be lost.") :
            L"Return to Options. Changes will take effect on the next launch.");
    } else if (e.kind == PressChoice && !screen.updating) {
        RestartAnswer(e.owner, e.index);
    }
    return Action::Consume;
}
}

bool RefreshCategories(Obj owner) {
    if (!Current() || screen.menu != owner || !screen.view.open || screen.updating) return false;
    screen.updating = true;
    browser.Build(editor.mods);
    screen.view.total = int(browser.rows.size());
    screen.focus = 0;
    const bool ok = screen.scroll.Restore() &&
        screen.scroll.Fit(screen.categories, screen.view.Count(), 14, ui::ScrollSide::Left) &&
        ui::Count(screen.categories, screen.view.Count()) && ui::Refresh(screen.categories) &&
        ui::Select(screen.categories, screen.focus);
    screen.updating = false;
    Trace("MCM categories refreshed count=%d ok=%d", screen.view.Count(), ok);
    return ok && !screen.renderFailed;
}

void ConfirmEdit(Obj owner, int index) {
    if (owner != screen.menu || !Current() || !editor.visible || !editor.edit.Active()) return;
    editor.edit.draft = index;
    if (!editor.Finish(index == 1 || (index == 0 && editor.AddDisabled()))) LeaveSettings();
}

void Style(const Event& e) {
    // Rows may be recycled individually or synchronously inside a list refresh.
    ui::WidgetBatch draw;
    const auto title = ui::Find(e.cell, "Txt_Title");
    const auto button = ui::Find(e.cell, "MainMenu_Btn");
    const bool open = screen.view.open;
    const auto& view = screen.view;
    const wchar_t* name = label;
    const wchar_t* description = L"Configure your installed mods.";
    int icon = gear;
    constexpr auto defaultIcon = L"native:U_Icon_Craft_Other";
    constexpr auto searchIcon = L"native:U_MainMenu_EnemyReport_LoupeIcon";
    std::wstring_view key = defaultIcon;
    std::wstring text, help;
    bool dim = false;
    if (open && !view.total) {
        name = L"No mod settings available";
        description = L"No installed mods provide settings.";
    } else if (open) {
        auto& cells = screen.categoriesInUse;
        cells.erase(std::remove_if(cells.begin(),cells.end(),[&](const auto& item) {
            return item.first == e.index || item.second == e.cell;
        }),cells.end());
        cells.emplace_back(e.index,e.cell);
        const int index = browser.At(e.index);
        if (index == Browser::Update) {
            auto& update = browser.update;
            text = L"Update to " + update.version;
            help = update.managed ? L"Vortex will deploy the verified update after you exit the game." :
                                    L"Install the verified reLink update when you exit the game.";
            switch (update.state) {
            case updates::Requested:
            case updates::Downloading: text = L"Update requested"; break;
            case updates::Staged: text = L"Updating on exit"; break;
            case updates::Failed:
                text = L"Update unavailable";
                help = L"Update verification failed. Try again on the next launch.";
                break;
            case updates::ManagedOffline:
                text = L"Update available (v" + update.version + L")";
                help = screen.nexusOpenFailed
                    ? L"Couldn't open the browser. Find reLink on Nexus Mods (Rebirth mod 2635)."
                    : L"Opens the reLink Files page. Close the game before updating through Vortex.";
                break;
            case updates::Conflict:
                text = L"Check installation";
                help = L"Update blocked. Check the installed files and Vortex ownership.";
                break;
            default: break;
            }
            key = L"native:U_Icon_Update";
        } else if (index == Browser::Order) {
            text = L"Load Order";
            help = L"Change the order within each startup phase. Required mods load first.";
            key = L"native:U_Icon_ChapterSelect";
            icon = CategoryIcon(L"menus",gear);
        } else if (index == Browser::Filter) {
            text = browser.field ? L"View Settings" : L"Search & Filter";
            if (!browser.query.empty()) {
                const auto shortQuery=browser.query.size()>16 ? browser.query.substr(0,15)+L"\u2026" : browser.query;
                text=L"Search: "+shortQuery;
            } else if (!browser.field && browser.mode) text += L"  *";
            help = Browser::names[browser.mode];
            if (!browser.query.empty()) help += L"  /  " + browser.query;
            help += L"    Search by name, author, or ID.";
            key = searchIcon;
        } else if (index == Browser::Divider) {
            text = L"\u2014\u2014  " + std::wstring(Browser::names[browser.mode]) + L"  \u2014\u2014";
            if (!browser.query.empty()) {
                const int results=browser.At(browser.tools)==Browser::Empty ? 0 : int(browser.rows.size())-browser.tools;
                text=L"\u2014\u2014  "+std::to_wstring(results)+(results==1 ? L" Result" : L" Results")+L"  \u2014\u2014";
            }
            dim = true;
        } else if (index == Browser::Empty) {
            text = L"No matches";
            help = L"No mods match the current search and filters.";
            key = searchIcon;
        } else {
            const auto& mod = editor.mods[index];
            text = mod.DisplayName();
            if (e.index >= browser.tools && browser.Favorite(mod)) text.insert(0, L"\u2605 ");
            help = mod.description;
            if ((browser.installed || browser.field) && e.index >= browser.tools) {
                if (!mod.version.empty()) help += L"  v" + mod.version;
                if (!mod.author.empty()) help += L"  by " + mod.author;
                if (mod.Managed()) {
                    dim = !EnabledPackage(mod);
                    if (dim) text += L"  [Off]";
                    if (!browser.plan.errors[index].empty()) text += L"  [Blocked]";
                    else if (mod.FailedStartup()) text += L"  [Failed]";
                    help = mod.manager.status + L"   " + help;
                }
                if (Pending(mod)) { text += L"  [Pending]"; help = L"Restart pending.  " + help; }
            }
            if (mod.id == L"@framework") key = L"native:U_Icon_Options";
            else if (mod.id == L"@compatibility") key = L"native:U_Icon_ReportList_2";
            else if (!mod.icon.empty()) {
                key = mod.icon;
                icon = CategoryIcon(key, gear);
            }
        }
        name = text.c_str();
        description = help.c_str();
    }
    if (dim) {
        ui::Dim(title, true);
        if (std::find(dimmedCells.begin(), dimmedCells.end(), e.cell) == dimmedCells.end())
            dimmedCells.push_back(e.cell);
    }
    auto image = ui::Find(e.cell, "Icon_SystemCategory");
    if (open && browser.At(e.index) == Browser::Divider) {
        ui::Visibility(image,2);
        hiddenCell = e.cell;
    }
    else {
        ui::Visibility(image,4);
        if (!ui::SetCategoryImage(e.cell, image, icon, gear, NativeIconPath(key))) {
            ui::Visibility(image, 2);
            hiddenCell = e.cell;
        }
    }
    const bool ok = ui::SetText(title, name) && ui::SetHelp(button, description);
    if (!ok) screen.renderFailed = true;
    if (open && !screen.updating && e.index==screen.focus) RootHints();
    Trace("MCM row page=%d rendered=%d", open, ok);
}

bool OpenDefaults(uintptr_t menu) {
    if (screen.menu != menu || !screen.view.open || !Current() || screen.utility ||
        ui::InDialog(menu) || screen.prompt || screen.updating) return false;
    if (tools.page == MenuTools::Order) return QuickToggle();
    if (tools.page) return false;
    if (!editor.visible) return QuickToggle();
    const bool handled = editor.Defaults();
    if (editor.failed && !editor.busy) LeaveSettings();
    return handled;
}

bool SliderWheel(uintptr_t menu, int steps) {
    if (screen.menu != menu || !screen.view.open || !editor.visible || !editor.edit.Active() ||
        !Current() || !ui::IsA(editor.gauge, "EndVirtualScrollBox")) return false;
    const bool handled = editor.Adjust(steps);
    if (editor.failed && !editor.busy) LeaveSettings();
    return handled;
}

bool JumpBrowser(int direction) {
    const int target = browser.Jump(screen.focus, direction);
    if (target != screen.focus && ui::Select(screen.categories, target) && screen.focus != target) {
        screen.focus = target;
        RootHints();
    }
    return true;
}

bool EditorKey(uintptr_t menu, const char* name, bool repeat) {
    if (screen.menu != menu || !screen.view.open || screen.updating || screen.prompt ||
        screen.utility || ui::InDialog(menu)) return false;
    ui::WidgetBatch draw;
    if (tools.page == MenuTools::Order && !tools.draft.Moving() &&
        (!std::strcmp(name,"G") || !std::strcmp(name,"Gamepad_FaceButton_Left"))) {
        if (!repeat) QuickToggle();
        return true;
    }
    if (tools.page) {
        const bool handled=tools.Key(editor,browser,name,repeat);
        if (tools.Searching() && tools.input!=browser.query) Rebuild(Browser::Filter,true);
        return handled;
    }
    if (!editor.visible) {
        if (screen.view.Count() > 14) {
            if (!std::strcmp(name,"Left") || !std::strcmp(name,"Gamepad_DPad_Left")) return JumpBrowser(-1);
            if (!std::strcmp(name,"Right") || !std::strcmp(name,"Gamepad_DPad_Right")) return JumpBrowser(1);
        }
        if (!std::strcmp(name,"G") || !std::strcmp(name,"Gamepad_FaceButton_Left"))
            return ToggleFavorite(repeat);
        if (!repeat && (!std::strcmp(name,"R") || !std::strcmp(name,"Gamepad_FaceButton_Top")))
            return QuickToggle();
        return false;
    }
    if ((!std::strcmp(name,"Delete") || !std::strcmp(name,"Gamepad_FaceButton_Left")) &&
        editor.ClearSearch()) return true;
    const auto handled = editor.Key(name, repeat);
    if (editor.failed && !editor.busy) LeaveSettings();
    return handled;
}

bool ToolTyping(Obj menu) {
    return screen.menu == menu && !screen.utility && !ui::InDialog(menu) &&
        (editor.Typing() || tools.Searching() || tools.page == MenuTools::Position);
}

bool ToolText(Obj menu, wchar_t c) {
    if (!ToolTyping(menu)) return false;
    if (editor.Typing()) return editor.Text(c);
    const bool handled=tools.Text(editor,c);
    if (tools.Searching() && tools.input!=browser.query) Rebuild(Browser::Filter,true);
    return handled;
}

bool PressSearch(Obj menu, Pointer point) {
    if (!editor.search.panel || !ToolTyping(menu) || point.width<=0 || point.height<=0) return false;
    ui::Bounds surface,bar;
    if (!ui::PaintedBounds(menu,surface) || !ui::PaintedBounds(editor.search.panel,bar)) return false;
    const float x=surface.x+point.x*surface.width/point.width;
    const float y=surface.y+point.y*surface.height/point.height;
    if (!bar.Contains(x,y)) return false;
    if (x>=bar.x+bar.width*(1-ui::SearchBar::clearWidth/ui::SearchBar::width))
        EditorKey(menu,"Delete",false);
    return true; // A click inside the focused field must never select a row behind it.
}

bool MiddleBrowser(Obj menu, Pointer point) {
    if (menu != screen.menu || !screen.view.open || !browser.installed || tools.page ||
        editor.visible || screen.utility || screen.prompt || screen.updating || ui::InDialog(menu)) return false;
    ui::WidgetBatch batch;
    ui::Bounds surface, viewport, row;
    if (!ui::PaintedBounds(menu,surface) || !ui::PaintedBounds(screen.categories,viewport) ||
        point.width <= 0 || point.height <= 0) return true;
    const float x = surface.x + point.x * surface.width / point.width;
    const float y = surface.y + point.y * surface.height / point.height;
    if (!viewport.Contains(x,y)) return true;
    for (const auto [line,cell] : screen.categoriesInUse) {
        if (!ui::PaintedBounds(cell,row) || !row.Contains(x,y)) continue;
        if (browser.At(line) >= 0 && ui::Select(screen.categories,line) && screen.focus == line)
            QuickToggle();
        break; // toggling can rebuild the entire list
    }
    return true;
}

bool JumpOrder(Obj menu, bool right) {
    if (menu != screen.menu || tools.page != MenuTools::Order || !tools.draft.Moving()) return false;
    return EditorKey(menu, right ? "Right" : "Left", false);
}

bool OrderOffset(Obj menu, float& offset) {
    return screen.menu == menu && tools.page == MenuTools::Order && tools.draft.Moving() &&
           !screen.utility && !tools.busy && !ui::InDialog(menu) && tools.scroll.Offset(offset);
}

// The game can report Press before its hover update. Resolve the painted
// cell now, before selecting anything that could recycle it.
bool PressOrder(Obj menu, Pointer point, bool middle, OrderPress& press) {
    press = {};
    if (screen.menu != menu || tools.page != MenuTools::Order || screen.utility ||
        tools.busy || screen.updating || ui::InDialog(menu)) return false;
    ui::WidgetBatch batch;
    ui::Bounds surface, viewport, row;
    if (point.width <= 0 || point.height <= 0 || !ui::PaintedBounds(menu,surface) ||
        !ui::PaintedBounds(tools.list,viewport)) return middle;
    const float scale = surface.height / point.height;
    const float x = surface.x + point.x * surface.width / point.width;
    const float y = surface.y + point.y * scale;
    if (!viewport.Contains(x,y)) return true; // never lift a row from a click in the left column
    const int line = tools.Hit(x,y,row);
    const int pos = tools.draft.Position(line);
    if (pos < 0) return true; // divider, whitespace, or a recycled cell
    Trace("MCM order pointer line=%d middle=%d",line,middle);
    if (middle) {
        if (!tools.draft.Moving() && ui::Select(tools.list,line) && tools.focus == pos)
            QuickToggle();
        return true;
    }
    if (!tools.draft.CanPick(pos)) {
        if (!tools.draft.Moving()) ui::Select(tools.list,line);
        return true;
    }
    const bool pickup = !tools.draft.Moving();
    ToolResult(tools.Handle(editor,browser,{PressOption,menu,0,screen.categories,tools.list,line}));
    float offset{};
    if (pickup && OrderOffset(menu,offset)) press = {line,row.height/scale,row.scale/scale,offset};
    return true;
}

bool OrderDrag(Obj menu, int from, int to, bool release) {
    return screen.menu == menu && !screen.utility && !ui::InDialog(menu) &&
        tools.Drag(editor, from, to, release);
}

bool PageKey(uintptr_t menu, bool back, bool repeat) {
    if (screen.menu != menu || !screen.view.open) return false;
    if (ui::InDialog(menu)) return true;
    if (back && !repeat && !editor.busy) {
        ui::WidgetBatch draw;
        if (screen.utility) UtilityAnswer(menu, -1);
        else if (tools.page) ToolResult(tools.Back(editor));
        else if (screen.prompt) ClosePrompt(false);
        else if (editor.edit.Active() || editor.Nested()) {
            if (!editor.Back()) LeaveSettings();
        } else if (editor.visible) LeaveSettings();
        else if (PendingRestart(editor.mods)) AskRestart();
        else Show(false);
    }
    // Suppress Options-only actions, including stock reset, throughout MCM.
    return true;
}

Action Before(const Event& e) {
    if (e.origin == Origin::Unknown) return Action::Stock;
    // Nested setup notifications share verified metadata until this action
    // returns. Always resolve the live receiver and cell contents again.
    ui::WidgetBatch draw;
    if (screen.menu == e.owner && ui::InDialog(e.owner)) return Action::Consume;
    if (screen.menu == e.owner && screen.utility) return UtilityChoice(e);
    if (screen.menu == e.owner && tools.page) {
        if (e.kind == SetupCategory)
            return screen.view.Route(e.kind,e.index);
        if (!screen.updating && e.categories == screen.categories)
            ToolResult(tools.Handle(editor,browser,e));
        return Action::Consume;
    }
    if (screen.prompt && screen.menu == e.owner) return RestartChoice(e);
    if (editor.visible && screen.menu == e.owner) {
        if (e.kind == SetupCategory) return screen.view.Route(e.kind, e.index);
        if (e.kind >= SetupOption) {
            editor.Option(e);
            if (editor.failed && !editor.busy) LeaveSettings();
        }
        return Action::Consume;
    }
    if (screen.pendingOptionRefresh && screen.view.open && e.owner == screen.menu &&
        e.kind == SetupOption && e.options == editor.list) return Action::Consume;
    if (e.kind > PressCategory) return Action::Stock;
    if (e.kind == SetupCategory && e.cell) {
        ui::RecycleTitle(e.cell);
        ui::RestoreCategoryImage(e.cell);
    }
    if (e.kind == SetupCategory && e.cell && !dimmedCells.empty()) {
        auto it = std::find(dimmedCells.begin(), dimmedCells.end(), e.cell);
        if (it != dimmedCells.end()) {
            ui::Dim(ui::Find(e.cell,"Txt_Title"),false);
            dimmedCells.erase(it);
        }
    }
    if (e.kind == SetupCategory && e.cell && e.cell == hiddenCell) {
        ui::Visibility(ui::Find(e.cell, "Icon_SystemCategory"), 4);
        hiddenCell = 0;
    }
    if (e.kind == SetupCategory && e.index == 0 && e.left > 1 && !screen.updating &&
        (screen.menu != e.owner || screen.categories != e.categories || e.left != screen.view.Count())) {
        ListenForMouse(0);
        if (screen.view.open && screen.menu==e.owner) editor.Hints(false);
        screen = {};
        verifiedMenu = CellReady(e.cell) ? e.owner : 0;
    }
    if (screen.menu != e.owner || screen.categories != e.categories) return Action::Stock;
    if (screen.view.open && e.kind == SelectCategory && !screen.updating &&
        e.index >= 0 && e.index < screen.view.Count()) {
        if (browser.At(e.index) == Browser::Divider) {
            const int target = e.index + (screen.focus < e.index ? 1 : -1);
            screen.updating = true;
            if (ui::Select(screen.categories, target)) screen.focus = target;
            screen.updating = false;
        } else screen.focus = e.index;
        screen.scroll.Report(screen.focus);
        RootHints();
    }
    const auto action = screen.view.Route(e.kind, e.index);
    if (screen.updating && (action == Action::Open || action == Action::Back)) return Action::Consume;
    if (action == Action::Back && screen.view.total) {
        const int index = browser.At(e.index);
        if (index == Browser::Divider) return Action::Consume;
        ui::TrackTitle();
        screen.focus = e.index;
        if (index == Browser::Update) {
            if (browser.update.state == updates::ManagedOffline) {
                // Opening the Files tab never approves an install or queues a restart.
                screen.nexusOpenFailed = !updates::OpenNexusFiles();
                Rebuild(index);
                return Action::Consume;
            }
            if (browser.update.state != updates::Available) return Action::Consume;
            browser.update = updates::Read(browser.update.version);
            Trace("MCM update request version=%ls state=%ld managed=%d", browser.update.version.c_str(),
                  long(browser.update.state), browser.update.managed);
            Rebuild(index);
        } else if (index == Browser::Order || index == Browser::Filter) {
            if (!tools.Open(editor, browser, index == Browser::Order ? MenuTools::Order : MenuTools::Filters,
                            e.right)) {
                if (tools.page) LeaveTool();
                else Rebuild(index);
            }
        } else if (index == Browser::Empty) {
            browser.mode = Browser::All;
            browser.query.clear();
            Rebuild(Browser::Filter);
        } else if (!editor.Open(e.right, index)) LeaveSettings();
        return Action::Consume;
    }
    if (action == Action::Open || action == Action::Back) Show(action == Action::Open);
    return action;
}

void AfterStock(const Event& e) {
    if (e.kind==SetupOption && e.index==0 && e.owner==verifiedMenu && e.right>0) {
        prepared=e;
        prepared.cell=0;
    }
    ui::WidgetBatch draw;
    if (e.origin != Origin::Unknown && e.kind == SetupCategory && e.index == 0 && verifiedMenu == e.owner)
        gear = ui::ReadIcon(e.cell);
    if (!CanAttach(e) || screen.menu == e.owner) return;

    // The game has set both counts and made its first selection. Do not
    // extend a list from one of the many earlier setup callbacks.
    Screen next{e.owner, e.categories, Heading(e.owner), {e.left}};
    if (verifiedMenu != e.owner || !ui::Ready() ||
        !ui::IsA(e.owner, "EndMainOptionsMenu") ||
        ui::Find(ui::Find(e.owner, "LeftMenu"), "LeftMenu_ScrollBox") != e.categories ||
        !ui::ReadText(next.heading, next.original, 256) || !BindKeys(e.owner)) {
        Trace("MCM unavailable: unverified menu, row, title, or input");
        return;
    }
    editor = {};
    BootMods();
    editor.lightBackground = e.origin == Origin::System;
    editor.Prepare(e.owner, e.options);
    browser = {};
    browser.favorites = ReadFavorites();
    tools = {};
    browser.Build(editor.mods);
    next.view.total = int(browser.rows.size());
    screen = next;
    screen.updating = true;
    const bool ok = ui::Count(e.categories, next.view.Count()) && ui::Refresh(e.categories);
    screen.updating = false;
    if (!ok || screen.renderFailed) return RestoreStock();
    Trace("MCM append stock=%d count=%d", e.left, screen.view.Count());
    Trace("MCM gear=%d origin=%s", gear, e.origin == Origin::System ? "system" : "title");
}

// A dedicated copy of the actual Options widget runs its own Construct,
// populating both stock lists. Only borrow them after their delegates and
// initial counts have been observed on this exact instance.
bool OpenFieldOptions(Obj menu) {
    ui::WidgetBatch draw;
    const auto e=prepared;
    if (!menu || e.owner!=menu || verifiedMenu!=menu || !ui::Ready() ||
        e.left<2 || e.left>128 || e.right<=0 ||
        !ui::Bound(e.categories,"EndVirtualScrollBox",menu,"OnCategoryListSetupItem")) return false;
    editor={};
    editor.lightBackground=true;
    editor.fieldMode=true;
    if (!editor.Prepare(menu,e.options)) return false;
    browser={};
    tools={};
    browser.favorites = ReadFavorites();
    browser.field=true;
    browser.mode=Browser::Live;
    browser.Build(editor.mods);
    screen={menu,e.categories,Heading(menu),{e.left}};
    screen.view.total=int(browser.rows.size());
    screen.fieldCount=e.right;
    Show(true);
    if (!screen.view.open || !Current()) return false;
    if (browser.At(browser.tools)>=0) {
        screen.focus=browser.tools;
        if (!ui::Select(screen.categories,screen.focus)) return false;
    }
    Trace("Live settings browser count=%d",screen.view.total);
    return true;
}

void CloseFieldOptions(Obj menu) {
    if (menu && screen.menu==menu) {
        ui::TrackTitle();
        ListenForMouse(0);
        ui::RestoreActionRows();
        editor.Hints(false);
        screen={};
        editor={};
        tools={};
        browser={};
        dimmedCells.clear();
        hiddenCell=verifiedMenu=0;
    }
    if (prepared.owner==menu) prepared={};
}

bool FieldKey(Obj menu,live::Key key) {
    using live::Key;
    if (!menu || screen.menu!=menu || !screen.view.open || !Current()) return false;
    if (screen.updating || editor.busy || tools.busy) return true;
    ui::WidgetBatch draw;
    if (key==Key::Back) {
        if (!editor.visible && !tools.page) return false;
        PageKey(menu,true,false);
        return true;
    }
    if (key==Key::Keyboard) {
        EditorKey(menu,"Gamepad_RightThumbstick",false);
        return true;
    }
    if (key==Key::Reset && editor.search.panel) return EditorKey(menu,"Gamepad_FaceButton_Left",false);
    const bool enter=key==Key::Confirm;
    const int move=key==Key::Up ? -1 : key==Key::Down ? 1 : 0;
    const int side=key==Key::Left ? -1 : key==Key::Right ? 1 : 0;
    auto send=[](Kind kind,int index) {
        Before({kind,screen.menu,0,screen.categories,editor.list,index,screen.view.Count(),screen.fieldCount,Origin::System});
    };
    if (tools.page) {
        if (tools.choosing) {
            if (move || side) {
                screen.choice=live::Step(screen.choice,int(std::size(Browser::names)),move ? move : side);
                return ui::Select(editor.choices,screen.choice);
            }
            if (enter) send(PressChoice,screen.choice);
        } else if (move) {
            int next=live::Step(tools.focus,tools.Count(),move);
            if (tools.page==MenuTools::Filters && next==1) next+=move;
            if (!ui::Select(editor.list,next)) return false;
            if (tools.focus!=next) send(SelectOption,next);
        } else if (enter) {
            screen.choice=int(browser.mode);
            send(PressOption,tools.focus);
        }
    } else if (editor.visible) {
        if (key==Key::View || key==Key::Reset) editor.Defaults(key==Key::Reset);
        else if (!editor.FieldKey(move,side,enter)) return false;
    } else if (key==Key::Reset) {
        ToggleFavorite(false);
    } else if (key==Key::View) {
        browser.mode=browser.mode==Browser::Live ? Browser::All : Browser::Live;
        browser.query.clear();
        Rebuild(browser.At(screen.focus));
    } else if (move) {
        screen.focus=live::Step(screen.focus,screen.view.Count(),move);
        if (browser.At(screen.focus)==Browser::Divider)
            screen.focus=live::Step(screen.focus,screen.view.Count(),move);
        if (!ui::Select(screen.categories,screen.focus)) return false;
        RootHints();
    } else if (side && screen.view.Count()>14) return JumpBrowser(side>0 ? 1 : -1);
    else if (enter || side>0) send(PressCategory,screen.focus);
    return screen.view.open && !screen.renderFailed;
}
}
