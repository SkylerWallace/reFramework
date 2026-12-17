#pragma once
#include <roapi.h>
#include <winrt/base.h>

namespace settings::mcm {
struct JsonApartment {
    HRESULT result = RoInitialize(RO_INIT_MULTITHREADED);
    JsonApartment() {
        if (result != RPC_E_CHANGED_MODE) winrt::check_hresult(result);
    }
    ~JsonApartment() {
        // In a standalone process the outermost apartment can disappear
        // between edits. Drop this module's cached factories before teardown.
        if (SUCCEEDED(result)) {
            winrt::clear_factory_cache();
            RoUninitialize();
        }
    }
};
}
