// Exercise the real menu coordinator with synchronous, recycled test widgets.
// No game assets, hooks, Unreal installation, or live process are required.
#include "Menu.h"
#include "LiveSettings.h"
#include "ModBrowser.h"
#include "Libraries.h"
#include "Icons.h"
#include "NativeIcons.h"
static std::wstring drawnSprite;
#include "MenuKeys.h"
#include "SliderPad.h"
#include "SettingRows.h"
#include "RegisteredPages.h"
#include "Widgets.h"
#include "rebirth_addr.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
using namespace settings::mcm;
using settings::ui::Obj;
Obj menu = 1;
constexpr Obj categoryImage = 9000;
int batchDepth{}, outerBatches{};
int rowDepth{}, rowPasses{};
Origin origin = Origin::Title;
constexpr Obj list = 2, options = 3, heading = 4, cell = 5;
int count, focus, writes, modCount = 1, headerCount, slot, scrollRows;
bool restartMode{}, inventory{}, nativeDialogs{};
settings::ui::Answer answer{};
void Reply(int choice) {
    const auto done = answer;
    assert(done);
    answer = nullptr;
    done(menu, choice);
}
int categoryRefreshes{}, optionRefreshes{}, valueControlLookups{};
std::wstring valueText, rowLabel, guide, helpText;
constexpr auto navigation = L"<button=decide>\u00a0Confirm    <button=cancel>\u00a0Back";
constexpr Obj titleBox = 89;
constexpr Obj valueBox = 90;
bool scrollAvailable = true;
int fieldCount = 3, settingRows;
float listOffset, panelY;
std::wstring activeName;
constexpr Obj choices = 10, gauge = 11;
int committedValue = -1;
int optionCount, choiceCount, optionFocus, choiceFocus, commits, gaugeCount;
Obj wheelOwner{}, mouseOwner{};
int restores{}, restarts{};
bool ready = true, failNextRefresh, input = true;
std::wstring caption = L"Options", row;

bool browserTestWidgets{},fieldFixture{};
Event Category(Kind kind, int index) {
    const Obj widget = ((kind == SetupCategory && browserTestWidgets) || kind == SetupOption) ? 500 + index : cell;
    return {kind, menu, widget, list, options, index, count, optionCount, origin};
}

void Begin(int stock) {
    optionCount = 7;
    count = stock;
    focus = 0;
    assert(Before(Category(SetupCategory, 0)) == Action::Stock);
    assert(Before(Category(SelectCategory, 0)) == Action::Stock);
    AfterStock(Category(SelectCategory, 0));
}
}

namespace rebirth_addr {
LiveReadBatch::LiveReadBatch() { if (!rowDepth++) ++rowPasses; }
LiveReadBatch::~LiveReadBatch() { --rowDepth; }
}

