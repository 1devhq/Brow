#include "brow/app.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
namespace brow {
namespace {
bool horizontal(WidgetKind k){return k==WidgetKind::Row||k==WidgetKind::Toolbar;}
bool data(WidgetKind k){return k==WidgetKind::List||k==WidgetKind::Table||k==WidgetKind::Tree;}
bool framed(WidgetKind k){return k==WidgetKind::Panel||k==WidgetKind::Card||k==WidgetKind::Scroll||k==WidgetKind::Sidebar||k==WidgetKind::Menu||k==WidgetKind::Dialog;}
struct Engine {
    const std::vector<Widget>& ws;const State& s;const Theme& t;
    std::map<std::string,std::vector<std::size_t>> children;
    std::vector<float> heights;
    WidgetLayout result;
    float header(std::size_t i)const{return framed(ws[i].kind)?32.f:0.f;}
    float pad(std::size_t i)const{return framed(ws[i].kind)?t.padding:0.f;}
    float measure(std::size_t i){
        auto& w=ws[i];
        if(!is_container(w.kind)){
            float h=std::max(40.f,static_cast<float>(t.font)+24);
            if(w.kind==WidgetKind::Separator)h=12;
            if(w.kind==WidgetKind::Multiline)h=116;
            if(w.kind==WidgetKind::Chart)h=160;
            if(data(w.kind)){
                auto it=s.find(w.state);
                auto rows=it==s.end()?0u:std::min(it->second.size(),100000u);
                h=34+24.f*rows;
            }
            if(w.height>0&&!data(w.kind))h=std::max(h,w.height);
            return heights[i]=h;
        }
        const auto& sub=children[w.id];
        std::vector<float> child;
        for(auto k:sub)child.push_back(measure(k));
        float content=0;
        unsigned cols=horizontal(w.kind)?static_cast<unsigned>(sub.size()):w.kind==WidgetKind::Grid?w.columns:1;
        cols=std::max(1u,cols);
        for(std::size_t first=0;first<child.size();first+=cols){
            auto end=std::min(child.size(),first+cols);
            if(first)content+=t.gap;
            content+=*std::max_element(child.begin()+first,child.begin()+end);
        }
        return heights[i]=std::max(w.height,content+header(i)+2*pad(i));
    }
    float arrange(const std::vector<std::size_t>& sub,Rect box,unsigned cols){
        float y=box.y;cols=std::max(1u,cols);
        float gap=cols>1?std::min(t.gap,box.w/static_cast<float>(cols-1)):0.f;
        float width=std::max(0.f,(box.w-(cols-1)*gap)/cols);
        for(std::size_t first=0;first<sub.size();first+=cols){
            float h=0;
            for(std::size_t j=first;j<std::min(sub.size(),first+cols);++j)h=std::max(h,heights[sub[j]]);
            for(std::size_t j=first;j<std::min(sub.size(),first+cols);++j){
                auto i=sub[j];Rect r{box.x+static_cast<float>(j-first)*(width+gap),y,width,heights[i]};
                result.placements.push_back({i,r});
                if(is_container(ws[i].kind)){
                    auto p=pad(i);const auto& c=children[ws[i].id];
                    unsigned n=horizontal(ws[i].kind)?static_cast<unsigned>(c.size()):ws[i].kind==WidgetKind::Grid?ws[i].columns:1;
                    arrange(c,{r.x+p,r.y+p+header(i),std::max(0.f,r.w-2*p),r.h},n);
                }
            }
            y+=h+t.gap;
        }
        return sub.empty()?0:y-box.y-t.gap;
    }
};
}
WidgetLayout layout_widgets(const std::vector<Widget>& w,const State& s,Rect viewport,const Theme& theme){
    Engine e{w,s,theme,{},std::vector<float>(w.size()),{}};
    // Parents must precede descendants. This also prevents recursion cycles.
    std::map<std::string,std::size_t> ids;std::vector<bool> visible(w.size());
    for(std::size_t i=0;i<w.size();++i){
        if(!w[i].parent.empty()&&(!ids.contains(w[i].parent)||!is_container(w[ids.at(w[i].parent)].kind)))throw std::invalid_argument("invalid layout parent");
        if(!ids.emplace(w[i].id,i).second)throw std::invalid_argument("duplicate layout id");
        visible[i]=(w[i].parent.empty()||visible[ids.at(w[i].parent)])&&(w[i].visible_key.empty()||(s.contains(w[i].visible_key)&&s.at(w[i].visible_key)==w[i].visible_value));
        if(visible[i])e.children[w[i].parent].push_back(i);
    }
    std::size_t modal=w.size();
    for(auto i:e.children[""])if(w[i].kind==WidgetKind::Dialog&&(modal==w.size()||w[i].id>w[modal].id))modal=i;
    if(modal!=w.size()){
        const auto h=e.measure(modal);
        float width=std::min(640.f,viewport.w);
        Rect box{viewport.x+(viewport.w-width)/2,viewport.y+std::max(0.f,(viewport.h-h)/2),width,viewport.h};
        e.result.height=e.arrange({modal},box,1);
        return e.result;
    }
    for(auto i:e.children[""])e.measure(i);
    e.result.height=e.arrange(e.children[""],viewport,1);
    return e.result;
}
}
