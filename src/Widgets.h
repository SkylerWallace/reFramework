#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "BlueprintEvents.h"
#include "CommandLookup.h"

namespace settings::mcm { struct Mod; enum class Presentation; }

// Game-thread only. Objects are borrowed for the current UI dispatch.
namespace settings::ui {
using Obj = uintptr_t;

// Vertical positions from EEndMenuScrollBarPosition.
enum class ScrollSide : uint8_t { Right = 1, Left = 2 };

// Borrow a vertical EndVirtualScrollBox for one screen. The game handles
// scrolling, row recycling, input, and rendering its own scrollbar.
struct ScrollRegion {
    Obj list{};
    int desired{};
    uint8_t position{};
    struct Margin { float left, top, right, bottom; } bounds{};
    bool Fit(Obj widget, int rows, int capacity, ScrollSide side);
    bool Restore();
    bool Offset(float& value) const;
    void Resume(float value) const;
    void Report(int index) const;
};

// Options uses a 1920 x 1080 design canvas. Keep the last glyph group
// aligned with the stock guide and grow the shaded strip to the left.
struct FooterLayout {
    static constexpr float right = 1860.f, top = 1013.f, scale = .88f;
    float width;
    float Left() const { return right - width * scale; }
    float StripLeft() const { return Left() - 54.f; }
    static FooterLayout Fit(float measured) {
        return {measured > 0 && measured < 970.f ? measured : 970.f};
    }
};
// EndListBox owns choice input. The Options virtual list owns the scrollbar.
struct ChoiceBar {
    Obj owner{},bar{};
    void Draw(Obj list,Obj cell,int first,int shown,int total,float rowHeight);
    void Clear();
};
// The focused native list keeps its navigation while this field receives text.
struct SearchBar {
    Obj panel{}, value{}, count{}, caret{}, clear{};
    static constexpr float width=620.f, height=44.f, clearWidth=44.f;
    bool Show(Obj menu, float x, float y, const wchar_t* hint, const std::wstring& query,
              int matches, int total);
    void Clear();
};
struct Footer {
    Obj text{}, shade{};
    std::wstring label;
    // Keep the device-aware navigation pair last, in stock Options order.
    // Informational rows have no Confirm action.
    void Actions(Obj menu, const wchar_t* extra = nullptr, const wchar_t* confirm = L"Confirm",
                 const wchar_t* back = L"Back") {
        std::wstring keys;
        if (extra) keys = std::wstring(extra) + L"    ";
        if (confirm) keys += std::wstring(L"<button=decide>\u00a0") + confirm + L"    ";
        keys += std::wstring(L"<button=cancel>\u00a0") + back;
        Show(menu, keys.c_str());
    }
    void Show(Obj menu, const wchar_t* keys);
    void Clear();
};
void Notice(Obj menu, Obj& widget, const wchar_t* label, bool light);
using Answer = void (*)(Obj, int);
bool Question(Obj menu, const wchar_t* text, const wchar_t* cancel, const wchar_t* accept, Answer answer);
bool Message(Obj menu, const wchar_t* text, const wchar_t* const* labels, int count, Answer answer);
bool InDialog(Obj menu);
void VerifyDispatcher(const char* stage = "early") noexcept;
bool Ready();
bool IsA(Obj object, const char* type);
bool ActorClass(Obj type,const std::wstring& expected);
bool StartBlueprintActor(const mcm::Mod& mod,Obj context);
void VisitBlueprintWorld(Obj context) noexcept;
enum class DresscodeState { NoReunion, Waiting, Present };
DresscodeState InspectDresscode(Obj context);
void LiveField(Obj context) noexcept;
void CaptureKeyboardPad(bool active);
bool CreateFieldOptions(Obj owner,Obj& widget);
void RemoveFieldOptions(Obj& widget);
void IndexFieldHud(bool restart,bool hide);
void FieldHud(Obj command,Obj options,bool hide);
void StopBlueprintActors() noexcept;
bool ScriptSettings(Obj actor,const mcm::Mod& mod);
bool ScriptEvent(Obj actor,blueprint::Event event,bool validateOnly,bool* answer=nullptr,
                 Obj before=0,Obj after=0);
Obj LegacyThumbnail(Obj meta);
bool OriginalOptions(Obj config,const std::vector<uint64_t>& keys, uint8_t* values,bool write);
bool LegacyBoolean(Obj loader,Obj config,uint64_t key,bool write,bool& value);
bool ConnectCommandLookup(blueprint::CommandLookup& lookup,Obj instance);
bool VerifyCommandLookup(Obj actor,Obj extension);
void DisconnectCommandLookup(blueprint::CommandLookup& lookup);
bool CommandMenuClosed(Obj actor);
bool OpenCommandMenu(Obj actor);
bool CacheCommandMenus(Obj actor,Obj controller);
bool RegisterExtension(Obj loader,Obj extension);
bool RegisterLegacy(Obj loader,Obj actor,Obj config,Obj meta,uint64_t plugin,unsigned count);
bool ScriptActor(Obj actor,Obj expectedClass,const std::string& name);
// For immediate logging. The next 16 name lookups reuse these buffers.
const char* Name(Obj object);
const char* ClassName(Obj object);
Obj Property(Obj owner, const char* property);
Obj Find(Obj userWidget, const char* name);

bool Invoke(Obj object, const char* type, const char* function, void* params, unsigned size);
bool SetText(Obj object, const wchar_t* text);
bool ReadText(Obj widget, wchar_t* value, int capacity);
bool SetHelp(Obj button, const wchar_t* text);
int ReadIcon(Obj cell);
Obj LoadMenuSprite(const wchar_t* path);
void RestoreCategoryImage(Obj cell);
bool SetCategoryImage(Obj cell, Obj icon, int index, int gear, const wchar_t* path);
void Dim(Obj text, bool dim);
enum class RowStyle { Default, Action, Heading, Muted, Held };
// Scoped to one synchronous UI operation, including nested setup callbacks.
struct WidgetBatch {
    WidgetBatch();
    ~WidgetBatch();
    WidgetBatch(const WidgetBatch&) = delete;
    WidgetBatch& operator=(const WidgetBatch&) = delete;
};

// A non-interactive native canvas inside a virtual button. The host retains
// navigation and help. Rank zero omits the number column for plain actions.
struct Bounds {
    float x{}, y{}, width{}, height{}, scale{};
    bool Contains(float px, float py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};
bool PaintedBounds(Obj widget, Bounds& bounds);
void TrackTitle(Obj cell=0, const std::wstring& full={});
void RecycleTitle(Obj cell);

// Only accept a unique hit on a complete, ordered set of native choices.
struct OrderChoices {
    Bounds rows[3]{};
    int Hit(float x, float y) const {
        int hit = -1;
        for (int i=0; i<3; ++i) {
            const auto& row = rows[i];
            if (!(row.height > 0 && row.width > 0) ||
                (i && rows[i-1].y + rows[i-1].height > row.y)) return -1;
            if (row.Contains(x,y)) hit = i;
        }
        return hit;
    }
};
void OrderDialogClick(Obj menu, float x, float y);
bool ActionRow(Obj cell, int line, RowStyle style, int rank, const std::wstring& text,
               const wchar_t* group=nullptr);
void FocusActionRow(Obj list, int line);
void RestoreActionRow(Obj cell);
void RestoreActionRows();
bool Visibility(Obj object, uint8_t value);
bool Count(Obj scroller, int value);
bool Refresh(Obj scroller);
bool Select(Obj scroller, int index);
bool EditorReady();
bool ShowHeader(Obj menu, const mcm::Mod& mod, Obj (&widgets)[3], bool light);
bool LabelIcon(Obj cell,const wchar_t* path,bool divider=false);
bool ChoiceIcon(Obj cell,const wchar_t* path);
bool Indicator(Obj cell,mcm::Presentation style,bool checked,bool popup=false);
void Preview(Obj menu,const mcm::Mod& mod,Obj& image,const std::wstring& name);
void RemoveHeader(Obj (&widgets)[3]);
Obj Child(Obj list, int index);
bool Move(Obj object, float x, float y);
bool Panel(Obj object, bool visible, float y = 0);
bool Bound(Obj list, const char* type, Obj menu, const char* setup);
}