namespace settings {
void Trace(const char*, ...) {}
namespace mcm {
void BootMods() noexcept {}
bool frameworkTest{}, browserTest{}, groupedTest{};
Favorites savedFavorites;
bool failFavorites{};
updates::View testUpdate;
int nexusOpens{};
bool browserAvailable{};
bool updates::OpenNexusFiles() noexcept {
    ++nexusOpens;
    return browserAvailable;
}
updates::View updates::Read(const std::wstring& approvedVersion) noexcept {
    if (approvedVersion == testUpdate.version && testUpdate.state == updates::Available) testUpdate.state = updates::Requested;
    return testUpdate;
}
Favorites ReadFavorites() noexcept { return savedFavorites; }
bool SaveFavorites(const Favorites& before, const Favorites& next) noexcept {
    assert(before == savedFavorites);
    if (failFavorites) return false;
    savedFavorites = next;
    return true;
}
int applied{};
std::vector<size_t> lastOrder;
void LibraryPage::Insert(Registry& mods) {
    if (!frameworkTest) return;
    Mod page;
    page.framework = true;
    if (browserTest) page.id = L"@framework";
    page.name = L"reLink Settings";
    page.fields = {{L"", L"External Mod Directory", L"Browse", Control::Dropdown, {L"Not configured"}}};
    mods.insert(mods.begin(), page);
}
namespace startup { bool OpenSupportReport(const Registry&) noexcept { return true; } }
bool LibraryPage::Propose(const Field&, int, std::wstring&) { question = L"Add directory?"; return true; }
bool LibraryPage::Save(Registry& pages, std::wstring&) {
    auto& page = pages.front();
    page.fields = {
        {L"", L"Enable External Mods", L"", Control::Dropdown, {L"Off",L"On"}, 1,1},
        {L"", L"Add External Mod Directory", L"", Control::Dropdown, {L"Browse..."}}
    };
    page.fields[0].directory = -2;
    page.fields[1].directory = -1;
    page.libraryPending = true;
    pages.resize(16);
    return true;
}
bool Reconcile(const Registry&, Registry&, size_t, std::wstring&) { return browserTest; }
void CacheManagement(const Mod&) {}
bool SaveOrder(Registry&,const std::vector<size_t>& order,bool,std::wstring&) {
    ++applied;
    lastOrder = order;
    return true;
}
bool ScheduleExit(bool restart) { assert(restart); ++restarts; return true; }
void ListenForMouse(Obj owner, bool slider) {
    mouseOwner = owner;
    wheelOwner = slider ? owner : 0;
}
bool RestoreAllDefaults(Mod& mod,const std::wstring& scope) noexcept {
    for (auto& field : mod.fields) if (field.Within(scope)) field.saved = field.initial;
    ++restores;
    return true;
}
static bool floatingAvailable{};
static int floatingAttempts{};
bool OpenSteamKeyboard(uintptr_t,bool) { ++floatingAttempts; return floatingAvailable; }
bool BindKeys(Obj) { return input; }
static int fieldReads{};
static bool modern{},nested{},longList{},radioTest{};
Registry FieldMods() { ++fieldReads; return DiscoverMods(); }
Registry DiscoverMods(bool) noexcept {
    if (browserTest) {
        Registry many(18);
        for (int i=0;i<18;++i) {
            auto& m = many[i];
            m.id = L"example." + std::to_wstring(i);
            m.name = L"Example " + std::to_wstring(i);
            m.author = i == 3 ? L"Author" : L"";
            m.manager.type = Package::Archive;
            m.fields = {{L"@enabled",L"Enabled",L"",Control::Toggle,{L"Off",L"On"}},
                        {L"@order",L"Load Order",L"",Control::Slider,{}},
                        {L"@variant",L"Variant",L"",Control::Dropdown,{L"A",L"B"}}};
            m.fields[0].command = Command::Enabled;
            m.fields[0].presentation = Presentation::Switch;
            m.fields[0].apply = Apply::Restart;
            m.fields[0].active = m.fields[0].saved = i != 17;
            m.fields[1].command = Command::Order;
            m.fields[1].saved = i;
            m.fields[2].command = Command::Variant;
        }
        if (groupedTest) {
            many.resize(5);
            for (int i=0; i<5; ++i) {
                many[i].manager.type = i==2 ? Package::Blueprint : Package::Native;
                many[i].manager.phase = i%2 ? RF_UI_READY : RF_GAME_READY;
            }
            return many;
        }
        many[2].manager.requiresIds = {many[0].id};
        return many;
    }
    Mod mod;
    mod.name = L"Sample Mod";
    mod.fields = {
        {L"hints", L"Hints", L"Tips", Control::Toggle, {L"Off",L"On"}, 1,1},
        {L"volume", L"Volume", L"Slider", Control::Slider, {L"0",L"1",L"2"}, 1,1},
        {L"theme", L"Theme", L"Color", Control::Dropdown, {L"A",L"B",L"C"}, 0,0}
    };
    if (radioTest) {
        mod.fields[2].presentation=Presentation::Radio;
        mod.fields[2].confirmNondefault=true;
    }
    if (longList) {
        auto& f=mod.fields[2];
        f.presentation=Presentation::Search;
        for (int i=3;i<30;++i) f.choices.push_back(L"Item "+std::to_wstring(i));
        f.saved=24;
    }
    if (modern) {
        auto& f=mod.fields;
        f[0].presentation=Presentation::Switch;
        f[1].presentation=Presentation::Number;
        f[1].parent=0;
        f[1].required=1;
        f[2].presentation=Presentation::Search;
        f[2].group=L"Optional";
        f.push_back({L"text",L"Text",L"Caption",Control::Dropdown,{L"Default"}});
        f.back().presentation=Presentation::Text;
    }
    if (nested) {
        mod.fields[1].page=L"Gear/Stats";
        mod.fields[2].page=L"Gear/Colors";
    }
    mod.readOnly = inventory;
    if (fieldFixture) {
        mod.fields.front().apply=Apply::Live;
        mod.id = L"example.field";
    }
    if (restartMode) mod.fields[1].apply = Apply::Restart;
    const auto templates = mod.fields;
    while (static_cast<int>(mod.fields.size()) < fieldCount)
        mod.fields.push_back(templates[mod.fields.size() % templates.size()]);
    Registry mods(modCount, mod);
    for (int i = 1; i < modCount; ++i) {
        mods[i].name = L"Mod " + std::to_wstring(i);
        mods[i].icon = i==11 ? L"native:U_Icon_Costume" : L"music";
        mods[i].fields.resize(1);
    }
    return mods;
}
bool Commit(Mod& mod, int index, int value) noexcept {
    assert(mod.Contains(index) && mod.fields[index].Contains(value));
    mod.fields[index].saved = value;
    committedValue = value;
    ++commits;
    return true;
}
}
namespace ui {
std::wstring confirmLabel;
bool Question(Obj owner, const wchar_t*, const wchar_t*, const wchar_t* confirm, Answer callback) {
    confirmLabel = confirm ? confirm : L"";
    if (!nativeDialogs) return false;
    assert(owner == menu && !answer);
    answer = callback;
    return true;
}
bool InDialog(Obj owner) { return owner == menu && answer != nullptr; }
std::wstring searchText;
int matches=-1,eligible=-1;
bool SearchBar::Show(Obj owner,float,float,const wchar_t* hint,const std::wstring& query,int found,int total) {
    assert(owner==menu && hint && *hint && found>=0 && found<=total);
    panel=998;
    searchText=query;
    matches=found;
    eligible=total;
    return true;
}
void SearchBar::Clear() { panel=0; matches=eligible=-1; searchText.clear(); }
DresscodeState InspectDresscode(Obj) { return DresscodeState::NoReunion; }
void Footer::Show(Obj, const wchar_t* keys) { guide = label = keys; }
void Footer::Clear() { guide.clear(); label.clear(); }
void Notice(Obj, Obj& widget, const wchar_t* label, bool light) {
    if (label) assert(light == (origin == mcm::Origin::System));
    widget = label ? 100 : 0;
}
Obj Child(Obj widget, int i) { return widget == gauge && i < gaugeCount ? cell : 0; }
bool Move(Obj widget, float, float) { return widget != 0; }
bool ScrollRegion::Fit(Obj widget, int rows, int capacity, ScrollSide side) {
    assert((widget == ::list || widget == options) && capacity > 0);
    assert(side == (widget == options ? ScrollSide::Right : ScrollSide::Left));
    if (rows <= capacity) return true;
    if (!scrollAvailable) return false;
    list = widget;
    (widget == options ? settingRows : scrollRows) = capacity;
    return true;
}
bool ScrollRegion::Offset(float& value) const {
    value = list == options ? listOffset : 0;
    return true;
}
void ScrollRegion::Resume(float) const {}
void ScrollRegion::Report(int) const {}
bool ScrollRegion::Restore() {
    if (list == options) settingRows = 0;
    if (list == ::list) scrollRows = 0;
    list = 0;
    return true;
}
bool EditorReady() { return true; }
bool Panel(Obj widget, bool show, float y) {
    if (show) panelY = y;
    return widget != 0;
}
bool Bound(Obj widget, const char*, Obj, const char*) { return widget != 0; }
bool Ready() { return ready; }
bool IsA(Obj widget, const char*) { return widget != 0; }
Obj Find(Obj widget, const char* name) {
    if (!widget) return 0;
    if (!std::strcmp(name,"Icon_SystemCategory")) return categoryImage;
    if (!std::strcmp(name,"Txt_Title")) return titleBox;
    if (!std::strcmp(name,"Txt_AbilityName")) { ++valueControlLookups; return valueBox; }
    if (!std::strcmp(name, "Txt_MainTitle")) return heading;
    if (!std::strcmp(name, "LeftMenu_ScrollBox")) return list;
    if (!std::strcmp(name, "SettingList")) return options;
    if (!std::strcmp(name, "SelectList")) return choices;
    if (!std::strcmp(name, "Gauge")) return gauge;
    return cell;
}
bool ReadText(Obj widget, wchar_t* value, int capacity) {
    assert(widget == heading);
    return !wcscpy_s(value, capacity, caption.c_str());
}
void TrackTitle(Obj, const std::wstring&) {}
void RecycleTitle(Obj) {}
bool SetText(Obj widget, const wchar_t* value) {
    if (widget == titleBox) rowLabel = value;
    if (widget == valueBox) valueText = value;
    (widget == heading ? caption : row) = value;
    return true;
}
int ReadIcon(Obj) { return 0; }
void RestoreCategoryImage(Obj) { drawnSprite.clear(); }
bool SetCategoryImage(Obj, Obj icon, int index, int, const wchar_t* path) {
    drawnSprite=path ? path : L"";
    assert(icon == categoryImage && batchDepth > 0);
    slot = index;
    return true;
}
bool ShowHeader(Obj, const mcm::Mod& mod, Obj (&widgets)[3], bool light) {
    assert(light == (origin == mcm::Origin::System));
    assert(!widgets[0] && !headerCount);
    activeName = mod.name;
    ++headerCount;
    widgets[0] = 99;
    return true;
}
void ChoiceBar::Clear() {}
void ChoiceBar::Draw(Obj,Obj,int first,int shown,int total,float) {
    assert(first>=0 && first+shown<=total && shown==6);
}
bool LabelIcon(Obj,const wchar_t* path,bool) { return path!=nullptr; }
bool ChoiceIcon(Obj,const wchar_t*) { return true; }
bool Indicator(Obj,mcm::Presentation,bool,bool) { return true; }
void Preview(Obj,const mcm::Mod&,Obj&,const std::wstring&) {}
void RemoveHeader(Obj (&widgets)[3]) {
    assert(widgets[0] == 99 && headerCount == 1);
    --headerCount;
    widgets[0] = 0;
}
void Dim(Obj,bool) {}
RowStyle rowStyle{};
WidgetBatch::WidgetBatch() {
    if (!batchDepth++) ++outerBatches;
}
WidgetBatch::~WidgetBatch() { --batchDepth; }
int actionFocus = -1, ranks[64]{};
bool failComposition{};
bool PaintedBounds(Obj widget, Bounds& bounds) {
    if (widget==998) bounds={100,50,620,44,1};
    else if (widget == list) bounds = {200,100,600,14*65,1.25f};
    else if (widget == menu) bounds = {0,0,1500,1200,1.25f};
    else if (widget == options) bounds = {200,100,600,12 * 65,1.25f};
    else if (widget >= 500 && widget < 564)
        bounds = {200,100 + 65.f * (widget-500) - listOffset*1.25f,580,65,1.25f};
    else return false;
    return true;
}
bool ActionRow(Obj widget, int line, RowStyle style, int rank, const std::wstring& text,const wchar_t*) {
    assert(rowDepth > 0);
    assert(widget >= 500 && line >= 0 && line < 64 && !text.empty());
    if (style == RowStyle::Heading) assert(rank == 0);
    ranks[line] = rank;
    rowStyle = style;
    return !failComposition;
}
void FocusActionRow(Obj owner, int line) { assert(owner == options); actionFocus = line; }
void RestoreActionRow(Obj) {}
void RestoreActionRows() { actionFocus = -1; rowStyle = RowStyle::Default; }
bool Visibility(Obj, uint8_t) { return true; }
bool SetHelp(Obj, const wchar_t* value) {
    helpText = value;
    for (const auto* instruction : {L"Up/down", L"Left/right", L"wheel", L"Confirm to", L"Back to", L"<button="})
        assert(helpText.find(instruction) == std::wstring::npos);
    return true;
}
bool Count(Obj scroller, int size) {
    if (scroller == options || scroller == choices || scroller == gauge) {
        auto kind = scroller == options ? mcm::SetupOption :
                    scroller == choices ? mcm::SetupChoice : mcm::SetupGauge;
        (scroller == options ? optionCount : scroller == choices ? choiceCount : gaugeCount) = size;
        for (int i = 0; i < size; ++i) mcm::Before(Category(kind, i));
        return true;
    }
    assert(scroller == list);
    ++writes;
    count = size;
    // SetItemCount may immediately rebuild the list before returning.
    for (int i = 0; i < count; ++i) {
        const auto event = Category(SetupCategory, i);
        if (mcm::Before(event) == mcm::Action::Style) mcm::Style(event);
    }
    return true;
}
bool Refresh(Obj widget) {
    if (widget == options) ++optionRefreshes;
    if (widget == list) ++categoryRefreshes;
    if (!failNextRefresh) return true;
    failNextRefresh = false;
    return false;
}
bool Select(Obj scroller, int index) {
    if (scroller == options || scroller == choices) {
        assert(index >= 0 && index < (scroller == options ? optionCount : choiceCount));
        (scroller == options ? optionFocus : choiceFocus) = index;
        mcm::Before(Category(scroller == options ? mcm::SelectOption : mcm::SelectChoice, index));
        return true;
    }
    assert(scroller == list && index >= 0 && index < count);
    focus = index;
    mcm::Before(Category(mcm::SelectCategory, index));
    return true;
}
}
}

