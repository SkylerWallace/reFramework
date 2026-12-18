#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"
#include "Dispatcher.h"

#include <cassert>
#include <cstdio>
#include <new>

namespace settings {
void Trace(const char*, ...) { assert(false && "unexpected registration warning"); }
}

namespace {
using namespace settings;
void Original(void*, void*, void*) {}
int observations;
void Observer(void*, void*, void*) { ++observations; }
void OtherOwner(void*, void*, void*) { observations += 2; }

void CheckGroup(bool collision, bool incomplete) {
    using Table = std::array<void*, 2>;
    void* page = VirtualAlloc(nullptr, sizeof(Table), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(page);
    auto* table = new (page) Table{reinterpret_cast<void*>(Original),
                                   reinterpret_cast<void*>(collision ? OtherOwner : Original)};
    const auto initial = *table;
    DWORD ignored;
    assert(VirtualProtect(page, sizeof(Table), PAGE_READONLY, &ignored));
    Sites sites{};
    sites[1] = {&(*table)[0], Original};
    sites[2] = {incomplete ? nullptr : &(*table)[1], Original};
    Callbacks callbacks{};
    callbacks[1] = callbacks[2] = Observer;
    const bool success = Register({"test", 1, 3}, sites, callbacks);
    assert(success == (!collision && !incomplete));
    MEMORY_BASIC_INFORMATION info{};
    assert(VirtualQuery(page, &info, sizeof info) && info.Protect == PAGE_READONLY);
    if (success) {
        for (auto entry : *table) reinterpret_cast<Callback>(entry)(nullptr, nullptr, nullptr);
        assert(observations == 2);
    } else {
        assert(*table == initial);
    }
    assert(VirtualFree(page, 0, MEM_RELEASE));
}
}

int main() {
    settings::ui::DispatcherAddress address;
    struct Probe { uintptr_t address; bool valid; explicit operator bool() const { return valid; } };
    int attempts=0;
    auto check=[&](bool valid) {
        address.Check([&] { ++attempts; return Probe{42,valid}; }, [](Probe) {});
    };
    check(false);
    assert(!address.Get());
    check(true);
    check(false);
    assert(address.Get()==42 && attempts==2);
    CheckGroup(false, false);
    CheckGroup(true, false);
    CheckGroup(false, true);
    std::puts("Registration, conflict rollback, and page protection verified");
}
