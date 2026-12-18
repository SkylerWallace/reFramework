#pragma once
#include <windows.h>
#include <d3dcompiler.h>

namespace settings::compiler {
using Disassemble = decltype(&D3DDisassemble);
struct Status { const wchar_t* value; const wchar_t* help; };
void Start(bool safe) noexcept;
Status Current() noexcept;
Disassemble Next() noexcept;
}
