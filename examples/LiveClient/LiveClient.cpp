#include "reFramework.hpp"

#ifndef RF_SAMPLE_LOG
#define RF_SAMPLE_LOG OutputDebugStringW
#endif

class LiveClient {
    void SetHints(bool enabled) {
        RF_SAMPLE_LOG(enabled ? L"Live Client: hints on\n" : L"Live Client: hints off\n");
    }
public:
    bool Start(rf::Mod& mod) {
        SetHints(mod.Get("hints", false));
        return mod.Watch<bool>("hints", [this](bool value) { SetHints(value); });
    }
    void Stop() noexcept {
        // The SDK has already released subscriptions. Undo mod-specific work here.
        RF_SAMPLE_LOG(L"Live Client: stopped\n");
    }
};

RF_PLUGIN("example.live", LiveClient)
