#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Widgets.h"
#include "Dispatcher.h"
#include "ReunionOptions.h"
#include "MenuNames.h"
#include "../sdk/RetroFitsPair.h"
#include "NativeUI.h"
#include "Overflow.h"
#include "rui_game.h"
#include "rui_layout.h"
#include "Controls.h"
#include "SettingArt.h"
#include "BlueprintSettings.h"
#include "Settings.h"
#include "rebirth_addr.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cwchar>
#include <initializer_list>

namespace settings::ui {
namespace {
namespace ue = rebirth_addr;
constexpr auto scrollType = "EndVirtualScrollBox";

// Candidate x64 UE4.26 reflection layout, shared with rebirth_addr. Resolve
// game-specific fields by name and validate live identities before dispatch.
constexpr unsigned objectClass = 0x10, objectName = 0x18, outer = 0x20;
constexpr unsigned superClass = 0x40, structSize = 0x58;
constexpr unsigned flags = 0xB0, parameterSize = 0xB6;
constexpr unsigned properties = 0x50, fieldClass = 0x08, fieldOwner = 0x10, nextField = 0x20;
constexpr unsigned arrayDim = 0x38, elementSize = 0x3C, fieldOffset = 0x4C;
struct FName { uint32_t index, number; };

template<class T>
T Read(Obj address) {
    T value{};
    __try {
        std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof value);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ?
                EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return {};
    }
    return value;
}

// A list rebuild can perform thousands of identical reflection lookups.
// Share only immutable metadata for one synchronous call and its callbacks.
struct ReflectionBatch {
    struct Type { std::string name; Obj cls; };
    struct Field { Obj cls; std::string name; int offset; };
    struct Call { Obj cls; std::string name; unsigned bytes; Obj method; };
    std::vector<Type> types;
    std::vector<Field> fields;
    std::vector<Call> calls;
    std::vector<std::pair<Obj,Obj>> parents;
    Obj gameplay{};
    int depth{};
};
thread_local ReflectionBatch batch;

Obj WidgetClass(const char* name) {
    if (!batch.depth) return ue::live_find_class(name);
    for (const auto& t : batch.types) if (t.name == name) return t.cls;
    const auto cls = ue::live_find_class(name);
    if (cls) batch.types.push_back({name,cls});
    return cls;
}

int WidgetField(Obj cls, const char* type, const char* field) {
    if (!batch.depth) return ue::live_property_offset(type,field);
    for (const auto& f : batch.fields) if (f.cls == cls && f.name == field) return f.offset;
    const auto offset = ue::live_property_offset(type,field);
    if (offset >= 0) batch.fields.push_back({cls,field,offset});
    return offset;
}

// For known base classes use the declaring class as the cache key, just
// as Property does for the concrete widget class. Never cache field values.
int WidgetField(const char* type, const char* field) {
    if (!batch.depth) return ue::live_property_offset(type,field);
    const auto cls = WidgetClass(type);
    return cls ? WidgetField(cls, type, field) : -1;
}

Obj ClassOf(Obj object) {
    return ue::live_object_valid(object) ? Read<Obj>(object + objectClass) : 0;
}

DispatcherAddress dispatcher;
Obj Dispatcher() { return dispatcher.Get(); }

// A direct call to the base implementation is only valid if this receiver
// uses it. Locate the resolved method in the receiver's own virtual table.
bool SupportsDispatch(Obj object, Obj target) {
    const auto table = Read<Obj>(object);
    if (!table || !target) return false;
    for (unsigned slot = 0; slot < 96; ++slot) {
        if (Read<Obj>(table + slot * sizeof(Obj)) == target) return true;
    }
    return false;
}

struct Parameter {
    unsigned offset, size;
    const char* kind;
};

// A changed signature can have the same total byte count. Check each
// reflected parameter before interpreting its bytes as a known UI control.
bool Matches(Obj method, std::initializer_list<Parameter> expected, bool script=false) {
    Obj field = Read<Obj>(method + properties);
    for (const auto& param : expected) {
        if (!field || Read<Obj>(field + fieldOwner) != method ||
            Read<unsigned>(field + arrayDim) != 1 ||
            Read<unsigned>(field + elementSize) != param.size ||
            Read<unsigned>(field + fieldOffset) != param.offset) return false;
        const auto type = Read<Obj>(field + fieldClass);
        if (!type) return false;
        const auto id = Read<FName>(type);
        char kind[64]{};
        if (!ue::live_name(id.index, id.number, kind, sizeof kind)) return false;
        const bool byteEnum = !std::strcmp(param.kind, "ByteProperty") &&
                              !std::strcmp(kind, "EnumProperty");
        if (!byteEnum && std::strcmp(kind, param.kind)) return false;
        field = Read<Obj>(field + nextField);
    }
    // Script locals follow the parameters and belong to the VM.
    return !field || (script && !(Read<uint64_t>(field+0x40)&0x80));
}

bool Compatible(Obj method, const char* type, const char* function) {
    if ((!std::strcmp(type,"EndFieldAPI") && (!std::strcmp(function,"IsEnableFieldFullScreenMainMenu") ||
                                              !std::strcmp(function,"IsDuringBattle"))) ||
        (!std::strcmp(type,"EndBattleAPI") && !std::strcmp(function,"IsInBattle")) ||
        (!std::strcmp(type,"EndMenuAPI") && !std::strcmp(function,"IsPauseMenuClosed")) ||
        (!std::strcmp(type,"UserWidget") && !std::strcmp(function,"IsInViewport")) ||
        (!std::strcmp(type,"Widget") && !std::strcmp(function,"IsVisible")))
        return Matches(method,{{0,1,"BoolProperty"}}) &&
               (Read<uint64_t>(Read<Obj>(method+properties)+0x40)&0x480)==0x480;
    if (!std::strcmp(type, "EndMenuAPI")) {
        if (!std::strcmp(function, "ShowMessageWindow"))
            return Matches(method, {{0,8,"ObjectProperty"}, {8,16,"StrProperty"}, {24,16,"ArrayProperty"},
                                    {40,1,"ByteProperty"}, {48,8,"ObjectProperty"}});
        if (!std::strcmp(function, "IsMessageWindowClosed"))
            return Matches(method, {{0,8,"ObjectProperty"}, {8,1,"BoolProperty"}});
        if (!std::strcmp(function, "GetMessageWindowSelectedIndex"))
            return Matches(method, {{0,8,"ObjectProperty"}, {8,4,"IntProperty"}});
        return false;
    }
    if (!std::strcmp(function, "SpawnObject"))
        return Matches(method, {{0,8,"ClassProperty"}, {8,8,"ObjectProperty"}, {16,8,"ObjectProperty"}});
    if (!std::strcmp(function, "ImportBufferAsTexture2D"))
        return Matches(method, {{0,8,"ObjectProperty"}, {8,16,"ArrayProperty"}, {24,8,"ObjectProperty"}});
    if (!std::strcmp(function, "SetBrushFromTexture"))
        return Matches(method, {{0,8,"ObjectProperty"}, {8,1,"BoolProperty"}});
    if (!std::strcmp(function, "AddChildToCanvas"))
        return Matches(method, {{0,8,"ObjectProperty"}, {8,8,"ObjectProperty"}});
    if (!std::strcmp(type, "EndCanvasPanelSlot") &&
        (!std::strcmp(function, "GetLayout") || !std::strcmp(function, "SetLayout")))
        return Matches(method, {{0,40,"StructProperty"}});
    if (!std::strcmp(function, "SetPosition") || !std::strcmp(function, "SetSize"))
        return Matches(method, {{0,8,"StructProperty"}});
    if (!std::strcmp(function, "SetFont")) return Matches(method, {{0,8,"ObjectProperty"}});
    if (!std::strcmp(function, "SetAutoShrinkText") || !std::strcmp(function, "SetAllowMacro"))
        return Matches(method, {{0,1,"BoolProperty"}});
    if (!std::strcmp(function, "RemoveFromParent")) return Matches(method, {});
    if (!std::strcmp(type,"EndTextBlock")) {
        if (!std::strcmp(function,"SetColorAndOpacity") || !std::strcmp(function,"SetBottomColorAndOpacity"))
            return Matches(method, {{0,40,"StructProperty"}});
        if (!std::strcmp(function,"SetShadowOffset")) return Matches(method, {{0,8,"StructProperty"}});
        if (!std::strcmp(function,"SetShadowColorAndOpacity")) return Matches(method, {{0,16,"StructProperty"}});
        if (!std::strcmp(function,"SetJustification")) return Matches(method, {{0,1,"ByteProperty"}});
        if (!std::strcmp(function,"SetAutoUpdateButtons")) return Matches(method, {{0,1,"BoolProperty"}});
    }
    if (!std::strcmp(type,"Widget")) {
        if (!std::strcmp(function,"SetClipping")) return Matches(method,{{0,1,"ByteProperty"}});
        if (!std::strcmp(function,"GetCachedGeometry"))
            return Matches(method, {{0,sizeof(rui::Geometry),"StructProperty"}});
        if (!std::strcmp(function,"ForceLayoutPrepass")) return Matches(method,{});
        if (!std::strcmp(function,"GetDesiredSize") || !std::strcmp(function,"SetRenderTransformPivot"))
            return Matches(method, {{0,8,"StructProperty"}});
    }
    if (!std::strcmp(function, "SetColorAndOpacity") || !std::strcmp(function, "SetContentColorAndOpacity"))
        return Matches(method, {{0, 16, "StructProperty"}});
    if (!std::strcmp(type, "EndListBox")) {
        if (!std::strcmp(function, "SetItemCount")) return Matches(method, {{0, 4, "IntProperty"}});
        if (!std::strcmp(function, "RefreshItems")) return Matches(method, {});
        if (!std::strcmp(function, "SetSelectedIndex"))
            return Matches(method, {{0, 4, "IntProperty"}, {4, 4, "IntProperty"}});
    }
    if (!std::strcmp(type, "Widget") && !std::strcmp(function, "SetRenderOpacity"))
        return Matches(method, {{0,4,"FloatProperty"}});
    if (!std::strcmp(type, "Widget") &&
        (!std::strcmp(function, "SetRenderTranslation") || !std::strcmp(function, "SetRenderScale")))
        return Matches(method, {{0, 8, "StructProperty"}});
    if (!std::strcmp(type, scrollType)) {
        if (!std::strcmp(function, "SetScrollBarPosition")) return Matches(method, {{0, 1, "ByteProperty"}});
        if (!std::strcmp(function, "SetDesiredCount")) return Matches(method, {{0, 4, "IntProperty"}});
        if (!std::strcmp(function, "ScrollToStart")) return Matches(method, {});
        if (!std::strcmp(function, "SetCullingBoundsExtension"))
            return Matches(method, {{0, 16, "StructProperty"}});
        if (!std::strcmp(function, "GetScrollBarVisibility")) return Matches(method, {{0, 1, "ByteProperty"}});
        if (!std::strcmp(function, "SetScrollOffset"))
            return Matches(method, {{0,4,"FloatProperty"},{4,1,"BoolProperty"}}) || Matches(method,{{0,4,"FloatProperty"}});
        if (!std::strcmp(function, "GetMaxScrollOffset") || !std::strcmp(function, "GetScrollOffset"))
            return Matches(method, {{0, 4, "FloatProperty"}});
        if (!std::strcmp(function, "GetChildAt"))
            return Matches(method, {{0, 4, "IntProperty"}, {8, 8, "ObjectProperty"}});
        if (!std::strcmp(function, "SetItemCount")) return Matches(method, {{0, 4, "IntProperty"}});
        if (!std::strcmp(function, "RefreshItems")) return Matches(method, {});
        if (!std::strcmp(function, "SetSelectedIndex"))
            return Matches(method, {{0, 4, "IntProperty"}, {4, 4, "IntProperty"},
                                    {8, 1, "BoolProperty"}, {9, 1, "BoolProperty"},
                                    {16, 8, "ObjectProperty"}});
    }
    if (!std::strcmp(type, "EndTextBlock") && !std::strcmp(function, "SetText"))
        return Matches(method, {{0, 16, "StrProperty"}});
    if (!std::strcmp(type, "EndButton") &&
        (!std::strcmp(function, "SetHelpText") || !std::strcmp(function, "SetGuideText")))
        return Matches(method, {{0, 16, "StrProperty"}});
    if (!std::strcmp(type, "EndImageSet") && !std::strcmp(function, "SetSelectedIndex"))
        return Matches(method, {{0, 4, "IntProperty"}});
    if (!std::strcmp(type, "Widget") && !std::strcmp(function, "SetVisibility"))
        return Matches(method, {{0, 1, "ByteProperty"}});
    if (!std::strcmp(type, "PanelWidget")) {
        if (!std::strcmp(function, "GetChildrenCount")) return Matches(method, {{0, 4, "IntProperty"}});
        if (!std::strcmp(function, "GetChildAt"))
            return Matches(method, {{0, 4, "IntProperty"}, {8, 8, "ObjectProperty"}});
    }
    if (!std::strcmp(type,"WidgetBlueprintLibrary") && !std::strcmp(function,"Create"))
        return Matches(method,{{0,8,"ObjectProperty"},{8,8,"ClassProperty"},
                               {16,8,"ObjectProperty"},{24,8,"ObjectProperty"}});
    if (!std::strcmp(type,"UserWidget") && !std::strcmp(function,"AddToViewport"))
        return Matches(method,{{0,4,"IntProperty"}});
    if (!std::strcmp(type,"KismetStringLibrary") && !std::strcmp(function,"Conv_StringToName"))
        return Matches(method,{{0,16,"StrProperty"},{16,8,"NameProperty"}});
    if (!std::strcmp(type,"Actor") && !std::strcmp(function,"EnableInput"))
        return Matches(method,{{0,8,"ObjectProperty"}});
    if (!std::strcmp(type,"Actor") && !std::strcmp(function,"IsActorTickEnabled"))
        return Matches(method,{{0,1,"BoolProperty"}});
    if (!std::strcmp(type,"KismetSystemLibrary")) {
        if (!std::strcmp(function,"SetObjectPropertyByName"))
            return Matches(method,{{0,8,"ObjectProperty"},{8,8,"NameProperty"},{16,8,"ObjectProperty"}});
        if (!std::strcmp(function,"MakeSoftObjectPath"))
            return Matches(method,{{0,16,"StrProperty"},{16,24,"StructProperty"}});
        if (!std::strcmp(function,"Conv_SoftObjPathToSoftObjRef"))
            return Matches(method,{{0,24,"StructProperty"},{24,40,"SoftObjectProperty"}});
        if (!std::strcmp(function,"LoadAsset_Blocking"))
            return Matches(method,{{0,40,"SoftObjectProperty"},{40,8,"ObjectProperty"}});
        if (!std::strcmp(function,"MakeSoftClassPath"))
            return Matches(method,{{0,16,"StrProperty"},{16,24,"StructProperty"}});
        if (!std::strcmp(function,"Conv_SoftClassPathToSoftClassRef"))
            return Matches(method,{{0,24,"StructProperty"},{24,40,"SoftClassProperty"}});
        if (!std::strcmp(function,"LoadClassAsset_Blocking"))
            return Matches(method,{{0,40,"SoftClassProperty"},{40,8,"ClassProperty"}});
    }
    if (!std::strcmp(type,"GameplayStatics")) {
        if (!std::strcmp(function,"GetGameState") || !std::strcmp(function,"GetGameInstance"))
            return Matches(method,{{0,8,"ObjectProperty"},{8,8,"ObjectProperty"}});
        if (!std::strcmp(function,"GetActorOfClass"))
            return Matches(method,{{0,8,"ObjectProperty"},{8,8,"ClassProperty"},{16,8,"ObjectProperty"}});
        if (!std::strcmp(function,"GetPlayerPawn") || !std::strcmp(function,"GetPlayerController"))
            return Matches(method,{{0,8,"ObjectProperty"},{8,4,"IntProperty"},{16,8,"ObjectProperty"}});
        if (!std::strcmp(function,"BeginDeferredActorSpawnFromClass"))
            return Matches(method,{{0,8,"ObjectProperty"},{8,8,"ClassProperty"},{16,48,"StructProperty"},
                                   {64,1,"ByteProperty"},{72,8,"ObjectProperty"},{80,8,"ObjectProperty"}});
        if (!std::strcmp(function,"FinishSpawningActor"))
            return Matches(method,{{0,8,"ObjectProperty"},{16,48,"StructProperty"},{64,8,"ObjectProperty"}});
    }
    // Generic Invoke clients supply their own layout for other methods.
    return true;
}

Obj Method(const char* type, const char* function, unsigned bytes) {
    const auto cls = WidgetClass(type);
    if (!cls) return 0;
    if (batch.depth) for (const auto& call : batch.calls)
        if (call.cls == cls && call.bytes == bytes && call.name == function) return call.method;
    Obj native{};
    const auto method = ue::live_find_function(type, function, &native);
    if (!ue::live_object_valid(method) || !native || !ue::rva_of(native) ||
        Read<Obj>(method + outer) != cls ||
        !(Read<unsigned>(method + flags) & 0x400) ||
        Read<uint16_t>(method + parameterSize) != bytes ||
        !Compatible(method, type, function)) return 0;
    if (batch.depth) batch.calls.push_back({cls,function,bytes,method});
    return method;
}

struct Selection {
    int user, index;
    uint8_t animate, force;
    uint8_t padding[6];
    Obj root;
};
static_assert(sizeof(Selection) == 24);

// Walk only the current user widget's root and panel descendants. Nested
// user widgets have their own namescope. Bound the walk even on bad data.
Obj Descendant(Obj widget, const char* name, int depth, int& remaining) {
    if (!widget || depth >= 32 || remaining <= 0) return 0;
    --remaining;
    if (name ? !std::strcmp(Name(widget), name) : IsA(widget, "EndImageSet")) return widget;
    if (!IsA(widget, "PanelWidget")) return 0;
    int count = 0;
    if (!Invoke(widget, "PanelWidget", "GetChildrenCount", &count, sizeof count) ||
        count < 0 || count > remaining) return 0;
    for (int i = 0; i < count && remaining; ++i) {
        struct { int index, padding; Obj child; } params{i, 0, 0};
        if (!Invoke(widget, "PanelWidget", "GetChildAt", &params, sizeof params)) return 0;
        if (auto match = Descendant(params.child, name, depth + 1, remaining)) return match;
    }
    return 0;
}
}

