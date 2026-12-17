#pragma once
#include <string>

namespace settings::mcm {
// Both peers must use the same IPC layout. Bump the suffix when event
// semantics or picker data change. Older peers cannot acknowledge this session.
inline std::wstring HostPrefix(unsigned long pid) {
    return L"Local\\reFramework-"+std::to_wstring(pid)+L"-v1";
}
}