int main() {
    {
        settings::mcm::KeyboardRequest request;
        request.Start(1);
        assert(!request.Retry(1000,false,true));
        assert(request.Retry(1001,false,true));
        assert(!request.Retry(2001,false,true) && !request.deadline);
        request.Start(3000);
        assert(!request.Retry(3050,true,true) && !request.deadline);
        assert(!request.Retry(4300,false,true)); // Dismissal cannot reopen it.
        request.Start(5000);
        assert(!request.Retry(6000,false,false) && !request.deadline);
    }
    {
        settings::mcm::SliderPad slider;
        assert(slider.Sample(false,true,0)==0);
        assert(slider.Sample(false,false,1)==0);
        assert(slider.Sample(false,true,2)==1);
        assert(slider.Sample(false,true,3)==0);
        assert(slider.Sample(false,true,332)==1);
        assert(slider.Sample(false,true,333)==0);
        assert(slider.Sample(true,false,340)==-1);
        assert(slider.Sample(false,false,350)==0);
        assert(slider.Sample(true,false,360)==-1);
    }
    {
        using namespace settings::mcm;
        Registry entries(2);
        auto& pack=entries.front();
        pack.id=L"sample";
        pack.name=L"Example Loader";
        pack.manager.type=Package::Native;
        pack.manager.dualBinary=L"example.dll";
        pack.fields.resize(2);
        pack.fields.front().command=Command::Enabled;
        pack.fields.front().saved=pack.fields.front().active=1;
        RF_SettingsPage provider{};
        provider.id=L"Sample";
        auto& page=entries.back();
        page.id=L"@sample";
        page.name=L"Example";
        page.icon=L"native:U_Icon_Costume";
        page.provider=&provider;
        page.fields.resize(3);
        page.fields[0].apply=Apply::Live;
        pages::LinkMenuPages(entries);
        assert(pack.DisplayName()==L"Example" && page.attachedPage && pack.menuPage==1);
        assert(pack.icon==page.icon);
        pack.icon=L"outfits";
        pages::LinkMenuPages(entries);
        assert(pack.icon==L"outfits");
        Browser menuList;
        menuList.favorites.insert(page.id);
        menuList.Build(entries);
        assert(menuList.rows.size()==1 && menuList.Favorite(pack));
        auto joined=pages::JoinedView(pack,page);
        assert(joined.manager.first==3 && joined.fields.size()==5 &&
               joined.fields[3].command==Command::Enabled);
        assert(pack.manager.first==0 && pack.fields.size()==2 && page.fields.size()==3);
        SettingRows rows;
        rows.Build(joined);
        assert((rows.items==std::vector<int>{3,SettingRows::divider,0,1,2}));
        rows.Build(pack);
        assert((rows.items==std::vector<int>{0}));
        menuList.field=true;
        menuList.mode=Browser::Live;
        menuList.Build(entries);
        assert(menuList.rows.size()==3 && menuList.rows[2]==0);
        provider.id=L"Unrelated";
        pages::LinkMenuPages(entries);
        assert(!page.attachedPage && pack.menuPage<0);
        entries.pop_back(); // A disabled package did not register a settings page.
        pack.fields.front().saved=pack.fields.front().active=0;
        pages::LinkMenuPages(entries);
        menuList.field=false;
        menuList.mode=Browser::Disabled;
        menuList.Build(entries);
        assert(menuList.rows.size()==1 && menuList.At(0)==0 && menuList.Favorite(pack));
        assert(pack.DisplayName()==L"Example" && pack.fields.front().command==Command::Enabled);
    }
    settings::ui::OrderChoices buttons{{{100,30,400,40},{100,80,400,40},{100,130,400,40}}};
    assert(buttons.Hit(200,50) == 0 && buttons.Hit(200,100) == 1 && buttons.Hit(200,150) == 2);
    assert(buttons.Hit(55,100) == -1 && buttons.Hit(200,73) == -1);
    buttons.rows[1].y = 60;
    assert(buttons.Hit(200,65) == -1);
    buttons.rows[1] = {};
    assert(buttons.Hit(200,150) == -1);
    using settings::ui::FooterLayout;
    const auto single = FooterLayout::Fit(100), pair = FooterLayout::Fit(300);
    assert(single.Left() > pair.Left() && single.StripLeft() > pair.StripLeft());
    for (auto layout : {single, pair, FooterLayout::Fit(0), FooterLayout::Fit(2000)}) {
        assert(layout.Left() + layout.width * layout.scale == 1860.f);
        assert(layout.StripLeft() < layout.Left() && layout.StripLeft() > 940.f);
    }
    assert(OptionsOrigin("GameInstance_2147482461")==Origin::Title);
    assert(OptionsOrigin("GameInstance_")==Origin::Unknown);
    assert(OptionsOrigin("GameInstance_1_extra")==Origin::Unknown);
    assert(OptionsOrigin("OtherGameInstance_1")==Origin::Unknown);
    assert(OptionsOrigin("EndGameInstance_2147482461")==Origin::Title);
    assert(OptionsOrigin("BP_EndGameInstance_C_2147482461")==Origin::Title);
    assert(OptionsOrigin("MenuRenderingWorld")==Origin::System);
    assert(OptionsOrigin("BP_EndGameInstance_C_")==Origin::Unknown);
    assert(OptionsOrigin("Fake_BP_EndGameInstance_C_1")==Origin::Unknown);
    assert(OptionsOrigin("BP_EndGameInstance_C_123_extra")==Origin::Unknown);
    optionCount = 7;
    count = 7;
    origin=OptionsOrigin("BP_EndGameInstance_C_2147482461");
    auto event = Category(SelectCategory, 0);
    assert(CanAttach(event));
    event.origin = Origin::Unknown;
    assert(!CanAttach(event));
    assert(Before(event) == Action::Stock);
    event.origin = Origin::System;
    assert(CanAttach(event));
    event.origin = Origin::Title;
    event.options = event.categories;
    assert(!CanAttach(event));
    event.options = options;
    event.left = -1;
    assert(!CanAttach(event));

    ready = false;
    Begin(7);
    assert(writes == 0);
    ready = true;
    input = false;
    Begin(7);
    assert(writes == 0);
    input = true;
    for (int stock : {7, 7, 8, 12}) {
        // Reopen the same instance with seven categories, then simulate
        // fresh instances on builds with additional native categories.
        origin = stock == 8 ? Origin::System : Origin::Title;
        if (stock != 7) menu = 100 + stock;
        Begin(stock);
        assert(count == stock + 1 && row == L"Mods");
        const int before = writes;
        // The native game also issues setup at zero with the *old*
        // extended count before reinstalling its stock count.
        assert(Before(Category(SetupCategory, 0)) == Action::Stock);
        assert(Before(Category(SetupCategory, stock)) == Action::Style);
        AfterStock(Category(SelectCategory, 0));
        assert(writes == before);
        for (int i = 0; i < stock; ++i) {
            assert(Before(Category(SetupCategory, i)) == Action::Stock);
            assert(Before(Category(SelectCategory, i)) == Action::Stock);
            assert(Before(Category(PressCategory, i)) == Action::Stock);
        }
        assert(Before(Category(SelectCategory, stock)) == Action::Consume);
        // Count synchronously calls back into Before and Style for each
        // recycled row. None should start a second reflection lifetime.
        const int opening = outerBatches;
        assert(Before(Category(PressCategory, stock)) == Action::Open);
        assert(batchDepth == 0 && outerBatches == opening + 1);
        assert(count == 1 && focus == 0 && caption == L"Mods");
        assert(row == L"No mod settings available");
        assert(!PageKey(menu + 1, true, false));
        assert(PageKey(menu, false, false));
        assert(PageKey(menu, true, true));
        assert(count == 1);
        const int closing = outerBatches;
        assert(PageKey(menu, true, false));
        assert(batchDepth == 0 && outerBatches == closing + 1);
        assert(count == stock + 1 && focus == stock && caption == L"Options");
        assert(!PageKey(menu, true, false));
        assert(Before(Category(PressCategory, stock)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Back);
        assert(count == stock + 1 && focus == stock);
        for (auto kind : {SetupOption, SelectOption, PressOption})
            assert(Before(Category(kind, 0)) == Action::Stock);
    }
    failNextRefresh = true;
    Begin(7);
    assert(count == 7 && focus == 0 && caption == L"Options");
    assert(Before(Category(PressCategory, 0)) == Action::Stock);
    EnableEditor(true);
    menu = 200;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(row == L"Sample Mod");
    assert(guide == navigation);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(optionCount == 3 && optionFocus == 0);
    assert(guide.find(navigation) != std::wstring::npos && guide.find(L"Reset All") != std::wstring::npos);
    Before(Category(SetupOption,0));
    assert(helpText == L"Tips");
    assert(EditorKey(menu,"G",false) && choiceCount == 2 && guide == navigation);
    assert(PageKey(menu,true,false));
    assert(Before(Category(PressOption, 0)) == Action::Consume);
    assert(choiceCount == 2 && choiceFocus == 1);
    assert(guide.find(L"<button=vert>") == 0 && guide.find(L"Reset") == std::wstring::npos);
    assert(Before(Category(SelectChoice, 0)) == Action::Consume);
    assert(PageKey(menu, true, false));
    assert(commits == 0 && optionFocus == 0);
    assert(Before(Category(PressOption, 0)) == Action::Consume);
    assert(Before(Category(PressChoice, 0)) == Action::Consume);
    assert(commits == 1 && optionFocus == 0);
    assert(Before(Category(PressOption, 1)) == Action::Consume);
    assert(gaugeCount == 2 && wheelOwner == menu);
    assert(guide.find(L"<button=horz>") == 0 && guide.find(navigation) != std::wstring::npos);
    assert(!SliderWheel(menu + 1, 1));
    assert(SliderWheel(menu, 0) && SliderWheel(menu, -1));
    assert(EditorKey(menu, "Gamepad_DPad_Right", false));
    assert(EditorKey(menu, "Gamepad_DPad_Left", true));
    assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", true) && commits == 1);
    assert(SliderWheel(menu, 1));
    assert(Before(Category(SelectOption, 2)) == Action::Consume && optionFocus == 1);
    assert(!EditorKey(menu + 1, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_LeftStick_Left", false));
    assert(PageKey(menu, true, false) && commits == 1 && optionFocus == 1);
    assert(!wheelOwner && !SliderWheel(menu, 1));
    assert(Before(Category(PressOption, 2)) == Action::Consume);
    assert(choiceFocus == 0 && choiceCount == 3);
    assert(Before(Category(PressChoice, 8)) == Action::Consume && commits == 1);
    assert(Before(Category(PressChoice, 2)) == Action::Consume && commits == 2);
    assert(optionFocus == 2);
    assert(PageKey(menu, true, false) && optionCount == 7 && focus == 0 && count == 1);
    assert(PageKey(menu, true, false) && focus == 7 && count == 8);
    assert(guide.empty());
    assert(Before(Category(PressOption, 0)) == Action::Stock);
    assert(Before(Category(PressChoice, 0)) == Action::Stock);
    assert(CategoryIcon(L"camera", 6) == 7 && CategoryIcon(L"unknown", 6) == 6);
    assert(CategoryIcon(L"outfits", 6) == 13 && CategoryIcon(L"music", 6) == 8);
    nested=true;
    menu=819;
    Begin(7);
    assert(Before(Category(PressCategory,7))==Action::Open);
    Before(Category(PressCategory,0));
    assert(optionCount==2);
    Before(Category(PressOption,1));
    assert(optionCount==2 && optionFocus==0);
    Before(Category(PressOption,1));
    assert(optionCount==1);
    Before(Category(PressOption,0));
    assert(PageKey(menu,true,false) && optionCount==1); // Cancel the draft first.
    assert(PageKey(menu,true,false) && optionCount==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && optionCount==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && optionCount==7);
    assert(PageKey(menu,true,false));
    nested=false;
    {
        const int savedCommits=commits;
        browserTestWidgets=longList=true;
        menu=819;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        Before(Category(PressOption,2));
        assert(optionCount==3 && choiceCount==6 && choiceFocus==3 && wheelOwner==menu);
        assert(EditorKey(menu,"Gamepad_DPad_Left",false) && choiceFocus==3); // 18
        assert(EditorKey(menu,"Gamepad_DPad_Right",false) && choiceFocus==3); // 24
        assert(settings::ui::Select(choices,4) && choiceFocus==4); // 25
        assert(settings::ui::Select(choices,5) && choiceFocus==4); // 26
        assert(SliderWheel(menu,-3) && choiceFocus==5); // 29 is now the last visible choice.
        assert(PageKey(menu,true,false) && optionCount==3 && optionFocus==2);
        assert(commits==savedCommits && !settingRows && !wheelOwner);
        Before(Category(PressOption,2));
        assert(guide.find(L"Steam Keyboard")!=std::wstring::npos);
        const auto priorAttempts=floatingAttempts;
        assert(EditorKey(menu,"Gamepad_RightThumbstick",false));
        assert(EditorKey(menu,"Gamepad_RightThumbstick",true));
        assert(floatingAttempts==priorAttempts+1 && choiceCount==6 && choiceFocus==3 && commits==savedCommits);
        assert(EditorKey(menu,"F2",false) && floatingAttempts==priorAttempts+2);
        floatingAttempts=priorAttempts;
        assert(settings::ui::matches==30 && settings::ui::searchText.empty());
        assert(ToolText(menu,L'9') && choiceCount==3 && settings::ui::matches==3);
        assert(ToolText(menu,L'z') && choiceCount==1 && settings::ui::matches==0);
        assert(PressSearch(menu,{200,60,1500,1200}) && settings::ui::searchText==L"9z");
        assert(PressSearch(menu,{710,60,1500,1200}) && settings::ui::matches==30);
        assert(ToolText(menu,L'9') && choiceCount==3);
        assert(guide.find(L"Steam Keyboard")!=std::wstring::npos);
        Before(Category(PressChoice,2));
        assert(committedValue==29 && commits==savedCommits+1 && optionCount==3);
        assert(settings::ui::matches==-1);
        assert(optionFocus==2 && PageKey(menu,true,false) && PageKey(menu,true,false));
        browserTestWidgets=longList=false;
        commits=savedCommits;
    }
    {
        const int prior=commits;
        const bool dialogs=nativeDialogs;
        nativeDialogs=radioTest=browserTestWidgets=true;
        menu=821;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        assert(optionCount==5);
        Before(Category(PressOption,4));
        assert(answer && commits==prior);
        Reply(0);
        assert(commits==prior);
        Before(Category(PressOption,4));
        Reply(1);
        assert(commits==prior+1 && optionFocus==4 && committedValue==2 && settings::ui::actionFocus==4);
        Before(Category(PressOption,2));
        assert(!answer && committedValue==0 && optionFocus==2);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        radioTest=browserTestWidgets=false;
        nativeDialogs=dialogs;
        commits=prior;
    }
    // Filtered rows and headings must never become persisted setting indices.
    const auto priorCommits=commits;
    modern=true;
    menu=820;
    Begin(7);
    assert(Before(Category(PressCategory,7))==Action::Open);
    Before(Category(PressCategory,0));
    assert(optionCount==5);
    Before(Category(PressOption,0));
    assert(optionCount==4 && committedValue==0);
    Before(Category(PressOption,1));
    assert(optionCount==3 && optionFocus==1);
    Before(Category(PressOption,1));
    Before(Category(PressOption,2));
    assert(ToolTyping(menu) && ToolText(menu,L'c') && choiceCount==1);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && settings::ui::matches==3);
    assert(ToolText(menu,L'c') && settings::ui::matches==1);
    Before(Category(PressChoice,0));
    assert(!ToolTyping(menu) && committedValue==2 && optionFocus==2);
    assert(settings::ui::matches==-1);
    Before(Category(PressOption,3));
    assert(ToolText(menu,L'Z') && PageKey(menu,true,false) && committedValue==2);
    Before(Category(PressOption,3));
    assert(ToolText(menu,L'A'));
    Before(Category(PressChoice,0));
    assert(committedValue==1 && optionFocus==3 && !floatingAttempts);
    Before(Category(PressOption,3));
    Before(Category(PressChoice,2)); // Steam unavailable
    assert(floatingAttempts==1 && choiceCount==3);
    // Steam unavailable leaves the draft available for physical input.
    assert(ToolText(menu,L'A') && ToolText(menu,L'b'));
    assert(ToolTyping(menu) && committedValue==1);
    Before(Category(PressChoice,0));
    assert(committedValue==2);
    floatingAvailable=true;
    Before(Category(PressOption,3));
    Before(Category(PressChoice,2));
    assert(floatingAttempts==2 && choiceCount==3 && ToolTyping(menu));
    assert(ToolText(menu,L'C') && PageKey(menu,true,false) && committedValue==2);
    floatingAvailable=false;
    Before(Category(PressOption,0));
    assert(optionCount==5);
    Before(Category(PressOption,1));
    assert(ToolText(menu,L'9'));
    Before(Category(PressChoice,0));
    assert(ToolTyping(menu) && ToolText(menu,L'\b') && ToolText(menu,L'2'));
    Before(Category(PressChoice,0));
    assert(!ToolTyping(menu) && committedValue==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    modern=false;
    assert(commits==priorCommits+6);
    commits=priorCommits;
    menu = 201;
    modCount = 25;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(count == 25 && scrollRows == 14 && focus == 0);
    assert(Before(Category(PressCategory, 25)) == Action::Consume && !headerCount);
    for (const auto& entry : nativeIcons)
        assert(entry.key.size()<=64 && NativeIconPath(entry.key)==entry.object);
    assert(!NativeIconPath(L"native:/Game/Other") && !NativeIconPath(L"native:U_CardGame_CostIcon_00"));
    assert(Before(Category(SetupCategory, 11)) == Action::Style);
    Style(Category(SetupCategory, 11));
    assert(drawnSprite==L"/Game/Menu/Resident/Texture/U_Icon_Costume.U_Icon_Costume");
    assert(Before(Category(SetupCategory, 12)) == Action::Style);
    assert(drawnSprite.empty());
    Style(Category(SetupCategory, 12));
    assert(row == L"Mod 12" && slot == 8 && drawnSprite.empty());
    for (int i : {0, 13, 14, 15, 24, 0}) {
        assert(Before(Category(SelectCategory, i)) == Action::Consume);
        assert(Before(Category(PressCategory, i)) == Action::Consume);
        assert(activeName == (i ? L"Mod " + std::to_wstring(i) : L"Sample Mod"));
        assert(optionCount == (i ? 1 : 3) && headerCount == 1);
        assert(PageKey(menu, true, false) && focus == i && optionCount == 7 && !headerCount);
        assert(count == 25 && scrollRows == 14);
    }
    assert(PageKey(menu, true, false) && count == 8 && focus == 7 && !scrollRows);
    for (int rows : {14, 15}) {
        ++menu;
        modCount = rows;
        Begin(7);
        assert(Before(Category(PressCategory, 7)) == Action::Open);
        assert(count == rows && scrollRows == (rows > 14 ? 14 : 0));
        assert(PageKey(menu, true, false) && !scrollRows);
    }
    // Borrow both scroll boxes together. Drafts and commits stay on the
    // absolute field even though its popup is in viewport coordinates.
    ++menu;
    fieldCount = 36;
    modCount = 25;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(optionCount == 36 && settingRows == 12 && scrollRows == 14);
    listOffset = 24 * 52.f;
    assert(Before(Category(PressOption, 34)) == Action::Consume);
    assert(panelY == -316.f + 96.f + 10 * 52.f);
    assert(EditorKey(menu, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", false));
    assert(commits == 3 && optionFocus == 34);
    assert(Before(Category(PressOption, 35)) == Action::Consume);
    assert(panelY <= -280.f + 96.f + 11 * 52.f);
    assert(PageKey(menu, true, false) && optionFocus == 35 && commits == 3);
    assert(PageKey(menu, true, false) && !settingRows && scrollRows == 14);
    assert(Before(Category(PressCategory, 1)) == Action::Consume);
    assert(optionCount == 1 && !settingRows && optionFocus == 0);
    assert(PageKey(menu, true, false) && focus == 1);
    assert(PageKey(menu, true, false) && !scrollRows && optionCount == 7);
    for (int fields : {12, 13, 128}) {
        ++menu;
        fieldCount = fields;
        modCount = 1;
        listOffset = 0;
        Begin(7);
        assert(Before(Category(PressCategory, 7)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Consume);
        assert(optionCount == fields && settingRows == (fields > 12 ? 12 : 0));
        // Press immediately during wrap, before the native offset catches up.
        assert(Before(Category(PressOption, fields - 1)) == Action::Consume);
        assert(panelY <= 395.f);
        assert(PageKey(menu, true, false) && optionFocus == fields - 1);
        assert(PageKey(menu, true, false) && !settingRows && optionCount == 7);
        assert(PageKey(menu, true, false));
    }
    // Defaults are actions on the highlighted field, never extra list rows.
    ++menu;
    fieldCount = 36;
    modCount = 1;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open && !OpenDefaults(menu));
    assert(Before(Category(PressCategory, 0)) == Action::Consume && mouseOwner == menu);
    const int prior = commits;
    listOffset = 24 * 52.f;
    assert(Before(Category(SelectOption, 34)) == Action::Consume);
    assert(!OpenDefaults(menu + 1) && !EditorKey(menu, "Gamepad_DPad_Left", true));
    assert(!EditorKey(menu, "Gamepad_DPad_Left", false));
    assert(!EditorKey(menu, "Gamepad_FaceButton_Top", true));
    const int previousChoices = choiceCount;
    assert(EditorKey(menu, "Gamepad_FaceButton_Top", false));
    assert(choiceCount == previousChoices && !wheelOwner && !SliderWheel(menu, 1));
    assert(!EditorKey(menu, "Gamepad_FaceButton_Left", true));
    assert(optionFocus == 34 && committedValue == 1 && commits == prior + 1 && !restores);
    for (int confirm : {-1, 0, 1}) {
        assert(EditorKey(menu, "Gamepad_FaceButton_Left", false));
        assert(!OpenDefaults(menu));
        assert(choiceCount == 2 && !choiceFocus && !restores);
        assert(Before(Category(PressChoice, 2)) == Action::Consume && !restores);
        if (confirm < 0) assert(PageKey(menu, true, false));
        else assert(Before(Category(PressChoice, confirm)) == Action::Consume);
        assert(optionCount == 36 && optionFocus == 34 && commits == prior + 1);
        assert(restores == (confirm == 1 ? 1 : 0));
    }
    assert(Before(Category(PressOption, 34)) == Action::Consume && !OpenDefaults(menu));
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && !mouseOwner);
    assert(PageKey(menu, true, false) && !OpenDefaults(menu));
    listOffset = 0;

    // Change origins and reopen the same field menu. One wheel movement
    // can contain many notches. Direction changes start at the clamped value.
    origin = Origin::System;
    ++menu;
    fieldCount = 3;
    for (int steps : {30, -30}) {
        Begin(8);
        assert(count == 9 && Before(Category(PressCategory, 8)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Consume);
        assert(!SliderWheel(menu, steps));
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(SliderWheel(menu, steps));
        const int previous = commits;
        assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", true) && previous == commits);
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(committedValue == (steps > 0 ? 2 : 0) && commits == previous + 1);
        assert(!wheelOwner && !SliderWheel(menu, steps));
        assert(PageKey(menu, true, false) && optionCount == 7);
        assert(PageKey(menu, true, false) && count == 9 && focus == 8);
    }
    origin = Origin::Title;
    ++menu;
    restartMode = true;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    const int beforeRestart = commits;
    for (int confirm : {0, 1}) {
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(EditorKey(menu, "Gamepad_DPad_Right", false));
        assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", false));
        assert(!wheelOwner && choiceCount == 2 && choiceFocus == 0 && commits == beforeRestart);
        assert(Before(Category(PressChoice, confirm)) == Action::Consume);
        assert(commits == beforeRestart + confirm && optionFocus == 1);
    }
    assert(committedValue == 2 && EditorKey(menu, "Gamepad_FaceButton_Left", false));
    assert(PageKey(menu, true, false) && restores == 1);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false));
    assert(choiceCount == 2 && choiceFocus == 0 && !restarts);
    assert(PageKey(menu, true, false) && !restarts);
    assert(PageKey(menu, true, false) && !restarts);
    assert(Before(Category(PressChoice, 0)) == Action::Consume && !restarts && count == 8);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(PageKey(menu, true, false));
    assert(Before(Category(PressChoice, 1)) == Action::Consume && restarts == 1);
    // The Changing Booth message owns input until it reports a result.
    nativeDialogs = true;
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(EditorKey(menu, "Gamepad_FaceButton_Left", false) && answer);
    assert(PageKey(menu, true, false) && answer);
    assert(Before(Category(PressChoice, 1)) == Action::Consume && restores == 1);
    Reply(-1);
    assert(restores == 1 && optionFocus == 0);
    assert(EditorKey(menu, "Gamepad_FaceButton_Left", false) && answer);
    Reply(1);
    assert(restores == 2);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && answer);
    assert(settings::ui::confirmLabel == L"Restart Game Now");
    Reply(2);
    testUpdate = {updates::Staged,L"1.2.3",false};
    assert(restarts == 1 && PageKey(menu, true, false) && answer);
    assert(settings::ui::confirmLabel == L"Exit Game");
    testUpdate = {};
    Reply(0);
    assert(restarts == 1 && count == 8);
    nativeDialogs = false;
    restartMode = false;
    inventory = true;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(Before(Category(PressOption, 0)) == Action::Consume && !OpenDefaults(menu));
    assert(guide == L"<button=cancel>\u00a0Back");
    assert(PageKey(menu, true, false) && !mouseOwner && PageKey(menu, true, false));
    inventory = false;
    ++menu;
    modCount = 25;
    scrollAvailable = false;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(!scrollRows && count == 7 && caption == L"Options" && focus == 0);
    scrollAvailable = true;
    frameworkTest = nativeDialogs = true;
    modCount = 0;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open && count == 1);
    assert(Before(Category(PressCategory, 0)) == Action::Consume && optionCount == 1);
    assert(valueText == L"Not configured" && guide == navigation);
    assert(!OpenDefaults(menu) && !EditorKey(menu, "Gamepad_FaceButton_Left", false));
    assert(Before(Category(PressOption, 0)) == Action::Consume && answer);
    Reply(0);
    assert(optionCount == 1 && Before(Category(PressOption, 0)) == Action::Consume && answer);
    Reply(1);
    assert(optionCount == 2 && optionFocus == 0);
    Before(Category(SetupOption,0));
    assert(rowLabel == L"Enable External Mods" && valueText == L"On");
    Before(Category(SetupOption,1));
    assert(rowLabel == L"Add External Mod Directory" && valueText == L"Browse...");
    assert(count == 16 && scrollRows == 14 && focus == 0);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && answer);
    Reply(0);
    assert(count == 8);
    ++menu;
    browserTest = browserTestWidgets = true;
    {
        auto hidden = DiscoverMods();
        hidden[1].internal = true;
        Browser visible;
        visible.Build(hidden);
        const auto& startup = visible.plan.order;
        assert(std::find(startup.begin(),startup.end(),1) != startup.end());
        assert(visible.rows.size()==17 && std::find(visible.rows.begin(),visible.rows.end(),1)==visible.rows.end());
        OrderDraft order;
        order.Start(hidden);
        assert(order.Count()==17);
        for (int i=0; i<order.Count(); ++i) assert(order.PackageAt(i)!=1);

        auto disabled = DiscoverMods();
        for (auto& mod : disabled) mod.fields[0].saved = 0;
        OrderDraft draft;
        draft.Start(disabled);
        assert(draft.rows.empty() && draft.Count() == 18 && draft.LineCount() == 19);
        assert(!draft.CanPick(0));
        auto singlePhase = disabled;
        singlePhase[0].fields[0].saved = 1;
        OrderDraft only;
        only.Start(singlePhase);
        assert(only.Ranked(0) && !only.CanPick(0));
        only.Pick(singlePhase, 0);
        assert(!only.Moving());
        assert(draft.Position(0) == -1); // Only the Inactive heading is skipped.
        for (int pos = 0; pos < draft.Count(); ++pos) {
            assert(!draft.Ranked(pos) && draft.PackageAt(pos) == pos);
            assert(draft.Line(pos) == pos + 1 && draft.Position(pos + 1) == pos);
        }
    }
    testUpdate = {updates::Available,L"1.2.3",false};
    Begin(7);
    assert(Before(Category(PressCategory,7)) == Action::Open && count == 23);
    Style(Category(SetupCategory,0));
    assert(rowLabel != L"Update to 1.2.3" && testUpdate.state == updates::Available);
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_Options"));
    Style(Category(SetupCategory,1));
    assert(rowLabel == L"Update to 1.2.3" && testUpdate.state == updates::Available);
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_Update"));
    assert(Before(Category(PressCategory,1)) == Action::Consume && testUpdate.state == updates::Requested);
    Style(Category(SetupCategory,1));
    assert(rowLabel == L"Update requested");
    assert(nexusOpens == 0);

    // A managed install without a live bridge has only a browser action.
    assert(std::wstring(updates::nexusFiles) == L"https://www.nexusmods.com/finalfantasy7rebirth/mods/2635?tab=files");
    testUpdate = {updates::ManagedOffline,L"1.2.3",true};
    Begin(7);
    assert(Before(Category(PressCategory,7)) == Action::Open && count == 23);
    settings::ui::Select(list,1);
    Style(Category(SetupCategory,1));
    assert(rowLabel == L"Update available (v1.2.3)" && helpText.find(L"Vortex") != std::wstring::npos);
    assert(guide.find(L"Open Nexus Mods") != std::wstring::npos && nexusOpens == 0);
    assert(Before(Category(PressCategory,1)) == Action::Consume && nexusOpens == 1);
    Style(Category(SetupCategory,1));
    assert(helpText.find(L"2635") != std::wstring::npos);
    browserAvailable = true;
    assert(Before(Category(PressCategory,1)) == Action::Consume && nexusOpens == 2);
    Style(Category(SetupCategory,1));
    assert(testUpdate.state == updates::ManagedOffline && helpText.find(L"2635") == std::wstring::npos);

    testUpdate = {updates::Conflict,L"1.2.3",true};
    Begin(7);
    assert(Before(Category(PressCategory,7)) == Action::Open);
    assert(Before(Category(PressCategory,1)) == Action::Consume && nexusOpens == 2);
    testUpdate = {};
    Begin(7);
    assert(Before(Category(PressCategory,7)) == Action::Open && count == 22);
    // Directory, load order, search, divider, then 18 installed mods.
    Style(Category(SetupCategory,1));
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_ChapterSelect"));
    Style(Category(SetupCategory,2));
    assert(drawnSprite == NativeIconPath(L"native:U_MainMenu_EnemyReport_LoupeIcon"));
    Style(Category(SetupCategory,4));
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_Craft_Other"));
    assert(!EditorKey(menu,"G",false) && guide.find(L"Favorite") == std::wstring::npos);
    settings::ui::Select(list,21);
    assert(guide.find(L"<button=square>\u00a0Favorite") != std::wstring::npos);
    assert(guide.find(navigation) != std::wstring::npos);
    assert(EditorKey(menu,"G",false) && focus == 4 && count == 22);
    assert(savedFavorites.count(L"example.17") && guide.find(L"Unfavorite") != std::wstring::npos);
    assert(EditorKey(menu,"G",true) && focus == 4 && savedFavorites.size() == 1);
    Style(Category(SetupCategory,4));
    assert(rowLabel == L"\u2605 Example 17  [Off]");
    settings::ui::Select(list,8);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && focus == 4);
    Style(Category(SetupCategory,4));
    assert(rowLabel == L"\u2605 Example 3" && savedFavorites.size() == 2);
    Style(Category(SetupCategory,5));
    assert(rowLabel == L"\u2605 Example 17  [Off]");
    failFavorites = true;
    assert(EditorKey(menu,"G",false) && savedFavorites.size() == 2 && focus == 4);
    failFavorites = false;
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && focus == 8);
    Style(Category(SetupCategory,8));
    assert(rowLabel == L"Example 3");
    settings::ui::Select(list,4);
    assert(EditorKey(menu,"G",false) && focus == 21 && savedFavorites.empty());
    assert(!applied && !answer);
    {
        Browser filtered;
        auto mods = DiscoverMods();
        LibraryPage{}.Insert(mods);
        filtered.query = L"Author";
        filtered.favorites = {L"example.17", L"example.3"};
        filtered.Build(mods);
        assert(filtered.rows.size() == 5 && filtered.At(4) == 4);
        assert(mods[4].id == L"example.3" && mods[18].id == L"example.17");
        // Only the All Mods view promotes failures. A failed favorite stays pinned once.
        {
            auto failures = mods;
            for (int i : {4, 8, 12}) {
                failures[i].manager.type = Package::Native;
                failures[i].manager.startupIssue = L"Test failure";
                failures[i].fields[0].active = 0;
            }
            Browser sortedMods;
            sortedMods.favorites = filtered.favorites;
            const auto plan = Resolve(failures);
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==18 && sortedMods.At(6)==8 && sortedMods.At(7)==12 && sortedMods.At(8)==1);
            assert(sortedMods.plan.order == plan.order && std::count(sortedMods.rows.begin(),sortedMods.rows.end(),4)==1);
            sortedMods.mode = Browser::Enabled;
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==1);
            sortedMods.mode = Browser::All;
            sortedMods.favorites.clear();
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==8 && sortedMods.At(6)==12);
        }
        const auto originalOrder = filtered.plan.order;
        mods[18].menuName = L"Archive Pack";
        mods[18].fileStem = L"ZArchivePack_P";
        filtered.query.clear();
        filtered.Build(mods);
        assert(filtered.At(4) == 18 && filtered.At(5) == 4 && filtered.plan.order == originalOrder);
        for (auto query : {L"archive pack",L"zarchivepack_p",L"example.17"}) {
            filtered.query = query;
            filtered.Build(mods);
            assert(filtered.rows.size() == 5 && filtered.At(4) == 18);
        }
    }
    settings::ui::Select(list,2);
    settings::ui::Select(list,3);
    assert(focus == 4);
    settings::ui::Select(list,3);
    assert(focus == 2);
    assert(EditorKey(menu,"Right",false) && focus == 13);
    assert(EditorKey(menu,"Gamepad_DPad_Left",false) && focus == 2);
    assert(EditorKey(menu,"Left",false) && focus == 0);
    assert(EditorKey(menu,"Gamepad_DPad_Right",false) && focus == 11);
    assert(MiddleBrowser(menu,{220,305,1500,1200}) && !answer); // divider
    assert(MiddleBrowser(menu,{220,570,1500,1200}) && answer && focus == 7);
    Reply(0);
    assert(MiddleBrowser(menu,{80,305,1500,1200}) && !answer && focus == 7);
    const int beforeValues = valueControlLookups, beforeCategories = categoryRefreshes;
    const int beforePaint = rowPasses;
    Before(Category(PressCategory,1));
    assert(rowDepth == 0 && rowPasses == beforePaint + 1);
    // A deferred row must validate independently of the opening callback.
    Before(Category(SetupOption, 10));
    assert(rowDepth == 0 && rowPasses == beforePaint + 2);
    assert(count == 22 && scrollRows == 14 && caption == L"Mods");
    assert(optionCount == 19 && settingRows == 12 && settings::ui::actionFocus == 0);
    assert(guide.find(L"Pick Up") != std::wstring::npos && guide.find(L"Reset Order") != std::wstring::npos);
    assert(categoryRefreshes == beforeCategories && settings::ui::ranks[16] == 17);
    assert(settings::ui::ranks[17] == 0 && settings::ui::ranks[18] == 0);
    // Pointer pickup must follow the rendered cell even when the native
    // selection is stale. Clipped rows and the divider cannot start a drag.
    listOffset = 0;
    OrderPress press;
    assert(!JumpOrder(menu,true) && !MiddleBrowser(menu,{220,570,1500,1200}));
    assert(PressOrder(menu,{100,340,1500,1200},false,press) && press.line == -1);
    assert(PressOrder(menu,{300,900,1500,1200},false,press) && press.line == -1);
    assert(PressOrder(menu,{300,315,1500,1200},false,press) && press.line == 3 && optionFocus == 3);
    assert(press.height == 65 && press.scale == 1.25f &&
           !JumpOrder(menu+1,true));
    assert(JumpOrder(menu,true) && optionFocus == 13);
    assert(guide.find(L"Position") != std::wstring::npos && guide.find(L"Undo") != std::wstring::npos);
    assert(EditorKey(menu,"Gamepad_DPad_Left",false) && optionFocus == 3);
    assert(EditorKey(menu,"Gamepad_LeftStick_Right",false) && optionFocus == 13);
    assert(EditorKey(menu,"Gamepad_DPad_Right",true) && optionFocus == 16);
    assert(EditorKey(menu,"Gamepad_LeftStick_Left",false) && optionFocus == 6);
    assert(JumpOrder(menu,false) && optionFocus == 0);
    assert(PageKey(menu,true,false) && optionFocus == 3 && !answer);
    listOffset = 7 * 52.f;
    assert(PressOrder(menu,{300,770,1500,1200},false,press) && press.line == -1);
    // A 1000 x 800 client rendering a 1500 x 1200 UI with a scrolled list.
    assert(PressOrder(menu,{200,80,1000,800},false,press) && press.line == 7 && optionFocus == 7);
    assert(press.height > 43 && press.height < 44);
    assert(PressOrder(menu,{300,120,1500,1200},false,press) && press.line == -1 && !JumpOrder(menu,true));
    assert(PressOrder(menu,{300,185,1500,1200},true,press) && answer && optionFocus == 8);
    assert(!JumpOrder(menu,true) && !PressOrder(menu,{300,315,1500,1200},false,press));
    Reply(0);
    listOffset = 0;
    assert(!OrderDrag(menu,18,1,true)); // inactive rows never enter SaveOrder
    settings::ui::Select(options,16);
    settings::ui::Select(options,17);
    assert(optionFocus == 18);
    assert(EditorKey(menu,"G",false) && answer);
    Reply(0);
    assert(optionCount == 19 && optionFocus == 18);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && answer);
    Reply(1);
    assert(optionCount == 18 && optionFocus == 17 && settings::ui::ranks[17] == 18);
    assert(OpenDefaults(menu) && !answer); // revert a pending enable
    assert(optionCount == 19 && optionFocus == 18);
    settings::ui::Select(options,0);
    assert(EditorKey(menu,"G",false) && answer);
    Reply(1); // Example 2 still requires Example 0
    assert(optionCount == 19 && optionFocus == 0);
    assert(PageKey(menu,true,false) && focus == 1);
    const int refreshed = categoryRefreshes;
    Before(Category(PressCategory,1));
    assert(PageKey(menu,true,false) && focus == 1 && refreshed == categoryRefreshes);
    Before(Category(PressCategory,1));
    // Delayed callbacks from the mod list must never operate on a tool.
    assert(Before(Category(PressCategory,0)) == Action::Consume && !ToolTyping(menu));
    Before(Category(PressOption,0));
    settings::ui::Select(options,3);
    assert(optionFocus == 0); // requires Example 0
    settings::ui::Select(options,1);
    assert(PageKey(menu,true,false) && optionFocus == 0 && !answer);
    Before(Category(PressOption,3));
    const int beforeMove = optionRefreshes;
    settings::ui::Select(options,15);
    assert(beforeMove == optionRefreshes);
    Before(Category(PressOption,15));
    assert(EditorKey(menu,"G",false) && !answer); // protect a dirty draft
    assert(PageKey(menu,true,false) && answer);
    Reply(2);
    assert(optionCount == 19 && !applied);
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(optionCount == 7 && settings::ui::actionFocus == -1);
    assert(!applied && focus == 1 && !settingRows && caption == L"Mods" && count == 22);
    Before(Category(PressCategory,1));
    assert(OrderDrag(menu,3,14,false) && OrderDrag(menu,3,14,true));
    assert(PageKey(menu,true,false) && answer);
    Reply(1);
    assert(applied == 1 && lastOrder[14] == 4);
    Before(Category(PressCategory,1));
    Before(Category(PressOption,3));
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && ToolTyping(menu));
    assert(ToolText(menu,L'1') && ToolText(menu,L'2'));
    Before(Category(PressOption,0));
    assert(optionFocus == 11);
    Before(Category(PressOption,11));
    assert(EditorKey(menu,"R",false));
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(beforeValues == valueControlLookups);
    Before(Category(PressCategory,2));
    assert(optionCount==4 && optionFocus==0 && ToolTyping(menu));
    Before(Category(SelectOption,1));
    assert(optionFocus==2 && !ToolTyping(menu));
    Before(Category(SetupOption,2));
    assert(rowLabel==L"Filter" && valueText==L"All Mods" && helpText==Browser::descriptions[Browser::All]);
    Before(Category(PressOption,2));
    assert(choiceCount==5 && choiceFocus==0);
    Before(Category(SelectChoice,Browser::Restart));
    assert(PageKey(menu,true,false) && optionCount==4 && optionFocus==2);
    Before(Category(SetupOption,2));
    assert(valueText==L"All Mods");
    Before(Category(SelectOption,1));
    assert(optionFocus==0 && ToolTyping(menu));
    Before(Category(PressOption,0));
    assert(settings::ui::matches==18 && settings::ui::eligible==18);
    assert(ToolText(menu,L'z') && count==5 && EditorKey(menu,"Delete",false) && count==22);
    const int beforeTyping=optionRefreshes;
    for (auto c:std::wstring(L"AUTHOR")) assert(ToolText(menu,c));
    assert(beforeTyping==optionRefreshes && ToolTyping(menu));
    assert(settings::ui::matches==1 && settings::ui::searchText==L"AUTHOR" && count==5);
    assert(PageKey(menu,true,false) && settings::ui::matches==-1 && count==5);
    Before(Category(PressCategory,4));
    assert(optionCount == 3 && activeName == L"Example 3");
    Before(Category(SetupOption,0));
    assert(settings::ui::rowStyle==settings::ui::RowStyle::Action);
    Before(Category(PressOption,0));
    assert(answer);
    Reply(0);
    Before(Category(SelectOption,1));
    assert(optionFocus==2);
    Before(Category(SelectOption,1));
    assert(optionFocus==0);
    Before(Category(PressOption,2));
    assert(choiceCount == 2); // variant, no priority slider
    PageKey(menu,true,false);
    PageKey(menu,true,false);
    assert(focus == 4 && EditorKey(menu,"Gamepad_FaceButton_Top",false) && answer);
    Reply(1);
    Before(Category(PressCategory,2));
    Before(Category(PressOption,3));
    assert(count == 22);
    Before(Category(PressCategory,2));
    Before(Category(PressOption,2));
    assert(choiceCount == 5 && choiceFocus == Browser::All);
    Before(Category(PressChoice,Browser::Restart));
    assert(count == 5);
    Before(Category(PressCategory,2));
    Before(Category(PressOption,2));
    assert(choiceFocus == Browser::Restart);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(count == 8);
    ++menu;
    groupedTest = true;
    Begin(7);
    Before(Category(PressCategory,7));
    Before(Category(PressCategory,1));
    assert(settings::ui::ranks[0] == 0 && settings::ui::ranks[1] == 1);
    assert(settings::ui::ranks[4] == 0 && settings::ui::ranks[5] == 1);
    assert(optionCount == 7 && optionFocus == 1 && settings::ui::rowStyle == settings::ui::RowStyle::Action);
    const int beforeClose = optionRefreshes;
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == beforeClose && Before(Category(SetupOption,0)) == Action::Consume);
    Before(Category(PressCategory,1));
    assert(optionFocus == 1 && settings::ui::ranks[1] == 1);
    Before(Category(PressOption,0)); // heading cannot pick up a package
    settings::ui::Select(options,3);
    settings::ui::Select(options,4);
    assert(optionFocus == 5 && settings::ui::actionFocus == 5);
    settings::ui::Select(options,4);
    assert(optionFocus == 3);
    const int initialRefreshes = optionRefreshes;
    Before(Category(PressOption,3));
    Before(Category(SetupOption,3));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Held);
    Before(Category(SetupOption,4));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Heading);
    Before(Category(SetupOption,5));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Muted);
    settings::ui::Select(options,4);
    assert(optionFocus == 3);
    settings::ui::Select(options,5);
    assert(optionFocus == 3);
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == initialRefreshes);
    settings::ui::Select(options,5);
    Before(Category(PressOption,5));
    assert(EditorKey(menu,"G",false) && ToolText(menu,L'2'));
    Before(Category(PressOption,0));
    assert(optionFocus == 6);
    Before(Category(PressOption,6));
    assert(PageKey(menu,true,false) && answer);
    Reply(1);
    assert((lastOrder == std::vector<size_t>{1,3,5,4,2}));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Default);
    Before(Category(PressCategory,1));
    assert(OrderDrag(menu,1,6,true) && optionFocus == 3);
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(PageKey(menu,true,false));
    Before(Category(PressCategory,7));
    settings::ui::failComposition = true;
    Before(Category(PressCategory,1));
    assert(optionCount == 7 && settings::ui::actionFocus == -1 && focus == 1 && caption == L"Mods");
    settings::ui::failComposition = false;
    const int beforeStock = optionRefreshes;
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == beforeStock + 1 && Before(Category(SetupOption,0)) == Action::Stock);
    // A freshly constructed Options widget skips the stock category page in the field.
    using settings::live::Key;
    ++menu;
    origin=Origin::System;
    fieldFixture=true;
    browserTest=groupedTest=browserTestWidgets=inventory=restartMode=false;
    fieldCount=3;
    modCount=1;
    count=optionCount=7;
    assert(!OpenFieldOptions(menu));
    assert(Before(Category(SetupCategory,0))==Action::Stock);
    AfterStock(Category(SetupCategory,0));
    AfterStock(Category(SetupOption,0));
    assert(OpenFieldOptions(menu) && fieldReads==1 && caption==L"Mods" && count==3 && focus==2);
    assert(guide.find(L"All Mods") != std::wstring::npos && guide.find(navigation) != std::wstring::npos);
    assert(FieldKey(menu,Key::Reset) && savedFavorites.count(L"example.field"));
    assert(guide.find(L"Unfavorite") != std::wstring::npos);
    assert(FieldKey(menu,Key::Reset) && savedFavorites.empty());
    assert(FieldKey(menu,Key::Confirm) && optionCount==3);
    const int previousCommits=commits;
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Up));
    assert(FieldKey(menu,Key::Back) && commits==previousCommits);
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Up));
    assert(FieldKey(menu,Key::Confirm) && commits==previousCommits+1 && committedValue==0);
    assert(FieldKey(menu,Key::Back) && focus==2);
    assert(FieldKey(menu,Key::Up) && focus==0);
    assert(FieldKey(menu,Key::Down) && focus==2);
    assert(FieldKey(menu,Key::Up) && focus==0);
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Down) && FieldKey(menu,Key::Confirm) && choiceCount==6);
    assert(FieldKey(menu,Key::Down) && FieldKey(menu,Key::Confirm));
    assert(!FieldKey(menu,Key::Back));
    CloseFieldOptions(menu);
    assert(guide.empty());
    assert(!FieldKey(menu,Key::Confirm));
    ++menu;
    Begin(7);
    assert(count==8);
    std::puts("MCM navigation, recycling, fallback, and stock routing passed");
}
