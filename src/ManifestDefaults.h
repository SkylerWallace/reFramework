#pragma once
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <stdexcept>
#include <string>

// Expand short schema 2 declarations in memory. The ordinary parser still
// validates every control, binding, file name, and apply policy.
namespace settings::mcm::manifest {
using namespace winrt::Windows::Data::Json;

inline void DefaultText(const JsonObject& object, const wchar_t* key, const std::wstring& text) {
    if (!object.HasKey(key)) object.SetNamedValue(key, JsonValue::CreateStringValue(text));
}

inline std::wstring Label(std::wstring id, size_t limit) {
    // The last component is usually the mod name in an author.mod ID.
    const auto dot = id.rfind(L'.');
    if (dot != id.npos && dot + 1 < id.size()) id.erase(0, dot + 1);
    std::wstring label;
    bool space = false, lower = false;
    for (auto c : id) {
        if (c == L'_' || c == L'-' || c == L' ') {
            space = true;
            continue;
        }
        bool upper = c >= L'A' && c <= L'Z';
        if (!label.empty() && (space || (lower && upper))) label += L' ';
        lower = c >= L'a' && c <= L'z';
        if (lower && (label.empty() || space)) c = static_cast<wchar_t>(c - L'a' + L'A');
        label += c;
        space = false;
    }
    if (label.size() > limit) {
        label.resize(limit - 3);
        if (label.back() >= 0xd800 && label.back() <= 0xdbff) label.pop_back();
        label += L"...";
    }
    return label;
}

inline void ControlDefaults(const JsonObject& item) {
    if (!item.HasKey(L"label"))
        DefaultText(item, L"label", Label(std::wstring(item.GetNamedString(L"id")), 32));
    if (!item.HasKey(L"help"))
        DefaultText(item, L"help", L"Configure " + std::wstring(item.GetNamedString(L"label")) + L".");
    if (!item.HasKey(L"type")) {
        auto kind = item.GetNamedValue(L"default").ValueType();
        bool range = item.HasKey(L"min") || item.HasKey(L"max") || item.HasKey(L"step");
        bool choices = item.HasKey(L"choices");
        if (kind == JsonValueType::Boolean && !range && !choices) DefaultText(item, L"type", L"toggle");
        else if (kind == JsonValueType::Number && range && !choices) DefaultText(item, L"type", L"slider");
        else if (kind == JsonValueType::String && !range &&
                 (choices || item.GetNamedString(L"control",L"")==L"text")) DefaultText(item, L"type", L"dropdown");
        else throw std::runtime_error("ambiguous control");
    }
    if (item.GetNamedString(L"type") == L"slider" && !item.HasKey(L"step"))
        item.SetNamedValue(L"step", JsonValue::CreateNumberValue(1));
}

inline void Bind(const JsonObject& item, const JsonObject& config) {
    if (item.HasKey(L"binding")) throw std::runtime_error("choose config or per-setting bindings");
    const auto file = config.GetNamedString(L"file");
    const auto ext = std::filesystem::path(std::wstring(file)).extension().wstring();
    const bool ini = !_wcsicmp(ext.c_str(), L".ini");
    if (!ini && _wcsicmp(ext.c_str(), L".json")) throw std::runtime_error("expected INI or JSON");
    JsonObject binding;
    DefaultText(binding, L"format", ini ? L"ini" : L"json");
    binding.SetNamedValue(L"file", config.GetNamedValue(L"file"));
    binding.SetNamedValue(L"key", item.GetNamedValue(item.HasKey(L"key") ? L"key" : L"id"));
    if (item.HasKey(L"section")) binding.SetNamedValue(L"section", item.GetNamedValue(L"section"));
    else if (config.HasKey(L"section")) binding.SetNamedValue(L"section", config.GetNamedValue(L"section"));
    item.SetNamedValue(L"binding", binding);
}

inline void Expand(const JsonObject& data, std::string* section = nullptr) {
    if (!data.HasKey(L"name"))
        DefaultText(data, L"name", Label(std::wstring(data.GetNamedString(L"id")), 28));
    if (!data.HasKey(L"description"))
        DefaultText(data, L"description", L"Settings for " + std::wstring(data.GetNamedString(L"name")) + L".");
    const bool shared = data.HasKey(L"config");
    JsonObject config{nullptr};
    if (shared) {
        config = data.GetNamedObject(L"config");
        for (const auto& entry : config)
            if (entry.Key() != L"file" && entry.Key() != L"section")
                throw std::runtime_error("unknown config property");
        if (!data.GetNamedArray(L"settings").Size()) throw std::runtime_error("config requires settings");
    }
    if (!data.HasKey(L"settings")) return;
    unsigned index=0;
    for (auto value : data.GetNamedArray(L"settings")) {
        if (section) *section="settings[" + std::to_string(index++) + "]";
        const auto item = value.GetObject();
        ControlDefaults(item);
        if (shared) Bind(item, config);
        else if (item.HasKey(L"section") || item.HasKey(L"key"))
            throw std::runtime_error("short bindings require config");
    }
}
}
