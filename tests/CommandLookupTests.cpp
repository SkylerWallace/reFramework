#include "CommandLookup.h"
#include <array>
#include <cassert>
#include <cstdio>

namespace {
using Lookup=settings::blueprint::CommandLookup;
using Buffer=std::array<uint8_t,Lookup::scriptSize>;
constexpr uintptr_t legacy=0xABCDEF12, stock=0xFEDCBA98, getter=0xCABBA123;

void Put(Buffer& bytes,size_t at,uintptr_t ref) {
    std::memcpy(bytes.data()+at,&ref,sizeof ref);
}

// Synthetic property identities. No game objects or game code are needed.
Buffer Expression() {
    Buffer code{};
    code[0]=0x4c;
    code[1]=0x85;
    code[2]=5;
    code[5]=0x5f;
    Put(code,7,21);
    code[15]=0x68;
    Put(code,16,getter);
    Put(code,25,22);
    code[33]=0x16;
    code[34]=0x0f;
    Put(code,44,23);
    code[52]=0x2e;
    Put(code,53,legacy);
    Put(code,62,21);
    code[70]=0x0f;
    Put(code,80,24);
    code[88]=0x38;
    code[89]=0x47;
    Put(code,91,23);
    code[99]=0x4f;
    Put(code,101,24);
    code[109]=0x19;
    code.back()=0x53;
    return code;
}
}

int main() {
    Lookup lookup;
    auto code=Expression();
    const auto before=code;
    Lookup::Script current{1,code.data(),code.size()};
    assert(!lookup.Attach({},getter,legacy,stock));
    assert(!lookup.Attach({1,code.data(),1},getter,legacy,stock));
    assert(!lookup.Attach(current,getter,legacy,legacy));
    assert(!lookup.Attach(current,getter+1,legacy,stock));
    assert(!lookup.Attach(current,getter,legacy+1,stock));
    assert(code==before);

    for (auto index : {0,2,5,15,16,33,34,43,52,53,62,70,88,89,91,99,101,109,1415}) {
        auto broken=before;
        broken[index]^=0xff;
        code=broken;
        assert(!lookup.Attach(current,getter,legacy,stock) && code==broken);
    }
    code=before;
    Put(code,400,legacy);
    assert(!lookup.Attach(current,getter,legacy,stock));
    code=before;
    assert(lookup.Attach(current,getter,legacy,stock));
    Buffer expected=before;
    Put(expected,53,stock);
    assert(code==expected && lookup.Active());
    assert(!lookup.Attach(current,getter,legacy,stock));
    assert(lookup.Release(current,legacy) && code==before && !lookup.Active());
    assert(!lookup.Release(current,legacy));

    // Never restore through a stale function, a new buffer, or a new owner.
    assert(lookup.Attach(current,getter,legacy,stock));
    assert(!lookup.Release({2,code.data(),code.size()},legacy) && code==expected);
    code=before;
    assert(lookup.Attach(current,getter,legacy,stock));
    auto moved=code;
    assert(!lookup.Release({1,moved.data(),moved.size()},legacy) && moved==expected);
    code=before;
    assert(lookup.Attach(current,getter,legacy,stock));
    Put(code,53,777);
    const auto changed=code;
    assert(!lookup.Release(current,legacy) && code==changed);
    std::puts("Command menu lookup passed: class identity, decoded expression, ownership, and release");
}
