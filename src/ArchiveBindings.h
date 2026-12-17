#pragma once
#include "rebirth_addr.h"

namespace settings::archives {
// Same two call shapes checked by retroFITS' Steam binding catalog.
// Require unique image-wide matches and verify the loose call's callee
// independently. No executable version or image offset selects a site.
inline constexpr auto pluginShape = "48 8B 01 FF 50 48 49 8D 8D A8 00 00 00 48 8D 55 C8";
inline constexpr auto looseShape = "E8 ?? ?? ?? ?? 41 8D 4C 24 01 84 C0";
inline constexpr auto loaderShape =
    "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 F0 FE FF FF "
    "B8 10 02 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 00 02 00 00 "
    "48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 F8 00 00 00 44 8A B5 70 01 00 00";

struct Routes {
    rebirth_addr::Result plugin, loader, loose;
    explicit operator bool() const { return plugin && loader && loose; }
};

inline Routes ResolveRoutes() {
    const char* patterns[] = {pluginShape, loaderShape};
    rebirth_addr::Result hits[2]{};
    rebirth_addr::scan_batch(patterns, hits, 2);
    Routes routes{hits[0], hits[1], {}};
    const char* call = looseShape;
    if (routes.loader) rebirth_addr::scan_batch(&call, &routes.loose, 1, &routes.loader.address);
    return routes;
}
bool Install();
}
