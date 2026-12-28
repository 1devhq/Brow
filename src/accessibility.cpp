#include "brow/accessibility.hpp"
#include "brow/protocol.hpp"
#include <map>
namespace brow {
AccessibilitySnapshot accessibility_snapshot(const App& app,const ScrollState& scroll,std::size_t focus,int width,int height){
    AccessibilitySnapshot tree;tree.title=app.title();tree.width=width;tree.height=height;
    std::map<std::string,std::size_t> ids;std::map<std::string,bool> enabled;
    const auto semantic=app.snapshot();for(const auto& a:semantic["actions"])enabled[a["id"].asString()]=a["enabled"].asBool();
    for(std::size_t i=0;i<app.widgets().size();++i){
        const auto& w=app.widgets()[i];AccessibleNode n;n.id=i+1;n.parent=w.parent.empty()?0:ids.at(w.parent);ids[w.id]=n.id;n.kind=w.kind;n.minimum=w.minimum;n.maximum=w.maximum;n.step=w.step;n.name=w.label.empty()?w.id:w.label;n.description=w.tooltip;
        n.visible=scroll.present(i);n.bounds=scroll.clipping(i);n.offscreen=!n.visible||n.bounds.w<=0||n.bounds.h<=0;
        n.focusable=is_interactive(w.kind);n.enabled=!n.focusable||enabled[w.action];n.focused=n.visible&&n.enabled&&n.focusable&&focus==i;
        n.can_activate=n.visible&&n.enabled&&n.focusable;n.can_set=n.can_activate&&w.kind!=WidgetKind::Button;n.read_only=!n.can_set;
        if(!w.state.empty()&&n.visible){
            auto it=app.kernel().state().find(w.state);if(it!=app.kernel().state().end()){const auto& v=it->second;n.value=v.isString()?v.asString():encode(v);n.checked=v.isBool()&&v.asBool();}
        }
        if(n.focused)tree.focus=n.id;
        tree.nodes.push_back(std::move(n));
    }
    return tree;
}
}
