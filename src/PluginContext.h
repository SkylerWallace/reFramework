#pragma once
#include "Controls.h"

namespace settings::mcm {
// A provider can only register actions while its own start routine runs.
// The loader keeps DLLs resident, but never keeps actions after a stop or
// failed start. The UI binds the cleanup handler on the game thread.
using RemoveActions = void (*)(const std::wstring&) noexcept;
inline RemoveActions removeActions{};
inline thread_local const Mod* startingPlugin{};

class PluginContext {
    const Mod* previous;
    const Mod& mod;
    bool keep{};
public:
    explicit PluginContext(const Mod& current)
        : previous(startingPlugin), mod(current) { startingPlugin=&mod; }
    ~PluginContext() {
        startingPlugin=previous;
        if (!keep && removeActions) removeActions(mod.id);
    }
    void Commit() { keep=true; }
    PluginContext(const PluginContext&)=delete;
    PluginContext& operator=(const PluginContext&)=delete;
};
}
