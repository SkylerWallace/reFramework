#pragma once
#include "Controls.h"
#include <algorithm>
#include <cwctype>
#include <map>

namespace settings::mcm::labels {
inline std::wstring Fit(std::wstring text) {
    if (text.size() <= 28) return text;
    text.resize(25);
    if (text.back() >= 0xd800 && text.back() <= 0xdbff) text.pop_back();
    return text + L"...";
}

// Split English filename boundaries while keeping initials, Roman numerals,
// punctuation, and non-Latin characters intact.
inline std::wstring FullWords(std::wstring stem, bool archive) {
    const auto upper = [](wchar_t c) { return c >= L'A' && c <= L'Z'; };
    const auto lower = [](wchar_t c) { return c >= L'a' && c <= L'z'; };
    if (archive && stem.size() > 2 && !_wcsicmp(stem.c_str() + stem.size() - 2, L"_P")) {
        stem.resize(stem.size() - 2);
        // Common sortable PAK prefixes, e.g. z300_Yuffie and ZCloud.
        if (stem.front() == L'z' || stem.front() == L'Z') {
            const auto end = stem.find_first_not_of(L"0123456789", 1);
            if (end != stem.npos && end > 1 && stem[end] == L'_' && end + 1 < stem.size())
                stem.erase(0, end + 1);
            else if (stem.size() > 2 && upper(stem[1]) && lower(stem[2]))
                stem.erase(0, 1);
        }
    }
    std::wstring out;
    bool space = false;
    for (size_t i = 0; i < stem.size(); ++i) {
        const auto c = stem[i];
        if (c == L'_' || c == L' ') { space = true; continue; }
        if (i && upper(c) && (lower(stem[i-1]) ||
            (upper(stem[i-1]) && i+1 < stem.size() && lower(stem[i+1])))) space = true;
        if (space && !out.empty()) out += L' ';
        out += c;
        space = false;
    }
    return out.empty() ? stem : out;
}

inline std::wstring Words(std::wstring stem, bool archive) {
    return Fit(FullWords(std::move(stem),archive));
}

// Never scroll an unrelated filename in place of an author's chosen label.
inline std::wstring Expanded(const Mod& mod) {
    const auto& idle=mod.DisplayName();
    if (idle.size()<3 || idle.compare(idle.size()-3,3,L"...")!=0) return {};
    for (const auto& full : {FullWords(mod.fileStem,true), FullWords(mod.fileStem,false), mod.fileStem})
        if (full!=idle && Fit(full)==idle) return full;
    return {};
}

inline std::wstring Fold(std::wstring text) {
    for (auto& c : text) c = wchar_t(std::towlower(c));
    return text;
}

inline bool UsefulTitle(const std::wstring& title) {
    if (title.empty() || title.size() > 28 || title.find_first_of(L"<>$") != title.npos) return false;
    const auto key = Fold(title);
    if (key == L"main" || key == L"main file" || key == L"optional" || key == L"update" ||
        key == L"relink settings" || key == L"reframework settings" || key == L"load order" || key == L"compatibility" ||
        key == L"search & filter" || key == L"all mods") return false;
    for (const std::wstring prefix : {L"version", L"dresscode", L"dress code", L"v", L""}) {
        if (key.compare(0, prefix.size(), prefix) == 0 &&
            key.find_first_not_of(L" v0123456789.-_()", prefix.size()) == key.npos) return false;
    }
    return true;
}

// A single receipt can cover several mods. Fall back to each filename
// when an inferred title collides, then to the original if spacing collides.
inline void Distinguish(Registry& mods) {
    for (bool useStem : {true, false}) {
        std::map<std::wstring, unsigned> counts;
        for (const auto& mod : mods) ++counts[Fold(mod.DisplayName())];
        bool collision = false;
        for (auto& mod : mods) {
            if (mod.menuName.empty() || counts[Fold(mod.menuName)] == 1) continue;
            collision = true;
            mod.menuName = useStem ? Words(mod.fileStem, mod.id.compare(0, 8, L"@plugin/") != 0) : L"";
        }
        if (!collision) break;
    }
}
}
