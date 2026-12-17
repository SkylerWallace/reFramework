#include "../sdk/RetroFitsPair.h"
#include "RegisteredPagesTests.h"
#include <cassert>
#include <cstdio>
using namespace settings;
using namespace settings::mcm;

namespace settings::mcm {
void Publish(Mod& mod,const Mod& next) noexcept {
    for (size_t i=0;i<mod.fields.size();++i)
        mod.fields[i].active=mod.fields[i].saved=next.fields[i].saved;
}
}
int main() {
    native_test::Check();
    RF_FitsPair pair{sizeof(RF_FitsPair),RF_FitsPairVersion,
        [](void*,void* r,const void*,const void*){return r;}};
    auto bad=pair;
    bad.version--;
    assert(!fits::Connect(&bad));
    bad=pair;
    bad.size++;
    assert(!fits::Connect(&bad));
    bad=pair;
    bad.key=nullptr;
    assert(!fits::Connect(&bad) && !fits::HostLayout());
    assert(fits::Connect(&pair) && fits::HostLayout() && !fits::Connect(&pair));
    RF_RoomLayout room{};
    assert(fits::RoomLayout({5,10,414,180},{20,30,450,232},0.5f,room));
    assert(room.viewport.width==400 && room.viewport.height==340 && room.bar.x==412);
    assert(room.footer.y==356 && room.backdrop.y==120 && room.backdrop.height==432);
    assert(!fits::RoomLayout({5,10,0,180},{20,30,450,232},0.5f,room));
    assert(!fits::RoomLayout({5,10,414,180},{20,30,450,232},1.1f,room));
    puts("Registered settings pages and paired equipment layout passed");
}