WidgetBatch::WidgetBatch() { ++batch.depth; }
WidgetBatch::~WidgetBatch() {
    if (--batch.depth == 0) {
        batch.types.clear();
        batch.fields.clear();
        batch.calls.clear();
        batch.parents.clear();
        batch.gameplay = 0;
    }
}

// Resolve the original dispatch entry while the game image is pristine.
// Calls still require the live receiver and reflected signature to match.
void VerifyDispatcher(const char* stage) noexcept {
    if (Dispatcher()) return;
    try {
        dispatcher.Check([] { return ue::resolve("ue.UObject.ProcessEvent"); },
            [stage](const auto& result) {
                Trace("MCM %s dispatcher verified=%d status=%s detail=%.240s", stage,
                      int(bool(result)), ue::status_name(result.status), result.detail);
            });
    } catch (...) { Trace("MCM %s dispatcher unavailable", stage); }
}

bool Ready() {
    if (!Dispatcher()) VerifyDispatcher("options");
    return Dispatcher() && Method("EndTextBlock", "SetText", 16) &&
           Method("EndButton", "SetHelpText", 16) && Method("EndButton", "SetGuideText", 16) &&
           Method(scrollType, "SetItemCount", 4) && Method(scrollType, "RefreshItems", 0) &&
           Method(scrollType, "SetSelectedIndex", sizeof(Selection));
}

bool IsA(Obj object, const char* type) {
    if (!object || !type || !*type) return false;
    const auto expected = WidgetClass(type);
    if (!expected) return false;
    const auto receiver = ClassOf(object);
    if (batch.depth && receiver)
        for (const auto& pair : batch.parents)
            if (pair.first == receiver && pair.second == expected) return true;
    auto cls = receiver;
    for (int depth = 0; cls && depth < 64 && ue::live_object_valid(cls); ++depth) {
        if (cls == expected) {
            if (batch.depth) batch.parents.push_back({receiver,expected});
            return true;
        }
        cls = Read<Obj>(cls + superClass);
    }
    return false;
}

const char* Name(Obj object) {
    if (!ue::live_object_valid(object)) return "?";
    static thread_local char names[16][192]{};
    static thread_local unsigned next = 0;
    auto& buffer = names[next++ % 16];
    const auto id = Read<FName>(object + objectName);
    return ue::live_name(id.index, id.number, buffer, sizeof buffer) ? buffer : "?";
}

const char* ClassName(Obj object) { return Name(ClassOf(object)); }

Obj Property(Obj owner, const char* property) {
    const auto cls = ClassOf(owner);
    if (!cls || !property || !*property) return 0;
    const auto type = Name(cls);
    if (WidgetClass(type) != cls) return 0;
    const int offset = WidgetField(cls,type,property);
    const int bytes = Read<int>(cls + structSize);
    if (offset < 0 || bytes < int(sizeof(Obj)) || offset > bytes - int(sizeof(Obj))) return 0;
    const auto value = Read<Obj>(owner + offset);
    return ue::live_object_valid(value) ? value : 0;
}

Obj Find(Obj userWidget, const char* name) {
    if (!name || !*name || !IsA(userWidget, "UserWidget")) return 0;
    const auto direct = Property(userWidget, name);
    if (direct && IsA(direct, "Widget") && !std::strcmp(Name(direct), name)) return direct;
    const auto tree = Property(userWidget, "WidgetTree");
    if (!IsA(tree, "WidgetTree")) return 0;
    int remaining = 512;
    return Descendant(Property(tree, "RootWidget"), name, 0, remaining);
}

bool ActorClass(Obj type,const std::wstring& expected) {
    if (!IsA(type,"BlueprintGeneratedClass") ||
        !Method("GameplayStatics","BeginDeferredActorSpawnFromClass",88) ||
        !Method("GameplayStatics","FinishSpawningActor",72)) return false;
    auto package=Read<Obj>(type+outer);
    if (!IsA(package,"Package")) return false;
    std::string full=Name(package);
    full+='.';
    full+=Name(type);
    if (std::wstring(full.begin(),full.end())!=expected) return false;
    const auto actor=ue::live_find_class("Actor");
    for (int n=0;n<64 && ue::live_object_valid(type);++n) {
        if (type==actor && actor) return true;
        type=Read<Obj>(type+superClass);
    }
    return false;
}

namespace {
// AActor overrides ProcessEvent in UE4. Find its virtual slot by matching
// the verified UObject implementation on two unrelated default objects.
// Only accept the same game-owned override as the native Actor default.
Obj ActorDispatch(Obj actor) {
    auto base=Dispatcher();
    if (SupportsDispatch(actor,base)) return base;
    if (!base || !IsA(actor,"Actor")) return 0;
    auto table=[](const char* type,const char* instance) {
        int32_t cursor=0;
        auto obj=ue::live_find_instance(type,instance,cursor);
        return obj && IsA(obj,type) ? Read<Obj>(obj) : Obj{};
    };
    auto first=table("KismetSystemLibrary","Default__KismetSystemLibrary");
    auto second=table("GameplayStatics","Default__GameplayStatics");
    auto reference=table("Actor","Default__Actor");
    auto actual=Read<Obj>(actor);
    if (!first || !second || !reference || !actual) return 0;
    Obj match{};
    for (unsigned i=0;i<96;++i) {
        const size_t offset=i*sizeof(Obj);
        if (Read<Obj>(first+offset)!=base || Read<Obj>(second+offset)!=base) continue;
        auto fn=Read<Obj>(reference+offset);
        if (match || !fn || !ue::rva_of(fn) || Read<Obj>(actual+offset)!=fn) return 0;
        match=fn;
    }
    return match;
}
}

bool ScriptActor(Obj actor,Obj expectedClass,const std::string& name) {
    constexpr unsigned objectFlags=8, deadOrTemplate=0x8000|0x10000|0x10|0x20;
    return actor && ClassOf(actor)==expectedClass && IsA(actor,"Actor") &&
           !(Read<uint32_t>(actor+objectFlags)&deadOrTemplate) && name==Name(actor);
}

// A manifest may opt into exactly one direct, non-networked script method.
// Bind by FName, never by the order in which the mod author drew the pins.
bool ScriptSettings(Obj actor,const mcm::Mod& mod) {
    if (!IsA(actor,"Actor") || !mod.manager.settingsFunction) return false;
    const auto cls=ClassOf(actor);
    if (!IsA(cls,"BlueprintGeneratedClass")) return false;
    const std::string type=Name(cls);
    if (ue::live_find_class(type.c_str())!=cls) return false;
    const auto method=ue::live_find_function(type.c_str(),"RF_ApplySettings");
    constexpr unsigned nativeOrStaticOrNetwork=0x400|0x2000|0x40;
    if (!method || !IsA(method,"Function") || Read<Obj>(method+outer)!=cls ||
        (Read<unsigned>(method+flags)&nativeOrStaticOrNetwork)) return false;
    blueprint::SettingsFrame frame;
    const auto size=Read<uint16_t>(method+parameterSize);
    for (auto field=Read<Obj>(method+properties);field;field=Read<Obj>(field+nextField)) {
        const auto attributes=Read<uint64_t>(field+0x40);
        if (!(attributes & frame.parameter)) break; // Local variables follow parameters.
        if (Read<Obj>(field+fieldOwner)!=method || Read<unsigned>(field+arrayDim)!=1) return false;
        const auto fieldType=Read<Obj>(field+fieldClass);
        if (!fieldType) return false;
        const auto id=Read<FName>(field+0x28), property=Read<FName>(fieldType);
        char name[128]{},kind[64]{};
        if (!ue::live_name(id.index,id.number,name,sizeof name) ||
            !ue::live_name(property.index,property.number,kind,sizeof kind)) return false;
        const auto offset=Read<unsigned>(field+fieldOffset), width=Read<unsigned>(field+elementSize);
        if (!frame.Bind(mod,std::wstring(name,name+std::strlen(name)),kind,offset,width,attributes)) {
            Trace("Blueprint settings invalid pin=%s kind=%s offset=%u width=%u flags=%llx",name,kind,offset,width,attributes);
            return false;
        }
    }
    if (!frame.Complete(mod.manager.first,size)) return false;
    const auto dispatch=ActorDispatch(actor);
    if (!dispatch) return false;
    using ProcessEvent=void (*)(Obj,Obj,void*);
    reinterpret_cast<ProcessEvent>(dispatch)(actor,method,frame.bytes.data());
    Trace("Blueprint settings id=%ls inputs=%zu acknowledged=%d accepted=%d",
          mod.id.c_str(),frame.inputs,frame.ack!=frame.bytes.size(),frame.Accepted());
    return frame.Accepted();
}

// Script events differ from native thunks. Resolve the most-derived method
// on this actor's class chain and validate its exact parameter shape first.
bool ScriptEvent(Obj actor,blueprint::Event event,bool validateOnly,bool* answer,Obj before,Obj after) {
    using E=blueprint::Event;
    if (event>=E::Count || !IsA(actor,"Actor")) return false;
    Obj method{};
    auto cls=ClassOf(actor);
    for (unsigned n=0;n<32 && IsA(cls,"BlueprintGeneratedClass");++n) {
        std::string type=Name(cls);
        if (ue::live_find_class(type.c_str())!=cls) return false;
        method=ue::live_find_function(type.c_str(),blueprint::names[unsigned(event)]);
        if (method) break;
        cls=Read<Obj>(cls+superClass);
    }
    constexpr unsigned nativeOrStaticOrNetwork=0x400|0x2000|0x40;
    if (validateOnly) Trace("Blueprint inspect event=%s resolved=%d owner=%d flags=%x bytes=%u fields=%d",
        blueprint::names[unsigned(event)],!!method,method && Read<Obj>(method+outer)==cls,
        method ? Read<unsigned>(method+flags) : 0,method ? Read<uint16_t>(method+parameterSize) : 0,
        method && Read<Obj>(method+properties)!=0);
    if (!method || !IsA(method,"Function") || Read<Obj>(method+outer)!=cls ||
        (Read<unsigned>(method+flags)&nativeOrStaticOrNetwork)) return false;
    const auto bytes=Read<uint16_t>(method+parameterSize);
    const auto field=Read<Obj>(method+properties);
    const bool boolean=event==E::OpenWidget || event==E::IsDeactivated;
    constexpr unsigned propertyFlags=0x40;
    constexpr uint64_t param=0x80, out=0x100, result=0x400;
    if (boolean) {
        if (bytes!=1 || !Matches(method,{{0,1,"BoolProperty"}},true) ||
            (Read<uint64_t>(field+propertyFlags)&(param|out|result))!=(param|out)) return false;
    } else if (event==E::OnNewChar) {
        if (bytes!=17 || !Matches(method,{{0,8,"ObjectProperty"},{8,8,"ObjectProperty"},
                                          {16,1,"BoolProperty"}})) return false;
        auto slot=field;
        for (unsigned i=0;i<3;++i) {
            if ((Read<uint64_t>(slot+propertyFlags)&(param|out|result))!=param) return false;
            // FObjectPropertyBase::PropertyClass in the UE4.26 layout.
            if (i<2 && Read<Obj>(slot+0x78)!=ue::live_find_class("Object")) return false;
            slot=Read<Obj>(slot+nextField);
        }
    } else if (bytes || (field && (Read<uint64_t>(field+propertyFlags)&param))) return false;
    auto dispatch=ActorDispatch(actor);
    if (!dispatch) { Trace("Blueprint actor dispatch unsupported"); return false; }
    if (validateOnly) return true;
    struct Character { Obj before,after; uint8_t changed; } change{before,after,1};
    uint64_t value{};
    using ProcessEvent=void (*)(Obj,Obj,void*);
    reinterpret_cast<ProcessEvent>(dispatch)(actor,method,event==E::OnNewChar ?
        static_cast<void*>(&change) : static_cast<void*>(&value));
    if (boolean && answer) *answer=(value&1)!=0;
    Trace("Blueprint callback=%s",blueprint::names[unsigned(event)]);
    return true;
}

bool LegacyBoolean(Obj loader,Obj config,uint64_t key,bool write,bool& value) {
    constexpr auto type="BP_FF7RModLoader_C";
    const auto fn=ue::live_find_function(type,write ? "RF_SetBool" : "RF_GetBool");
    const auto dispatch=Dispatcher();
    if (!key || !IsA(loader,type) || !IsA(config,"PDA_ModConfig_C") ||
        !IsA(fn,"Function") || Read<Obj>(fn+outer)!=ClassOf(loader) ||
        !SupportsDispatch(loader,dispatch) || (Read<unsigned>(fn+flags)&0x2440) ||
        Read<uint16_t>(fn+parameterSize)!=(write ? 17 : 18)) return false;
    if (write ? !Matches(fn,{{0,8,"ObjectProperty"},{8,8,"NameProperty"},{16,1,"BoolProperty"}},true) :
        !Matches(fn,{{0,8,"ObjectProperty"},{8,8,"NameProperty"},
                    {16,1,"BoolProperty"},{17,1,"BoolProperty"}},true)) return false;
    auto field=Read<Obj>(fn+properties);
    for (int i=0;i<(write ? 3 : 4);++i) {
        const unsigned expected=!write && i>=2 ? 0x180 : 0x80;
        if ((Read<uint64_t>(field+0x40)&0x580)!=expected) return false;
        field=Read<Obj>(field+nextField);
    }
    struct Args { Obj config; uint64_t key; uint8_t value,found; } args{config,key,uint8_t(value),0};
    using ProcessEvent=void (*)(Obj,Obj,void*);
    reinterpret_cast<ProcessEvent>(dispatch)(loader,fn,&args);
    if (!write && !args.found) return false;
    value=args.value!=0;
    return true;
}

