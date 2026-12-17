#include "Editor.h"
#include "NativeIcons.h"
#include "LiveSettings.h"
#include "Startup.h"
#include "rebirth_addr.h"
#include "RegisteredPages.h"
#include "Management.h"
#include "MenuKeys.h"
#include "Widgets.h"
#include <algorithm>
#include <cstring>
#include <cwchar>

namespace settings::mcm {
namespace {
using ui::Obj;
// Native Options uses 52 design units per setting and 49 per choice.
constexpr int visibleSettings = 12;
constexpr float rowHeight = 52.f;
constexpr float choiceHeight = 49.f;
// Relative to the select panel's native anchor, clear of the help strip.
constexpr float choiceBottom = 780.f;
bool editorsRegistered = false;

bool Preference(const Field& field) {
    return !field.action && field.command == Command::None;
}

}

bool Editor::CanReset(bool all) const {
    const auto& mod=Current();
    if (mod.framework || mod.readOnly) return false;
    if (!all) return mod.Contains(focused) && Preference(mod.fields[focused]);
    if (tree.api) return tree.reset;
    return std::any_of(mod.fields.begin(),mod.fields.end(),[&](const auto& field){
        return field.Within(rows.scope) && Preference(field);
    });
}

std::wstring Editor::Caption() const {
    if (Nested()) return parents.back().label;
    return inset ? L"Settings" : Current().DisplayName();
}

bool Editor::ShowPage(int key) {
    busy=true;
    std::wstring trail;
    for (const auto& parent:parents) {
        if (!trail.empty()) trail+=L"  >  ";
        trail+=parent.label;
    }
    if (tree.api) Current().name=Caption();
    rows.items.clear(); // Always restore the old viewport, even for equal counts.
    const bool ok=(!inset || ui::SetText(header[1],Nested() ? trail.c_str() : Current().description.c_str())) &&
        ui::SetText(title,Caption().c_str()) && Relayout(key);
    busy=false;
    Trace("MCM nested depth=%zu rows=%d focus=%d ok=%d",parents.size(),rows.Count(),focused,ok);
    Hints(true);
    return ok && !failed;
}

bool Editor::Navigate(int key) {
    const auto& mod=Current();
    const bool dynamic=tree.api || (mod.provider && mod.provider->version==RF_SETTINGS_PAGE_V2);
    const auto label=rows.Link(key) ? rows.Label(key) : mod.fields[key].label;
    SettingRows next;
    pages::TreePage child;
    if (dynamic) {
        auto api=tree.api ? tree.api : reinterpret_cast<const RF_SettingsPageV2*>(mod.provider);
        std::wstring route=tree.path;
        if (tree.api) {
            if (!route.empty()) route+=L"/";
            route+=mod.fields[key].id;
        }
        if (parents.size()>=8 || !child.Load(api,route)) {
            Trace("MCM unavailable child page depth=%zu",parents.size());
            return ui::SetText(title,L"Page unavailable");
        }
    } else next.scope=rows.scope.empty() ? label : rows.scope+L"/"+label;
    float offset{};
    scroll.Offset(offset);
    parents.push_back({std::move(rows),std::move(tree),key,offset,label});
    rows=std::move(next);
    tree=std::move(child);
    rows.Build(Current());
    return !rows.items.empty() && ShowPage(rows.items.front());
}

bool Editor::Change(int row,int value,bool all,bool restore) {
    if (!tree.api) {
        auto& target=joined.provider ? mods[mods[selected].menuPage] : Current();
        const bool saved=all ? RestoreAllDefaults(target,rows.scope) : Commit(target,row,value);
        if (saved && joined.provider) UpdateJoinedView();
        return saved;
    }
    const auto& field=Current().fields[row];
    if (!tree.api->change(tree.path.c_str(),all ? nullptr : field.id.c_str(),restore || all ? -1 : value))
        return false;
    // Re-read dependent choices and the active snapshot after every commit.
    if (!tree.Load(tree.api,tree.path)) {
        failed=true;
        return false;
    }
    Current().name=Caption();
    return true;
}
void EnableEditor(bool available) { editorsRegistered = available; }

// Original Reunion owns the wardrobe and its settings. Preserve Vortex's
// deployment row while distinguishing installed files from a live actor.
static void DresscodePage(Mod& mod,Obj menu) {
    const auto state=ui::InspectDresscode(menu);
    const bool loaded=state==ui::DresscodeState::Present;
    const bool reunion=state!=ui::DresscodeState::NoReunion;
    Trace("Blueprint external Reunion instance=%d Dresscode actor=%d",reunion,loaded);
    mod.description=loaded ? L"Open Dresscode in Reunion Mod Menu to change outfits." :
        reunion ? L"Reunion is active. Check Dresscode in the field after loading a save." :
                  L"Dresscode needs original Reunion and its data library. Check Reunion startup.";
    if (!mod.fields.empty() && mod.fields.front().label==L"Requires") mod.fields.clear();
    mod.fields.push_back({L"",L"Reunion",mod.description,Control::Dropdown,
                          {reunion ? L"Active" : L"Not detected"}});
    mod.fields.push_back({L"",L"Dresscode",mod.description,Control::Dropdown,
                          {loaded ? L"Loaded" : L"Not detected"}});
}

bool Editor::Prepare(Obj owner, Obj options) {
    if (!editorsRegistered) return false;
    menu = owner;
    listPanel = ui::Find(owner, "Options_List");
    list = ui::Find(listPanel, "SettingList");
    titlePanel = ui::Find(owner, "Pnl_Title");
    title = ui::Find(owner, "Txt_Title");
    popup = ui::Find(owner, "Options_SelectList");
    choices = ui::Find(popup, "SelectList");
    gaugePanel = ui::Find(owner, "Options_Gauge");
    gauge = ui::Find(gaugePanel, "Gauge");
    const bool validRows = list == options && ui::Bound(list, "EndVirtualScrollBox", menu, "OnOptionListSetupItem");
    const bool select = ui::Bound(choices, "EndListBox", menu, "OnSelectListSetupItem");
    const bool range = ui::Bound(gauge, "EndVirtualScrollBox", menu, "OnSetupGaugeItem");
    const bool panels = ui::EditorReady() && titlePanel && ui::IsA(title, "EndTextBlock") &&
                        ui::IsA(ui::Find(gaugePanel, "Txt_Setting"), "EndTextBlock");
    if (!validRows || !select || !range || !panels) {
        Trace("MCM editor unavailable rows=%d select=%d range=%d panels=%d", validRows, select, range, panels);
        return false;
    }
    mods = fieldMode ? FieldMods() : DiscoverMods(/*includeLegacy=*/true);
    for (auto& mod:mods)
        if (mod.readOnly && mod.reunionWardrobe) DresscodePage(mod,menu);
    pages::Actions(mods,!lightBackground);
    if (!fieldMode) libraries.Insert(mods);
    pages::LinkMenuPages(mods);
    Trace("MCM registry count=%zu", mods.size());
    for (const auto& mod : mods) {
        Trace("MCM registered id=%ls fields=%zu", mod.id.c_str(), mod.fields.size());
        if (mod.restart || mod.live || mod.readOnly)
            Trace("MCM capabilities live=%d restart=%d inventory=%d", mod.live, mod.restart, mod.readOnly);
        for (size_t i = 0; i < mod.fields.size(); ++i)
            Trace("MCM value row=%zu index=%d", i, mod.fields[i].saved);
    }
    return fieldMode || !mods.empty();
}

void Editor::Hints(bool open) {
    const bool page = open && visible && !edit.Active();
    const bool reset = page && CanReset(false);
    const bool all = page && CanReset(true);
    const auto keys = reset && !all ? L"<button=triangle>\u00a0Reset" : reset ? L"<button=triangle>\u00a0Reset    <button=square>\u00a0Reset All" :
                      all ? L"<button=square>\u00a0Reset All" : nullptr;
    if (!open) shortcut.Clear();
    else if (visible) {
        const auto& mod = Current();
        if (page) {
            const bool action=mod.Contains(focused) && (mod.fields[focused].presentation==Presentation::Radio ||
                mod.fields[focused].command==Command::Enabled);
            ui::FocusActionRow(list,action ? rows.Position(focused)+radioChoice : -1);
        }
        const bool info = mod.readOnly || (mod.framework && mod.Contains(focused) && mod.fields[focused].directory == -3);
        if (Typing() && mod.fields[edit.row].presentation==Presentation::Search)
            shortcut.Actions(menu, ActiveField().choices.size()>popupRows ?
                L"<button=vert>\u00a0Choose    <button=horz>\u00a0Jump    <button=R3>\u00a0Steam Keyboard" :
                L"<button=vert>\u00a0Choose    <button=R3>\u00a0Steam Keyboard");
        else if (edit.Active() && (mode == Mode::Value || longChoices))
            shortcut.Actions(menu, ActiveField().type == Control::Slider ?
                L"<button=horz>\u00a0Adjust" : longChoices && ActiveField().choices.size()>popupRows ?
                L"<button=vert>\u00a0Choose    <button=horz>\u00a0Jump" : L"<button=vert>\u00a0Choose");
        else shortcut.Actions(menu, keys, info ? nullptr : L"Confirm");
    }
    ui::Notice(menu, notice, open && PendingRestart(mods) ? L"Restart pending" : nullptr, lightBackground);
}

void Editor::UpdateJoinedView() {
    const auto& package=mods[selected];
    joined=package.menuPage<0 ? Mod{} : pages::JoinedView(package,mods[package.menuPage]);
}

bool Editor::ChangeManagement(int row,int value,std::wstring& error) {
    if (!joined.provider) return Manage(mods,selected,row,value,error);
    const int local=row-int(joined.manager.first);
    if (!mods[selected].Contains(local)) return false;
    const bool saved=Manage(mods,selected,local,value,error);
    if (saved) UpdateJoinedView();
    return saved;
}

bool Editor::Open(int count, int index) {
    if (visible || count <= 0 || index < 0 || index >= static_cast<int>(mods.size()) ||
        list != ui::Find(listPanel, "SettingList")) return false;
    parents.clear();
    tree={};
    rows={};
    selected = index;
    UpdateJoinedView();
    focused = 0;
    const auto& mod = Current();
    stockCount = count;
    // SetItemCount and SetSelectedIndex can call back before returning.
    visible = busy = true;
    failed = false;
    inset = ui::ShowHeader(menu, mod, header, lightBackground) ? 96.f : 0.f;
    Trace("MCM page id=%ls header=%d banner=%d", mod.id.c_str(), inset > 0, header[2] != 0);
    rows.folded.clear();
    rows.Build(mod);
    artwork.clear();
    if (!rows.Count()) { busy=false; return false; }
    radioChoice=0;
    focused=rows.items.front();
    const bool ok = scroll.Fit(list, rows.Count(), visibleSettings, ui::ScrollSide::Right) &&
                    ui::SetText(title, !inset ? mod.DisplayName().c_str() : mod.readOnly ? L"Information" : L"Settings") &&
                    ui::Panel(titlePanel, true, inset) && ui::Panel(listPanel, true, inset) &&
                    ui::Count(list, rows.Count()) && ui::Refresh(list) && ui::Select(list, 0);
    busy = false;
    if (ok && !failed) { ListenForMouse(menu); Artwork(focused); Hints(true); }
    Trace("MCM settings open ok=%d fields=%zu", ok && !failed, mod.fields.size());
    return ok && !failed;
}

bool Editor::Close() {
    if (!visible) return true;
    busy = true;
    if (edit.Active()) Finish(false);
    // Return ownership before stock setup runs. Do not select a stock
    // option or dispatch a change while restoring the original count.
    ListenForMouse(0);
    visible = false;
    parents.clear();
    tree={};
    shortcut.Actions(menu);
    ui::RestoreActionRows();
    ui::RemoveHeader(header);
    const bool hidden = ui::Panel(listPanel, false) && ui::Panel(titlePanel, false);
    const bool layout = scroll.Restore();
    // Let the browser repopulate stock controls only once it hands back
    // the screen. Refreshing here reattaches Gameplay's button prompts.
    const bool restored = ui::Count(list, stockCount) && layout;
    busy = false;
    Trace("MCM settings back restored=%d", hidden && restored);
    return hidden && restored;
}

bool Editor::Relayout(int key) {
    auto previous=rows.items;
    rows.Build(Current());
    if (!rows.Count()) return false;
    int index=rows.Position(key);
    focused=rows.items[index];
    const auto& mod=Current();
    if (mod.Contains(focused) && mod.fields[focused].presentation==Presentation::Radio) {
        radioChoice=mod.fields[focused].saved;
        index+=radioChoice;
    } else radioChoice=0;
    if (previous!=rows.items && (!scroll.Restore() ||
        !scroll.Fit(list,rows.Count(),visibleSettings,ui::ScrollSide::Right) ||
        !ui::Count(list,rows.Count()))) return false;
    Artwork(focused);
    return ui::Refresh(list) && ui::Select(list,index);
}

void Editor::Artwork(int key) {
    const auto& mod=Current();
    const auto name=mod.Contains(key) ? mod.fields[key].preview : L"";
    if (!inset || name==artwork) return;
    artwork=name;
    ui::Preview(menu,mod,header[2],name);
}

bool Editor::Render(const Event& e) {
    auto& mod = Current();
    bool labelIcon=false;
    if (e.kind==SetupOption) {
        const auto* row=mod.Contains(e.index) ? &mod.fields[e.index] : nullptr;
        labelIcon=ui::LabelIcon(e.cell,row ? NativeIconPath(row->labelIcon) : nullptr,row && row->dividerBefore);
        const bool divider=e.index==SettingRows::divider;
        const bool enabled=mod.Contains(e.index) && mod.fields[e.index].command==Command::Enabled;
        if (divider || enabled) {
            rebirth_addr::LiveReadBatch reads;
            ui::Indicator(e.cell,Presentation::Native,false);
            if (divider) return ui::ActionRow(e.cell,rows.Position(e.index),ui::RowStyle::Heading,0,
                                              L"\u2014\u2014   Mod Settings   \u2014\u2014");
            const auto& field=mod.fields[e.index];
            std::wstring label=field.saved ? L"Enabled" : L"Disabled";
            if (field.blocked) label+=L" (blocked)";
            else if (field.Pending()) label+=L" (pending restart)";
            else if (field.saved && !field.active) label+=L" (inactive)";
            if (!ui::ActionRow(e.cell,0,ui::RowStyle::Action,0,label)) return false;
            ui::Indicator(e.cell,Presentation::Switch,field.saved!=0);
            return ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),field.help.c_str());
        }
        ui::RestoreActionRow(e.cell);
    }
    if (e.kind==SetupOption && rows.Link(e.index)) {
        const auto& label=rows.Label(e.index);
        ui::Indicator(e.cell,Presentation::Native,false);
        return ui::SetText(ui::Find(e.cell,"Txt_Title"),label.c_str()) &&
               ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),L"Open...") &&
               ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),label.c_str());
    }
    if (e.kind==SetupOption && e.index<0 && mod.Contains(~e.index)) {
        const auto& group=mod.fields[~e.index].group;
        const bool closed=rows.folded.count(group)!=0;
        ui::Indicator(e.cell,Presentation::Native,false);
        return ui::SetText(ui::Find(e.cell,"Txt_Title"),(L"\u2500\u2500  "+group+L"  \u2500\u2500").c_str()) &&
               ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),closed ? L"Expand" : L"Collapse") &&
               ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),group.c_str());
    }
    if (e.kind == SetupOption && mod.Contains(e.index)) {
        const auto& field = mod.fields[e.index];
        ui::Dim(ui::Find(e.cell, "Txt_Title"), false);
        ui::Dim(ui::Find(e.cell, "Txt_AbilityName"), false);
        const auto button = ui::Find(e.cell, "BattleSetting_Btn");
        ui::Indicator(e.cell,field.presentation,field.saved!=0);
        // Every settings page uses the native label/value columns, including
        // the directory picker, toggles, and read-only package information.
        auto draw = [&](const std::wstring& value) {
            const auto label=(labelIcon ? L"        " : L"")+field.label;
            return ui::SetText(ui::Find(e.cell, "Txt_Title"), label.c_str()) &&
                   ui::SetText(ui::Find(e.cell, "Txt_AbilityName"), value.c_str());
        };
        if (mod.framework || mod.readOnly) {
            return draw(field.choices[field.saved]) &&
                   ui::SetHelp(button, field.help.c_str());
        }
        const auto policy = field.blocked ? L"Blocked. " : field.Pending() ? L"Restart pending. " :
            field.apply == Apply::Restart ? L"Requires restart. " : field.apply == Apply::Live ? L"Live. " : L"";
        const auto help = policy + field.help;
        const auto& value=field.choices[field.saved];
        const auto display = (value.empty() ? std::wstring(L"(empty)") : value) +
            (field.blocked ? L" (blocked)" : field.Pending() ? L" (pending restart)" : L"");
        return draw(display) &&
               ui::SetHelp(button, help.c_str());
    }
    if (!edit.Active()) return true;
    const auto& field = ActiveField();
    if (e.kind == SetupChoice && field.Contains(e.index)) {
        const auto& target = mod.fields[edit.row];
        if (mode==Mode::Directory) ui::ChoiceIcon(e.cell,nullptr);
        if (mode == Mode::Directory)
            return ui::SetText(ui::Find(e.cell, "Txt_Name"), field.choices[e.index].c_str()) &&
                   ui::SetHelp(ui::Find(e.cell, "SelectBtn"), libraries.question.c_str());
        const int original=mode==Mode::Input && e.index<int(input.map.size()) ? input.map[e.index] : e.index;
        const auto path=(mode==Mode::Value || mode==Mode::Input) && original>=0 &&
            size_t(original)<target.choiceIcons.size() ? NativeIconPath(target.choiceIcons[original]) : nullptr;
        const bool icon=ui::ChoiceIcon(e.cell,path);
        if (mode==Mode::Input || icon) {
            const auto text=(icon ? L"       " : L"")+field.choices[e.index];
            return ui::SetText(ui::Find(e.cell,"Txt_Name"),text.c_str()) &&
                ui::SetHelp(ui::Find(e.cell,"SelectBtn"),target.help.c_str());
        }
        wchar_t prompt[192]{};
        if (mode==Mode::ConfirmValue)
            _snwprintf_s(prompt,_TRUNCATE,L"Apply %s? %s",target.choices[requested].c_str(),target.help.c_str());
        else if (mode == Mode::Restart) {
            if (resetAll) swprintf_s(prompt, L"Restore all defaults for %s? Live changes apply now. Others require restarting the game.", Nested() ? Caption().c_str() : mod.DisplayName().c_str());
            else swprintf_s(prompt, L"Save %s as %s? Restart the game to apply it.", target.label.c_str(),
                            target.choices[requested].c_str());
        } else if (mode == Mode::ConfirmAll)
            swprintf_s(prompt, L"Restore all settings for %s?", Nested() ? Caption().c_str() : mod.DisplayName().c_str());

        return ui::SetText(ui::Find(e.cell, "Txt_Name"), field.choices[e.index].c_str()) &&
               ui::SetHelp(ui::Find(e.cell, "SelectBtn"), mode == Mode::Value ? field.help.c_str() : prompt);
    }
    if (e.kind == SetupGauge) {
        const bool lit = e.index >= 0 && e.index < GaugePosition(field,edit.draft);
        return ui::Visibility(ui::Find(e.cell, "CellOff"), lit ? 2 : 3) &&
               ui::Visibility(ui::Find(e.cell, "CellOn"), lit ? 3 : 2);
    }
    return true;
}

