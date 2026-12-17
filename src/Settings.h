#pragma once

#include <array>
#include <cstdint>

namespace settings {
using Callback = void (*)(void* object, void* frame, void* result);
enum class Args { None, Index, Row };

struct Event {
    const char* name;
    Args args;
};

// The first six form the required Settings group. The next two give context.
// The optional editor group is resolved before the first group is installed.
inline constexpr Event events[] = {
    {"OnCategoryListSetupItem", Args::Row},
    {"OnCategoryListSelectedIndexChanged", Args::Index},
    {"OnCategoryListPressedItem", Args::Index},
    {"OnOptionListSetupItem", Args::Row},
    {"OnOptionListSelectedIndexChanged", Args::Index},
    {"OnOptionListPressedItem", Args::Index},
    {"OnOptions", Args::None},
    {"OnLeftMenuPressedItem", Args::Index},
    {"OnSelectListSetupItem", Args::Row},
    {"OnSelectListSelectedIndexChanged", Args::Index},
    {"OnSelectListPressedItem", Args::Index},
    {"OnSetupGaugeItem", Args::Row},
    {"OnListMenuSetupItem", Args::Row},
    {"OnScrollBoxClothesSelectedIndexChanged", Args::Index},
    {"OnPartySetIcon", Args::Row},
    {"OnCommandMemberSelecterIconSetup", Args::Row},
    {"OnReserveMemberListSetupItem", Args::Row},
    {"OnQuitGame", Args::None},
    {"OnBattleMemberListSetupItem", Args::Row},
    {"OnScrollBoxMemberSetupItem", Args::Row},
    {"OnScrollBoxClothesSetupItem", Args::Row},
};
inline constexpr size_t coreCount = 6;
inline constexpr size_t editorBegin = 8;
inline constexpr size_t titleSetup = 12;
inline constexpr size_t costumeSelect = 13;
inline constexpr size_t fieldParty = 14;
inline constexpr size_t commandMember = 15;
inline constexpr size_t reserveMember = 16;
inline constexpr size_t quitGame = 17;
inline constexpr size_t battleMember = 18;
inline constexpr size_t costumeMembers = 19;
inline constexpr size_t costumeClothes = 20;
struct Group {
    const char* owner;
    size_t begin;
    size_t end;
};
inline constexpr Group groups[] = {
    {"EndMainOptionsMenu", 0, coreCount},
    {"EndStartMenu", 6, 7},
    {"EndMainSystemMenu", 7, 8},
    {"EndMainOptionsMenu", editorBegin, titleSetup},
    {"EndStartMenu", titleSetup, costumeSelect},
    {"EndCostumeMenu", costumeSelect, fieldParty},
    {"EndFieldStatusMenu", fieldParty, commandMember},
    {"EndFieldCommandMenu", commandMember, reserveMember},
    {"EndMemberChangeWindow", reserveMember, quitGame},
    {"EndStartMenu", quitGame, battleMember},
    {"EndMemberChangeWindow", battleMember, costumeMembers},
    {"EndCostumeMenu", costumeMembers, std::size(events)},
};

struct Site {
    void** registration = nullptr;
    Callback original = nullptr;
    uintptr_t functionCache = 0;
};
using Sites = std::array<Site, std::size(events)>;
using Callbacks = std::array<Callback, std::size(events)>;

// The in-game DLL and offline checks use the same discovery and shape checks.
const char* Discover(Group group, Sites& sites);
bool Register(Group group, const Sites& sites, const Callbacks& observers);
void Trace(const char* format, ...);
}