// Entry point belongs only to the independent provider. Inspect the
// declared pins, then verify the generated arrays after the callback.
namespace {
using Lookup=blueprint::CommandLookup;
constexpr auto clientLibrary="BPFL_FF7RModToolsAPI_C";

bool InPackage(Obj type,const char* expected) {
    if (!IsA(type,"BlueprintGeneratedClass")) return false;
    auto package=Read<Obj>(type+outer);
    return IsA(package,"Package") && !std::strcmp(Name(package),expected);
}

Lookup::Script CommandScript() {
    auto cls=ue::live_find_class(clientLibrary);
    if (!InPackage(cls,"/FF7RModToolsAPI/Libraries/BPFL_FF7RModToolsAPI")) return {};
    auto fn=ue::live_find_function(clientLibrary,"Get Mod Tools API");
    if (!IsA(fn,"Function") || Read<Obj>(fn+outer)!=cls ||
        (Read<unsigned>(fn+flags)&0x2440)!=0x2000 || Read<uint16_t>(fn+parameterSize)!=24 ||
        !Matches(fn,{{0,8,"ObjectProperty"},{8,8,"ObjectProperty"},{16,8,"ObjectProperty"}},true)) return {};

    auto field=Read<Obj>(fn+properties);
    for (auto name : {"Object","BP_ModToolsAPISingleton_C","BP_ModToolsAPIExtension_C"}) {
        auto expected=ue::live_find_class(name);
        auto direction=!std::strcmp(name,"Object") ? 0x80u : 0x180u;
        if (!expected || Read<Obj>(field+0x78)!=expected ||
            (Read<uint64_t>(field+0x40)&0x580)!=direction) return {};
        field=Read<Obj>(field+nextField);
    }

    // In this UE4.26 layout UStruct::Script follows PropertiesSize and
    // MinAlignment. Only accept ordinary writable data in a single region.
    struct Array { Obj data; int count,capacity; };
    auto script=Read<Array>(fn+structSize+2*sizeof(int));
    MEMORY_BASIC_INFORMATION page{};
    if (script.count!=int(Lookup::scriptSize) || script.capacity<script.count ||
        script.capacity>4096 || !script.data ||
        !VirtualQuery(reinterpret_cast<void*>(script.data),&page,sizeof page) ||
        page.State!=MEM_COMMIT || page.Type!=MEM_PRIVATE || page.Protect!=PAGE_READWRITE ||
        page.RegionSize<Lookup::scriptSize ||
        script.data-reinterpret_cast<Obj>(page.BaseAddress)>page.RegionSize-Lookup::scriptSize) return {};
    return {fn,reinterpret_cast<uint8_t*>(script.data),Lookup::scriptSize};
}
}

// Read the current world only. Never force-load the Dresscode class, spawn
// a second actor, connect command hooks, or change Reunion's saved settings.
DresscodeState InspectDresscode(Obj context) {
    int cursor=0;
    const auto game=ue::live_find_instance("GameplayStatics","Default__GameplayStatics",cursor);
    struct { Obj context,instance; } current{context,0};
    if (!Invoke(game,"GameplayStatics","GetGameInstance",&current,sizeof current) ||
        !InPackage(ClassOf(current.instance),"/FF7RML/BP_EndGameInstance") ||
        !IsA(current.instance,"BP_EndGameInstance_C")) return DresscodeState::NoReunion;
    const auto type=ue::live_find_class("DresscodeLoader_C");
    struct { Obj context,type,actor; } find{context,type,0};
    if (!InPackage(type,"/Dresscode/DresscodeLoader") ||
        !Invoke(game,"GameplayStatics","GetActorOfClass",&find,sizeof find) ||
        ClassOf(find.actor)!=type || !IsA(find.actor,"BP_ModActor_C")) return DresscodeState::Waiting;
    return DresscodeState::Present;
}

bool ConnectCommandLookup(blueprint::CommandLookup& lookup,Obj instance) {
    auto stock=ue::live_find_class("EndGameInstance");
    auto legacy=ue::live_find_class("BP_EndGameInstance_C");
    if (!stock || ClassOf(instance)!=stock || !InPackage(legacy,"/FF7RML/BP_EndGameInstance") ||
        Read<Obj>(legacy+superClass)!=stock) return false;
    auto script=CommandScript();
    if (!script.function) { Trace("Blueprint command lookup contract unavailable"); return false; }
    return lookup.Attach(script,Method("GameplayStatics","GetGameInstance",16),legacy,stock);
}

bool VerifyCommandLookup(Obj actor,Obj extension) {
    auto script=CommandScript();
    int32_t cursor=0;
    auto tools=ue::live_find_instance(clientLibrary,"Default__BPFL_FF7RModToolsAPI_C",cursor);
    auto dispatch=Dispatcher();
    if (!script.function || !dispatch || !IsA(tools,clientLibrary) || !SupportsDispatch(tools,dispatch) ||
        !IsA(actor,"BP_ModToolsAPISingleton_C") || !IsA(extension,"BP_ModToolsAPIExtension_C")) return false;
    struct Args { Obj context,singleton,extension; } args{actor,0,0};
    using Call=void (*)(Obj,Obj,void*);
    reinterpret_cast<Call>(dispatch)(tools,script.function,&args);
    Trace("Blueprint command lookup singleton=%d extension=%d",args.singleton==actor,args.extension==extension);
    return args.singleton==actor && args.extension==extension;
}

void DisconnectCommandLookup(blueprint::CommandLookup& lookup) {
    if (lookup.Active()) {
        auto legacy=ue::live_find_class("BP_EndGameInstance_C");
        Trace("Blueprint command lookup restored=%d",lookup.Release(CommandScript(),legacy));
    }
}

// The title and field can share a game instance while their viewport
// widgets and controller change. Ask the client to rebuild its own cache.
// The independent party provider is the only caller. A closed client can
// retain its widget, so object existence alone cannot determine visibility.
bool CommandMenuClosed(Obj actor) {
    const Obj menu=Property(actor,"ModdedCommandMenu");
    if (!menu) return true;
    uint8_t attached{},visible{};
    if (!IsA(menu,"MTAPI_ModdedCommandMenu_C") ||
        !Invoke(menu,"UserWidget","IsInViewport",&attached,1)) return false;
    return !attached || (Invoke(menu,"Widget","IsVisible",&visible,1) && !visible);
}

bool OpenCommandMenu(Obj actor) {
    constexpr auto type="BP_ModToolsAPISingleton_C";
    auto fn=ue::live_find_function(type,"Toggle Modded Command Menu");
    auto dispatch=ActorDispatch(actor);
    if (!dispatch || !IsA(actor,type) || !IsA(fn,"Function") ||
        Read<Obj>(fn+outer)!=ClassOf(actor) || (Read<unsigned>(fn+flags)&0x2440) ||
        Read<uint16_t>(fn+parameterSize)!=1 || !Matches(fn,{{0,1,"BoolProperty"}},true) ||
        (Read<uint64_t>(Read<Obj>(fn+properties)+0x40)&0x580)!=0x80 ||
        !CommandMenuClosed(actor)) return false;
    uint64_t automatic=0;
    using Call=void (*)(Obj,Obj,void*);
    reinterpret_cast<Call>(dispatch)(actor,fn,&automatic);
    return Property(actor,"ModdedCommandMenu") && !CommandMenuClosed(actor);
}

bool CacheCommandMenus(Obj actor,Obj controller) {
    constexpr auto type="BP_ModToolsAPISingleton_C";
    auto fn=ue::live_find_function(type,"Cache Field Menus");
    auto dispatch=ActorDispatch(actor);
    if (!dispatch || !IsA(actor,type) || !IsA(controller,"PlayerController") ||
        !IsA(fn,"Function") || Read<Obj>(fn+outer)!=ClassOf(actor) ||
        (Read<unsigned>(fn+flags)&0x2440) || Read<uint16_t>(fn+parameterSize)!=1 ||
        !Matches(fn,{{0,1,"BoolProperty"}},true) ||
        (Read<uint64_t>(Read<Obj>(fn+properties)+0x40)&0x580)!=0x180) {
        Trace("Blueprint field cache signature unavailable");
        return false;
    }
    uint64_t result{};
    using Call=void (*)(Obj,Obj,void*);
    reinterpret_cast<Call>(dispatch)(actor,fn,&result);
    const bool ready=(result&1) && Property(actor,"Command Menu Cache");
    const bool input=ready && Invoke(actor,"Actor","EnableInput",&controller,sizeof controller);
    Trace("Blueprint field cache result=%d ready=%d input=%d component=%d",int(result&1),ready,input,
          !!Property(actor,"InputComponent"));
    return input;
}

// Use the provider graph to own the extension array. The unchanged
// client supplies PreInit and PostInit on the concrete widget.
bool RegisterExtension(Obj loader,Obj extension) {
    constexpr auto type="BP_FF7RModLoader_C";
    constexpr auto child="BP_ModToolsAPIExtension_C";
    const auto fn=ue::live_find_function(type,"RF_AddExtension");
    const auto dispatch=Dispatcher();
    if (!IsA(loader,type) || !IsA(extension,child) ||
        !IsA(extension,"BP_FF7RModLoaderExtension_Base_C") ||
        !SupportsDispatch(loader,dispatch) || !SupportsDispatch(extension,dispatch) ||
        !IsA(fn,"Function") || Read<Obj>(fn+outer)!=ClassOf(loader) ||
        (Read<unsigned>(fn+flags)&0x2440) || Read<uint16_t>(fn+parameterSize)!=8 ||
        !Matches(fn,{{0,8,"ObjectProperty"}},true)) return false;
    auto parameter=Read<Obj>(fn+properties);
    if (Read<Obj>(parameter+0x78)!=ue::live_find_class("Object") ||
        (Read<uint64_t>(parameter+0x40)&0x580)!=0x80) return false;
    Obj methods[2]{};
    int i=0;
    for (auto name : {"PreInit","PostInit"}) {
        auto method=ue::live_find_function(child,name);
        if (!IsA(method,"Function") || Read<Obj>(method+outer)!=ClassOf(extension) ||
            (Read<unsigned>(method+flags)&0x2440) || Read<uint16_t>(method+parameterSize)) return false;
        methods[i++]=method;
    }
    using ProcessEvent=void (*)(Obj,Obj,void*);
    auto call=reinterpret_cast<ProcessEvent>(dispatch);
    call(loader,fn,&extension);
    auto offset=ue::live_property_offset(type,"Extensions");
    if (offset<0 || offset>Read<int>(ClassOf(loader)+structSize)-16 ||
        Read<int>(loader+offset+sizeof(Obj))!=1 || Read<Obj>(Read<Obj>(loader+offset))!=extension)
        return false;
    for (auto method : methods) {
        if (!IsA(extension,child) || !IsA(loader,type)) return false;
        uint64_t empty{};
        call(extension,method,&empty);
        Trace("Blueprint extension callback=%s",Name(method));
    }
    return true;
}

bool RegisterLegacy(Obj loader,Obj actor,Obj config,Obj meta,uint64_t plugin,unsigned count) {
    constexpr auto type="BP_FF7RModLoader_C";
    auto fn=ue::live_find_function(type,"RF_Register");
    auto dispatch=Dispatcher();
    if (!fn || !IsA(loader,type) || !IsA(actor,"BP_ModActor_C") ||
        !IsA(config,"PDA_ModConfig_C") || !IsA(meta,"PDA_ModMetaData_C") ||
        !plugin || !SupportsDispatch(loader,dispatch) || !IsA(fn,"Function") ||
        Read<Obj>(fn+outer)!=ClassOf(loader) || Read<uint16_t>(fn+parameterSize)!=40 ||
        (Read<unsigned>(fn+flags)&(0x400|0x2000|0x40)) ||
        !Matches(fn,{{0,8,"ObjectProperty"},{8,8,"ObjectProperty"},
                     {16,8,"ObjectProperty"},{24,8,"NameProperty"},{32,8,"ClassProperty"}},true)) return false;
    struct Args { Obj actor,config,meta; uint64_t plugin; Obj actorType; } args{actor,config,meta,plugin,ClassOf(actor)};
    auto field=Read<Obj>(fn+properties);
    for (auto name : {"Actor","Config","Meta","Name","ActorType"}) {
        char actual[64]{};
        auto id=Read<FName>(field+0x28);
        if (!ue::live_name(id.index,id.number,actual,sizeof actual) || _stricmp(actual,name) ||
            (Read<uint64_t>(field+0x40)&0x580)!=0x80) return false;
        field=Read<Obj>(field+nextField);
    }
    using ProcessEvent=void (*)(Obj,Obj,void*);
    reinterpret_cast<ProcessEvent>(dispatch)(loader,fn,&args);
    for (auto name : {"ModActors","ModExports","ModActorClasses"}) {
        auto offset=ue::live_property_offset(type,name);
        if (offset<0) return false;
        auto n=Read<unsigned>(loader+offset+sizeof(Obj));
        Trace("Blueprint provider %s=%u",name,n);
        if (n!=count) return false;
        auto data=Read<Obj>(loader+offset);
        auto item=Read<Obj>(data+(count-1)*sizeof(Obj));
        if (!data) return false;
        if (!std::strcmp(name,"ModExports")) {
            if (!IsA(item,"BP_ModExport_C")) return false;
        } else if (item!=(!std::strcmp(name,"ModActors") ? actor : ClassOf(actor))) return false;
    }
    return true;
}

bool Invoke(Obj object, const char* type, const char* function, void* params, unsigned size) {
    if ((size && !params) || !function || !IsA(object, type)) return false;
    const auto method = Method(type, function, size);
    const bool actorCall=!std::strcmp(type,"Actor");
    const auto dispatch = actorCall ? ActorDispatch(object) : Dispatcher();
    if (!method || !dispatch || (!actorCall && !SupportsDispatch(object, dispatch))) return false;
    using ProcessEvent = void (*)(Obj, Obj, void*);
    uintptr_t unused{};
    reinterpret_cast<ProcessEvent>(dispatch)(object, method, size ? params : &unused);
    return true;
}

static bool SetString(Obj object, const char* type, const char* setter, const wchar_t* text) {
    // EndTextBlock::SetText takes a const FString&. Borrow the caller's
    // terminated text for the synchronous call. No FText or heap ownership.
    if (!text) return false;
    const auto length = std::wcslen(text);
    if (length >= INT32_MAX) return false;
    const int count = static_cast<int>(length + 1);
    struct { const wchar_t* data; int count, capacity; } string{text, count, count};
    return Invoke(object, type, setter, &string, sizeof string);
}

bool SetText(Obj object, const wchar_t* text) {
    return SetString(object, "EndTextBlock", "SetText", text);
}

void Dim(Obj text, bool dim) {
    if (!IsA(text, "EndTextBlock")) return;
    float alpha = dim ? 0.56f : 1.f;
    Invoke(text,"Widget","SetRenderOpacity",&alpha,sizeof alpha);
}

bool SetHelp(Obj button, const wchar_t* text) {
    // Clear the template's secondary guide. It can take precedence over
    // the new help string when the active input device changes.
    return SetString(button, "EndButton", "SetHelpText", text) &&
           SetString(button, "EndButton", "SetGuideText", L"");
}

