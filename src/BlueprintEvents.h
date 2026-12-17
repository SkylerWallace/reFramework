#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace settings::blueprint {
// This is a closed set of checked signatures. A manifest never supplies
// a free-form ProcessEvent target. Startup order belongs to the author.
enum class Event : unsigned {
    PostGameInstanceInit, PostInit, LoadData, BindEvents, Activate,
    Shutdown, IsDeactivated, OpenWidget, OnNewChar, Count
};
inline constexpr const char* names[]={
    "PostGameInstanceInit","PostInit","LoadData","BindEvents","Activate",
    "Shutdown","IsDeactivated","OpenWidget","OnNewChar"
};
static_assert(std::size(names)==static_cast<unsigned>(Event::Count));
using Events=std::vector<Event>;
inline bool Has(const Events& callbacks,Event event) {
    return std::find(callbacks.begin(),callbacks.end(),event)!=callbacks.end();
}
inline bool Add(Events& callbacks,const std::wstring& name) {
    for (unsigned i=0;i<std::size(names);++i) {
        std::string label=names[i];
        if (name!=std::wstring(label.begin(),label.end())) continue;
        auto event=static_cast<Event>(i);
        if (Has(callbacks,event)) return false;
        callbacks.push_back(event);
        return true;
    }
    return false;
}

template<class Call>
bool Initialize(const Events& callbacks,Call call) {
    bool disabled=false;
    if (Has(callbacks,Event::IsDeactivated) &&
        (!call(Event::IsDeactivated,&disabled) || disabled)) return false;
    for (auto event : callbacks)
        if (event<Event::Shutdown && !call(event,nullptr)) return false;
    return true;
}
}
