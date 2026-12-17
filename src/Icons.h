#pragma once
#include <string_view>

namespace settings::mcm {
// Visual slots from the verified native Options atlas. The widget layer
// checks the live layout and falls back to the observed stock gear.
inline int CategoryIcon(std::wstring_view name, int fallback) {
    static constexpr struct { std::wstring_view key; int slot; } icons[] = {
        {L"gameplay", 1}, {L"balance", 1}, {L"combat", 1}, {L"difficulty", 1},
        {L"cheats", 1}, {L"progression", 1}, {L"materia", 1}, {L"magic", 1},
        {L"abilities", 1}, {L"summons", 1},
        {L"travel", 2}, {L"exploration", 2}, {L"map", 2}, {L"world", 2},
        {L"mounts", 2}, {L"vehicles", 2},
        {L"fixes", 4}, {L"patch", 4}, {L"qol", 4}, {L"accessibility", 4},
        {L"ui", 5}, {L"hud", 5}, {L"menus", 5}, {L"inventory", 5},
        {L"quests", 5},
        {L"system", 6}, {L"tools", 6}, {L"framework", 6}, {L"utility", 6},
        {L"performance", 6}, {L"misc", 6},
        {L"camera", 7}, {L"photo", 7}, {L"cutscenes", 7}, {L"animation", 7},
        {L"video", 7},
        {L"audio", 8}, {L"music", 8}, {L"sound", 8},
        {L"voice", 9}, {L"dialogue", 9}, {L"localization", 9}, {L"subtitles", 9},
        {L"language", 9},
        {L"input", 10}, {L"controller", 10}, {L"controls", 10}, {L"minigames", 10},
        {L"keyboard", 11}, {L"mouse", 11},
        {L"save", 12}, {L"saves", 12},
        {L"appearance", 13}, {L"outfits", 13}, {L"costumes", 13}, {L"clothing", 13},
        {L"skins", 13}, {L"characters", 13}, {L"party", 13}, {L"models", 13},
        {L"hair", 13}, {L"cosmetics", 13}, {L"equipment", 13}, {L"weapons", 13},
        {L"accessories", 13}, {L"swaps", 13},
        {L"items", 15}, {L"crafting", 15}, {L"economy", 15}, {L"shops", 15},
        {L"graphics", 16}, {L"textures", 16}, {L"lighting", 16}, {L"visuals", 16},
        {L"effects", 16}, {L"reshade", 16}, {L"environment", 16},
    };
    for (const auto& icon : icons)
        if (icon.key == name) return icon.slot;
    return fallback;
}
}
