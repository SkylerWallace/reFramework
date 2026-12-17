#pragma once
#include "Controls.h"

namespace settings::mcm {
// Preserve unrelated lines, comments, and line endings. Fail on ambiguous
// mappings instead of choosing the first matching key.
class Ini {
    std::wstring text;
    struct Location {
        size_t start{}, length{};
        bool section{}, found{};
    };
    Location Find(const Binding& binding) const;
public:
    explicit Ini(std::wstring contents) : text(std::move(contents)) {}
    int Read(Field& field) const;
    void Set(const Field& field);
    const std::wstring& Text() const { return text; }
};
}
