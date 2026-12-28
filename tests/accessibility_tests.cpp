#include "brow/accessibility.hpp"
#include <iostream>
using namespace brow;
int main(){
    App a("Accessible");
    a.state("on",true).setter("set","Set","on",{"boolean"},"enabled")
     .begin(WidgetKind::Scroll,"scroll","Scroll").checkbox("check","Checked","on","set");
    for(int i=0;i<20;++i)a.label("item."+std::to_string(i),"Item");
    a.end().begin_if(WidgetKind::Panel,"hidden","Hidden","on",false).label("hidden.label","Hidden child").end();a.seal();
    ScrollState scrolling;Rect viewport{0,0,500,220};auto l=layout_widgets(a.widgets(),a.kernel().state(),viewport,a.theme());scrolling.sync(l,a.widgets().size(),viewport);
    auto tree=accessibility_snapshot(a,scrolling,1,500,220);
    if(tree.nodes.size()!=24||tree.focus!=2||tree.nodes[1].parent!=1||!tree.nodes[1].checked||!tree.nodes[1].can_activate||!tree.nodes[1].focused)return 1;
    if(!tree.nodes[21].offscreen||tree.nodes[23].visible||!tree.nodes[23].offscreen)return 2;
    if(tree.nodes[1].bounds.h<=0)return 3;
    scrolling.ensure_visible(21);tree=accessibility_snapshot(a,scrolling,21,500,220);
    if(tree.nodes[21].offscreen||!tree.nodes[1].offscreen)return 4;
    std::cout<<"Accessibility tree, state and clipped bounds: PASS\n";return 0;
}
