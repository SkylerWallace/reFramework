#pragma once
#include "Libraries.h"
#include "SettingRows.h"
#include "SettingsTree.h"
#include "Menu.h"
#include "Widgets.h"

namespace settings::mcm {
// Native controls are borrowed only for the lifetime of this Options menu.
// The game's underlying category and option data are never edited.
bool RefreshCategories(uintptr_t owner);
void ConfirmEdit(uintptr_t owner, int index);
struct Editor {
    Registry mods;
    int selected{};
    uintptr_t header[3]{}, notice{};
    ui::Footer shortcut;
    ui::SearchBar search;
    bool ClearSearch();
    bool lightBackground{},fieldMode{};
    bool FieldKey(int move,int side,bool enter);
    void Hints(bool open);
    float inset{};
    ui::ScrollRegion scroll;
    Edit edit;
    uintptr_t menu{}, listPanel{}, list{}, title{}, titlePanel{}, popup{}, choices{}, gaugePanel{}, gauge{};
    int stockCount{};
    bool visible{}, busy{}, failed{};
    bool Prepare(uintptr_t owner, uintptr_t options);
    bool Open(int count, int index);
    bool Close();
    void Option(const Event& event);
    bool Defaults(bool all = false);
    bool Adjust(int steps);
    bool Key(const char* name, bool repeat);
    bool Finish(bool save);
    bool Typing() const { return visible && !busy && edit.Active() && mode==Mode::Input; }
    bool SearchKeyboard();
    bool Text(wchar_t c);
    bool Back();
    bool Nested() const { return !parents.empty(); }
    bool AddDisabled() const { return mode == Mode::Directory && libraries.adding; }

private:
    enum class Mode { Value, ConfirmAll, ConfirmValue, Restart, Directory, Input };
    SettingRows rows;
    pages::TreePage tree;
    struct Parent {
        SettingRows rows;
        pages::TreePage tree;
        int focus;
        float offset;
        std::wstring label;
    };
    std::vector<Parent> parents;
    Mod joined;
    void UpdateJoinedView();
    bool ChangeManagement(int row,int value,std::wstring& error);
    Mod& Current() { return tree.api ? tree.view : joined.provider ? joined : mods[selected]; }
    const Mod& Current() const { return tree.api ? tree.view : joined.provider ? joined : mods[selected]; }
    bool CanReset(bool all) const;
    bool Navigate(int key);
    bool ShowPage(int key);
    bool Change(int row,int value,bool all,bool restore);
    std::wstring Caption() const;
    bool restoring{};
    ValuePopup input;
    float searchTop{};
    bool longChoices{};
    static constexpr int popupRows=6;
    int firstChoice{};
    ui::ChoiceBar choiceBar;
    bool ShowChoices();
    bool MoveChoice(int target);
    void CloseChoices();
    bool Relayout(int key);
    bool RefreshInput(int select=-1);
    bool InputCommand();
    void Artwork(int key);
    std::wstring artwork;
    LibraryPage libraries;
    bool DirectoryEdit(int row, int choice, bool confirm, bool save);
    Mode mode{};
    int focused{}, requested{}, radioChoice{};
    bool resetAll{};
    const Field& ActiveField() const;
    bool Begin(int row, Mode next = Mode::Value);
    bool DrawSlider();
    bool Render(const Event& event);
};
}