bool ReadText(Obj widget, wchar_t* value, int capacity) {
    if (!value || !IsA(widget, "EndTextBlock")) return false;
    const int offset = WidgetField("EndTextBlock", "Text");
    if (offset < 0) return false;
    struct String { const wchar_t* data; int length, capacity; };
    const auto source = Read<String>(widget + offset);
    if (!source.data || source.length <= 1 || source.length > capacity ||
        source.capacity < source.length) return false;
    __try {
        std::memcpy(value, source.data, source.length * sizeof(wchar_t));
        return value[source.length - 1] == 0;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ?
                EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

bool Visibility(Obj object, uint8_t value) {
    return value <= 4 && Invoke(object, "Widget", "SetVisibility", &value, sizeof value);
}

// The gear belongs to the native category icon's image set. Reuse only
// its visual index, never the stock row's action, label, or contextual help.
static Obj IconSet(Obj icon) {
    const auto tree = Property(icon, "WidgetTree");
    int remaining = 64;
    return Descendant(Property(tree, "RootWidget"), nullptr, 0, remaining);
}

int ReadIcon(Obj cell) {
    const auto images = IconSet(Find(cell, "Icon_SystemCategory"));
    if (!images) return -1;
    const int offset = WidgetField("EndImageSet", "SelectedIndex");
    return offset < 0 ? -1 : Read<int>(images + offset);
}

// EndImageSet paints the selected entry from its own Images array. Borrow
// the camera entry only on a mod row and put it back before stock setup.
// Never keep a pointer into a TArray across engine dispatch.
namespace {
struct IconLayout {
    uint32_t stride{}, resource{};
    bool Resolve(Obj images) {
        if (stride) return true;
        constexpr rui::LayoutEntry fields[] = {
            {"stride","EndMenuImage","",0,0},
            {"resource","EndMenuImage","Brush.ResourceObject",0,0},
            {"size","EndMenuImage","Brush.ResourceObject:size",0,0},
            {"images","EndImageSet","Images:size",0,0}
        };
        uint32_t values[4]{};
        rui::LayoutResult result{};
        if (!rui::ResolveLayout(reinterpret_cast<void*>(images),fields,4,values,ue::live_name,&result) ||
            values[0]>4096 || !values[1] || values[1]%sizeof(Obj) ||
            values[2]!=sizeof(Obj) || values[3]!=16 || values[1]+sizeof(Obj)>values[0]) return false;
        stride=values[0];
        resource=values[1];
        return true;
    }
};
constexpr int cameraSlot=7;
Obj CameraResource(Obj images) {
    static thread_local IconLayout layout;
    if (!IsA(images,"EndImageSet") || !layout.Resolve(images)) return 0;
    const int offset=WidgetField("EndImageSet","Images");
    if (offset<=0) return 0;
    struct Array { Obj data; int count, capacity; };
    const auto array=Read<Array>(images+offset);
    if (!array.data || array.count<=cameraSlot || array.count>256 ||
        array.capacity<array.count || array.capacity>1024) return 0;
    return array.data+layout.stride*cameraSlot+layout.resource;
}

bool ReplaceResource(Obj address, Obj expected, Obj value) {
    if (!address || address%sizeof(Obj) || !expected || !value) return false;
    __try {
        auto target=reinterpret_cast<void* volatile*>(address);
        auto before=reinterpret_cast<void*>(expected);
        return InterlockedCompareExchangePointer(target,reinterpret_cast<void*>(value),before)==before;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

struct BorrowedIcon { Obj cell, images, original, replacement; };
thread_local std::vector<BorrowedIcon> borrowedIcons;
bool CameraSprite(Obj value) {
    return IsA(value,"PaperSprite") && !std::strcmp(Name(value),"U_Icon_CameraSetting");
}
}

void RestoreCategoryImage(Obj cell) {
    const auto it=std::find_if(borrowedIcons.begin(),borrowedIcons.end(),
        [cell](const auto& item){ return item.cell==cell; });
    if (it==borrowedIcons.end()) return;
    const auto item=*it;
    borrowedIcons.erase(it);
    const auto images=IconSet(Find(cell,"Icon_SystemCategory"));
    if (images!=item.images || !CameraSprite(item.original) ||
        !ReplaceResource(CameraResource(images),item.replacement,item.original))
        Trace("MCM native icon restore skipped: cell changed");
}

static bool NativeCategoryImage(Obj cell, Obj icon, const wchar_t* path) {
    const auto images=IconSet(icon);
    const auto original=Read<Obj>(CameraResource(images));
    if (!CameraSprite(original)) return false;
    const auto sprite=LoadMenuSprite(path);
    if (!sprite || IconSet(Find(cell,"Icon_SystemCategory"))!=images || !CameraSprite(original))
        return false;
    // The template retains the stock sprite. The live brush retains the new
    // sprite for the time it is displayed. The records themselves are weak.
    borrowedIcons.erase(std::remove_if(borrowedIcons.begin(),borrowedIcons.end(),
        [](const auto& item){ return !ue::live_object_valid(item.images); }),borrowedIcons.end());
    int slot=cameraSlot;
    if (sprite!=original) {
        borrowedIcons.push_back({cell,images,original,sprite});
        if (!ReplaceResource(CameraResource(images),original,sprite)) {
            borrowedIcons.pop_back();
            return false;
        }
    }
    if (Invoke(images,"EndImageSet","SetSelectedIndex",&slot,sizeof slot)) return true;
    RestoreCategoryImage(cell);
    return false;
}

bool SetCategoryImage(Obj cell, Obj icon, int index, int gear, const wchar_t* path) {
    RestoreCategoryImage(cell);
    if (path && gear==6) {
        if (NativeCategoryImage(cell,icon,path)) return true;
        Trace("MCM native icon unavailable, using gear");
    }
    const auto images = IconSet(icon);
    const int offset = WidgetField("EndImageSet", "Images");
    if (!images || offset < 0 || index < 0) return false;
    const int count = Read<int>(images + offset + sizeof(Obj));
    // Builds can append images. Require the expected gear anchor and
    // validate the requested slot against this live cell's actual array.
    if (count <= 0 || count > 256) return false;
    if (gear != 6 || index >= count) index = gear;
    Trace("MCM icon count=%d slot=%d", count, index);
    if (index < 0 || index >= count) return false;
    return Invoke(images, "EndImageSet", "SetSelectedIndex", &index, sizeof index);
}

bool Count(Obj scroller, int value) {
    const auto type = IsA(scroller, "EndListBox") ? "EndListBox" : scrollType;
    return value >= 0 && Invoke(scroller, type, "SetItemCount", &value, sizeof value);
}

bool Refresh(Obj scroller) {
    const auto type = IsA(scroller, "EndListBox") ? "EndListBox" : scrollType;
    return Invoke(scroller, type, "RefreshItems", nullptr, 0);
}

bool Select(Obj scroller, int index) {
    if (IsA(scroller, "EndListBox")) {
        int pair[]{0, index};
        return index >= 0 && Invoke(scroller, "EndListBox", "SetSelectedIndex", pair, sizeof pair);
    }
    Selection params{};
    params.index = index;
    return index >= 0 && Invoke(scroller, scrollType, "SetSelectedIndex", &params, sizeof params);
}

bool EditorReady() {
    return Method("EndListBox", "SetItemCount", 4) && Method("EndListBox", "SetSelectedIndex", 8) &&
           Method("EndListBox", "RefreshItems", 0) && Method("Widget", "SetVisibility", 1) &&
           Method("Widget", "SetRenderTranslation", 8) && Method(scrollType, "GetChildAt", 16) &&
           Method("UserWidget", "SetColorAndOpacity", 16) &&
           Method("EndCanvasPanel", "SetContentColorAndOpacity", 16);
}

Obj Child(Obj list, int index) {
    struct { int index, padding; Obj widget; } args{index, 0, 0};
    return Invoke(list, scrollType, "GetChildAt", &args, sizeof args) ? args.widget : 0;
}

bool Move(Obj object, float x, float y) {
    float offset[]{x, y};
    return Invoke(object, "Widget", "SetRenderTranslation", offset, sizeof offset);
}

// These screens animate the tint's alpha. Changing Widget.RenderOpacity or
// Visibility instead leaves the following stock category invisible.
bool Panel(Obj object, bool visible, float y) {
    const bool user = IsA(object, "UserWidget");
    const auto type = user ? "UserWidget" : "EndCanvasPanel";
    const auto property = user ? "ColorAndOpacity" : "ContentColorAndOpacity";
    const int offset = WidgetField(type, property);
    if (offset < 0 || !IsA(object, type)) return false;
    struct Color { float r, g, b, a; };
    auto color = Read<Color>(object + offset);
    color.a = visible ? 1.f : 0.f;
    return Move(object, 0, y) &&
           Invoke(object, type, user ? "SetColorAndOpacity" : "SetContentColorAndOpacity", &color, sizeof color);
}

bool Bound(Obj list, const char* type, Obj menu, const char* setup) {
    if (!IsA(list, type) || !IsA(menu, "EndMainOptionsMenu")) return false;
    const int offset = WidgetField(type, "OnSetupItem");
    if (offset < 0) return false;
    char callback[96]{};
    const auto name = Read<FName>(list + offset + 8);
    // Options initializes its gauge delegate lazily on the first stock
    // slider press. An empty delegate is valid here only for that gauge.
    if (!name.index && !name.number && Read<int>(list + offset) == -1 &&
        !std::strcmp(setup, "OnSetupGaugeItem")) return true;
    return Read<int>(list + offset) == Read<int>(menu + 0x0C) &&
           ue::live_name(name.index, name.number, callback, sizeof callback) &&
           !std::strcmp(callback, setup);
}

namespace {
Obj Spawn(Obj menu, const char* type) {
    int cursor = 0;
    const auto library = batch.gameplay ? batch.gameplay :
        ue::live_find_instance("GameplayStatics", "Default__GameplayStatics", cursor);
    if (batch.depth) batch.gameplay = library;
    struct { Obj cls, owner, result; } args{WidgetClass(type), Property(menu, "WidgetTree"), 0};
    if (!args.cls || !IsA(args.owner, "WidgetTree") ||
        !Invoke(library, "GameplayStatics", "SpawnObject", &args, sizeof args) ||
        !IsA(args.result, type)) return 0;
    return args.result;
}

void Detach(Obj& widget) {
    if (widget) {
        Visibility(widget, 2);
        Invoke(widget, "Widget", "RemoveFromParent", nullptr, 0);
        widget = 0;
    }
}

// Position in native design units and keep decorations out of hit testing.
bool Place(Obj canvas, Obj widget, float x, float y, float width, float height) {
    struct { Obj child, slot; } args{widget, 0};
    float origin[]{x, y}, size[]{width, height};
    return widget && Invoke(canvas, "EndCanvasPanel", "AddChildToCanvas", &args, sizeof args) &&
           Invoke(args.slot, "EndCanvasPanelSlot", "SetPosition", origin, sizeof origin) &&
           Invoke(args.slot, "EndCanvasPanelSlot", "SetSize", size, sizeof size) &&
           Visibility(widget, 3);
}

bool TextureImage(Obj menu, const unsigned char* data, int length, Obj& image) {
    int cursor = 0;
    const auto library = ue::live_find_instance("KismetRenderingLibrary", "Default__KismetRenderingLibrary", cursor);
    struct { Obj world; const unsigned char* bytes; int size, capacity; Obj texture; }
        args{menu, data, length, length, 0};
    if (!Invoke(library, "KismetRenderingLibrary", "ImportBufferAsTexture2D", &args, sizeof args) ||
        !IsA(args.texture, "Texture2D")) return false;
    image = Spawn(menu, "EndImage");
    struct { Obj texture; uint8_t matchSize; } brush{args.texture, 0};
    return Invoke(image, "EndImage", "SetBrushFromTexture", &brush, 9);
}

// Resolve the nested user-defined struct through reflected field identities.
Obj Member(Obj owner,const char* key,const char* kind,int bytes) {
        auto field=Read<Obj>(owner+properties);
        for (int i=0;field && i<128;++i,field=Read<Obj>(field+nextField)) {
            if (Read<Obj>(field+fieldOwner)!=owner) return 0;
            auto id=Read<FName>(field+0x28);
            char name[128]{};
            if (!ue::live_name(id.index,id.number,name,sizeof name)) continue;
            if (std::strcmp(name,key)) continue;
            auto type=Read<FName>(Read<Obj>(field+fieldClass));
            const int offset=Read<int>(field+fieldOffset);
            if (ue::live_name(type.index,type.number,name,sizeof name) && !std::strcmp(name,kind) &&
                Read<int>(field+arrayDim)==1 && Read<int>(field+elementSize)==bytes &&
                offset>=0 && offset<=Read<int>(owner+structSize)-bytes) return field;
        }
        return 0;
}

// Only use the actor's existing hard reference. Never load an author path.
Obj Thumbnail(Obj meta) {
    if (!IsA(meta,"PDA_ModMetaData_C") || std::strcmp(Name(meta),"DA_ModMetaData")) return 0;
    int cursor=0;
    auto record=ue::live_find_instance("UserDefinedStruct","UDS_ModMetaData",cursor);
    if (!record) { Trace("Blueprint thumbnail struct unavailable"); return 0; }
    int size=Read<int>(record+structSize);
    if (size<8 || size>8192) return 0;
    auto data=Member(ClassOf(meta),"MetaData","StructProperty",size);
    auto slot=Member(record,"Thumbnail_41_671E8B53470D848DCAF860BDCD707C79","ObjectProperty",sizeof(Obj));
    if (!data || !slot) {
        Trace("Blueprint thumbnail rejected size=%d member=%d slot=%d",size,!!data,!!slot);
        return 0;
    }
    auto texture=Read<Obj>(meta+Read<int>(data+fieldOffset)+Read<int>(slot+fieldOffset));
    return IsA(texture,"Texture2D") ? texture : 0;
}

bool Picture(Obj menu, Obj canvas, const mcm::Mod& mod, Obj& image,const std::wstring& preview={}) {
    if (mod.thumbnail && preview.empty()) {
        const auto texture=mod.thumbnail;
        if (!IsA(texture,"Texture2D") || mod.textureName!=Name(texture)) return false;
        Trace("MCM Blueprint thumbnail id=%ls texture=%s",mod.id.c_str(),Name(texture));
        if (!texture) return false;
        image=Spawn(menu,"EndImage");
        struct { Obj texture; uint8_t matchSize; } brush{texture,0};
        return Invoke(image,"EndImage","SetBrushFromTexture",&brush,9) &&
               Place(canvas,image,1712,114,80,80);
    }
    const auto data=preview.empty() ? mcm::ReadBanner(mod) : mcm::ReadArtwork(mod,preview);
    if (data.empty() || !TextureImage(menu,data.data(),static_cast<int>(data.size()),image)) return false;
    const bool square=!std::memcmp(data.data()+16,data.data()+20,4);
    return Place(canvas,image,square ? 1712.f : 1536.f,114,square ? 80.f : 256.f,80);
}
}

namespace {
constexpr auto apiType = "EndMenuAPI";
struct Dialog {
    Obj menu{}, api{}, panel{};
    UINT_PTR timer{};
    Answer done{};
    int count{}, clicked{-1};
    ULONGLONG clickTime{};
};
thread_local Dialog dialog;

// The native message window confirms its highlighted button on mouse-down,
// even when the pointer crossed to a different button in the same frame.
// Inspect only our own three-choice window and only on a left click.
void FindChoices(Obj widget, Obj button, OrderChoices& choices, int depth, int& remaining) {
    if (!widget || depth >= 28 || --remaining < 0) return;
    if (IsA(widget,"EndButton")) button = widget;
    if (IsA(widget,"EndTextBlock")) {
        wchar_t text[32]{};
        if (!ReadText(widget,text,32)) return;
        constexpr const wchar_t* labels[]{L"Discard",L"Apply Order",L"Cancel"};
        for (int i=0; i<3; ++i) if (!wcscmp(text,labels[i])) {
            auto& row = choices.rows[i];
            if (row.width || !PaintedBounds(button ? button : widget,row)) remaining = -1;
        }
        return;
    }
    if (IsA(widget,"UserWidget")) {
        const auto tree = Property(widget,"WidgetTree");
        if (IsA(tree,"WidgetTree"))
            FindChoices(Property(tree,"RootWidget"),button,choices,depth+1,remaining);
    } else if (IsA(widget,"PanelWidget")) {
        int count{};
        if (!Invoke(widget,"PanelWidget","GetChildrenCount",&count,4) || count < 0 || count > remaining) return;
        for (int i=0; i<count && remaining>0; ++i) {
            struct { int index, padding; Obj child; } item{i,0,0};
            if (Invoke(widget,"PanelWidget","GetChildAt",&item,sizeof item))
                FindChoices(item.child,button,choices,depth+1,remaining);
        }
    }
}

// Poll only our own native window, on its UI thread. Never intercept
// another mod's selection delegate or rely on a private panel offset.
void CALLBACK CheckDialog(HWND, UINT, UINT_PTR timer, DWORD) {
    if (!dialog.timer || dialog.timer != timer) return;
    struct Closed { Obj panel; bool closed; } status{dialog.panel, false};
    if (IsA(dialog.panel, "UserWidget") &&
        Invoke(dialog.api, apiType, "IsMessageWindowClosed", &status, 9) && !status.closed) return;
    const auto previous = dialog;
    KillTimer(nullptr, timer);
    dialog = {};
    struct Result { Obj panel; int index; } choice{previous.panel, -1};
    if (status.closed && IsA(previous.panel, "UserWidget"))
        Invoke(previous.api, apiType, "GetMessageWindowSelectedIndex", &choice, 12);
    if (previous.clicked >= 0 && choice.index >= 0 && choice.index < 3 &&
        GetTickCount64() - previous.clickTime < 750 && choice.index != previous.clicked) {
        Trace("MCM order click corrected highlighted=%d clicked=%d",choice.index,previous.clicked);
        choice.index = previous.clicked;
    }
    Trace("MCM message closed=%d selection=%d", status.closed, choice.index);
    if (IsA(previous.menu, "EndMainOptionsMenu") || IsA(previous.menu, "EndStartMenu"))
        previous.done(previous.menu, choice.index);
}
}

void OrderDialogClick(Obj menu, float x, float y) {
    if (!menu || menu != dialog.menu || dialog.count != 3) return;
    dialog.clicked = -1;
    WidgetBatch clickBatch;
    Bounds surface;
    if (!PaintedBounds(menu,surface)) return;
    OrderChoices choices;
    int remaining = 384;
    FindChoices(dialog.panel,0,choices,0,remaining);
    if (remaining <= 0) return;
    dialog.clicked = choices.Hit(surface.x+x*surface.width,surface.y+y*surface.height);
    dialog.clickTime = GetTickCount64();
    Trace("MCM order click hit=%d visited=%d heights=%.0f,%.0f,%.0f",dialog.clicked,384-remaining,
          choices.rows[0].height,choices.rows[1].height,choices.rows[2].height);
}

bool InDialog(Obj menu) { return menu && dialog.menu == menu; }

bool Question(Obj menu, const wchar_t* text, const wchar_t* cancel, const wchar_t* accept, Answer answer) {
    const wchar_t* labels[]{cancel, accept, L"Cancel"};
    return Message(menu, text, labels, !wcscmp(cancel, L"Cancel") ? 2 : 3, answer);
}

bool Message(Obj menu, const wchar_t* text, const wchar_t* const* labels, int count, Answer answer) {
    if (dialog.menu || !menu || !answer || !text || !labels || count < 1 || count > 4) return false;
    int cursor = 0;
    auto api = ue::live_find_instance(apiType, "Default__EndMenuAPI", cursor);
    auto show = Method(apiType, "ShowMessageWindow", 56);
    // UFunction::ParmsSize excludes the C++ tail padding after the result.
    auto closed = Method(apiType, "IsMessageWindowClosed", 9);
    auto selected = Method(apiType, "GetMessageWindowSelectedIndex", 12);
    if (!api || !show || !closed || !selected) {
        for (auto name : {"IsMessageWindowClosed", "GetMessageWindowSelectedIndex"}) {
            auto f = ue::live_find_function(apiType, name);
            if (f) Trace("MCM message %s bytes=%d shape=%d", name, Read<uint16_t>(f + parameterSize), Compatible(f, apiType, name));
        }
        Trace("MCM message unavailable api=%d show=%d closed=%d selected=%d", !!api, !!show, !!closed, !!selected);
        return false;
    }
    struct String { const wchar_t* data; int count, capacity; };
    auto string = [](const wchar_t* data) {
        int n = int(wcslen(data)) + 1;
        return String{data, n, n};
    };
    String items[4]{};
    for (int i = 0; i < count; ++i) {
        if (!labels[i]) return false;
        items[i] = string(labels[i]);
    }
    // EEndMenuMessageWindowFlags::PauseMenu, as in the Changing Booth.
    struct Show {
        Obj context;
        String message;
        String* labels;
        int size, capacity;
        uint8_t mode;
        Obj panel;
    } args{menu, string(text), items, count, count, 2, 0};
    auto timer = SetTimer(nullptr, 0, 50, CheckDialog);
    if (!timer) return false;
    if (!Invoke(api, apiType, "ShowMessageWindow", &args, sizeof args) || !IsA(args.panel, "UserWidget")) {
        KillTimer(nullptr, timer);
        Trace("MCM message not opened");
        return false;
    }
    dialog = {menu, api, args.panel, timer, answer, count};
    Trace("MCM message opened class=%s buttons=%d", ClassName(args.panel), count);
    return true;
}

namespace {
// EndTextBlock takes FSlateColor, unlike the linear tint on EndImage.
// Specify both ends of the gradient without binding to a theme object.
struct TextTint {
    float rgba[4];
    uint8_t rule, padding[7];
    Obj linked[2];
};
static_assert(sizeof(TextTint) == 40);

void StyleText(Obj text, bool light) {
    constexpr auto type = "EndTextBlock";
    float black[]{0,0,0,1}, offset[]{1.5f,1.5f};
    const bool shadow = Invoke(text,type,"SetShadowColorAndOpacity",black,sizeof black) &&
                        Invoke(text,type,"SetShadowOffset",offset,sizeof offset);
    if (!shadow) Trace("MCM text shadow unavailable");
    if (!light) return;
    // Match the gold controller name in System > Options. Leave the
    // original white foreground on the dark title-screen background.
    TextTint gold{{1.f,.52f,0.f,1.f},0,{},{}};
    if (!Invoke(text,type,"SetColorAndOpacity",&gold,sizeof gold) ||
        !Invoke(text,type,"SetBottomColorAndOpacity",&gold,sizeof gold))
        Trace("MCM system header tint unavailable");
}

bool SizeGuide(Obj widget, float left, float width, float height) {
    const auto slot = Property(widget,"Slot");
    float origin[]{left,FooterLayout::top}, size[]{width,height};
    return Invoke(slot,"EndCanvasPanelSlot","SetPosition",origin,sizeof origin) &&
           Invoke(slot,"EndCanvasPanelSlot","SetSize",size,sizeof size) &&
           Visibility(widget,3);
}

Obj GuideShade(Obj menu, Obj canvas) {
    // Original 64x1 RGBA PNG. Black with alpha 125 * min(1,x/8,(63-x)/10).
    // Stretch one native image under the whole guide, including the margins.
    static constexpr unsigned char ramp[]{
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,
        64,0,0,0,1,8,6,0,0,0,110,109,168,23,0,0,0,53,73,
        68,65,84,120,156,99,96,128,0,126,32,150,7,98,61,32,182,3,98,
        63,32,142,5,226,92,32,174,29,162,184,0,136,83,128,56,28,136,189,
        161,254,50,2,98,85,32,150,4,98,30,144,199,1,68,192,26,89,235,
        3,222,62,0,0,0,0,73,69,78,68,174,66,96,130
    };
    Obj image{};
    if (!TextureImage(menu, ramp, sizeof ramp, image) ||
        !Place(canvas,image,0,0,1,1)) {
        Trace("MCM footer background unavailable");
        Detach(image);
    }
    return image;
}
}

namespace {
// Reuse Load Order's FScrollBarStyle on the new UMG widget before Slate
// constructs it. Copy only reflected visual fields. A shallow copy of the
// whole style would alias engine-owned handles and linked Slate colors.
bool OptionsBarStyle(Obj list,Obj bar) {
    const int style=WidgetField(scrollType,"WidgetBarStyle");
    if (style<=0) return false;
    constexpr rui::LayoutEntry entries[]={
        {"source",scrollType,"WidgetBarStyle:size",0,0},
        {"size","ScrollBarStyle","",0,0},
        {"brush","SlateBrush","",0,0},
        {"background","ScrollBarStyle","VerticalBackgroundImage",0,0},
        {"top","ScrollBarStyle","VerticalTopSlotImage",0,0},
        {"bottom","ScrollBarStyle","VerticalBottomSlotImage",0,0},
        {"thumb","ScrollBarStyle","NormalThumbImage",0,0},
        {"hover","ScrollBarStyle","HoveredThumbImage",0,0},
        {"drag","ScrollBarStyle","DraggedThumbImage",0,0},
        {"image","SlateBrush","ImageSize",0,0},
        {"margin","SlateBrush","Margin",0,0},
        {"color","SlateBrush","TintColor.SpecifiedColor",0,0},
        {"rule","SlateBrush","TintColor.ColorUseRule",0,0},
        {"texture","SlateBrush","ResourceObject",0,0},
        {"name","SlateBrush","ResourceName",0,0},
        {"draw","SlateBrush","DrawAs",0,0},
        {"tile","SlateBrush","Tiling",0,0},
        {"mirror","SlateBrush","Mirroring",0,0},
        {"type","SlateBrush","ImageType",0,0}
    };
    uint32_t offsets[std::size(entries)]{};
    rui::LayoutResult result{};
    if (!rui::ResolveLayout(reinterpret_cast<void*>(list),entries,int(std::size(entries)),offsets,ue::live_name,&result))
        return false;
    const auto size=offsets[0];
    if (size!=offsets[1] || size>4096 || offsets[2]>size ||
        style+size>Read<unsigned>(WidgetClass(scrollType)+structSize)) return false;
    constexpr unsigned widths[]={8,16,16,1,8,8,1,1,1,1};
    for (unsigned i=3;i<9;++i) {
        const auto brush=offsets[i];
        if (!brush || brush>size-offsets[2]) return false;
        for (unsigned j=0;j<std::size(widths);++j) {
            const auto field=offsets[9+j];
            if (field>offsets[2] || widths[j]>offsets[2]-field ||
                !rui::ReadBytes(reinterpret_cast<void*>(list),style+brush+field,
                                reinterpret_cast<void*>(bar+style+brush+field),widths[j])) return false;
        }
    }
    return true;
}

// Initialize a private native list before Unreal creates its Slate widget.
// Its empty slots mirror the dropdown, which keeps its own buttons and focus.
template<typename T>
bool InitListField(Obj box,const char* name,const T& value) {
    const int offset=WidgetField(scrollType,name);
    const int size=Read<int>(WidgetClass(scrollType)+structSize);
    if (offset<=0 || offset>size-int(sizeof value)) return false;
    std::memcpy(reinterpret_cast<void*>(box+offset),&value,sizeof value);
    return true;
}

bool MakeChoiceList(Obj list,Obj box,int shown,float height) {
    if (!IsA(list,scrollType) || !IsA(box,scrollType)) return false;
    const Obj empty=WidgetClass("EndCanvasPanel");
    const float thickness[]{7.f,7.f};
    const float padding[]{0,0,0,height};
    return empty && InitListField(box,"ContentClass",empty) &&
        InitListField(box,"Orientation",uint8_t{1}) && InitListField(box,"ScrollBarVisibility",uint8_t{0}) &&
        InitListField(box,"ScrollBarPosition",uint8_t(ScrollSide::Right)) &&
        InitListField(box,"AlwaysShowScrollbar",true) && InitListField(box,"ScrollbarThickness",thickness) &&
        InitListField(box,"SlotPadding",padding) && InitListField(box,"DesiredCount",shown) &&
        OptionsBarStyle(list,box);
}
}

void ChoiceBar::Clear() {
    Detach(bar);
    owner=0;
}

void ChoiceBar::Draw(Obj list,Obj cell,int first,int shown,int total,float rowHeight) {
    if (total<=shown) { Clear(); return; }
    const auto root=Property(Property(cell,"WidgetTree"),"RootWidget");
    if (!IsA(root,"EndCanvasPanel")) return;
    if (owner!=root) {
        Clear();
        owner=root;
        bar=Spawn(cell,scrollType);
        // Native option cells are 600 design units wide, with a 10-unit rim.
        const bool ready=MakeChoiceList(list,bar,shown,rowHeight) &&
            Place(root,bar,598.f,-(shown-1)*rowHeight,9.f,shown*rowHeight) && Count(bar,total);
        Trace("MCM dropdown native list ready=%d",ready);
        if (!ready) { Detach(bar); return; }
    }
    if (!bar) return;
    struct { float offset; uint8_t animate; } scroll{first*rowHeight,0};
    const bool moved=Invoke(bar,scrollType,"SetScrollOffset",&scroll,5) ||
        Invoke(bar,scrollType,"SetScrollOffset",&scroll,4);
    if (!moved) Trace("MCM dropdown scrollbar offset unavailable");
}

void Footer::Clear() {
    Detach(text);
    Detach(shade);
    label.clear();
}

void Footer::Show(Obj menu, const wchar_t* keys) {
    // Keep the native brush for the current Mods visit. Selection changes
    // only replace the text and resize the strip when the action changes.
    if (label == keys) return;
    WidgetBatch draw;
    constexpr auto type = "EndTextBlock";
    if (!text) {
        auto canvas = Find(menu,"All_Options_Top");
        auto font = Property(Find(menu,"Txt_Title"),"Font");
        if (!IsA(canvas,"EndCanvasPanel") || !IsA(font,"EndFont")) return;
        shade = GuideShade(menu,canvas);
        text = Spawn(menu,type);
        uint8_t yes = 1, right = 2; // ETextJustify::Right
        if (!Invoke(text,type,"SetFont",&font,sizeof font) ||
            !Invoke(text,type,"SetAllowMacro",&yes,1) ||
            !Invoke(text,type,"SetJustification",&right,1) ||
            !Place(canvas,text,0,0,600,42)) {
            Trace("MCM footer unavailable");
            return Clear();
        }
        Invoke(text,type,"SetAutoUpdateButtons",&yes,1);
        StyleText(text,false);
        float pivot[]{0,0}, scale[]{FooterLayout::scale,FooterLayout::scale};
        if (!Invoke(text,"Widget","SetRenderTransformPivot",pivot,sizeof pivot) ||
            !Invoke(text,"Widget","SetRenderScale",scale,sizeof scale)) {
            Trace("MCM footer scale unavailable");
            return Clear();
        }
    }
    // Measure the expanded controller/keyboard macros without the old slot
    // clamping the desired width. Re-enable shrinking for oversized guides.
    uint8_t no = 0, yes = 1;
    float desired[2]{};
    if (!Visibility(text,3) || !SetText(text,keys)) return Clear();
    if (Invoke(text,type,"SetAutoShrinkText",&no,1) &&
        Invoke(text,"Widget","ForceLayoutPrepass",nullptr,0))
        Invoke(text,"Widget","GetDesiredSize",desired,sizeof desired);
    Invoke(text,type,"SetAutoShrinkText",&yes,1);
    const auto layout = FooterLayout::Fit(desired[0]);
    if (!SizeGuide(text,layout.Left(),layout.width,42)) return Clear();
    if (shade && !SizeGuide(shade,layout.StripLeft(),1920.f-layout.StripLeft(),34)) Detach(shade);
    label = keys;
    Trace("MCM footer width=%.1f backing=%d",desired[0],!!shade);
}

void Notice(Obj menu, Obj& widget, const wchar_t* label, bool light) {
    if (!label) return Detach(widget);
    if (widget && SetText(widget, label)) return;
    auto canvas = Find(menu, "All_Options_Top");
    auto font = Property(Find(menu, "Txt_Title"), "Font");
    if (!IsA(canvas, "EndCanvasPanel") || !IsA(font, "EndFont")) return;
    widget = Spawn(menu, "EndTextBlock");
    uint8_t yes = 1;
    if (!Invoke(widget, "EndTextBlock", "SetFont", &font, sizeof font) ||
        !Invoke(widget, "EndTextBlock", "SetAllowMacro", &yes, 1) ||
        !Invoke(widget, "EndTextBlock", "SetAutoShrinkText", &yes, 1) ||
        !SetText(widget, label) ||
        !Place(canvas, widget, 1140, 40, 660, 48)) {
        Trace("MCM notice unavailable");
        return Detach(widget);
    }
    StyleText(widget,light);
}

// Original Reunion does not export RF_GetBool / RF_SetBool. Its menu
// and Get Lei'd both read the same data asset. Borrow only existing bool
// values during this synchronous game-thread call. Never edit a save object.
bool OriginalOptions(Obj config,const std::vector<uint64_t>& keys,uint8_t* values,bool write) {
    auto belongs=[](Obj item,const char* path) {
        auto package=Read<Obj>(item+outer);
        return IsA(package,"Package") && !std::strcmp(Name(package),path);
    };
    if (!IsA(config,"PDA_ModConfig_C") || !belongs(config,"/GetLeid/MetaData/DA_ModConfig") ||
        !InPackage(ClassOf(config),"/FF7RML/ModLoaders/Structs/PDA_ModConfig")) return false;
    int cursor=0;
    auto record=ue::live_find_instance("UserDefinedStruct","UDS_ModConfigOption",cursor);
    if (!record || !belongs(record,"/FF7RML/ModLoaders/Structs/UDS_ModConfigOption")) return false;
    const auto map=Member(ClassOf(config),"ModConfiguration","MapProperty",80);
    const auto toggle=Member(record,"DefaultBool_11_AB948C2F4B970F5DAF91A78BBDEC0486","BoolProperty",1);
    const auto kind=Member(record,"ConfigType_23_EC8F00134F6A3C98CF7F389EC3476448","ByteProperty",1);
    const int size=Read<int>(record+structSize);
    if (!map || !toggle || !kind || size<32 || size>256 || size%8) {
        Trace("Reunion option schema unavailable map=%d toggle=%d kind=%d size=%d",!!map,!!toggle,!!kind,size);
        return false;
    }
    struct Storage { unsigned char* data; int used,capacity; };
    const auto storage=Read<Storage>(config+Read<int>(map+fieldOffset));
    if (!storage.data || storage.used!=int(reunion::count) || storage.capacity<storage.used ||
        storage.capacity>1024) return false;
    MEMORY_BASIC_INFORMATION region{};
    const size_t stride=size+16, bytes=stride*reunion::count;
    if (!VirtualQuery(storage.data,&region,sizeof region) || region.State!=MEM_COMMIT ||
        region.Protect!=PAGE_READWRITE || bytes>region.RegionSize ||
        Obj(storage.data)-Obj(region.BaseAddress)>region.RegionSize-bytes) return false;
    reunion::Slots slots{};
    if (!reunion::Resolve(storage.data,bytes,stride,Read<int>(kind+fieldOffset),
                          Read<int>(toggle+fieldOffset),keys,slots)) {
        Trace("Reunion settings did not match the verified config keys");
        return false;
    }
    for (size_t i=0;i<slots.size();++i) {
        if (write) *slots[i]=values[i];
        else values[i]=*slots[i];
    }
    return true;
}

Obj LegacyThumbnail(Obj meta) {
    const auto image=Thumbnail(meta);
    Trace("Blueprint thumbnail asset=%s image=%s",Name(meta),Name(image));
    return image;
}

void Preview(Obj menu,const mcm::Mod& mod,Obj& image,const std::wstring& name) {
    WidgetBatch draw;
    auto canvas=Find(menu,"All_Options_Top");
    Detach(image);
    if (!name.empty() && Picture(menu,canvas,mod,image,name)) {
        Trace("MCM setting preview displayed");
        return;
    }
    Detach(image);
    if ((mod.banner || mod.thumbnail) && !Picture(menu,canvas,mod,image)) Detach(image);
}

// The settings list recycles cells. Keep one decoration per mounted cell,
// separate from the title, button, cursor, and native selection animations.
namespace {
constexpr int labelMark = -2, dividerMark = -3;
struct Mark { Obj cell{},root{},image{}; int key{}; };
thread_local std::vector<Mark> marks;
}
bool Indicator(Obj cell,mcm::Presentation style,bool checked,bool popup) {
    using mcm::Presentation;
    const int key=style==Presentation::Checkbox ? 1+checked : style==Presentation::Switch ? 3+checked :
                  style==Presentation::Radio ? 5+checked : 0;
    const auto root=!key ? 0 : popup ? Property(Property(cell,"WidgetTree"),"RootWidget") :
        Find(cell,"All_BattleSetting_Btn");
    auto it=std::find_if(marks.begin(),marks.end(),[cell](auto& item){return item.cell==cell && item.key>labelMark;});
    if (it!=marks.end()) {
        if (it->key==key && it->root==root && IsA(it->image,"EndImage")) return true;
        Detach(it->image);
        marks.erase(it);
    }
    if (!key || !IsA(root,"EndCanvasPanel")) return false;
    Obj image{};
    const auto& art=settingArt[key-1];
    if (!TextureImage(cell,art.bytes,art.size,image) ||
        !Place(root,image,popup ? 542.f : 1190.f,10.f,art.width,28.f)) {
        Detach(image);
        return false;
    }
    marks.push_back({cell,root,image,key});
    return true;
}

static bool PlaceIcon(Obj cell,Obj root,const wchar_t* path,bool label) {
    if (!path || !IsA(root,"EndCanvasPanel")) return false;
    Obj sprite=LoadMenuSprite(path);
    if (!sprite) return false;
    Obj image=Spawn(cell,"EndImage");
    // Initialize the new image before attaching it to Slate. Resolve both
    // the brush and its object slot against this game's reflected layout.
    constexpr rui::LayoutEntry layout[]={
        {"brush","EndImage","Brush.ResourceObject",0,0},
        {"size","EndImage","Brush.ResourceObject:size",0,0}
    };
    uint32_t offsets[2]{};
    rui::LayoutResult result{};
    if (!image || !rui::ResolveLayout(reinterpret_cast<void*>(image),layout,2,offsets,ue::live_name,&result) ||
        offsets[1]!=sizeof sprite || !offsets[0] || offsets[0]+sizeof sprite>Read<unsigned>(ClassOf(image)+structSize))
        return false;
    std::memcpy(reinterpret_cast<void*>(image+offsets[0]),&sprite,sizeof sprite);
    const float size=label ? 38.f : 34.f;
    if (!Place(root,image,14.f,(48.f-size)/2,size,size)) {
        Detach(image);
        return false;
    }
    marks.push_back({cell,root,image,label ? labelMark : -1});
    return true;
}

bool ChoiceIcon(Obj cell,const wchar_t* path) {
    Indicator(cell,mcm::Presentation::Native,false,true);
    return path && PlaceIcon(cell,Property(Property(cell,"WidgetTree"),"RootWidget"),path,false);
}

bool LabelIcon(Obj cell,const wchar_t* path,bool divider) {
    // Recycled cells can have both a left decoration and a value indicator.
    for (auto it=marks.begin();it!=marks.end();) {
        if (it->cell!=cell || it->key>labelMark) { ++it; continue; }
        Detach(it->image);
        it=marks.erase(it);
    }
    if (divider) {
        // A thin native image occupies the slot boundary, never a focusable row.
        auto root=Find(cell,"All_BattleSetting_Btn");
        auto line=Spawn(cell,"EndImage");
        float opacity=.65f;
        if (IsA(root,"EndCanvasPanel") && Place(root,line,4.f,0.f,1272.f,2.f) &&
            Invoke(line,"Widget","SetRenderOpacity",&opacity,sizeof opacity))
            marks.push_back({cell,root,line,dividerMark});
        else Detach(line);
    }
    return path && PlaceIcon(cell,Find(cell,"All_BattleSetting_Btn"),path,true);
}

void RemoveHeader(Obj (&widgets)[3]) {
    for (auto& item:marks) Detach(item.image);
    marks.clear();
    for (auto& widget : widgets) Detach(widget);
}

bool ShowHeader(Obj menu, const mcm::Mod& mod, Obj (&widgets)[3], bool light) {
    WidgetBatch draw;
    const auto canvas = Find(menu, "All_Options_Top");
    const auto font = Property(Find(menu, "Txt_Title"), "Font");
    if (!IsA(canvas, "EndCanvasPanel") || !IsA(font, "EndFont") ||
        !Method("Widget", "RemoveFromParent", 0)) {
        Trace("MCM header canvas=%s font=%s", ClassName(canvas), ClassName(font));
        return false;
    }
    if ((mod.banner || mod.thumbnail) && !Picture(menu, canvas, mod, widgets[2])) {
        Trace("MCM banner skipped");
        Detach(widgets[2]);
    }
    auto line = mcm::labels::Expanded(mod);
    if (line.empty()) line=mod.DisplayName();
    if (!mod.version.empty()) line += L"    v" + mod.version;
    if (!mod.author.empty()) line += L"    by " + mod.author;
    for (int i = 0; i < 2; ++i) {
        auto& text = widgets[i];
        text = Spawn(menu, "EndTextBlock");
        uint8_t yes = 1, no = 0;
        Obj face = font;
        if (!Invoke(text, "EndTextBlock", "SetFont", &face, sizeof face) ||
            !Invoke(text, "EndTextBlock", "SetAllowMacro", &no, 1) ||
            !Invoke(text, "EndTextBlock", "SetAutoShrinkText", &yes, 1) ||
            !SetText(text, i ? mod.description.c_str() : line.c_str()) ||
            !Place(canvas, text, 515, 110 + i * 42.f, (widgets[2] || std::any_of(mod.fields.begin(),mod.fields.end(),[](const auto& f){return !f.preview.empty();})) ? 995.f : 1270.f, 42)) {
            Trace("MCM header could not place %s slot=%s", ClassName(text), ClassName(Property(text,"Slot")));
            RemoveHeader(widgets);
            return false;
        }
        StyleText(text,light);
    }
    Trace("MCM header theme=%s", light ? "gold" : "white");
    return true;
}

// The original widget retains its own scrollbar, cursor, and navigation.
// Read the template values once so its owner's layout can be restored.
template<class T>
static bool LayoutValue(Obj object, const char* type, const char* name, T& value) {
    if (!IsA(object, type)) return false;
    const auto cls = WidgetClass(type);
    const int offset = WidgetField(cls,type,name);
    const int size = Read<int>(cls + structSize);
    if (offset < 0 || size < int(sizeof(T)) || offset > size - int(sizeof(T))) return false;
    value = Read<T>(object + offset);
    return true;
}

namespace {
// Native action rows use a private canvas. Only the stock hit target and
// list slot participate in input, focus, and scrolling. Save the original
// slots by identity so the editor can borrow the same cells later.
constexpr auto canvasSlot = "EndCanvasPanelSlot";
struct RowBounds { float x,y,width,height,left,top,right,bottom,alignX,alignY; };
// The virtual list owns the animated value cursor independently of each
// button. Borrow only this list's current cursor and restore its exact scale.
struct ActionCursor {
    struct Vector { float x,y; };
    struct Transform { Vector translation,scale,shear; float angle; };
    Obj list{}, widget{}, root{};
    Transform transform{};
    bool hidden{};

    void Restore() {
        if (hidden && Property(Property(widget,"WidgetTree"),"RootWidget") == root)
            Invoke(root,"Widget","SetRenderScale",&transform.scale,sizeof(Vector));
        *this = {};
    }

    void Bind(Obj owner) {
        if (!IsA(owner,scrollType)) return;
        const auto current = Property(owner,"CursorWidget");
        if (list == owner && widget == current) return;
        Restore();
        list = owner;
        widget = current;
        root = Property(Property(widget,"WidgetTree"),"RootWidget");
        Vector zero{};
        hidden = IsA(widget,"UserWidget") && LayoutValue(root,"Widget","RenderTransform",transform) &&
                 Invoke(root,"Widget","SetRenderScale",&zero,sizeof zero);
        Trace("MCM action cursor type=%s root=%s hidden=%d cached=%s",ClassName(widget),
              ClassName(root),hidden,ClassName(Property(list,"CachedCursor")));
    }
};
thread_local ActionCursor actionCursor;

Obj RowText(Obj cell, Obj panel, Obj font, float x, float width, float height) {
    Obj text = Spawn(cell,"EndTextBlock");
    uint8_t yes = 1, no = 0;
    if (Invoke(text,"EndTextBlock","SetFont",&font,sizeof font) &&
        Invoke(text,"EndTextBlock","SetAllowMacro",&no,1) &&
        Invoke(text,"EndTextBlock","SetAutoShrinkText",&yes,1) &&
        Place(panel,text,x,height * .16f,width,height * .84f)) return text;
    Detach(text);
    return 0;
}

} // namespace

void SearchBar::Clear() {
    Detach(panel);
    *this={};
}

bool SearchBar::Show(Obj menu,float x,float y,const wchar_t* hint,const std::wstring& query,
                     int matches,int total) {
    WidgetBatch draw;
    constexpr auto type="EndTextBlock";
    constexpr float start=48, available=398;
    auto fail=[&]() {
        Trace("MCM search bar unavailable");
        Clear();
        return false;
    };
    // Attach the complete field once per edit. Never reimport art or take
    // Slate keyboard focus away from the popup on a keystroke.
    if (!panel) {
        const auto canvas=Find(menu,"All_Options_Top");
        const auto font=Property(Find(menu,"Txt_Title"),"Font");
        if (!IsA(canvas,"EndCanvasPanel") || !IsA(font,"EndFont")) return fail();
        panel=Spawn(menu,"EndCanvasPanel");
        Obj frame{};
        if (!Place(canvas,panel,x,y,width,height) ||
            !TextureImage(menu,searchFrame,sizeof searchFrame,frame) ||
            !Place(panel,frame,0,0,width,height)) return fail();
        value=RowText(menu,panel,font,start,available,height);
        count=RowText(menu,panel,font,468,104,height);
        clear=RowText(menu,panel,font,width-clearWidth,clearWidth,height);
        uint8_t center=1;
        if (!value || !count || !clear ||
            !Invoke(count,type,"SetJustification",&center,1) ||
            !Invoke(clear,type,"SetJustification",&center,1) || !SetText(clear,L"\u00d7") ||
            !TextureImage(menu,searchCursor,sizeof searchCursor,caret) ||
            !Place(panel,caret,start-4,10,2,24)) return fail();
    }
    auto tint=[&](Obj block,TextTint color) {
        Invoke(block,type,"SetColorAndOpacity",&color,sizeof color);
        Invoke(block,type,"SetBottomColorAndOpacity",&color,sizeof color);
    };
    const auto counter=std::to_wstring(matches)+L" / "+std::to_wstring(total);
    const bool empty=query.empty();
    if (!SetText(value,empty ? hint : query.c_str()) || !SetText(count,counter.c_str()) ||
        !Visibility(clear,empty ? 2 : 3)) return fail();
    tint(value,empty ? TextTint{{.46f,.64f,.82f,1}} : TextTint{{1,1,1,1}});
    tint(count,matches ? TextTint{{.22f,.93f,1,1}} : TextTint{{1,.54f,.18f,1}});
    // Measure with shrinking disabled so the caret follows proportional
    // glyphs. Oversize queries shrink inside the field, clear of the counter.
    float size[2]{};
    if (!empty) {
        uint8_t no=0,yes=1;
        Invoke(value,type,"SetAutoShrinkText",&no,1);
        Invoke(value,"Widget","ForceLayoutPrepass",nullptr,0);
        Invoke(value,"Widget","GetDesiredSize",size,sizeof size);
        Invoke(value,type,"SetAutoShrinkText",&yes,1);
    }
    return Move(caret,empty ? 0.f : (std::min)(available,size[0])+6.f,0) || fail();
}

namespace {
struct NativeActionRow {
    struct Layer {
        Obj widget{}, slot{};
        RowBounds layout{};
        float opacity{};
        bool backdrop{};
    };
    Obj cell{}, root{}, button{}, panel{}, marker{}, number{}, label{};
    ActionCursor::Transform originalTransform{};
    float originalOpacity{};
    std::vector<Layer> original;
    int line{-1}, rank{-1};
    std::wstring text;
    RowStyle style{};
    bool focused{};

    bool Capture(RowBounds& size) {
        root = Find(cell,"All_BattleSetting_Btn");
        button = Find(cell,"BattleSetting_Btn");
        int count{};
        if (!IsA(root,"EndCanvasPanel") || !IsA(button,"EndButton") ||
            !LayoutValue(root,"Widget","RenderTransform",originalTransform) ||
            !LayoutValue(root,"Widget","RenderOpacity",originalOpacity) ||
            !Invoke(root,"PanelWidget","GetChildrenCount",&count,4) || count < 2 || count > 64 ||
            !Method(canvasSlot,"SetLayout",sizeof size) || !Method("Widget","RemoveFromParent",0)) return false;
        for (int i=0; i<count; ++i) {
            struct { int index, padding; Obj widget; } child{i,0,0};
            if (!Invoke(root,"PanelWidget","GetChildAt",&child,sizeof child)) return false;
            Layer part{child.widget,Property(child.widget,"Slot")};
            if (!Invoke(part.slot,canvasSlot,"GetLayout",&part.layout,sizeof part.layout) ||
                !LayoutValue(part.widget,"Widget","RenderOpacity",part.opacity) ||
                !std::isfinite(part.opacity)) return false;
            if (part.widget == button) size = part.layout;
            part.backdrop = IsA(part.widget,"EndImage") &&
                (!std::strcmp(Name(part.widget),"BtnBaseLeft") ||
                 !std::strcmp(Name(part.widget),"BtnBaseLeft_1"));
            original.push_back(part);
        }
        return size.width >= 320 && size.width <= 3000 && size.height >= 24 &&
               size.height <= 120 && size.left == size.right && size.top == size.bottom;
    }

    bool split{};
    bool Build(bool grouped) {
        split=grouped;
        RowBounds size{};
        if (!Capture(size)) {
            Trace("MCM action row unsupported host=%s parts=%zu",ClassName(root),original.size());
            return false;
        }
        auto font = Property(Find(cell,"Txt_Title"),"Font");
        if (!IsA(font,"EndFont")) return false;
        panel = Spawn(cell,"EndCanvasPanel");
        if (!Place(root,panel,0,0,size.width,size.height) ||
            !Invoke(Property(panel,"Slot"),canvasSlot,"SetLayout",&size,sizeof size)) return false;
        marker = RowText(cell,panel,font,6,18,size.height);
        if (!marker || !SetText(marker,L"\u203a")) return false;
        number = RowText(cell,panel,font,28,split ? 700.f : 54.f,size.height);
        label = split ? RowText(cell,panel,font,770,400,size.height) :
                        RowText(cell,panel,font,86,size.width-106,size.height);
        if (!number || !label) return false;

        // Retain the animated, full-width native backgrounds. The other
        // artwork belongs to the settings editor and stays in its own slots.
        float transparent = 0;
        RowBounds empty{};
        for (auto& part : original) {
            if (part.backdrop) continue;
            if (!Invoke(part.widget,"Widget","SetRenderOpacity",&transparent,4)) return false;
            if (part.widget != button &&
                !Invoke(part.slot,canvasSlot,"SetLayout",&empty,sizeof empty)) return false;
        }
        return true;
    }

    bool Paint(RowStyle next, bool select) {
        const bool held = next == RowStyle::Held;
        select = (select || held) && next != RowStyle::Heading;
        if (style == next && focused == select) return true;
        if (!Visibility(marker,select ? 3 : 2)) return false;
        if (style != next) {
            if (next == RowStyle::Heading || style == RowStyle::Heading) {
                for (auto& part : original) if (part.backdrop) {
                    float alpha = next == RowStyle::Heading ? 0.f : part.opacity;
                    if (!Invoke(part.widget,"Widget","SetRenderOpacity",&alpha,4)) return false;
                }
            }
            float alpha = originalOpacity * (next == RowStyle::Muted ? 0.6f : 1.f);
            auto scale = originalTransform.scale;
            if (held) { scale.x *= .98f; scale.y *= 1.06f; }
            const auto origin = originalTransform.translation;
            if (!Invoke(root,"Widget","SetRenderOpacity",&alpha,4) ||
                !Invoke(root,"Widget","SetRenderScale",&scale,sizeof scale) ||
                !Move(root,origin.x + (held ? 12.f : 0.f),origin.y - (held ? 2.f : 0.f))) return false;
        }
        style = next;
        focused = select;
        return true;
    }

    bool Update(int index, RowStyle next, int position, const std::wstring& title, int focus,const wchar_t* group) {
        line = index;
        if (group) {
            if (!SetText(number,group)) return false;
        } else if (rank != position) {
            if (!SetText(number,position ? std::to_wstring(position).c_str() : L"") ||
                !Move(label,position ? 0.f : -58.f,0)) return false;
            rank = position;
        }
        if (text != title) {
            if (!SetText(label,title.c_str())) return false;
            text = title;
        }
        return Paint(next,focus == line);
    }

    void Restore() {
        if (!root || Find(cell,"All_BattleSetting_Btn") != root) return;
        Detach(panel);
        if (style != RowStyle::Default) {
            Invoke(root,"Widget","SetRenderOpacity",&originalOpacity,4);
            Invoke(root,"Widget","SetRenderScale",&originalTransform.scale,8);
            Invoke(root,"Widget","SetRenderTranslation",&originalTransform.translation,8);
        }
        for (auto& part : original) {
            if (Property(part.widget,"Slot") != part.slot) continue;
            if (part.widget != button && !part.backdrop)
                Invoke(part.slot,canvasSlot,"SetLayout",&part.layout,sizeof part.layout);
            Invoke(part.widget,"Widget","SetRenderOpacity",&part.opacity,4);
        }
    }
};

thread_local std::vector<NativeActionRow> actionRows;
thread_local int actionFocus = -1;
}

// Read the painted rectangle only at pointer-down. A list can recycle the
// cell on the next frame. Unsupported transforms leave hit testing to stock.
bool PaintedBounds(Obj widget, Bounds& bounds) {
    rui::Geometry g{};
    const bool measured = Invoke(widget,"Widget","GetCachedGeometry",&g,sizeof g);
    if (!measured || g.matrix[1] != 0 || g.matrix[2] != 0 || !(g.scale > 0)) {
        Trace("MCM hit geometry measured=%d scale=%.2f skew=%.2f %.2f",measured,g.scale,g.matrix[1],g.matrix[2]);
        return false;
    }
    bounds = {g.translation.x, g.translation.y, g.size.x * g.matrix[0],
              g.size.y * g.matrix[3], g.scale};
    return bounds.width > 0 && bounds.height > 0 && std::isfinite(bounds.width) &&
           std::isfinite(bounds.height) && std::isfinite(bounds.scale) &&
           std::isfinite(bounds.x) && std::isfinite(bounds.y);
}

namespace {
// As in the retroFITS picker, animate only one clipped copy. Leave the
// virtual row, native button, and selection animation in their own slots.
struct TitleTicker {
    Obj cell{}, original{}, clip{}, moving{};
    UINT_PTR timer{};
    ULONGLONG entered{};
    std::wstring full;
    float opacity{}, overflow{};
    bool hidden{};

    void Stop() {
        if (timer) KillTimer(nullptr,timer);
        if (hidden && Find(cell,"Txt_Title")==original)
            Invoke(original,"Widget","SetRenderOpacity",&opacity,sizeof opacity);
        if (clip && IsA(clip,"EndCanvasPanel")) Detach(clip);
        *this={};
    }

    bool Start() {
        Obj canvas=original;
        for (int depth=0; canvas && depth<8 && !IsA(canvas,"EndCanvasPanel"); ++depth)
            canvas=Property(Property(canvas,"Slot"),"Parent");
        Bounds parent, box;
        auto font=Property(original,"Font");
        if (!IsA(canvas,"EndCanvasPanel") || !IsA(font,"EndFont") ||
            !PaintedBounds(canvas,parent) || !PaintedBounds(original,box) ||
            !LayoutValue(original,"Widget","RenderOpacity",opacity)) return false;

        float x=(box.x-parent.x)/parent.scale, y=(box.y-parent.y)/parent.scale;
        float width=(std::min)(box.width,parent.x+parent.width-box.x)/parent.scale;
        float height=box.height/parent.scale;
        if (width<40 || height<8) return false;
        clip=Spawn(cell,"EndCanvasPanel");
        moving=Spawn(cell,"EndTextBlock");
        uint8_t bounds=1, no=0;
        float size[2]{}, transparent=0;
        if (!Place(canvas,clip,x,y,width,height) ||
            !Invoke(clip,"Widget","SetClipping",&bounds,1) ||
            !Invoke(moving,"EndTextBlock","SetFont",&font,sizeof font) ||
            !Invoke(moving,"EndTextBlock","SetAllowMacro",&no,1) ||
            !Invoke(moving,"EndTextBlock","SetAutoShrinkText",&no,1) ||
            !Place(clip,moving,0,0,8192,height) || !SetText(moving,full.c_str()) ||
            !Invoke(moving,"Widget","ForceLayoutPrepass",nullptr,0) ||
            !Invoke(moving,"Widget","GetDesiredSize",size,sizeof size) ||
            !(size[0]>0 && size[0]<8192)) return false;
        StyleText(moving,false);
        overflow=(std::max)(0.f,size[0]-width+2);
        hidden=Invoke(original,"Widget","SetRenderOpacity",&transparent,4);
        Trace("MCM title ticker active=%d width=%.1f overflow=%.1f",hidden,width,overflow);
        return hidden;
    }
};
thread_local TitleTicker ticker;

void CALLBACK TickTitle(HWND,UINT,UINT_PTR timer,DWORD) {
    if (timer!=ticker.timer) return;
    const auto elapsed=GetTickCount64()-ticker.entered;
    if (elapsed<500) return;
    WidgetBatch draw;
    if (Find(ticker.cell,"Txt_Title")!=ticker.original) return ticker.Stop();
    if (!ticker.hidden && !ticker.Start()) {
        Trace("MCM title ticker unavailable");
        return ticker.Stop();
    }
    // Match the picker at 75 design units/s, with a pause at either end.
    constexpr double speed=.075;
    const double phase=std::fmod(double(elapsed),500+ticker.overflow/speed+1200);
    const float offset=std::clamp(float((phase-500)*speed),0.f,ticker.overflow);
    if (!Move(ticker.moving,-offset,0)) ticker.Stop();
}
}

void TrackTitle(Obj cell,const std::wstring& full) {
    if (cell==ticker.cell && full==ticker.full) return;
    ticker.Stop();
    if (!cell || full.empty()) return;
    ticker.cell=cell;
    ticker.original=Find(cell,"Txt_Title");
    if (!ticker.original) return ticker.Stop();
    ticker.full=full;
    ticker.entered=GetTickCount64();
    ticker.timer=SetTimer(nullptr,0,16,TickTitle);
}

void RecycleTitle(Obj cell) {
    if (ticker.cell==cell) ticker.Stop();
}

bool ActionRow(Obj cell, int line, RowStyle style, int rank, const std::wstring& text,const wchar_t* group) {
    WidgetBatch draw;
    for (auto& row : actionRows) {
        if (row.cell!=cell) continue;
        if (row.split==bool(group)) return row.Update(line,style,rank,text,actionFocus,group);
        RestoreActionRow(cell);
        break;
    }
    auto& row = actionRows.emplace_back();
    row.cell = cell;
    if (!row.Build(group!=nullptr) || !row.Update(line,style,rank,text,actionFocus,group)) {
        Trace("MCM action row failed line=%d canvas=%d marker=%d labels=%d",line,
              !!row.panel,!!row.marker,!!row.label);
        row.Restore();
        actionRows.pop_back();
        return false;
    }
    if (actionRows.size() == 1) Trace("MCM native action row ready parts=%zu",row.original.size());
    return true;
}

void FocusActionRow(Obj list, int line) {
    if (line<0) actionCursor.Restore();
    else actionCursor.Bind(list);
    actionFocus = line;
    for (auto& row : actionRows) row.Paint(row.style,line == row.line);
}

void RestoreActionRow(Obj cell) {
    auto it=std::find_if(actionRows.begin(),actionRows.end(),[&](const auto& row){return row.cell==cell;});
    if (it==actionRows.end()) return;
    it->Restore();
    actionRows.erase(it);
}

void RestoreActionRows() {
    WidgetBatch draw;
    actionCursor.Restore();
    for (auto& row : actionRows) row.Restore();
    actionRows.clear();
    actionFocus = -1;
}

namespace {
struct AutoBar {
    Obj list{},slot{};
    bool owned{},applying{};

    void Apply(Obj widget,int count) {
        if (applying) return;
        auto parent=Property(widget,"Slot");
        if (widget!=list || parent!=slot) { list=widget; slot=parent; owned=false; }
        int capacity{};
        uint8_t position{},orientation{};
        if (!parent || !LayoutValue(list,scrollType,"DesiredCount",capacity) ||
            !LayoutValue(list,scrollType,"Orientation",orientation) || orientation!=1 ||
            !LayoutValue(list,scrollType,"ScrollBarPosition",position)) return;
        auto change=Overflow(count,capacity,position,owned);
        if (change==BarChange::Release) owned=false;
        if (change!=BarChange::Show && change!=BarChange::Hide) return;
        uint8_t side=change==BarChange::Show ? 1 : 0;
        applying=true;
        if (Invoke(list,scrollType,"SetScrollBarPosition",&side,1)) {
            owned=side!=0;
            Trace("UI native scrollbar list=%s rows=%d capacity=%d visible=%d",Name(list),count,capacity,owned);
        }
        applying=false;
    }
};
bool SetupMatches(Obj list,Obj menu,const char* callback) {
    struct Binding { int index,serial; FName name; } bound{};
    char name[128]{};
    return LayoutValue(list,scrollType,"OnSetupItem",bound) && bound.index==Read<int>(menu+0x0C) &&
        bound.serial>0 && ue::live_name(bound.name.index,bound.name.number,name,sizeof name) &&
        !std::strcmp(name,callback);
}
}

void AutoScroll(Obj menu,size_t event) noexcept {
    if (!ue::live_object_valid(menu) || event>=std::size(events)) return;
    const bool room=event==costumeClothes || event==costumeMembers;
    if (room && RetroFitsOwnsRoom()) return;
    if (!IsA(menu,room ? "EndCostumeMenu" : "EndMemberChangeWindow")) return;
    static AutoBar bars[std::size(events)];
    auto& bar=bars[event];
    auto matches=[&](Obj widget) { return SetupMatches(widget,menu,events[event].name); };
    Obj list=bar.list;
    if (!matches(list)) {
        list=0;
        if (room) {
            int32_t cursor=0;
            while (auto item=ue::live_find_instance(scrollType,nullptr,cursor)) if (matches(item)) {
                if (list) return;
                list=item;
            }
        } else {
            for (auto name : {"List_1","List_2"}) {
                auto item=Property(Property(menu,name),"BtnList");
                if (matches(item)) {
                    if (list) return;
                    list=item;
                }
            }
        }
    }
    int count{};
    if (list && LayoutValue(list,scrollType,"ItemCount",count)) bar.Apply(list,count);
}

namespace {
// These colors belong to the live equipment list, never to a shared asset.
// Resolve the brushes separately from the required equipment layout so a
// style change in a future build cannot disable scrolling.
struct RosterThumb {
    struct Brush {
        uint32_t offset{};
        ThumbColor original{};
    };
    Brush brushes[3]{};
    Obj slot{};

    void Apply(Obj list) {
        constexpr rui::LayoutEntry fields[]={
            {"normal",scrollType,"WidgetBarStyle.NormalThumbImage.TintColor.SpecifiedColor",0,0},
            {"normalSize",scrollType,"WidgetBarStyle.NormalThumbImage.TintColor.SpecifiedColor:size",0,0},
            {"normalRule",scrollType,"WidgetBarStyle.NormalThumbImage.TintColor.ColorUseRule",0,0},
            {"hover",scrollType,"WidgetBarStyle.HoveredThumbImage.TintColor.SpecifiedColor",0,0},
            {"hoverSize",scrollType,"WidgetBarStyle.HoveredThumbImage.TintColor.SpecifiedColor:size",0,0},
            {"hoverRule",scrollType,"WidgetBarStyle.HoveredThumbImage.TintColor.ColorUseRule",0,0},
            {"drag",scrollType,"WidgetBarStyle.DraggedThumbImage.TintColor.SpecifiedColor",0,0},
            {"dragSize",scrollType,"WidgetBarStyle.DraggedThumbImage.TintColor.SpecifiedColor:size",0,0},
            {"dragRule",scrollType,"WidgetBarStyle.DraggedThumbImage.TintColor.ColorUseRule",0,0}
        };
        uint32_t info[std::size(fields)]{};
        rui::LayoutResult result{};
        auto widget=reinterpret_cast<void*>(list);
        slot=Property(list,"Slot");
        if (!slot || !rui::ResolveLayout(widget,fields,int(std::size(fields)),info,ue::live_name,&result)) {
            Trace("UI equipment keeping stock scrollbar tint");
            return;
        }
        for (int i=0;i<3;++i) {
            const auto offset=info[i*3];
            uint8_t rule{};
            ThumbColor color{};
            if (!offset || info[i*3+1]!=sizeof color ||
                !rui::ReadBytes(widget,info[i*3+2],&rule,1) ||
                !rui::ReadBytes(widget,offset,&color,sizeof color) || !StockThumb(color,rule)) continue;
            unsigned written=0;
            while (written<3 && rui::WriteF32(widget,offset+4*written,1.0f)) ++written;
            if (written==3) brushes[i]={offset,color};
            else for (unsigned k=0;k<written;++k) rui::WriteF32(widget,offset+4*k,color.rgb[k]);
        }
        Trace("UI equipment white scrollbar=%d",brushes[0].offset!=0);
    }

    void Restore(Obj list) {
        if (!slot || Property(list,"Slot")!=slot) return;
        auto widget=reinterpret_cast<void*>(list);
        for (auto& brush : brushes) {
            ThumbColor current{};
            if (!brush.offset || !rui::ReadBytes(widget,brush.offset,&current,sizeof current) ||
                !OwnsThumb(current,brush.original)) continue;
            for (unsigned i=0;i<3;++i) rui::WriteF32(widget,brush.offset+4*i,brush.original.rgb[i]);
        }
    }
};
}

// The stock member selector leaves room for eight rows above Attributes.
// Reuse only a verified vertical list. A member picker and a mod's item
// page have distinct viewport lifetimes and cannot share a scroll lease.
// Category clipping and sizing belong to the native list adapter. Move only
// its scrollbar, preserving the original side for a later layout restore.
extern "C" void RF_CategoryScrollSide(void* box, uint8_t* saved, bool active) {
    const auto list=reinterpret_cast<Obj>(box);
    uint8_t side{};
    if (!IsA(list,scrollType) || !LayoutValue(list,scrollType,"ScrollBarPosition",side) || side>2) return;
    if (!active && !*saved) return;
    uint8_t target=active ? static_cast<uint8_t>(ScrollSide::Left) : uint8_t(*saved-1);
    if (side!=target && !Invoke(list,scrollType,"SetScrollBarPosition",&target,1)) return;
    *saved=active ? uint8_t(side+1) : 0;
    Trace("UI equipment category scrollbar side=%u",unsigned(target));
}

extern "C" void RF_EquipmentRoster(void* memberList,float room,bool active) {
    static ScrollRegion roster;
    static RosterThumb thumb;
    static bool busy{};
    if (busy) return;
    busy=true;
    const auto owner=reinterpret_cast<Obj>(memberList);
    Obj list=IsA(owner,scrollType) ? owner : 0;
    if (!list && active) {
        for (auto field : {"BtnList","MemberList","List","SelectList"}) {
            auto candidate=Property(owner,field);
            if (IsA(candidate,scrollType)) { list=candidate; break; }
        }
    }
    const int capacity=MemberCapacity(room);
    int rows{};
    const bool measured=active && capacity && LayoutValue(list,scrollType,"ItemCount",rows);
    if (roster.list && (!measured || roster.list!=list || rows<=capacity)) {
        if (IsA(roster.list,scrollType)) {
            thumb.Restore(roster.list);
            roster.Restore();
        }
        thumb={};
        roster={};
    }
    if (measured && !roster.list) {
        int desired{};
        uint8_t orientation{},side{};
        if (LayoutValue(list,scrollType,"Orientation",orientation) && orientation==1 &&
            LayoutValue(list,scrollType,"DesiredCount",desired) &&
            LayoutValue(list,scrollType,"ScrollBarPosition",side) && side<=2) {
            Trace("UI equipment roster rows=%d capacity=%d desired=%d side=%d",rows,capacity,desired,side);
            // The right edge of the stock list extends far into the 3D scene.
            // Its native left bar tracks the portraits inside the blue panel.
            if (FitRoster(rows,capacity,desired)) {
                if (roster.Fit(list,rows,capacity,ScrollSide::Left)) thumb.Apply(list);
                else {
                    roster.Restore();
                    roster={};
                }
            }
        } else Trace("UI equipment roster unchanged owner=%s list=%s",ClassName(owner),ClassName(list));
    }
    busy=false;
}

extern "C" void RF_EquipmentOverflow(void* box,int rows) {
    static AutoBar page;
    page.Apply(reinterpret_cast<Obj>(box),rows);
}

bool ScrollRegion::Fit(Obj widget, int rows, int capacity, ScrollSide side) {
    if (list || rows < 0 || capacity < 1) return false;
    if (rows <= capacity) return true;

    if (!LayoutValue(widget, scrollType, "DesiredCount", desired) || desired < 0 ||
        !LayoutValue(widget, scrollType, "ScrollBarPosition", position) || position > 2 ||
        !LayoutValue(widget, scrollType, "CullingBoundsExtension", bounds) ||
        !Method(scrollType, "SetDesiredCount", 4) || !Method(scrollType, "SetScrollBarPosition", 1) ||
        !Method(scrollType, "SetCullingBoundsExtension", 16) || !Method(scrollType, "ScrollToStart", 0)) {
        Trace("MCM scroll layout unavailable");
        return false;
    }
    list = widget;
    // Remove vertical overscan so recycled rows never draw across the
    // heading or help. Keep the horizontal glow of the native cursor.
    Margin visible{bounds.left, 0, bounds.right, 0};
    auto placement = static_cast<uint8_t>(side);
    const bool ok = Invoke(list, scrollType, "SetCullingBoundsExtension", &visible, sizeof visible) &&
                    Invoke(list, scrollType, "SetScrollBarPosition", &placement, 1) &&
                    Invoke(list, scrollType, "SetDesiredCount", &capacity, 4);
    Trace("MCM scroll rows=%d capacity=%d side=%s original=%u ok=%d", rows, capacity,
          side == ScrollSide::Left ? "left" : "right", unsigned(position), ok);
    return ok;
}

bool ScrollRegion::Restore() {
    if (!list) return true;
    const bool reset = Invoke(list, scrollType, "ScrollToStart", nullptr, 0);
    const bool size = Invoke(list, scrollType, "SetDesiredCount", &desired, 4);
    const bool side = Invoke(list, scrollType, "SetScrollBarPosition", &position, 1);
    const bool clip = Invoke(list, scrollType, "SetCullingBoundsExtension", &bounds, sizeof bounds);
    const bool ok = reset && size && side && clip;
    Trace("MCM scroll restored=%d", ok);
    if (ok) *this = {};
    return ok;
}

bool ScrollRegion::Offset(float& value) const {
    value = 0;
    if (!list) return true;
    return Invoke(list, scrollType, "GetScrollOffset", &value, sizeof value) &&
           std::isfinite(value) && value >= 0;
}

void ScrollRegion::Resume(float value) const {
    // Selection already brings the parent row into view. Some versions
    // also expose an exact offset setter. Use it only if reflected.
    if (!list || !std::isfinite(value) || value<=0) return;
    float maximum{};
    if (Invoke(list,scrollType,"GetMaxScrollOffset",&maximum,4) && value<=maximum &&
        Method(scrollType,"SetScrollOffset",4))
        Invoke(list,scrollType,"SetScrollOffset",&value,4);
}

void ScrollRegion::Report(int index) const {
    if (!list) return;
    float offset{}, maximum{};
    uint8_t visibility{};
    if (Invoke(list, scrollType, "GetScrollOffset", &offset, 4) &&
        Invoke(list, scrollType, "GetMaxScrollOffset", &maximum, 4) &&
        Invoke(list, scrollType, "GetScrollBarVisibility", &visibility, 1))
        Trace("MCM scroll index=%d offset=%.1f max=%.1f visible=%d", index, offset, maximum, visibility == 0);
}

// Match the room's information panel by widget name, parent chain, and
// anchors. Derive absolute positions from the original slots on every
// selection so recycling never compounds a translation.
void ChangingRoom(Obj menu, int index) {
    // The paired rich-text adapter requests this layout before reparenting
    // the body. Never lay it out twice from the selection observer.
    if (RetroFitsOwnsRoom() || fits::HostLayout() || !IsA(menu, "EndCostumeMenu")) return;
    const auto body = Find(menu, "Txt_Information");
    const auto textSlot = Property(body, "Slot");
    const auto canvas = Property(textSlot, "Parent");
    const auto panel = Property(canvas, "Slot");
    const auto root = Property(panel, "Parent");
    constexpr auto slotType = "EndCanvasPanelSlot";
    if (!IsA(body, "EndTextBlock") || !IsA(canvas, "EndCanvasPanel") || !IsA(root, "EndCanvasPanel") ||
        !Method(slotType, "SetLayout", 40)) return;
    struct Layout {
        float x, y, width, height, left, top, right, bottom, alignX, alignY;
    };
    auto read = [&](Obj slot, Layout& out) {
        return Invoke(slot, slotType, "GetLayout", &out, sizeof out) &&
               std::isfinite(out.x) && std::isfinite(out.y) &&
               out.width > 20 && out.width < 3000 && out.height > 0 && out.height < 1800;
    };
    Layout panelLayout{}, text{};
    if (!read(textSlot, text) || !read(panel, panelLayout) || text.top != text.bottom ||
        panelLayout.top != panelLayout.bottom || panelLayout.alignY < 0 || panelLayout.alignY > 1) return;
    int count{};
    if (!Invoke(root, "PanelWidget", "GetChildrenCount", &count, 4) || count < 2 || count > 64) return;
    Obj backdrop{};
    Layout original{};
    for (int i = 0; i < count; ++i) {
        struct { int i, pad; Obj item; } child{i, 0, 0};
        if (!Invoke(root, "PanelWidget", "GetChildAt", &child, sizeof child)) return;
        if (!IsA(child.item, "SizeBox") && !IsA(child.item, "EndSizeBox")) continue;
        auto slot = Property(child.item, "Slot");
        Layout candidate{};
        if (!read(slot, candidate) || candidate.left != 0 || candidate.top != 0 ||
            candidate.right != 0 || candidate.bottom != 1 || candidate.alignY != 0.5f) continue;
        if (backdrop) return;
        backdrop = slot;
        original = candidate;
    }
    if (!backdrop) return;
    RF_RoomLayout plan{};
    if (!fits::RoomLayout({text.x, text.y, text.width, text.height},
                          {panelLayout.x, panelLayout.y, panelLayout.width, panelLayout.height},
                          panelLayout.alignY, plan) || text.height >= plan.viewport.height) return;
    auto expanded = panelLayout;
    expanded.x = plan.backdrop.x;
    expanded.y = plan.backdrop.y;
    expanded.width = plan.backdrop.width;
    expanded.height = plan.backdrop.height;
    text.height = plan.viewport.height;
    if (!Invoke(backdrop, slotType, "SetLayout", &expanded, sizeof expanded)) return;
    if (!Invoke(textSlot, slotType, "SetLayout", &text, sizeof text)) {
        Invoke(backdrop, slotType, "SetLayout", &original, sizeof original);
        return;
    }
    Trace("UI changing room expanded row=%d", index);
}
}

namespace settings::ui {
namespace {
struct HudPart {
    Obj widget;
    std::string name;
    float opacity;
};
thread_local std::vector<HudPart> hiddenHud;
thread_local std::vector<HudPart> fieldParts;
thread_local int32_t hudCursor,hudEnd;
constexpr const char* hudTypes[]={"WidgetBlueprintGeneratedClass","NaviMap_End2_C","NaviMap_C","Compass_C","Compass_Top_C",
                                  "Field_BtnGuide_C","FieldTarget_01_C"};

void HideHudPart(Obj widget) {
    float value{},zero{};
    if (!LayoutValue(widget,"Widget","RenderOpacity",value) || value<=0 || value>1) return;
    hiddenHud.push_back({widget,Name(widget),value});
    Invoke(widget,"Widget","SetRenderOpacity",&zero,sizeof zero);
}

void HideIndexed(const HudPart& part) {
    Bounds bounds;
    if (part.name!=Name(part.widget)) return;
    auto type=ClassName(part.widget);
    for (auto expected:hudTypes) if (!std::strcmp(type,expected)) {
        if (PaintedBounds(part.widget,bounds)) HideHudPart(part.widget);
        break;
    }
}
}

// Collect HUD candidates over multiple field ticks. Missing optional widget
// classes must never cause a full object-table search on the opening frame.
void IndexFieldHud(bool restart,bool hide) {
    if (restart) {
        fieldParts.clear();
        hudCursor=0;
        hudEnd=ue::live_object_count();
    }
    if (hudCursor>=hudEnd) return;
    Obj items[64]{};
    const auto start=hudCursor;
    auto count=ue::live_instances(hudTypes,std::size(hudTypes),hudCursor,
        (std::min)(hudEnd,hudCursor+4096),items,std::size(items));
    if (start==hudCursor) hudEnd=start;
    for (size_t i=0;i<count;++i) {
        // Use the same slice to warm menu classes before the first open.
        // The resolver checks each class again when the menu uses it.
        if (!std::strcmp(ClassName(items[i]),"WidgetBlueprintGeneratedClass")) {
            const auto name=Name(items[i]);
            if (std::strstr(name,"MainMenu") || std::strstr(name,"Options"))
                ue::live_cache_class(items[i],name);
            continue;
        }
        fieldParts.push_back({items[i],Name(items[i]),0});
        if (hide) HideIndexed(fieldParts.back());
    }
}

void FieldHud(Obj command,Obj options,bool hide) {
    WidgetBatch batchScope;
    if (!hide) {
        for (auto& part:hiddenHud) {
            float value{};
            if (part.name==Name(part.widget) && LayoutValue(part.widget,"Widget","RenderOpacity",value) &&
                value==0) Invoke(part.widget,"Widget","SetRenderOpacity",&part.opacity,sizeof(float));
        }
        hiddenHud.clear();
        return;
    }
    const auto root=Property(Property(command,"WidgetTree"),"RootWidget");
    int count{};
    if (Invoke(root,"PanelWidget","GetChildrenCount",&count,4) && count<256)
        for (int i=0;i<count;++i) {
            struct {int index,pad; Obj child;} item{i,0,0};
            if (Invoke(root,"PanelWidget","GetChildAt",&item,sizeof item) && item.child!=options)
                HideHudPart(item.child);
        }
    for (const auto& part:fieldParts) HideIndexed(part);
}

void RemoveFieldOptions(Obj& widget) {
    if (IsA(widget,"EndMainOptionsMenu")) Detach(widget);
    widget=0;
}

bool CreateFieldOptions(Obj context,Obj& widget) {
    WidgetBatch scope;
    const auto type=ue::live_find_class("MainMenu_OptionsTop2_C");
    int cursor{};
    auto factory=ue::live_find_instance("WidgetBlueprintLibrary","Default__WidgetBlueprintLibrary",cursor);
    cursor=0;
    auto game=ue::live_find_instance("GameplayStatics","Default__GameplayStatics",cursor);
    struct { Obj context; int index,pad; Obj controller; } player{context,0,0,0};
    if (!IsA(type,"WidgetBlueprintGeneratedClass") || !Invoke(game,"GameplayStatics","GetPlayerController",&player,sizeof player) ||
        !IsA(player.controller,"PlayerController")) return false;
    struct { Obj context,type,owner,widget; } make{context,type,player.controller,0};
    if (!Invoke(factory,"WidgetBlueprintLibrary","Create",&make,sizeof make) ||
        !IsA(make.widget,"EndMainOptionsMenu")) return false;
    widget=make.widget;
    // Field menus live on the command HUD canvas. AddToViewport alone
    // constructs the lists but does not draw them in the field.
    const auto root=Property(Property(context,"WidgetTree"),"RootWidget");
    if (!IsA(root,"EndCanvasPanel") || !Place(root,widget,0,0,1920,1080)) return false;
    auto show=[](Obj part) {
        if (!part) return false;
        float alpha=1.f;
        return Visibility(part,3) && Panel(part,true) &&
            Invoke(part,"Widget","SetRenderOpacity",&alpha,sizeof alpha);
    };
    for (auto name:{"Base","Base_Black","Pnl_Base","Pnl_Billboard_Bg","System_BgRight","Pnl_BgStar",
                   "Options_Display","Options_List_keyboard","Txt_BrightnessTitle","ErrorMessage","ControllerList"})
        Visibility(Find(widget,name),2);
    for (auto name:{"Options_List","Pnl_Title","Options_SelectList","Options_Gauge"}) {
        auto part=Find(widget,name);
        if (!Visibility(part,3) || !Panel(part,false)) return false;
    }
    if (!show(widget)) return false;
    for (auto name:{"All_Options_Top","Pnl_Bg","System_BgLeft","LeftMenu","CategoryTitle"})
        if (!show(Find(widget,name))) return false;
    return true;
}
}
