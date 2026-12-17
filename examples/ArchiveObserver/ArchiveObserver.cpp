#include "../../sdk/Archives.h"
#include <atomic>

namespace {
std::atomic<unsigned> seen{}, mounted{}, phase{};
int Inspect(void*, const RF_Request*, RF_Choice*) { ++seen; return RF_OBSERVE; }
void Completed(void*, const RF_Request*, void*, int outcome, const wchar_t*) {
    if (outcome == RF_MOUNTED) ++mounted;
}
void Changed(void*, uint32_t value) { phase = value; }
}

extern "C" __declspec(dllexport) int RF_PreMount(const RF_Archives* host) {
    if (!host || host->abi != RF_ARCHIVES_V1 || host->size < sizeof(*host) ||
        host->phase() != RF_PRE_MOUNT) return 0;
    const RF_Handler observer{sizeof(RF_Handler), "example.archiveobserver", 100, 0,
        nullptr, Inspect, Completed, Changed};
    return host->add(&observer);
}

// Used by the lifecycle test, with no writes to the game or package.
extern "C" __declspec(dllexport) unsigned SampleCount(unsigned index) {
    if (index == 0) return seen.load();
    if (index == 1) return mounted.load();
    return phase.load();
}
