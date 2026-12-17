#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"
#include "rebirth_addr.h"

#include <cstring>

namespace settings {
namespace {
// Only read the x64 UE4.26 metadata layout when all references stay in the
// expected PE sections. These are descriptor fields, not game object offsets.
struct Span {
    uintptr_t first = 0;
    size_t size = 0;

    bool contains(uintptr_t p, size_t count) const {
        return first && p >= first && count <= size && p - first <= size - count;
    }
    bool named(uintptr_t p, const char* expected) const {
        const auto n = std::strlen(expected) + 1;
        return contains(p, n) && std::memcmp(reinterpret_cast<const void*>(p), expected, n) == 0;
    }
};

template<class T>
T Read(uintptr_t p) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(p), sizeof value);
    return value;
}

struct Sections {
    Span code, constants, data;

    explicit Sections(uintptr_t base) {
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const auto headers = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const auto& header = headers[i];
            const Span span{base + header.VirtualAddress, header.Misc.VirtualSize};
            const char* name = reinterpret_cast<const char*>(header.Name);
            if (!std::memcmp(name, ".text", 6)) code = span;
            if (!std::memcmp(name, ".rdata", 7)) constants = span;
            if (!std::memcmp(name, ".data", 6)) data = span;
        }
    }

    bool matches(const rebirth_addr::FunctionSite& fn, Event event, const char* indexName) const {
        const auto params = fn.params;
        const bool setup = event.args == Args::Row;
        const unsigned count = setup ? 2 : event.args == Args::Index ? 1 : 0;
        const unsigned size = setup ? 16 : count * 4;
        if (!data.contains(params, 72) || !data.contains(fn.cache_global, 8) ||
            !code.contains(Read<uintptr_t>(params), 1) || (fn.function_flags & 0x400) == 0 ||
            !constants.named(Read<uintptr_t>(params + 16), event.name) ||
            Read<uintptr_t>(params + 40) != size || Read<unsigned>(params + 56) != count)
            return false;

        const auto array = Read<uintptr_t>(params + 48);
        if (count && !constants.contains(array, count * 8)) return false;
        for (unsigned i = 0; i < count; ++i) {
            const auto field = Read<uintptr_t>(array + i * 8);
            const bool widget = setup && !i;
            // FPropertyParamsBaseWithOffset. Scalar inputs only. A float
            // occupying four bytes must never be accepted as an index.
            if (!constants.contains(field, 40) ||
                !constants.named(Read<uintptr_t>(field), widget ? "ItemWidget" : indexName) ||
                (Read<uint64_t>(field + 16) & 0x580) != 0x80 ||
                Read<unsigned>(field + 24) != (widget ? 0x12u : 3u) ||
                Read<unsigned>(field + 32) != 1 ||
                Read<unsigned>(field + 36) != i * 8) return false;
        }
        return true;
    }
};
}

const char* Discover(Group group, Sites& sites) {
    const auto cls = rebirth_addr::class_sites(group.owner);
    if (!cls) return cls.detail;
    if (!cls.class_global || !cls.natives_table || !cls.link_info)
        return "class metadata incomplete";
    const auto base = cls.class_global - rebirth_addr::rva_of(cls.class_global);
    const Sections image(base);
    if (!image.data.contains(cls.class_global, 8) || Read<uintptr_t>(cls.class_global))
        return "class already registered or class cache invalid";
    if (!image.constants.contains(cls.natives_table, 16ull * cls.natives_count) ||
        !image.constants.contains(cls.link_info, 16ull * cls.link_count))
        return "registration tables outside read-only data";

    auto pending = sites;
    for (auto i = group.begin; i < group.end; ++i) {
        const auto event = events[i];
        const auto native = rebirth_addr::native(cls, event.name);
        const auto fn = rebirth_addr::function(cls, event.name);
        if (!native) return native.detail;
        if (!fn) return fn.detail;
        if (!image.code.contains(native.exec, 1) ||
            !image.matches(fn, event, i < coreCount || (i >= editorBegin && i < titleSetup) || i == reserveMember || i == battleMember ? "CellIndex" : "ItemIndex"))
            return "native target or parameter mismatch";
        if (Read<uintptr_t>(fn.cache_global)) return "function already registered";
        unsigned matches = 0;
        for (unsigned k = 0; k < cls.natives_count; ++k) {
            if (image.constants.named(Read<uintptr_t>(cls.natives_table + 16ull*k), event.name))
                ++matches;
        }
        if (matches != 1) return "ambiguous registration";
        pending[i] = {reinterpret_cast<void**>(native.pair + 8),
                      reinterpret_cast<Callback>(native.exec), fn.cache_global};
    }
    sites = pending;
    return nullptr;
}
}
