#pragma once
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <stdexcept>

namespace settings::mcm::author {
using namespace winrt::Windows::Data::Json;

// The installed reader tolerates extensions. Catch misspellings more
// strictly in the author tool, before shorthand expansion adds properties.
inline void Keys(const JsonObject& object, std::initializer_list<std::wstring_view> allowed) {
    for (const auto& entry : object) {
        if (std::find(allowed.begin(),allowed.end(),std::wstring_view(entry.Key()))==allowed.end())
            throw std::runtime_error("unknown property " + winrt::to_string(entry.Key()));
    }
}

inline void CheckKeys(const JsonObject& data, bool legacy, std::string& section) {
    Keys(data,{L"schema",L"id",L"name",L"description",L"version",L"author",L"icon",L"banner",
               L"management",L"config",L"settings",L"capabilities"});
    if (legacy && (data.HasKey(L"management") || data.HasKey(L"config") || data.HasKey(L"capabilities")))
        throw std::runtime_error("use reFramework.json for schema 2 features");
    if (data.HasKey(L"management")) {
        section="management";
        auto setup=data.GetNamedObject(L"management");
        Keys(setup,{L"type",L"order",L"requires",L"versions",L"conflicts",L"contributions",L"patches",
                    L"variants",L"preserveName",L"phase",L"adapter",L"binary",L"autoStart",L"hot",L"actor",L"provider",
                    L"followWorld",L"settingsFunction",L"callbacks"});
        if (setup.GetNamedString(L"type")!=L"blueprint")
            for (auto key : {L"actor",L"provider",L"followWorld",L"settingsFunction",L"callbacks"})
                if (setup.HasKey(key)) throw std::runtime_error("Blueprint property on another package type");
        if (setup.HasKey(L"contributions"))
            for (auto entry : setup.GetNamedArray(L"contributions"))
                Keys(entry.GetObject(),{L"id",L"kind",L"reference",L"label"});
        if (setup.HasKey(L"patches"))
            for (auto entry : setup.GetNamedArray(L"patches"))
                Keys(entry.GetObject(),{L"id",L"path",L"requires",L"versions",L"supersedes"});
    }
    if (data.HasKey(L"settings")) {
        unsigned index=0;
        for (auto value : data.GetNamedArray(L"settings")) {
            section="settings[" + std::to_string(index++) + "]";
            auto item=value.GetObject();
            Keys(item,{L"id",L"type",L"default",L"label",L"help",L"apply",L"min",L"max",L"step",
                       L"choices",L"binding",L"section",L"key",L"control",L"group",L"page",L"visibleWhen",L"preview"});
            if (legacy && (item.HasKey(L"binding") || item.HasKey(L"apply") || item.HasKey(L"section") || item.HasKey(L"key")))
                throw std::runtime_error("use reFramework.json for setting bindings and apply policies");
            if (item.HasKey(L"binding"))
                Keys(item.GetNamedObject(L"binding"),{L"format",L"file",L"section",L"key"});
            if (item.HasKey(L"type")) {
                const auto type=item.GetNamedString(L"type");
                if ((type!=L"dropdown" && item.HasKey(L"choices")) ||
                    (type!=L"slider" && (item.HasKey(L"min") || item.HasKey(L"max") || item.HasKey(L"step"))))
                    throw std::runtime_error("control options disagree with type");
            }
        }
    }
    section="manifest";
}
}
