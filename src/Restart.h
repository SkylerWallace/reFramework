#pragma once
#include "Management.h"

namespace settings::mcm {
#ifdef RF_DLL_ONLY
bool WaitForPreviousGame() noexcept;
bool RestartAvailable() noexcept;
bool CloseForRestart(bool automatic) noexcept;
#else
inline bool CloseForRestart(bool) { return ScheduleExit(true); }
inline bool RestartAvailable() noexcept { return true; }
#endif
}
