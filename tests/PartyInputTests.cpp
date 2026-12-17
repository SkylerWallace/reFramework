#include "../src/PartyInput.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using settings::blueprint::PartyInput;
using B=PartyInput::Buttons;
using A=PartyInput::Action;

int main() {
    assert(PartyInput::MatchesShortcut(A::CheckConfirm,false));
    assert(PartyInput::MatchesShortcut(A::CheckSquare,true));
    assert(!PartyInput::MatchesShortcut(A::CheckConfirm,true));
    assert(!PartyInput::MatchesShortcut(A::CheckSquare,false));
    assert(PartyInput::CanOpen(true,true,true,false,false));
    assert(!PartyInput::CanOpen(false,true,true,false,false));
    assert(!PartyInput::CanOpen(true,false,true,false,false));
    assert(!PartyInput::CanOpen(true,true,false,false,false));
    assert(!PartyInput::CanOpen(true,true,true,true,false));
    assert(!PartyInput::CanOpen(true,true,true,false,true));
    PartyInput input;
    auto sample=[&](B buttons,uint64_t now,A expected=A::None) {
        assert(input.Sample(buttons,now)==expected);
    };
    sample(B::Shoulder,0);
    sample(B::Confirm,10);
    sample(B::Neutral,20);
    sample(B::Confirm,30);
    sample(B::Neutral,40);
    sample(B::Neutral,220);
    // Reopen with exactly one action per released shortcut.
    for (uint64_t t : {300ull,1100ull}) {
        sample(B::Shoulder,t);
        sample(B::Confirm,t+50,A::CheckConfirm);
        sample(B::Confirm,t+80);
        sample(B::Shoulder,t+110);
        sample(B::Neutral,t+180);
        sample(B::Neutral,t+280);
        sample(B::Neutral,t+320,A::Open);
        sample(B::Neutral,t+450);
    }
    sample(B::Shoulder,2000);
    sample(B::Square,2050,A::CheckSquare);
    sample(B::OnlyX,2070);
    sample(B::Neutral,2100);
    sample(B::Neutral,2240,A::Open);
    sample(B::Shoulder,2300);
    sample(B::Confirm,2340,A::CheckConfirm);
    input.Reset(); // client handled it, ineligible, focus lost, or controller disconnected
    sample(B::Neutral,2450);
    sample(B::Neutral,2650);
    sample(B::Shoulder,2700);
    sample(B::Confirm,2750,A::CheckConfirm);
    sample(B::Neutral,2800);
    sample(B::Other,2850);
    sample(B::Neutral,3000);
    sample(B::Shoulder,3100);
    sample(B::Confirm,3150,A::CheckConfirm);
    sample(B::Neutral,5100);
    sample(B::Neutral,5500);
    sample(B::Shoulder,5600);
    sample(B::Confirm,5650,A::CheckConfirm);
    sample(B::OnlyA,5700);
    sample(B::Neutral,5740);
    sample(B::Neutral,5900,A::Open);
    sample(B::Shoulder,6000);
    sample(B::Square,6040,A::CheckSquare);
    sample(B::OnlyA,6080);
    sample(B::Neutral,6120);
    sample(B::Neutral,6300);
    std::puts("Party input tests passed");
}
