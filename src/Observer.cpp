#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"
#include "Menu.h"
#include "Controls.h"
#include "Management.h"
#ifdef REFRAMEWORK_MCM
#include "NativeUI.h"
#include "Widgets.h"
#include "Blueprints.h"
#include "ArchiveBindings.h"
#include "ArchiveService.h"
#include "Startup.h"
#include "Updates.h"
#include "Libraries.h"
#endif
#include "rebirth_addr.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <utility>

namespace settings {
namespace {
HANDLE logFile = INVALID_HANDLE_VALUE;
Sites sites{};
volatile LONG sequence = 0;

// Unreal 4.26 UObject, UFunction, and FFrame fields. Treat these as candidate
// layouts only. Never consume a parameter until the current dispatch agrees
// with the cache, target, object, size, function flags, and native frame kind.
struct Frame {
    uintptr_t node;
    uintptr_t object;
    uintptr_t code;
    uintptr_t locals;
};
struct Name { uint32_t index, number; };

template<typename T>
T Read(uintptr_t address) {
    T result;
    std::memcpy(&result, reinterpret_cast<const void*>(address), sizeof result);
    return result;
}

template<size_t N>
bool ObjectName(uintptr_t address, char (&buffer)[N]) {
    if (!address || !rebirth_addr::live_object_valid(address)) return false;
    const auto name = Read<Name>(address + 0x18);
    return rebirth_addr::live_name(name.index, name.number, buffer, N);
}

struct List {
    const char* name;
    const char* setup;
    uintptr_t instance = 0;
    uintptr_t owner = 0;
};

// Only log a count for a named list that is still live and whose setup
// delegate targets this menu. A recycled UObject address alone is insufficient.
int ItemCount(List& list, uintptr_t context) {
    static const int count = rebirth_addr::live_property_offset("EndVirtualScrollBox", "ItemCount");
    static const int setup = rebirth_addr::live_property_offset("EndVirtualScrollBox", "OnSetupItem");
    if (count < 0 || setup < 0) return -1;
    const auto matches = [&](uintptr_t widget) {
        char widgetName[96]{}, callback[96]{}, type[96]{};
        if (!ObjectName(widget, widgetName) || std::strcmp(widgetName, list.name) ||
            !ObjectName(Read<uintptr_t>(widget + 0x10), type) ||
            std::strcmp(type, "EndVirtualScrollBox")) return false;
        const auto delegate = widget + setup;
        const auto name = Read<Name>(delegate + 8);
        return Read<int>(delegate) == Read<int>(context + 0x0C) &&
               rebirth_addr::live_name(name.index, name.number, callback, sizeof callback) &&
               std::strcmp(callback, list.setup) == 0;
    };
    if (list.owner != context || !matches(list.instance)) {
        list.owner = context;
        list.instance = 0;
#ifdef REFRAMEWORK_MCM
        // During native construction the second list may not be bound yet.
        // Resolve it locally on its next callback instead of walking every
        // UObject once for each early setup notification.
        if (ui::IsA(context,"EndMainOptionsMenu")) {
            auto panel=ui::Find(context,!std::strcmp(list.name,"SettingList") ? "Options_List" : "LeftMenu");
            auto widget=ui::Find(panel,list.name);
            if (!matches(widget)) return -1;
            list.instance=widget;
        } else
#endif
        {
            int32_t cursor = 0;
            while (auto widget = rebirth_addr::live_find_instance("EndVirtualScrollBox", list.name, cursor)) {
                if (matches(widget)) {
                    list.instance = widget;
                    break;
                }
            }
        }
    }
    if (!list.instance) return -1;
    const int value = Read<int>(list.instance + count);
    return value >= 0 && value < 65536 ? value : -1;
}

void Record(size_t i, uintptr_t context, uintptr_t stack, Callback observer, LONG id, mcm::Event& decoded) {
    const auto event = events[i];
    const auto frame = Read<Frame>(stack + 0x10);
    // The row descriptor allocates a 16-byte aligned struct. At dispatch
    // UFunction::ParmsSize can end immediately after CellIndex (byte 12).
    const unsigned length = event.args == Args::Row ? 12 : event.args == Args::Index ? 4 : 0;
    if (frame.object != context || !frame.node || frame.code ||
        (length && !frame.locals) || frame.node != Read<uintptr_t>(sites[i].functionCache) ||
        Read<Callback>(frame.node + 0xD8) != observer ||
        !(Read<uint32_t>(frame.node + 0xB0) & 0x400)) {
        Trace("#%ld %s frame=unverified", id, event.name);
        return;
    }

    const auto params = Read<uint16_t>(frame.node + 0xB6);
    if (params != length && !(event.args == Args::Row && params == 16)) {
        Trace("#%ld %s frame=unverified parameter_bytes=%u", id, event.name, unsigned(params));
        return;
    }
    char type[128]{}, cell[128]{}, parent[128]{};
    const bool valid = rebirth_addr::live_object_valid(context);
    if (valid) {
        ObjectName(Read<uintptr_t>(context + 0x10), type);
        ObjectName(Read<uintptr_t>(context + 0x20), parent);
    }
    const auto index = length ? Read<int>(frame.locals + (event.args == Args::Row ? 8 : 0)) : -1;
    if (event.args == Args::Row) ObjectName(Read<uintptr_t>(frame.locals), cell);

    // A list may not be initialized during an early setup notification.
    // Avoid a global scan on every cell while a list is being constructed.
    thread_local List categories{"LeftMenu_ScrollBox", "OnCategoryListSetupItem"};
    thread_local List options{"SettingList", "OnOptionListSetupItem"};
    int left = -1, right = -1;
    if (valid && i < coreCount && (event.args != Args::Row || index == 0)) {
        left = ItemCount(categories, context);
        right = ItemCount(options, context);
    }
#ifdef REFRAMEWORK_MCM
    if (valid && (i < coreCount || i >= editorBegin)) {
        decoded = {i, context, event.args == Args::Row ? Read<uintptr_t>(frame.locals) : 0,
                   categories.instance, options.instance, index, left, right,
                   mcm::OptionsOrigin(parent)};
    }
#else
    (void)decoded;
#endif
    Trace("#%ld %s owner=%s instance=%d outer=%s index=%d cell=%s left=%d right=%d bytes=%u",
          id, event.name, type[0] ? type : "?", valid ? Read<int>(context + 0x0C) : -1,
          parent[0] ? parent : "?", index, cell[0] ? cell : "-", left, right, unsigned(params));
}

void TryRecord(size_t i, void* context, void* stack, Callback observer, LONG id, mcm::Event& decoded) {
    __try {
        Record(i, reinterpret_cast<uintptr_t>(context), reinterpret_cast<uintptr_t>(stack), observer, id, decoded);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ?
                EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        Trace("#%ld %s frame=unreadable", id, events[i].name);
    }
}

template<size_t I>
void Observe(void* context, void* stack, void* result) {
    const LONG id = InterlockedIncrement(&sequence);
    mcm::Event decoded{};
    try {
        TryRecord(I, context, stack, &Observe<I>, id, decoded);
    } catch (...) {
        Trace("#%ld %s observation failed", id, events[I].name);
    }
#ifdef REFRAMEWORK_MCM
    if constexpr (I == titleSetup) {
        if (decoded.owner && decoded.index == 0) {
            ui::VerifyDispatcher("title");
            archives::Advance(RF_POST_MOUNT);
            ui::StartNativeUI();
            mcm::SetBlueprintHost(ui::StartBlueprintActor,decoded.owner);
            mcm::BootMods();
            if (mcm::startup::Safe()) mcm::EnableEditor(false);
#ifdef RF_DLL_ONLY
            else {
                static const bool monitoring = mcm::updates::StartCompanion();
                if (monitoring) Trace("Optional updater started");
            }
#endif
            mcm::SetBlueprintHost(nullptr,0);
            ui::VisitBlueprintWorld(decoded.owner);
        }
        sites[I].original(context, stack, result);
        if (decoded.owner && decoded.index == 1 && mcm::startup::TitleReady())
            mcm::startup::ShowRecovery(decoded.owner);
        return;
    }
    if constexpr (I == quitGame) {
        if (decoded.owner && ui::IsA(decoded.owner,"EndStartMenu")) ui::StopBlueprintActors();
        sites[I].original(context, stack, result);
        return;
    }
    if constexpr (I == fieldParty || I == commandMember || I == reserveMember || I == battleMember ||
                  I == costumeMembers || I == costumeClothes) {
        sites[I].original(context, stack, result);
        if (decoded.owner && decoded.index==0) {
            ui::VisitBlueprintWorld(decoded.owner);
            if constexpr (I==reserveMember || I==battleMember || I==costumeMembers || I==costumeClothes)
                ui::AutoScroll(decoded.owner,I);
        }
        return;
    }
    if constexpr (I == costumeSelect) {
        sites[I].original(context, stack, result);
        if (decoded.owner && decoded.index >= 0) ui::ChangingRoom(decoded.owner, decoded.index);
        return;
    }
    if constexpr (I == 0) {
        if (decoded.owner && decoded.index == 0) ui::StartNativeUI();
    }
    const auto action = decoded.owner ? mcm::Before(decoded) : mcm::Action::Stock;
    if (action == mcm::Action::Style) {
        mcm::Style(decoded);
    } else if (action == mcm::Action::Stock) {
        sites[I].original(context, stack, result);
        if (decoded.owner) mcm::AfterStock(decoded);
    }
#else
    sites[I].original(context, stack, result);
#endif
    if (events[I].args != Args::Row) Trace("#%ld returned", id);
}

template<size_t... I>
constexpr Callbacks Observers(std::index_sequence<I...>) {
    return {&Observe<I>...};
}
}

void Trace(const char* format, ...) {
    if (logFile == INVALID_HANDLE_VALUE) return;
    char text[960]{};
    va_list args;
    va_start(args, format);
    vsnprintf_s(text, sizeof text, _TRUNCATE, format, args);
    va_end(args);
    char line[1100]{};
    const auto n = sprintf_s(line, "%llu t=%lu %s\r\n", GetTickCount64(), GetCurrentThreadId(), text);
    DWORD written;
    if (n > 0) WriteFile(logFile, line, static_cast<DWORD>(n), &written, nullptr);
}

// Diagnostics are optional. A missing, read-only, or long TEMP must never
// prevent early archive ownership, recovery, or menu registration.
static void OpenTrace() {
    wchar_t path[MAX_PATH]{};
    const auto length = GetTempPathW(MAX_PATH, path);
    if (!length || length + 48 >= MAX_PATH) return;
    swprintf_s(path + length, MAX_PATH - length, L"reFramework-Settings-%lu.log", GetCurrentProcessId());
    logFile = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void Start() {
    wchar_t exe[MAX_PATH]{};
    const auto size = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!size || size >= MAX_PATH || !std::wcsrchr(exe, L'\\') ||
        _wcsicmp(std::wcsrchr(exe, L'\\') + 1, L"ff7rebirth_.exe")) return;
    OpenTrace();
#ifdef REFRAMEWORK_MCM
    Trace("reFramework native MCM prototype pid=%lu", GetCurrentProcessId());
    mcm::startup::Enable();
    ui::VerifyDispatcher();
    // A linked companion installs after its native address checks.
    HMODULE self{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&Start), &self);
    if (self && self != GetModuleHandleW(L"reFramework.dll")) {
        try { if (!archives::Install()) Trace("Archive adapter inactive"); }
        catch (...) { Trace("Archive adapter unavailable"); }
    }
#else
    Trace("reFramework Phase 0 settings observer pid=%lu", GetCurrentProcessId());
#endif
    constexpr auto observers = Observers(std::make_index_sequence<std::size(events)>{});
    // Discover both portions of the same native table before replacing any
    // entries. Resolution checks the original table as a whole.
#ifdef REFRAMEWORK_MCM
    const bool editors = true; // The built-in settings page also works with zero packages.
#else
    const bool editors = false;
#endif
    const char* failures[std::size(groups)]{};
    for (size_t n = 0; n < std::size(groups); ++n) {
#ifndef REFRAMEWORK_MCM
        if (groups[n].begin >= titleSetup) continue;
#endif
        if (groups[n].begin == editorBegin && !editors) continue;
        failures[n] = Discover(groups[n], sites);
    }
    for (size_t n = 0; n < std::size(groups); ++n) {
        const auto& group = groups[n];
#ifndef REFRAMEWORK_MCM
        if (group.begin >= titleSetup) continue;
#endif
        if (group.begin == editorBegin && !editors) continue;
        const char* failure = failures[n];
        if (!failure && !Register(group, sites, observers)) failure = "registration changed or busy";
#ifdef REFRAMEWORK_MCM
        if (group.begin == editorBegin) {
            mcm::EnableEditor(!failure);
            Trace("MCM editor %s", failure ? failure : "registered");
            continue;
        }
#endif
        Trace("%s %s", group.owner, failure ? failure : "registered");
        if (!group.begin && failure) return;
    }
}

void Stop() {
    Trace("detaching callbacks=%ld", sequence);
    if (logFile != INVALID_HANDLE_VALUE) CloseHandle(logFile);
}
}
