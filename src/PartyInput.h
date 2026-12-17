#pragma once
#include <cstdint>

namespace settings::blueprint {

// One focused controller at a time. A new connection or focus change
// requires a neutral sample. Let the client process its own shortcut
// before attempting recovery, and never forward a held A to the menu.
class PartyInput {
public:
    enum class Buttons { Neutral, Shoulder, Confirm, Square, OnlyA, OnlyX, Other };
    enum class Action { None, CheckConfirm, CheckSquare, Open };
    static bool MatchesShortcut(Action action,bool square) {
        return action==(square ? Action::CheckSquare : Action::CheckConfirm);
    }
    static bool CanOpen(bool checked,bool field,bool closed,bool during,bool battle) {
        return checked && field && closed && !during && !battle;
    }

    void Reset() { *this={}; }

    Action Sample(Buttons buttons, uint64_t now) {
        if (state==State::Blocked) {
            if (buttons==Buttons::Neutral) state=State::Ready;
            return Action::None;
        }
        if (state==State::Ready) {
            if (buttons==Buttons::Shoulder) state=State::Armed;
            else if (buttons!=Buttons::Neutral) Reset();
        } else if (state==State::Armed) {
            if (buttons==Buttons::Confirm || buttons==Buttons::Square) {
                started=now;
                chord=buttons;
                state=State::Held;
                return buttons==Buttons::Confirm ? Action::CheckConfirm : Action::CheckSquare;
            }
            if (buttons!=Buttons::Shoulder) state=buttons==Buttons::Neutral ? State::Ready : State::Blocked;
        } else if (state==State::Held) {
            if (now-started>1500) Reset();
            else if (buttons==Buttons::Neutral) {
                released=now;
                state=State::Waiting;
            } else if (buttons!=chord && buttons!=Buttons::Shoulder &&
                       buttons!=(chord==Buttons::Confirm ? Buttons::OnlyA : Buttons::OnlyX)) Reset();
        } else if (state==State::Waiting) {
            if (buttons!=Buttons::Neutral || now-released>500) Reset();
            else if (now-released>=120) {
                state=State::Ready;
                return Action::Open;
            }
        }
        return Action::None;
    }

private:
    enum class State { Blocked, Ready, Armed, Held, Waiting };
    State state=State::Blocked;
    Buttons chord{};
    uint64_t started{}, released{};
};
}
