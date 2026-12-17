#pragma once
#include <array>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <vector>

namespace settings::ui::reunion {
// Only the reviewed Get Lei'd layout. UE4.26 TSet stores a name, the
// reflected option struct, and two 32-bit hash links per occupied slot.
// Never resize a map or accept a partial match. Resolve all keys before
// making even a single value available to a caller.
constexpr size_t count=13;
using Slots=std::array<unsigned char*,count>;
inline bool Resolve(unsigned char* data, size_t bytes, size_t stride, size_t kind,
                    size_t toggle, const std::vector<uint64_t>& keys, Slots& slots) {
    if (!data || keys.size()!=count || stride<24 || stride>512 ||
        bytes!=stride*count || kind>=stride-16 || toggle>=stride-16 || kind==toggle) return false;
    Slots result{};
    for (size_t i=0;i<count;++i) {
        const auto row=data+i*stride;
        uint64_t name{};
        std::memcpy(&name,row,sizeof name);
        const auto it=std::find(keys.begin(),keys.end(),name);
        if (!name || it==keys.end() || result[it-keys.begin()]) return false;
        auto option=row+sizeof name;
        if (option[kind]!=0 || option[toggle]>1) return false;
        result[it-keys.begin()]=option+toggle;
    }
    slots=result;
    return true;
}
}