bool Editor::DrawSlider() {
    auto& mod = Current();
    const auto& field = mod.fields[edit.row];
    const auto head = ui::Find(gaugePanel, "Img_Gauge_Head");
    if (!ui::SetText(ui::Find(gaugePanel, "Txt_Setting"), field.choices[edit.draft].c_str()) ||
        !ui::Move(head, 28.f * GaugePosition(field,edit.draft), 0) || !ui::Refresh(gauge)) return false;
    // The stock gauge may not have a setup delegate until the player has
    // used a stock slider. Render the visible segments in either case.
    for (int i = 0; i < GaugeCells(field); ++i) {
        const auto cell = ui::Child(gauge, i);
        if (!cell || !Render({SetupGauge, menu, cell, 0, 0, i})) return false;
    }
    return true;
}

// Reuse the native choice popup without adding synthetic settings to the
// manifest or changing any scroll indices. Both prompts start on Cancel.
const Field& Editor::ActiveField() const {
    static const Field confirm{L"", L"", L"", Control::Dropdown,
                               {L"Cancel", L"Yes"}};
    static const Field restart{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Save for Next Launch"}};
    static const Field reset{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Yes, Save for Next Launch"}};
    static const Field apply{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Apply"}};
    static const Field add{L"", L"", L"", Control::Dropdown, {L"Add Disabled", L"Add and Enable", L"Cancel"}};
    if (mode == Mode::Input) return input.view;
    if (mode == Mode::ConfirmValue) return apply;
    if (mode == Mode::Directory) return libraries.adding ? add : apply;
    if (mode == Mode::Restart) return resetAll ? reset : restart;
    if (mode == Mode::ConfirmAll) return confirm;
    return Current().fields[edit.row];
}

bool Editor::Defaults(bool all) {
    if (!visible || busy || edit.Active()) return false;
    auto& mod = Current();
    if (!CanReset(all)) return false;
    const int row=mod.Contains(focused) ? focused : 0;
    const auto& target = mod.fields[row];
    restoring=true;
    resetAll = all;
    requested = target.initial;
    // Only subtree links can hide staged changes from the field scan.
    bool restart = all && tree.api && tree.api->pending &&
        std::any_of(mod.fields.begin(),mod.fields.end(),[](const Field& f){return f.action;});
    for (const auto& f : mod.fields) {
        if ((!all && &f != &target) || !f.Within(rows.scope)) continue;
        if (!f.action && f.command == Command::None && f.apply == Apply::Restart &&
            f.initial != f.saved && f.initial != f.active) restart = true;
    }
    if (all || restart) {
        if (!Begin(row, restart ? Mode::Restart : Mode::ConfirmAll)) failed = true;
    } else {
        busy = true;
        const bool ok = Change(focused, requested,false,true);
        Trace("MCM restore id=%ls row=%d all=0 ok=%d", mod.id.c_str(), focused, ok);
        if (!Relayout(focused) ||
            !ui::SetText(title, ok ? Caption().c_str() : L"Could not reset")) failed = true;
        busy = false;
        Hints(true);
    }
    return true;
}

bool Editor::Begin(int row, Mode next) {
    float scrolled{};
    if (!scroll.Offset(scrolled)) return false;
    scroll.Report(rows.Position(row));
    if (next==Mode::Value) focused = row;
    mode = next;
    if (next==Mode::Value) restoring=false;
    edit.row = row;
    const auto& original=Current().fields[row];
    const auto style=original.presentation;
    if (next==Mode::Value && (style==Presentation::Checkbox || style==Presentation::Switch ||
                             style==Presentation::Button)) {
        edit.draft=style==Presentation::Button ? 0 : !original.saved;
        return Finish(true);
    }
    if (next==Mode::Value && (style==Presentation::Number || style==Presentation::Text ||
                             style==Presentation::Search)) {
        mode=Mode::Input;
        input.Open(original);
    }
    const auto& field = ActiveField();
    const bool slider = field.type == Control::Slider;
    const int count = static_cast<int>(field.choices.size());
    // EndListBox owns selection and click targets for six visible cells.
    // The draft stays absolute even when the visible range changes.
    longChoices=!slider && count>popupRows;
    firstChoice=0;
    // Keep storage indices absolute. Only the native popup follows the
    // visible row. Lift a tall choice list clear of the bottom help strip.
    // Confirm can arrive while the native wrap animation is still moving.
    // Keep the popup in the viewport, allowing for three units of slot padding.
    const float lastRow = inset + (visibleSettings - 1) * rowHeight + 3.f;
    const int displayRow = rows.Position(row);
    float y = rowHeight * displayRow + inset - scrolled;
    if (y < inset) y = inset;
    if (y > lastRow) y = lastRow;
    if (!slider) {
        const float lastTop = choiceBottom - (std::min)(count,popupRows) * choiceHeight;
        if (y > lastTop) y = lastTop;
    }
    if (mode==Mode::Input) {
        if (y>choiceBottom-popupRows*choiceHeight) y=choiceBottom-popupRows*choiceHeight;
        if (!ui::Panel(popup,true,-280.f+y)) return false;
        // Match the native select panel's top edge, including its bottom clamp.
        searchTop=151.f+y-ui::SearchBar::height-5.f;
        return RefreshInput();
    }
    const float offset = (slider ? -316.f : -280.f) + y;
    Trace("MCM popup row=%d y=%.1f", row, y);
    edit.Begin(row, field);
    Hints(true);
    busy = true;
    if (mode != Mode::Value) {
        auto& mod = Current();
        auto& target = mod.fields[row];
        std::wstring prompt = mode == Mode::Directory ? libraries.question : resetAll ? L"Restore all settings for " + (Nested() ? Caption() : mod.DisplayName()) + L"?" :
            L"Save " + target.label + L" as " + target.choices[requested] + L"?";
        if (mode==Mode::ConfirmValue)
            prompt=target.label+L"\n"+target.choices[requested]+L"?\n"+target.help;
        if (mode == Mode::Restart) prompt += L"\nRestart the game to apply pending changes.";
        if (mode == Mode::Directory && libraries.profile.empty()) prompt += L"\nCompatible changes apply now. Others require a restart.";
        ui::Panel(popup, false);
        const auto accept = mode == Mode::Directory || mode==Mode::ConfirmValue ? field.choices[1].c_str() :
                            resetAll ? L"Reset All" : L"Save for Next Launch";
        if (!fieldMode && ui::Question(menu, prompt.c_str(), field.choices[0].c_str(), accept,
                         ConfirmEdit)) {
            busy = false;
            return true;
        }
    }
    const bool heading = mode == Mode::Value ||
        ui::SetText(title, mode == Mode::Directory || mode==Mode::ConfirmValue ? L"Apply changes?" : mode == Mode::Restart ? L"Restart required" : L"Restore all settings?");
    const bool ok = heading && (slider
        ? ui::Panel(gaugePanel, true, offset) && ui::Count(gauge, GaugeCells(field)) && DrawSlider()
        : ui::Panel(popup, true, offset) && ShowChoices());
    busy = false;
    if (slider && ok && !failed) ListenForMouse(menu, !fieldMode);
    if (mode == Mode::Restart) Trace("MCM restart prompt row=%d all=%d", row, resetAll);
    else if (mode != Mode::Value) Trace("MCM defaults row=%d confirm=%d", row, mode == Mode::ConfirmAll);
    Trace("MCM edit row=%d index=%d ok=%d", row, edit.draft, ok && !failed);
    return ok && !failed;
}

// Closing a directory action may rebuild the whole list. Release the
// choice popup and all references to the old fields before refreshing.
bool Editor::DirectoryEdit(int row, int choice, bool confirm, bool save) {
    busy = true;
    edit.Cancel();
    mode = Mode::Value;
    resetAll = false;
    std::wstring error;
    if (!ui::Panel(popup, false)) { busy = false; return false; }
    bool resized = false;
    try {
        if (save && !confirm && libraries.Propose(Current().fields[row], choice, error)) {
            busy = false;
            return Begin(row, Mode::Directory);
        }
        if (save && confirm) {
            if (libraries.adding && choice == 0) libraries.draft.entries.back().enabled = false;
            resized = libraries.Save(mods, error);
        }
    } catch (...) { error = L"Directory unavailable"; }
    if (!error.empty()) Trace("MCM directory error=%ls", error.c_str());
    if (resized) pages::LinkMenuPages(mods);
    const auto& mod = Current();
    rows.Build(mod);
    const int focus = row < rows.Count() ? row : rows.Count() - 1;
    const bool layout = !resized || (RefreshCategories(menu) && scroll.Restore() &&
        scroll.Fit(list, rows.Count(), visibleSettings, ui::ScrollSide::Right) && ui::Count(list, rows.Count()));
    focused = focus;
    const bool ok = layout && ui::Refresh(list) && ui::Select(list, focus) &&
        ui::SetText(title, error.empty() ? (inset ? L"Settings" : mod.DisplayName().c_str()) : error.c_str());
    busy = false;
    Hints(true);
    return ok && !failed;
}

bool Editor::ShowChoices() {
    const int count=int(ActiveField().choices.size());
    const int shown=(std::min)(count,popupRows);
    firstChoice=std::clamp(edit.draft-shown/2,0,count-shown);
    choiceBar.Clear();
    const bool ok=ui::Count(choices,shown) && ui::Refresh(choices) &&
        ui::Select(choices,edit.draft-firstChoice);
    if (longChoices) {
        ListenForMouse(menu,!fieldMode && count>shown);
        Trace("MCM dropdown count=%d first=%d selected=%d ok=%d",count,firstChoice,edit.draft,ok);
    }
    return ok;
}

bool Editor::MoveChoice(int target) {
    const int count=int(ActiveField().choices.size());
    const int previous=firstChoice;
    const int distance=target-edit.draft;
    edit.draft=std::clamp(target,0,count-1);
    // Leave a neighbor on either side so the stock cursor never hits
    // an artificial end while more options remain in that direction.
    if (count>popupRows) {
        if (std::abs(distance)==popupRows) firstChoice+=distance;
        firstChoice=std::clamp(firstChoice,edit.draft-popupRows+2,edit.draft-1);
        firstChoice=std::clamp(firstChoice,0,count-popupRows);
    }
    busy=true;
    const bool ok=(previous==firstChoice || ui::Refresh(choices)) &&
        ui::Select(choices,edit.draft-firstChoice);
    busy=false;
    Trace("MCM dropdown scroll first=%d selected=%d ok=%d",firstChoice,edit.draft,ok);
    return ok;
}

void Editor::CloseChoices() {
    search.Clear();
    if (!longChoices) return;
    longChoices=false;
    firstChoice=0;
    choiceBar.Clear();
    ListenForMouse(menu);
}

bool Editor::RefreshInput(int select) {
    busy=true;
    const auto& f=Current().fields[edit.row];
    input.Build(f);
    edit.draft=select>=0 ? select : input.view.saved;
    auto label=f.presentation==Presentation::Search ? f.label :
        f.presentation==Presentation::Number ? (f.type==Control::Dropdown ? f.label :
            f.choices.front()+L"  to  "+f.choices.back()) : L"Enter Text";
    if (f.presentation==Presentation::Search) {
        const int matches=input.map.front()==ValuePopup::Empty ? 0 : int(input.map.size());
        if (!search.Show(menu,1250.f,searchTop,L"Search choices...",input.buffer,matches,int(f.choices.size())))
            label=L"Search: "+input.buffer+L"_";
    }
    const bool ok=ui::SetText(title,label.c_str()) && ShowChoices();
    busy=false;
    Hints(true);
    return ok && !failed;
}

bool Editor::Text(wchar_t c) {
    if (!Typing()) return false;
    auto& text=input.buffer;
    const auto& field=Current().fields[edit.row];
    if (c==L'\b') {
        if (!text.empty()) text.pop_back();
    } else {
        if (c<32 || c==L'<' || c==127 || (c>=0xd800 && c<=0xdfff) ||
            (field.presentation==Presentation::Number && !std::wcschr(L"0123456789.-",c))) return true;
        if (input.replace) text.clear();
        if (text.size()<24 && !(text.empty() && c==L'$')) text.push_back(c);
    }
    input.replace=false;
    if (!RefreshInput()) failed=true;
    return true;
}

bool Editor::Back() {
    if (!edit.Active() && Nested()) {
        auto parent=std::move(parents.back());
        parents.pop_back();
        rows=std::move(parent.rows);
        tree=std::move(parent.tree);
        // Returning from a child can change a parent's links or values.
        // Reselect by ID even if the provider has reordered the collection.
        if (tree.api) {
            const auto id=tree.view.fields[parent.focus].id;
            if (!tree.Load(tree.api,tree.path)) return false;
            parent.focus=0;
            for (int i=0;tree.view.Contains(i);++i)
                if (tree.view.fields[i].id==id) parent.focus=i;
        }
        if (!ShowPage(parent.focus)) return false;
        scroll.Resume(parent.offset);
        return true;
    }
    return Finish(false);
}

bool Editor::ClearSearch() {
    if (!Typing() || Current().fields[edit.row].presentation!=Presentation::Search) return false;
    input.buffer.clear();
    if (!RefreshInput()) failed=true;
    return true;
}

bool Editor::SearchKeyboard() {
    if (!Typing() || Current().fields[edit.row].presentation!=Presentation::Search) return false;
    if (!OpenSteamKeyboard(search.panel ? search.panel : title,false)) ui::SetText(title,L"Steam keyboard unavailable");
    return true;
}

bool Editor::InputCommand() {
    if (!input.view.Contains(edit.draft)) return false;
    auto& target=Current().fields[edit.row];
    int index=input.map[edit.draft];
    if (index==ValuePopup::Keyboard) {
        const bool numeric=target.presentation==Presentation::Number;
        // Only a deliberate request can open an overlay. Physical typing
        // stays available regardless of which device opened the page.
        if (!RefreshInput()) return false;
        return OpenSteamKeyboard(popup,numeric) || ui::SetText(title,L"Steam keyboard unavailable");
    }
    if (index==ValuePopup::Empty) return true;
    if (index==ValuePopup::Clear) {
        input.buffer.clear();
        return RefreshInput();
    }
    if (index==ValuePopup::More || index==ValuePopup::Less) {
        const int current=input.NumberIndex(target);
        int next=current+(index==ValuePopup::More ? 1 : -1);
        if (current<0) next=target.saved;
        if (target.Contains(next)) input.buffer=target.choices[next];
        input.replace=true;
        return RefreshInput(edit.draft);
    }
    if (index==ValuePopup::Accept) {
        index=target.presentation==Presentation::Number ? input.NumberIndex(target) : target.Stage(input.buffer);
        if (index<0) return ui::SetText(title,L"Invalid value");
    }
    CloseChoices();
    mode=Mode::Value;
    edit.draft=index;
    if (!ui::Panel(popup,false)) return false;
    return Finish(true);
}

bool Editor::Finish(bool save) {
    if (!edit.Active()) return true;
    if (save && mode==Mode::Input) return InputCommand();
    auto& mod = Current();
    busy = true;
    const auto row = edit.row;
    CloseChoices();
    if (mod.framework) return DirectoryEdit(row, edit.draft, mode == Mode::Directory,
                                            save && (mode != Mode::Directory || edit.draft == 1 || (libraries.adding && edit.draft == 0)));
    const auto& field = ActiveField();
    const auto& target = mod.fields[row];
    if (field.type == Control::Slider) ListenForMouse(menu);
    if (mode != Mode::Value && edit.draft != 1) save = false;
    if (save && mode != Mode::Restart && mode != Mode::ConfirmValue) {
        resetAll = mode == Mode::ConfirmAll;
        requested = mode == Mode::Value ? edit.draft : target.initial;
        // Restore All has already presented a confirmation. Its restart
        // variant is chosen when opening that prompt.
        if (!resetAll && !target.Immediate(requested) && target.apply == Apply::Restart && requested != target.saved &&
            requested != target.active) {
            if (field.type == Control::Slider && !ui::Panel(gaugePanel, false)) {
                busy = false;
                return false;
            }
            busy = false;
            return Begin(row, Mode::Restart);
        }
        if (!resetAll && target.confirmNondefault && requested!=target.saved && requested!=target.initial) {
            if (field.type==Control::Slider && !ui::Panel(gaugePanel,false)) { busy=false; return false; }
            busy=false;
            return Begin(row,Mode::ConfirmValue);
        }
    }
    std::wstring error;
    const auto panel = field.type == Control::Slider ? gaugePanel : popup;
    const auto focus=resetAll && !mod.Contains(focused) ? focused : row;
    const auto fieldId=tree.api ? target.id : std::wstring{};
    const bool saved = save && (!resetAll && target.command != Command::None ?
        ChangeManagement(row,requested,error) : Change(row,requested,resetAll,restoring));
    if (!error.empty()) Trace("MCM management error=%ls", error.c_str());
    if (save && resetAll)
        Trace("MCM restore id=%ls row=%d all=%d ok=%d", mod.id.c_str(), row, resetAll, saved);
    Trace("MCM %s row=%d index=%d", saved ? "commit" : save ? "save-error" : "cancel", row,
          saved && mod.Contains(row) ? mod.fields[row].saved : edit.draft);
    if (saved && mod.restart && mod.Contains(row)) Trace("MCM restart row=%d pending=%d", row, mod.fields[row].Pending());
    edit.Cancel();
    mode = Mode::Value;
    int nextFocus=focus;
    if (saved && tree.api) {
        for (int i=0;mod.Contains(i);++i)
            if (mod.fields[i].id==fieldId) nextFocus=i;
    }
    const bool ok = ui::Panel(panel, false) && Relayout(nextFocus) &&
                    ui::SetText(title, !error.empty() ? error.c_str() : save && !saved ? L"Could not save settings" : Caption().c_str());
    busy = false;
    Hints(true);
    return ok && !failed;
}

void Editor::Option(const Event& native) {
    auto& mod = Current();
    // Keep the stored field indices stable. The priority between Enabled
    // and Variant has no row on an individual mod's page.
    auto e = native;
    if (e.kind>=SetupOption && e.kind<=PressOption) {
        if (native.index<0 || native.index>=rows.Count()) return;
        e.index=rows.items[native.index];
    }
    // Multiple visible radio choices share one field, save key, and reset target.
    if (e.kind>=SetupOption && e.kind<=PressOption && mod.Contains(e.index) &&
        mod.fields[e.index].presentation==Presentation::Radio) {
        const auto& field=mod.fields[e.index];
        const int choice=native.index-rows.Position(e.index);
        if (!field.Contains(choice)) return;
        if (e.kind==SetupOption) {
            rebirth_addr::LiveReadBatch reads;
            const auto& label=field.choices[choice];
            ui::LabelIcon(e.cell,nullptr);
            const auto group=choice ? L"" : field.label.c_str();
            ui::Indicator(e.cell,Presentation::Native,false);
            failed |= !ui::ActionRow(e.cell,native.index,ui::RowStyle::Action,0,label,group);
            if (!ui::Indicator(e.cell,Presentation::Radio,choice==field.saved))
                failed |= !ui::ActionRow(e.cell,native.index,ui::RowStyle::Action,0,
                    (choice==field.saved ? L"(o)   " : L"( )   ")+label,group);
            failed |= !ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),field.help.c_str());
            return;
        }
        if (!busy && !edit.Active() && e.kind==PressOption) {
            if (!mod.readOnly && field.saved!=choice) {
                focused=e.index;
                radioChoice=choice;
                mode=Mode::Value;
                restoring=false;
                edit.row=e.index;
                edit.draft=choice;
                failed=!Finish(true);
            }
            return;
        }
    }
    if (longChoices && e.kind>=SetupChoice && e.kind<=PressChoice) {
        if (e.index<0 || e.index>=popupRows) return;
        if (e.kind==SetupChoice && e.index==popupRows-1)
            choiceBar.Draw(list,e.cell,firstChoice,popupRows,int(ActiveField().choices.size()),choiceHeight);
        e.index+=firstChoice;
    }
    if (e.kind == SetupOption || e.kind == SetupChoice || e.kind == SetupGauge) {
        if (!Render(e)) {
            failed = true;
            Trace("MCM render failure kind=%zu index=%d", e.kind, e.index);
        }
        return;
    }
    if (busy) return;
    if (e.index==SettingRows::divider && (e.kind==SelectOption || e.kind==PressOption)) {
        if (e.kind==SelectOption && !edit.Active()) {
            const int next=rows.Position(focused)<native.index ? native.index+1 : native.index-1;
            busy=true;
            failed=!ui::Select(list,next);
            busy=false;
            if (!failed) Option({SelectOption,menu,0,0,list,next});
        }
        return;
    }
    if (e.kind == SelectOption) {
        // Some devices move the underlying list even with a popup open.
        // Keep the draft attached to its original row until Confirm/Back.
        if (edit.Active() && e.index != edit.row) {
            busy = true;
            if (ActiveField().type == Control::Slider)
                failed = !ui::Select(list, rows.Position(edit.row));
            else
                failed = !ui::Select(choices, edit.draft-firstChoice);
            busy = false;
        } else {
            if (mod.Contains(e.index) || e.index<0) {
                focused = e.index;
                radioChoice=native.index-rows.Position(focused);
                Artwork(focused);
                Hints(true);
            }
            scroll.Report(native.index);
            Trace("MCM focus row=%d", e.index);
        }
        return;
    }
    if (e.kind==PressOption && !edit.Active() && (rows.Link(e.index) ||
        (tree.api && mod.Contains(e.index) && mod.fields[e.index].action))) {
        failed=!Navigate(e.index);
        return;
    }
    if (e.kind==PressOption && !edit.Active() && e.index<0 && mod.Contains(~e.index)) {
        const auto& group=mod.fields[~e.index].group;
        if (!rows.folded.erase(group)) rows.folded.insert(group);
        busy=true;
        failed=!Relayout(e.index);
        busy=false;
        Hints(true);
        return;
    }
    if (e.kind == PressOption && !edit.Active() && mod.Contains(e.index)) {
        if (mod.framework && mod.fields[e.index].directory==-5) {
            busy=true;
            const bool ok=startup::OpenSupportReport(mods);
            busy=false;
            ui::SetText(title,ok ? L"Report opened" : L"Could not open report");
            return;
        }
        if (mod.readOnly) return;
        if (mod.framework && mod.fields[e.index].directory == -3) return;
        if (mod.framework && mod.fields[e.index].directory == -1)
            failed = !DirectoryEdit(e.index, 0, false, true);
        else if (!Begin(e.index)) failed = true;
    } else if (edit.Active()) {
        const auto& field = ActiveField();
        if (field.type != Control::Slider && field.Contains(e.index) &&
            (e.kind == SelectChoice || e.kind == PressChoice)) {
            if (longChoices && e.kind==SelectChoice && (native.index==0 || native.index==popupRows-1)) {
                if (!MoveChoice(e.index)) failed=true;
                return;
            }
            edit.draft = e.index;
            Trace("MCM preview row=%d index=%d", edit.row, edit.draft);
            if (e.kind == PressChoice) {
                if (!Finish(true)) failed = true;
            }
        }
        if (field.type == Control::Slider && e.kind == PressOption &&
            e.index == edit.row && !Finish(true)) failed = true;
    }
}

bool Editor::Adjust(int steps) {
    if (!visible || !edit.Active() || busy) return false;
    const auto& field = ActiveField();
    if (longChoices) {
        if (!MoveChoice(edit.draft-steps)) failed=true;
        return true;
    }
    if (field.type != Control::Slider) return false;
    const int direction = steps > 0 ? 1 : -1;
    const int initial = edit.draft;
    while (steps && edit.Move(field, direction)) steps -= direction;
    if (initial != edit.draft) {
        Trace("MCM preview row=%d index=%d", edit.row, edit.draft);
        busy = true;
        if (!DrawSlider()) failed = true;
        busy = false;
    }
    return true;
}

bool Editor::Key(const char* name, bool repeat) {
    if (!visible || busy) return false;
    const bool right = !std::strcmp(name, "Gamepad_DPad_Right") || !std::strcmp(name, "Gamepad_LeftStick_Right");
    const bool left = !std::strcmp(name, "Gamepad_DPad_Left") || !std::strcmp(name, "Gamepad_LeftStick_Left");
    if (!edit.Active()) {
        if (repeat) return false;
        if (!std::strcmp(name, "R") || !std::strcmp(name, "Gamepad_FaceButton_Top")) return Defaults();
        if (!std::strcmp(name, "G") || !std::strcmp(name, "Gamepad_FaceButton_Left")) return Defaults(true);
        return false;
    }
    if (Typing() && (!std::strcmp(name,"Gamepad_RightThumbstick") || !std::strcmp(name,"F2")))
        return repeat || SearchKeyboard();
    const int side=right || !std::strcmp(name,"Right") ? 1 :
                   left || !std::strcmp(name,"Left") ? -1 : 0;
    if (longChoices && side) {
        if (!MoveChoice(edit.draft+side*popupRows)) failed=true;
        return true;
    }
    if (ActiveField().type != Control::Slider) return false;
    if (side) return Adjust(side);
    if (!std::strcmp(name, "Gamepad_FaceButton_Bottom")) {
        if (!repeat && !Finish(true)) failed = true;
        return true;
    }
    return false;
}

bool Editor::FieldKey(int move,int side,bool enter) {
    if (edit.Active()) {
        const auto& field=ActiveField();
        if (enter) return Finish(true);
        if (field.type==Control::Slider) return !side || Adjust(side);
        if (!move && !side) return true;
        if (longChoices) return MoveChoice(edit.draft+(move ? move : side*popupRows));
        edit.draft=live::Step(edit.draft,int(field.choices.size()),move ? move : side);
        return ui::Select(choices,edit.draft);
    }
    int row=rows.Position(focused)+radioChoice;
    if (move) {
        row=live::Step(row,rows.Count(),move);
        if (rows.items[row]==SettingRows::divider) row=live::Step(row,rows.Count(),move);
        if (!ui::Select(list,row)) return false;
        Option({SelectOption,menu,0,0,list,row});
    } else if (enter) Option({PressOption,menu,0,0,list,row});
    return !failed;
}
}
