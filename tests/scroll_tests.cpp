#include "brow/scroll.hpp"
#include <iostream>
using namespace brow;
int main(){
    App a("Nested scrolling");
    a.begin(WidgetKind::Scroll,"outer","Outer").label("top","Top")
      .begin(WidgetKind::Scroll,"inner","Inner");
    for(int i=0;i<12;++i)a.label("inner."+std::to_string(i),"Item");
    a.end();
    for(int i=0;i<12;++i)a.label("outer."+std::to_string(i),"Item");
    a.end().label("footer","Footer");
    LayoutStyle o;o.viewport_height=240;a.layout("outer",o);
    LayoutStyle in;in.viewport_height=110;a.layout("inner",in);a.seal();
    Rect root{0,0,600,250};auto l=layout_widgets(a.widgets(),a.kernel().state(),root,a.theme());
    ScrollState s;s.sync(l,a.widgets().size(),root);
    if(l.scroll_regions.size()!=2||l.height>450||s.maximum(2)<=0||s.maximum(0)<=0)return 1;
    const auto inner=s.view(2),outer=s.view(0);
    s.wheel(inner.x+10,inner.y+10,60);s.animate(1,0,true);
    if(s.position(2)!=60||s.position(0)!=0||s.root_offset()!=0)return 2;
    if(s.clipping(3).h!=0||s.rect(3).y>=inner.y)return 3;
    s.wheel(inner.x+10,inner.y+10,10000);s.animate(1,0,true);
    if(s.position(2)!=s.maximum(2)||s.position(0)!=s.maximum(0)||s.root_offset()!=s.root_maximum())return 4;
    s.ensure_visible(4);auto clip=s.clipping(4);if(clip.h<=0||clip.w<=0)return 5;
    s.wheel(outer.x+10,outer.y+10,-10000);s.animate(1,0,true);
    s.sync(l,a.widgets().size(),root);if(s.position(2)>s.maximum(2))return 6;
    std::cout<<"Nested scroll and clipping: PASS\n";return 0;
}
