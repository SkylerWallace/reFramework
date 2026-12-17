#include "MenuKeys.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "rebirth_addr.h"
#include <cstring>
#include <mutex>

namespace settings::mcm {
namespace {
namespace ue = rebirth_addr;
bool InSection(uintptr_t address, size_t bytes, const char* name) {
    const auto rva = ue::rva_of(address);
    if (!rva) return false;
    const auto base = address - rva;
    const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    auto section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::strncmp(reinterpret_cast<const char*>(section->Name), name, 8)) continue;
        return rva >= section->VirtualAddress &&
               rva - section->VirtualAddress + bytes <= section->Misc.VirtualSize;
    }
    return false;
}

// Only the class tables and shared slot are stable for the loaded image.
// Never retain the live Options handler, Back binding, or a widget pointer.
struct KeyLayout {
    uintptr_t image{}, equipment{}, options{};
    int slot = -1;
};
std::mutex layoutLock;
KeyLayout verified;

KeyBinding CheckKeys(uintptr_t table, bool preparing) {
    const auto key = ue::resolve("game.ui.EquipWindow.KeyDown");
    const auto handled = ue::resolve("ue.FReply.Handled");
    if (!key || !handled ||
        !ue::pattern_at(handled.address, "33 C0 C6 01 01 48 89 41 08 48 89 41 10 88 41 20"))
        return {};
    const auto rva = ue::rva_of(key.address);
    if (!rva) return {};
    const auto image = key.address - rva;
    KeyLayout layout;
    {
        std::lock_guard<std::mutex> lock(layoutLock);
        if (verified.image == image) layout = verified;
    }
    const bool discover = layout.slot < 0;
    if (discover) {
        layout.image = image;
        layout.equipment = ue::class_sites("EndEquipWindow").vtable;
        layout.options = ue::class_sites("EndNewOptionsMenu").vtable;
    }
    constexpr int limit = 160;
    if (preparing) table = layout.options;
    if (!InSection(layout.equipment, limit * sizeof(void*), ".rdata") ||
        !InSection(layout.options, limit * sizeof(void*), ".rdata") ||
        !InSection(table, limit * sizeof(void*), ".rdata")) return {};

    // Equipment can replace its handler after the first successful check.
    // The live Options table must still agree with the named reference.
    if (discover) {
        for (int i = 0; i < limit; ++i) {
            if (reinterpret_cast<uintptr_t*>(layout.equipment)[i] != key.address) continue;
            if (layout.slot >= 0) return {};
            layout.slot = i;
        }
        if (layout.slot < 0) return {};
    }
    const int slot = layout.slot;
    const auto handler = reinterpret_cast<uintptr_t*>(table)[slot];
    if (handler != reinterpret_cast<uintptr_t*>(layout.options)[slot] ||
        !InSection(handler, 512, ".text")) return {};

    // Validate FKeyEvent.Key, the comparison with the mapped Back FName,
    // and the repeat test together. The compiler changes register allocation.
    uintptr_t back = 0;
    for (unsigned i = 0; i + 37 <= 512; ++i) {
        const auto p = handler + i;
        if (*reinterpret_cast<const uint8_t*>(p) != 0x49 ||
            !ue::pattern_at(p, "49 8B 79 28 49 8B 41 18 48 8D 4F 08 48 85 FF 74 02 FF 01 "
                               "48 3B 05 ?? ?? ?? ?? 75 09 ?? ?? 01 45 38 ?? 0A 74 03")) continue;
        int32_t displacement;
        std::memcpy(&displacement, reinterpret_cast<const void*>(p + 22), 4);
        if (back) return {};
        back = p + 26 + displacement;
    }
    if (!InSection(back, 8, ".data")) return {};
    if (discover) {
        std::lock_guard<std::mutex> lock(layoutLock);
        verified = layout;
    }
    return {reinterpret_cast<void**>(table) + slot, reinterpret_cast<void*>(handler), back, handled.address};
}

uintptr_t Relative(uintptr_t next) {
    int32_t delta{};
    std::memcpy(&delta,reinterpret_cast<const void*>(next-4),4);
    return next+delta;
}

// Match the FKey call made by each registered EndSystemAPI wrapper.
// Its by-value parameter is a 24-byte copy with a shared details handle.
uintptr_t InputQuery(const ue::ClassSites& system,const char* name) {
    const auto method=ue::native(system,name);
    if (!method || !InSection(method.exec,0xd0,".text")) return 0;
    uintptr_t target{};
    for (auto p=method.exec;p<method.exec+0xc0;++p) {
        if (!ue::pattern_at(p,"48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B 5D ?? 88 07 48 85 DB")) continue;
        if (target) return 0;
        target=Relative(p+9);
    }
    return InSection(target,32,".text") ? target : 0;
}
}

PauseBinding FindPauseAction() {
    // The first predicate is Rebirth's mapped PauseMenu request. A separate
    // secondary request and the later pause/main-menu choice stay stock.
    const auto hit=ue::scan("E8 ?? ?? ?? ?? 84 C0 75 0C E8 ?? ?? ?? ?? 41 8A FC 84 C0 74 03 "
                            "40 B7 01 48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ??");
    if (!hit || !InSection(hit.address,0x110,".text")) return {};
    const auto site=hit.address;
    const auto action=Relative(site+5);
    if (!InSection(action,0x140,".text") ||
        !ue::pattern_at(action,"B8 48 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 8B 88 F0 02 00 00 83 79 08 00")) return {};
    const auto system=ue::class_sites("EndSystemAPI");
    if (!system) return {};
    const auto pressed=InputQuery(system,"IsInputKeyPressed");
    const auto down=InputQuery(system,"IsInputKeyDown");
    if (!pressed || !down || pressed==down) return {};
    // Both branches copy the same FKey. The ordinary branch must call
    // the registered pressed query, and the sibling map gate checks down.
    uintptr_t load{};
    for (auto p=action;p+54<=action+0x140;++p) {
        if (*reinterpret_cast<const uint8_t*>(p)!=0x48 || !ue::pattern_at(p,"48 8B 05 ?? ?? ?? ?? 48 89 44 24 20 48 8B 05 ?? ?? ?? ?? 48 89 44 24 28 "
        "48 8B 05 ?? ?? ?? ?? 48 89 44 24 30 48 85 C0 74 03 FF 40 08 48 8D 4C 24 20 E8 ?? ?? ?? ??") ||
            Relative(p+54)!=pressed) continue;
        if (load) return {};
        load=p;
    }
    if (!load) return {};
    const auto key=Relative(load+7);
    const auto gate=site+0xe0;
    if (!InSection(key,24,".data") || Relative(load+19)!=key+8 || Relative(load+31)!=key+16 ||
        !ue::pattern_at(gate,"48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 84 C0 0F 85") ||
        Relative(gate+7)!=key || Relative(gate+24)!=down) return {};
    return {site,action,key,down};
}

bool PrepareKeys() {
    return bool(CheckKeys(0, true));
}

KeyBinding FindKeys(uintptr_t table) {
    return table ? CheckKeys(table, false) : KeyBinding{};
}
}
