#pragma once
#include "Updates.h"
#include "HostProtocol.h"

namespace settings::mcm::updates {
// One publisher (the host), one optional request per process. Publish
// immutable details before the state. Never receive paths from the game.
struct Channel {
    volatile LONG state;
    DWORD managed;
    wchar_t version[24];
};
inline std::wstring ChannelName(DWORD pid) { return HostPrefix(pid) + L"-updates-v1"; }
}
