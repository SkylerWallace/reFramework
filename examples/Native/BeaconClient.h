#pragma once
#include "../../sdk/reFramework.hpp"

// Keep this object alive until Stop. Call on the game thread outside
// DllMain. Replace these state assignments with your mod's own logic.
class BeaconClient {
    const RF_API* api{};
    uint64_t token{};
    static void OnChange(const wchar_t* key, const RF_Value* value, void* context) {
        auto& client = *static_cast<BeaconClient*>(context);
        if (!wcscmp(key, L"guide") && value->type == RF_BOOL)
            client.showGuide = value->number != 0;
    }
public:
    bool showGuide = true;
    int startupFov = 90;

    bool Start(HMODULE provider) {
        if (token) return true;
        api = rf::Connect(provider);
        if (!api) return false;
        showGuide = rf::Read<bool>(api, L"example.beacon", L"guide").value_or(true);
        startupFov = rf::Read<int>(api, L"example.beacon", L"fov").value_or(90);
        token = api->subscribe(L"example.beacon", OnChange, this);
        return token != 0;
    }
    void Stop() {
        if (token) api->unsubscribe(token);
        token = 0;
    }
};
