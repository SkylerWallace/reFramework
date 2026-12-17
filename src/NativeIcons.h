#pragma once
#include <algorithm>
#include <iterator>
#include <string_view>

namespace settings::mcm {
struct NativeIcon {
    std::wstring_view key;
    const wchar_t* object;
};

// Sorted, closed set. Never pass manifest text to the engine loader.
inline constexpr NativeIcon nativeIcons[] = {
#include "NativeIcons.inc"
};

inline const wchar_t* NativeIconPath(std::wstring_view key) {
    if (key.substr(0,7) != L"native:") return nullptr;
    const auto end = std::end(nativeIcons);
    const auto it = std::lower_bound(std::begin(nativeIcons),end,key,
        [](const NativeIcon& icon, std::wstring_view value) { return icon.key < value; });
    return it != end && it->key == key ? it->object : nullptr;
}
}
