#pragma once
#include <atomic>
#include <cstdint>

namespace settings::ui {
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
