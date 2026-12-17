#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"

namespace settings {
// Only swap named registration data before the engine copies it. No edits
// to game instructions, UObject instances, or the executable on disk.
bool Register(Group group, const Sites& sites, const Callbacks& observers) {
    std::array<DWORD, std::size(events)> protection{};
    size_t prepared = group.begin;
    for (; prepared < group.end; ++prepared) {
        const auto slot = sites[prepared].registration;
        if (!slot || !sites[prepared].original || !observers[prepared] ||
            !VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection[prepared])) break;
    }
    auto done = group.begin;
    if (prepared == group.end) {
        for (; done < group.end; ++done) {
            const auto& site = sites[done];
            auto expected = reinterpret_cast<void*>(site.original);
            if (InterlockedCompareExchangePointer(site.registration,
                    reinterpret_cast<void*>(observers[done]), expected) != expected) break;
        }
    }
    const bool success = done == group.end;
    if (!success) {
        while (done > group.begin) {
            --done;
            InterlockedCompareExchangePointer(sites[done].registration,
                reinterpret_cast<void*>(sites[done].original), reinterpret_cast<void*>(observers[done]));
        }
    }
    // Slots can share a page. Unwind protection changes in reverse order.
    while (prepared > group.begin) {
        --prepared;
        DWORD ignored;
        if (!VirtualProtect(sites[prepared].registration, sizeof(void*), protection[prepared], &ignored))
            Trace("warning: failed to restore registration protection (%lu)", GetLastError());
    }
    return success;
}
}
