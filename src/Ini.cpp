#include "Ini.h"
#include <algorithm>
#include <cwchar>
#include <stdexcept>

namespace settings::mcm {
namespace {
std::wstring Trim(const std::wstring& value) {
    const auto start = value.find_first_not_of(L" \t");
    if (start == std::wstring::npos) return {};
    return value.substr(start, value.find_last_not_of(L" \t") - start + 1);
}
}

Ini::Location Ini::Find(const Binding& b) const {
    Location result{};
    bool active = false;
    for (size_t pos = 0; pos < text.size();) {
        const size_t start = pos;
        auto end = text.find(L'\n', pos);
        pos = end == std::wstring::npos ? text.size() : end + 1;
        if (end == std::wstring::npos) end = pos;
        if (end > start && text[end - 1] == L'\r') --end;
        const auto line = text.substr(start, end - start);
        const auto clean = Trim(line);
        if (clean.empty() || clean[0] == L';' || clean[0] == L'#') continue;
        if (clean[0] == L'[') {
            const auto close = clean.find(L']');
            if (close == std::wstring::npos) throw std::runtime_error("invalid INI section");
            active = !_wcsicmp(Trim(clean.substr(1, close - 1)).c_str(), b.section.c_str());
            if (active) {
                if (result.section) throw std::runtime_error("duplicate INI section");
                result = {pos, 0, true, false};
            }
            continue;
        }
        if (!active) continue;
        const auto eq = line.find(L'=');
        if (eq == std::wstring::npos || _wcsicmp(Trim(line.substr(0, eq)).c_str(), b.key.c_str())) continue;
        if (result.found) throw std::runtime_error("duplicate INI key");
        const auto value = line.find_first_not_of(L" \t", eq + 1);
        if (value == std::wstring::npos) {
            result = {start + eq + 1, 0, true, true};
            continue;
        }
        const auto comment = line.find_first_of(L";#", value);
        result = {start + value, Trim(line.substr(value, comment - value)).size(), true, true};
    }
    return result;
}

int Ini::Read(Field& f) const {
    const auto location = Find(f.binding);
    if (!location.found) return f.initial;
    const auto value = text.substr(location.start, location.length);
    if (f.type == Control::Slider) {
        const int index=f.NumberIndex(value);
        if (index>=0) return index;
    } else if (f.type == Control::Toggle) {
        if (value == L"1" || !_wcsicmp(value.c_str(), L"true")) return 1;
        if (value == L"0" || !_wcsicmp(value.c_str(), L"false")) return 0;
    } else {
        if (f.presentation==Presentation::Text) {
            const int slot=f.Stage(value);
            if (slot>=0) return slot;
        }
        const auto match = std::find(f.choices.begin(), f.choices.end(), value);
        if (match != f.choices.end()) return static_cast<int>(match - f.choices.begin());
    }
    throw std::runtime_error("INI value outside choices");
}

void Ini::Set(const Field& f) {
    const auto at = Find(f.binding);
    auto value = f.choices[f.saved];
    if (f.type == Control::Toggle) {
        const bool numeric = at.found && at.length == 1;
        value = numeric ? (f.saved ? L"1" : L"0") : (f.saved ? L"true" : L"false");
    }
    if (at.found) {
        text.replace(at.start, at.length, value);
        return;
    }
    const std::wstring newline = text.find(L'\n') != std::wstring::npos &&
        text.find(L"\r\n") == std::wstring::npos ? L"\n" : L"\r\n";
    const auto pos = at.section ? at.start : text.size();
    std::wstring addition;
    if (pos && text[pos - 1] != L'\n') addition += newline;
    if (!at.section) addition += L"[" + f.binding.section + L"]" + newline;
    text.insert(pos, addition + f.binding.key + L"=" + value + newline);
}
}
