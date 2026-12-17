#pragma once
#include "RegisteredPages.h"
#include "NativeIcons.h"
#include <utility>

namespace settings::mcm::pages {
// A failed refresh leaves the last complete snapshot available. This also
// covers providers that keep emitting rows after the first rejected one.
struct TreePage {
    const RF_SettingsPageV2* api{};
    std::wstring path;
    Mod view;
    bool reset{};

    bool Load(const RF_SettingsPageV2* provider, const std::wstring& route) {
        TreePage next;
        next.api = provider;
        next.path = route;
        next.view.id = provider->base.id;
        const auto flags = provider->describe(route.c_str(), Emit, &next);
        constexpr int knownFlags = RF_TREE_OK | RF_TREE_RESET;
        if (!(flags & RF_TREE_OK) || (flags & ~knownFlags) || next.invalid || next.view.fields.empty())
            return false;
        next.reset = (flags & RF_TREE_RESET) != 0;
        *this = std::move(next);
        return true;
    }

private:
    static constexpr unsigned maxRows = 512;
    static constexpr unsigned maxChoices = 512;
    static constexpr unsigned maxLabel = 64;
    static constexpr unsigned maxHelp = 160;
    bool invalid{};

    static int Emit(void* context, const RF_TreeRow* row) noexcept {
        auto& page = *static_cast<TreePage*>(context);
        try {
            if (!page.invalid && row && page.Append(*row)) return 1;
        } catch (...) {
            // No C++ exception may cross the provider callback boundary.
        }
        page.invalid = true;
        return 0;
    }

    bool Append(const RF_TreeRow& row) {
        if (view.fields.size() >= maxRows || !Identifier(row.id, 64) ||
            !Text(row.label, maxLabel) || !Text(row.help, maxHelp)) return false;
        for (const auto& existing : view.fields)
            if (!_wcsicmp(existing.id.c_str(), row.id)) return false;

        Field field;
        field.id = row.id;
        field.label = row.label;
        field.help = row.help;
        field.type = Control::Dropdown;
        if (row.kind == RF_NODE_LINK) {
            if (row.count || row.choices || row.initial || row.saved || row.active) return false;
            field.action = true;
            field.choices = {L"Open..."};
        } else if (!CopyChoices(row, field)) {
            return false;
        }
        if (api->base.size==sizeof(RF_StyledSettingsPage)) {
            const auto styled=reinterpret_cast<const RF_StyledSettingsPage*>(api);
            RF_RowStyle style{};
            if (!styled->style) return false;
            styled->style(path.c_str(),row.id,&style);
            if (style.flags & ~(RF_ROW_LIVE | RF_ROW_DIVIDER_BEFORE | RF_ROW_SWITCH)) return false;
            if (style.flags & RF_ROW_SWITCH) {
                if (row.kind!=RF_NODE_CHECK) return false;
                field.presentation=Presentation::Switch;
            }
            field.dividerBefore=(style.flags & RF_ROW_DIVIDER_BEFORE)!=0;
            if (style.flags & RF_ROW_LIVE) {
                if (field.action || row.saved!=row.active) return false;
                field.apply=Apply::Live;
            }
            if (style.icon) {
                if (!Text(style.icon,96) || !NativeIconPath(style.icon)) return false;
                field.labelIcon=style.icon;
            }
        }
        view.fields.push_back(std::move(field));
        return true;
    }

    bool CopyChoices(const RF_TreeRow& row, Field& field) const {
        if (!row.choices || row.count < 2 || row.count > maxChoices ||
            row.initial >= row.count || row.saved >= row.count || row.active >= row.count)
            return false;
        if (!api->pending && row.saved != row.active) return false;
        switch (row.kind) {
        case RF_NODE_CHECK:
            if (row.count != 2) return false;
            field.type = Control::Toggle;
            field.presentation = Presentation::Checkbox;
            break;
        case RF_NODE_SLIDER:
            field.type = Control::Slider;
            break;
        case RF_NODE_ICON_SEARCH: {
            auto icons=reinterpret_cast<const RF_IconSearchRow&>(row).icons;
            if (!icons) return false;
            for (unsigned i=0;i<row.count;++i) {
                if (icons[i] && (!Text(icons[i],96) || !NativeIconPath(icons[i]))) return false;
                field.choiceIcons.emplace_back(icons[i] ? icons[i] : L"");
            }
            [[fallthrough]];
        }
        case RF_NODE_SEARCH:
            field.presentation = Presentation::Search;
            break;
        case RF_NODE_CHOICE:
            break;
        default:
            return false;
        }
        field.choices.reserve(row.count);
        for (unsigned i = 0; i < row.count; ++i) {
            if (!Text(row.choices[i], maxLabel)) return false;
            field.choices.emplace_back(row.choices[i]);
        }
        field.initial = int(row.initial);
        field.saved = int(row.saved);
        field.active = int(row.active);
        field.apply = api->pending ? Apply::Restart : Apply::Live;
        return true;
    }
};
}
