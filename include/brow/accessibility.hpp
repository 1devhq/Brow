#pragma once
#include "brow/scroll.hpp"
#include <string>
#include <vector>
namespace brow {
struct AccessibleNode {
    std::size_t id=0,parent=0; // 0 is root, widget IDs are stable declaration indexes + 1.
    WidgetKind kind=WidgetKind::Label;
    std::string name,value,description;
    Rect bounds{};
    int minimum=0,maximum=0,step=1;
    bool visible=false,offscreen=true,enabled=true,focusable=false,focused=false,checked=false,read_only=true;
    bool can_activate=false,can_set=false;
};
struct AccessibilitySnapshot {
    std::string title;
    std::vector<AccessibleNode> nodes;
    std::size_t focus=0;
    int width=0,height=0;
};
AccessibilitySnapshot accessibility_snapshot(const App&,const ScrollState&,std::size_t focus,int width,int height);
enum class AccessibleAction { Focus, Activate, SetValue, Increment, Decrement };
}
