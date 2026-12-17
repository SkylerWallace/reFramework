#pragma once
#include "Controls.h"
#include <array>
#include <cstring>
#include <cwchar>

namespace settings::blueprint {
// Blueprint pins are FNames. Keep the portable manifest subset unambiguous.
inline bool ValidInputs(const std::vector<mcm::Field>& fields) {
    if (fields.empty()) return false;
    for (const auto& field : fields) {
        const auto& id=field.id;
        if (id.empty() || !_wcsicmp(id.c_str(),L"Applied") || !_wcsicmp(id.c_str(),L"None") ||
            (id.front()>=L'0' && id.front()<=L'9') ||
            id.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")!=std::wstring::npos)
            return false;
        for (const auto& other : fields)
            if (&field!=&other && !_wcsicmp(id.c_str(),other.id.c_str())) return false;
    }
    return true;
}

// Text slots are local to each snapshot. Transfer the value, never a draft
// index. Validate the complete page before replacing any live actor state.
inline bool UpdateLiveInputs(mcm::Mod& actor, const mcm::Mod& page) {
    const auto count=actor.manager.first;
    if (count!=page.manager.first || count>actor.fields.size() || count>page.fields.size()) return false;
    auto updated=actor.fields;
    for (size_t i=0;i<count;++i) {
        auto& field=updated[i];
        const auto& next=page.fields[i];
        if (field.id!=next.id || field.type!=next.type || field.apply!=next.apply ||
            field.presentation!=next.presentation || field.decimal!=next.decimal ||
            !next.Contains(next.active)) return false;
        if (field.presentation==mcm::Presentation::Text) {
            if (!field.Contains(field.initial) || !next.Contains(next.initial) ||
                field.choices[field.initial]!=next.choices[next.initial]) return false;
            if (field.apply==mcm::Apply::Live) {
                const int slot=field.Stage(next.choices[next.active]);
                if (slot<0) return false;
                field.active=slot;
            }
        } else {
            if (field.choices!=next.choices) return false;
            if (field.apply==mcm::Apply::Live) field.active=next.active;
        }
    }
    actor.fields.swap(updated);
    return true;
}

// Only scalar, by-value Kismet pins. The frame borrows immutable strings from
// the owning snapshot for the synchronous call. Never pass output strings.
struct SettingsFrame {
    struct String { const wchar_t* data; int32_t count,capacity; };
    static_assert(sizeof(String)==16);
    alignas(16) std::array<unsigned char,16*(mcm::maxSettings+1)> bytes{};
    static constexpr uint64_t parameter=0x80, output=0x100, result=0x400, reference=0x8000000;
    std::array<bool,mcm::maxSettings> seen{};
    size_t inputs{},end{},ack=bytes.size();

    bool Bind(const mcm::Mod& mod,const std::wstring& name,const char* kind,
              unsigned offset,unsigned size,uint64_t flags) {
        const auto direction=flags & (parameter|output|result|reference);
        if (size!=1 && size!=4 && size!=16) return false;
        const unsigned alignment=size==16 ? 8 : size;
        if (offset!=(end+alignment-1)/alignment*alignment || offset+size>bytes.size()) return false;
        end=offset+size;
        if (direction==(parameter|output)) {
            if (ack!=bytes.size() || _wcsicmp(name.c_str(),L"Applied") ||
                size!=1 || std::strcmp(kind,"BoolProperty")) return false;
            ack=offset;
            return true;
        }
        if (direction!=parameter || mod.manager.first>seen.size() || mod.manager.first>mod.fields.size()) return false;
        for (size_t i=0;i<mod.manager.first;++i) {
            const auto& field=mod.fields[i];
            if (_wcsicmp(field.id.c_str(),name.c_str())) continue;
            if (seen[i] || !field.Contains(field.active)) return false;
            const auto& value=field.choices[field.active];
            auto dest=bytes.data()+offset;
            switch (field.type) {
            case mcm::Control::Toggle:
                if (size!=1 || std::strcmp(kind,"BoolProperty")) return false;
                *dest=static_cast<unsigned char>(field.active);
                break;
            case mcm::Control::Slider: {
                if (field.decimal) {
                    if (size!=4 || std::strcmp(kind,"FloatProperty")) return false;
                    const float number=float(field.Numeric(field.active));
                    std::memcpy(dest,&number,sizeof number);
                    break;
                }
                if (size!=4 || std::strcmp(kind,"IntProperty")) return false;
                const int32_t number=_wtoi(value.c_str());
                std::memcpy(dest,&number,sizeof number);
                break;
            }
            case mcm::Control::Dropdown: {
                if (size!=16 || std::strcmp(kind,"StrProperty")) return false;
                const int32_t length=static_cast<int32_t>(value.size()+1);
                const String text{value.c_str(),length,length};
                std::memcpy(dest,&text,sizeof text);
                break;
            }
            }
            seen[i]=true;
            ++inputs;
            return true;
        }
        return false;
    }

    bool Complete(size_t count,size_t size) const { return inputs && inputs==count && end==size; }
    bool Accepted() const { return ack==bytes.size() || bytes[ack]==1; }
};
}
