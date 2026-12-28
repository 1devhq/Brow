#include "brow/app.hpp"
#include "brow/animation.hpp"
#include <cmath>
#include <iostream>
#include <limits>
using namespace brow;
int main(){
    int failures=0;
    auto check=[&](bool ok,const char* label){if(!ok){std::cerr<<label<<'\n';++failures;}};
    auto close=[](float a,float b){return std::abs(a-b)<0.01f;};
    App app("Layout");
    app.begin(WidgetKind::Row,"row").label("a","A").label("b","B").end()
       .begin(WidgetKind::Grid,"grid","",3).label("c","C").label("d","D").label("e","E").end();
    LayoutStyle a;a.weight=1;a.min_width=30;a.max_width=100;app.layout("a",a);
    LayoutStyle b;b.weight=3;app.layout("b",b);
    LayoutStyle grid;grid.responsive_cell=150;grid.gap=10;app.layout("grid",grid);
    app.seal();
    auto layout=[&](float w){return layout_widgets(app.widgets(),app.kernel().state(),{0,0,w,500},app.theme());};
    auto wide=layout(600),narrow=layout(280),tiny=layout(1);
    auto rect=[](const WidgetLayout& l,std::size_t i){for(auto p:l.placements)if(p.widget==i)return p.rect;return Rect{};};
    check(close(rect(wide,1).w,100)&&close(rect(wide,2).w,492),"width cap redistributes");
    check(rect(wide,4).y==rect(wide,6).y&&rect(narrow,4).y<rect(narrow,5).y,"responsive grid reflow");
    check(narrow.height>wide.height,"nested height follows width");
    for(auto p:tiny.placements)check(p.rect.x>=0&&p.rect.x+p.rect.w<=1.001f&&p.rect.w>=0,"tiny bounds");
    App responsive("Responsive");responsive.begin(WidgetKind::Row,"toolbar").label("short","A").label("tall","B").label("last","C").end();
    LayoutStyle row;row.responsive_cell=100;responsive.layout("toolbar",row);
    LayoutStyle shortStyle;shortStyle.cross_align=Align::Center;responsive.layout("short",shortStyle);
    LayoutStyle tall;tall.min_height=80;responsive.layout("tall",tall);
    responsive.seal();
    auto wr=layout_widgets(responsive.widgets(),responsive.kernel().state(),{0,0,400,400},responsive.theme());
    auto nr=layout_widgets(responsive.widgets(),responsive.kernel().state(),{0,0,180,400},responsive.theme());
    check(rect(wr,1).y>rect(wr,2).y&&nr.height>wr.height,"responsive row and vertical alignment");
    App themeApp("Theme");themeApp.state("theme","Light").bind_theme("theme");themeApp.update_theme(true);
    check(themeApp.theme().background==Theme::light().background,"live theme binding");
    themeApp.reduce_motion(true);themeApp.update_theme(false);check(themeApp.theme().reduced_motion,"reduced motion override");
    App custom("Custom");custom.custom("preview","Signal",90,[](Canvas&,Rect,const State&,const Theme&){});custom.seal();
    auto cl=layout_widgets(custom.widgets(),custom.kernel().state(),{0,0,300,200},custom.theme());
    check(custom.custom_painter("preview")&&cl.placements.size()==1&&cl.placements[0].rect.h==90&&custom.snapshot()["nodes"][0]["role"]=="img","custom painter semantic layout");
    auto t=Theme::from_json(Theme::light().to_json());check(t.background==Theme::light().background&&t.font==16,"theme roundtrip");
    brow::Json j(::Json::objectValue);j["accent"]="#12ab34";j["row_height"]=30;
    t=Theme::from_json(j);check(t.accent==0x12ab34&&t.row_height==30,"custom colors and metrics");
    j["accent"]="#notrgb";try{Theme::from_json(j);check(false,"invalid color");}catch(const std::invalid_argument&){}
    t.motion=std::numeric_limits<float>::infinity();try{t.validate();check(false,"nonfinite theme");}catch(const std::invalid_argument&){}
    Tween x,y;x.retarget(1,1);y.retarget(1,1);
    for(int i=0;i<30;++i)x.advance(1.f/60);
    for(int i=0;i<120;++i)y.advance(1.f/240);
    check(close(x.value,y.value)&&x.value>0&&x.value<1,"refresh-independent tween");
    x.retarget(0,0.2f);x.advance(0,true);check(x.value==0&&!x.active(),"reduced motion");
    Spring s,r;for(int i=0;i<30;++i)s.advance(100,1.f/60,0.3f);for(int i=0;i<120;++i)r.advance(100,1.f/240,0.3f);
    check(close(s.value,r.value)&&std::abs(s.velocity-r.velocity)<0.01f,"refresh-independent spring");
    s.advance(20,0.01f,0.3f,true);check(s.value==20&&s.velocity==0,"reduced spring");
    std::cout<<"Rendering foundations: "<<(failures?"FAIL":"PASS")<<'\n';return failures?1:0;
}
