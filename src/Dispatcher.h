#pragma once
#include "rebirth_addr.h"
#include <atomic>
#include <cstdint>

namespace settings::ui {
// We call ProcessEvent through the original game entry, including any
// existing detour. Never use this permission to install a hook.
inline rebirth_addr::Result ResolveDispatcher() {
    return rebirth_addr::resolve("ue.UObject.ProcessEvent", true);
}

// Only publish a verified address. A failed early probe can be retried
// at UI initialization without scanning on every widget operation.
class DispatcherAddress {
    std::atomic<uintptr_t> address{};
public:
    uintptr_t Get() const noexcept { return address.load(); }
    template<class Resolve, class Report>
    void Check(Resolve resolve, Report report) {
        if (Get()) return;
        const auto result = resolve();
        if (result) {
            uintptr_t empty{};
            address.compare_exchange_strong(empty,result.address);
        }
        report(result);
    }
};
}
