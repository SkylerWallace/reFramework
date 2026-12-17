#pragma once
#include "Settings.h"
#include <windows.h>
#include <cstring>

namespace settings {
// One process-lifetime relay page per group of verified game calls.
inline unsigned char* AllocateRelay() {
    auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    unsigned char* page{};
    for (uintptr_t gap=0x10000; gap < 0x60000000 && gap < base && !page; gap+=0x10000)
        page = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(base-gap),
            4096, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE));
    return page;
}

struct CallSite {
    uintptr_t site;
    size_t size;
    unsigned char before[6]{}, after[6]{0xe8,0,0,0,0,0x90};
    DWORD protection{};
    bool Prepare(unsigned char* relay, uintptr_t callback) {
        const auto distance = reinterpret_cast<intptr_t>(relay) - static_cast<intptr_t>(site+5);
        if (distance < INT32_MIN || distance > INT32_MAX) return false;
        const auto delta = static_cast<int32_t>(distance);
        std::memcpy(before, reinterpret_cast<void*>(site), size);
        std::memcpy(after+1, &delta, sizeof delta);
        const unsigned char jump[] = {0xff,0x25,0,0,0,0};
        std::memcpy(relay, jump, sizeof jump);
        std::memcpy(relay+sizeof jump, &callback, sizeof callback);
        return true;
    }
    bool Open() {
        return VirtualProtect(reinterpret_cast<void*>(site),size,PAGE_EXECUTE_READWRITE,&protection) != 0;
    }
    void Close() {
        DWORD ignored;
        if (!VirtualProtect(reinterpret_cast<void*>(site),size,protection,&ignored))
            Trace("Native call protection restore failed");
    }
    void Publish() {
        std::memcpy(reinterpret_cast<void*>(site), after, size);
        FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),size);
    }
};
}
