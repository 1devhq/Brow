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
void validate(const LayoutStyle& s){
    for(float v:{s.min_width,s.max_width,s.weight,s.min_height,s.responsive_cell,s.viewport_height})if(!std::isfinite(v)||v<0||v>10000)throw std::invalid_argument("invalid layout constraint");
    for(float v:{s.gap,s.padding})if(!std::isfinite(v)||(v<0&&v!=-1)||v>128)throw std::invalid_argument("invalid layout spacing");
    if(static_cast<unsigned>(s.align)>static_cast<unsigned>(Align::End)||static_cast<unsigned>(s.cross_align)>static_cast<unsigned>(Align::End)||static_cast<unsigned>(s.justify)>static_cast<unsigned>(Align::End))throw std::invalid_argument("invalid alignment");
    if(s.max_width>0&&s.max_width<s.min_width)throw std::invalid_argument("invalid width bounds");
}
float offset(Align a,float slack){return a==Align::Center?slack*0.5f:a==Align::End?slack:0;}
struct Engine {
    const std::vector<Widget>& ws;const State& s;const Theme& t;
    std::map<std::string,std::vector<std::size_t>> children;
    WidgetLayout result;
    float header(std::size_t i)const{return framed(ws[i].kind)?t.font+16.f:0.f;}
    float pad(std::size_t i)const{return ws[i].layout.padding>=0?ws[i].layout.padding:framed(ws[i].kind)?t.padding:0.f;}
    float gap(std::size_t i)const{return i<ws.size()&&ws[i].layout.gap>=0?ws[i].layout.gap:t.gap;}
    float leaf(std::size_t i)const{
        const auto& w=ws[i];float h=std::max(t.control_height,static_cast<float>(t.font)+24);
        if(w.kind==WidgetKind::Separator)h=12;
        if(w.kind==WidgetKind::Multiline)h=116;
        if(w.kind==WidgetKind::Chart)h=160;
        if(data(w.kind)){auto it=s.find(w.state);auto rows=it==s.end()?0u:std::min(it->second.size(),100000u);h=t.font+18+std::max(t.row_height,float(t.font+6))*rows;}
        return std::max({h,w.height,w.layout.min_height});
    }
    unsigned cols(std::size_t i,float width,const std::vector<std::size_t>& sub)const{
        if(i>=ws.size())return 1;
        const auto& w=ws[i];
        if(horizontal(w.kind)){unsigned max=std::max(1u,static_cast<unsigned>(sub.size()));if(w.layout.responsive_cell>0)return std::clamp(static_cast<unsigned>(std::max(1.f,std::floor((width+gap(i))/(w.layout.responsive_cell+gap(i))))),1u,max);return max;}
        if(w.kind!=WidgetKind::Grid)return 1;
        if(w.layout.responsive_cell>0)return std::clamp(static_cast<unsigned>(std::max(1.f,std::floor((width+gap(i))/(w.layout.responsive_cell+gap(i))))),1u,w.columns);
        return w.columns;
    }
    std::vector<float> widths(const std::vector<std::size_t>& sub,std::size_t start,unsigned n,float width,float g,bool weighted)const{
        const auto len=std::min<std::size_t>(n,sub.size()-start);
        float budget=std::max(0.f,width-(static_cast<float>(weighted?len:n)-1)*g);
        std::vector<float> out(len, budget/n);
        if(!weighted)return out;
        float sum=0;for(std::size_t j=0;j<len;++j){out[j]=ws[sub[start+j]].layout.min_width;sum+=out[j];}
        if(sum>budget&&sum>0){for(auto& v:out)v*=budget/sum;return out;}
        float remaining=budget-sum;
        // Redistribute remaining space after max-width constraints bind.
        for(std::size_t pass=0;pass<len&&remaining>0.001f;++pass){
            float total=0;for(std::size_t j=0;j<len;++j){auto& st=ws[sub[start+j]].layout;if(st.max_width==0||out[j]<st.max_width-0.001f)total+=st.weight;}
            if(total<=0)break;
            float spent=0;for(std::size_t j=0;j<len;++j){auto& st=ws[sub[start+j]].layout;if(st.max_width>0&&out[j]>=st.max_width-0.001f)continue;float inc=remaining*st.weight/total;if(st.max_width>0)inc=std::min(inc,st.max_width-out[j]);out[j]+=inc;spent+=inc;}
            if(spent<=0.001f)break;remaining-=spent;
        }
        return out;
    }
    // One recursive pass: descendants are laid out at their actual allocated
    // width, so breakpoint changes propagate to all ancestor heights.
    float arrange(std::size_t parent,const std::vector<std::size_t>& sub,Rect box,std::size_t scroll_parent=no_widget){
        if(sub.empty())return 0;
        unsigned n=cols(parent,box.w,sub);
        float g=gap(parent);float xgap=n>1?std::min(g,box.w/static_cast<float>(n-1)):0;
        bool weighted=parent<ws.size()&&horizontal(ws[parent].kind);
        float y=box.y;
        for(std::size_t first=0;first<sub.size();first+=n){
            auto sz=widths(sub,first,n,box.w,xgap,weighted);
            float used=0;for(float v:sz)used+=v;
            used+=xgap*(sz.size()-1);
            float x=box.x+(weighted?offset(ws[parent].layout.justify,std::max(0.f,box.w-used)):0.f),rowheight=0;
            struct Range{std::size_t begin,end,scroll_begin,scroll_end;float height;Align alignment;};
            std::vector<Range> ranges;
            for(std::size_t j=0;j<sz.size();++j){
                auto i=sub[first+j];const auto& w=ws[i];float width=sz[j];
                if(w.layout.max_width>0)width=std::min(width,w.layout.max_width);
                if(w.layout.align!=Align::Stretch&&w.layout.min_width>0)width=std::min(width,w.layout.min_width);
                // Even under extreme narrow windows, boxes never exceed their cell.
                float xx=x+offset(w.layout.align,std::max(0.f,sz[j]-width));
                auto index=result.placements.size(),scroll_begin=result.scroll_regions.size();result.placements.push_back({i,{xx,y,width,0},scroll_parent});
                float h=0;
                if(is_container(w.kind)){
                    float p=std::min(pad(i),width*0.5f);
                    Rect inner{xx+p,y+p+header(i),std::max(0.f,width-2*p),box.h};
                    const bool scrolling=w.kind==WidgetKind::Scroll;
                    const float content=arrange(i,children[w.id],inner,scrolling?i:scroll_parent);
                    if(scrolling){
                        inner.h=w.layout.viewport_height>0?w.layout.viewport_height:240;
                        h=std::max({inner.h+2*p+header(i),w.height,w.layout.min_height});
                        inner.h=std::max(0.f,h-2*p-header(i));result.scroll_regions.push_back({i,inner,content});
                    }else h=std::max({content+2*p+header(i),w.height,w.layout.min_height});
                }else h=leaf(i);
                result.placements[index].rect.h=h;
                rowheight=std::max(rowheight,h);x+=sz[j]+xgap;
                ranges.push_back({index,result.placements.size(),scroll_begin,result.scroll_regions.size(),h,w.layout.cross_align});
            }
            for(const auto& range:ranges){
                const float extra=std::max(0.f,rowheight-range.height);
                const float dy=offset(range.alignment,extra);
                if(range.alignment==Align::Stretch)result.placements[range.begin].rect.h=rowheight;
                else if(dy>0){for(std::size_t i=range.begin;i<range.end;++i)result.placements[i].rect.y+=dy;for(std::size_t i=range.scroll_begin;i<range.scroll_end;++i)result.scroll_regions[i].viewport.y+=dy;}
            }
            y+=rowheight+g;
        }
        return y-box.y-g;
    }
};
}
WidgetLayout layout_widgets(const std::vector<Widget>& w,const State& s,Rect viewport,const Theme& theme){
    theme.validate();if(!std::isfinite(viewport.w)||!std::isfinite(viewport.h)||!std::isfinite(viewport.x)||!std::isfinite(viewport.y))throw std::invalid_argument("non-finite viewport");
    viewport.w=std::max(0.f,viewport.w);viewport.h=std::max(0.f,viewport.h);
    Engine e{w,s,theme,{},{}};
    std::map<std::string,std::size_t> ids;std::vector<bool> visible(w.size());std::vector<unsigned> depth(w.size());
    for(std::size_t i=0;i<w.size();++i){
        validate(w[i].layout);if(!w[i].columns||w[i].columns>32)throw std::invalid_argument("invalid grid columns");
        if(!w[i].parent.empty()&&(!ids.contains(w[i].parent)||!is_container(w[ids.at(w[i].parent)].kind)))throw std::invalid_argument("invalid layout parent");
        if(!ids.emplace(w[i].id,i).second)throw std::invalid_argument("duplicate layout id");
        if(!w[i].parent.empty()){depth[i]=depth[ids.at(w[i].parent)]+1;if(depth[i]>64)throw std::invalid_argument("layout nesting limit");}
        visible[i]=(w[i].parent.empty()||visible[ids.at(w[i].parent)])&&(w[i].visible_key.empty()||(s.contains(w[i].visible_key)&&s.at(w[i].visible_key)==w[i].visible_value));
        if(visible[i])e.children[w[i].parent].push_back(i);
    }
    std::size_t modal=w.size();
    for(auto i:e.children[""])if(w[i].kind==WidgetKind::Dialog&&(modal==w.size()||w[i].id>w[modal].id))modal=i;
    if(modal!=w.size()){
        float width=std::min(640.f,viewport.w);
        Rect box{viewport.x+(viewport.w-width)/2,viewport.y,width,viewport.h};
        e.result.height=e.arrange(w.size(),{modal},box);
        float dy=std::max(0.f,(viewport.h-e.result.height)/2);for(auto& p:e.result.placements)p.rect.y+=dy;for(auto& r:e.result.scroll_regions)r.viewport.y+=dy;
    }else e.result.height=e.arrange(w.size(),e.children[""],viewport);
    return e.result;
}
}
