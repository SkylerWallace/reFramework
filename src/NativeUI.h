#pragma once
#include "Widgets.h"

namespace settings::ui {
void StartNativeUI() noexcept;
void ChangingRoom(Obj menu, int index);
bool RetroFitsOwnsRoom();
void AutoScroll(Obj owner, size_t event) noexcept;
}
