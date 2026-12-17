#include "NativeUI.h"
#include "../sdk/RetroFitsPair.h"
#include "SharedLists.h"
#include "ArchiveBindings.h"
#include "../sdk/NativeUI.h"
#include "Settings.h"
#include "MenuKeys.h"
#include <map>
#include <cwchar>

namespace settings::ui {
namespace {
bool fitsAttached{};
bool initialized{};
const RuiApi* equipment{};

struct Lease {
    Obj slot, list;
    ScrollRegion region;
};
std::map<uint64_t, Lease> leases;
uint64_t sequence{};

uint64_t Fit(Obj list, int count, int capacity, int side) {
    if (count < 0 || count > 65535 || capacity < 1 || capacity > 65535 ||
        (side != RF_SCROLL_LEFT && side != RF_SCROLL_RIGHT) || !IsA(list, "EndVirtualScrollBox")) return 0;
    auto slot = Property(list, "Slot");
    if (!slot) return 0;
    for (const auto& entry : leases) if (entry.second.list == list) return 0;
    if (leases.size() >= 128) return 0;
    auto& lease = leases[++sequence];
    lease.list = list;
    lease.slot = slot;
    if (!lease.region.Fit(list, count, capacity, static_cast<ScrollSide>(side))) {
        lease.region.Restore();
        leases.erase(sequence);
        return 0;
    }
    return sequence;
}

int Restore(uint64_t token) {
    auto it = leases.find(token);
    if (it == leases.end()) return 0;
    auto& region = it->second.region;
    bool ok = !region.list || (Property(region.list, "Slot") == it->second.slot && region.Restore());
    leases.erase(it);
    return ok;
}

int Ask(Obj owner, const wchar_t* prompt, const wchar_t* accept, RF_Answer done) {
    if (!IsA(owner, "UserWidget") || !prompt || !accept || !done ||
        wcsnlen_s(prompt, 1025) > 1024 || wcsnlen_s(accept, 41) > 40) return 0;
    return Question(owner, prompt, L"Cancel", accept, done);
}
}

bool RetroFitsOwnsRoom() { return fitsAttached && !fits::HostLayout(); }

void StartNativeUI() noexcept {
    if (initialized) return;
    try {
        if (rui_equipment_hooks_pending()) return;
        initialized = true;
        if (!mcm::PrepareKeys()) {
            Trace("UI equipment skipped: could not preserve Options input");
            return;
        }
        equipment = rui_connect(1, 2, "reframework.ui", "1");
        if (equipment && (equipment->major != 1 || equipment->minor < 2 ||
            equipment->size < sizeof(RuiApi))) equipment = nullptr;
        ConnectLists(equipment);
        Trace("UI equipment available=%d provider=%s retroFITS=%d", !!equipment,
              equipment ? equipment->version() : rui_last_error(), fitsAttached);
    } catch (...) { Trace("UI equipment unavailable"); }
}
}

#pragma comment(linker, "/export:RF_GetUI")
extern "C" const RF_UI* RF_GetUI(uint32_t version) {
    using namespace settings::ui;
    if (version != RF_UI_V1) return nullptr;
    static RF_UI api{RF_UI_V1, sizeof(RF_UI), nullptr, Find,
        [](Obj label, const wchar_t* value) -> int { return value && SetText(label, value); },
        [](Obj button, const wchar_t* value) -> int { return value && SetHelp(button, value); },
        Ask, Fit, Restore};
    api.equipment = equipment;
    return &api;
}

// Optional import from the retroFITS bridge. This only establishes
// ownership. Neither game calls nor DLL loads are safe during attach.
#pragma comment(linker, "/export:RF_RetroFITSAttached")
extern "C" void RF_RetroFITSAttached() {
    settings::ui::fitsAttached = true;
    // retroFITS may connect on its first game tick, before title setup.
    // Inspect the unmodified image now, without calling Unreal or installing UI.
    try {
        settings::mcm::PrepareKeys();
    } catch (...) { /* Title setup will retry verification. */ }
}

#pragma comment(linker, "/export:RF_ConnectRetroFITS")
extern "C" int RF_ConnectRetroFITS(const RF_FitsPair* pair) {
    if (settings::ui::initialized) return 0;
    if (!pair) {
        if (!settings::fits::pair) return 0;
        settings::fits::pair=nullptr;
        settings::ui::fitsAttached=false;
        return 1;
    }
    if (!settings::fits::Connect(pair)) return 0;
    RF_RetroFITSAttached();
    return 1;
}

#pragma comment(linker, "/export:RF_LayoutRetroFITSRoom")
extern "C" int RF_LayoutRetroFITSRoom(const RF_RoomRect* body, const RF_RoomRect* panel,
                                     float alignY, RF_RoomLayout* out) {
    if (!settings::fits::HostLayout() || !body || !panel || !out ||
        !settings::fits::RoomLayout(*body, *panel, alignY, *out)) return 0;
    settings::Trace("UI changing room: host layout for retroFITS");
    return 1;
}
