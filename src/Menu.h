#pragma once
#include "Settings.h"
#include <string_view>

namespace settings::mcm {
// Corresponds to the first six verified registration sites in Settings.h.
enum Kind : size_t { SetupCategory, SelectCategory, PressCategory, SetupOption, SelectOption, PressOption,
                     SetupChoice = editorBegin, SelectChoice, PressChoice, SetupGauge };
void EnableEditor(bool available);

enum class Origin { Unknown, Title, System };

// Recognize the traced stock, Reunion, and generic GameInstance title owners.
// The observer still validates the callback, frame, owner, and live list bindings.
inline Origin OptionsOrigin(std::string_view outer) {
    if (outer=="MenuRenderingWorld") return Origin::System;
    for (std::string_view prefix : {"GameInstance_", "EndGameInstance_", "BP_EndGameInstance_C_"}) {
        if (outer.substr(0,prefix.size())!=prefix) continue;
        const auto number=outer.substr(prefix.size());
        if (!number.empty() && number.size()<=10 &&
            number.find_first_not_of("0123456789")==number.npos) return Origin::Title;
    }
    return Origin::Unknown;
}

struct Event {
    size_t kind{};
    uintptr_t owner{}, cell{}, categories{}, options{};
    int index{-1}, left{-1}, right{-1};
    Origin origin{};
};

enum class Action { Stock, Style, Consume, Open, Back };

struct View {
    int stock{};
    bool open{};

    int total{};
    int Count() const { return open ? (total ? total : 1) : stock + 1; }
    int Focus() const { return open ? 0 : stock; }

    Action Route(size_t kind, int index) const {
        if (!stock || kind > PressCategory) return Action::Stock;
        if (!open && index != Focus()) return Action::Stock;
        if (open && (index < 0 || index >= Count())) return Action::Consume;
        if (kind == SetupCategory) return Action::Style;
        if (kind == PressCategory) return open ? Action::Back : Action::Open;
        return Action::Consume;
    }
};

// Both native Options routes must finish populating both lists first.
inline bool CanAttach(const Event& e) {
    return e.origin != Origin::Unknown && e.kind == SelectCategory && e.index == 0 && e.owner &&
           e.categories && e.options && e.categories != e.options &&
           e.left > 1 && e.left <= 128 && e.right > 0;
}

Action Before(const Event& event);
void AfterStock(const Event& event);
void Style(const Event& event);
}
