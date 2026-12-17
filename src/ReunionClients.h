#pragma once
#include "BlueprintEvents.h"
#include <string>
#include <vector>

namespace settings::blueprint {
// Only audited classes enter this list. Runtime order is provider first,
// commands next, then clients in dependency order.
struct Client {
    std::wstring plugin, actor;
    bool needsGraph{};
    bool operator==(const Client& other) const {
        return plugin==other.plugin && actor==other.actor && needsGraph==other.needsGraph;
    }
};
using Clients=std::vector<Client>;
inline Clients PartyClients() {
    return {{L"FF7RModToolsAPI",L"BP_ModToolsAPISingleton"},
            {L"PartyModMenu",L"PartyModMenu_Singleton"}};
}

// All actors and the command extension must already be registered before
// the first callback. Finish a phase for everyone before advancing.
template<class Call>
bool ActivateClients(size_t count,Call call) {
    if (!count) return false;
    for (auto event : {Event::PostGameInstanceInit,Event::PostInit,Event::LoadData,
                       Event::BindEvents,Event::Activate})
        for (size_t i=0;i<count;++i) if (!call(i,event)) return false;
    return true;
}
}
