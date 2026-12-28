#include "brow/app.hpp"
#include "brow/animation.hpp"
#include "brow/scroll.hpp"
#include "brow/renderer.hpp"
#include "brow/text_edit.hpp"
#include "brow/native_accessibility.hpp"
#include <charconv>
#include <fstream>
#include "brow/ui.hpp"
#include "brow/protocol.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace brow {
namespace {
constexpr std::size_t none=std::numeric_limits<std::size_t>::max();
Color color(unsigned n){return {static_cast<unsigned char>(n>>16),static_cast<unsigned char>(n>>8),static_cast<unsigned char>(n)};}
Rect intersect(Rect a,Rect b){float x=std::max(a.x,b.x),y=std::max(a.y,b.y);return {x,y,std::max(0.f,std::min(a.x+a.w,b.x+b.w)-x),std::max(0.f,std::min(a.y+a.h,b.y+b.h)-y)};}
std::string display(const Json& v){return v.isString()?v.asString():encode(v);}
bool text_widget(WidgetKind k){return k==WidgetKind::Text||k==WidgetKind::Multiline;}
bool segmented(WidgetKind k){return k==WidgetKind::Radio||k==WidgetKind::Tabs;}
bool numeric(WidgetKind k){return k==WidgetKind::Slider||k==WidgetKind::Number;}
bool read_enabled(const Widget& w,const Json& snap){
    if(!is_interactive(w.kind))return false;
    for(const auto& a:snap["actions"])if(a["id"].asString()==w.action)return a["enabled"].asBool();
    return false;
}
void draw_checkbox(Canvas& c,Rect box,bool checked,bool enabled,const Theme& t){
    const auto accent=color(t.accent),surface=color(t.surface),border=color(t.border),bg=color(t.background);
    const auto fill=enabled?accent:mix(surface,accent,0.35f);
    c.outline(box,5,checked?fill:border,checked?fill:bg,1.5f);
    if(!checked)return;
    // Normalized geometry, symmetric margins, and rounded stroke caps.
    // No font metrics or character offsets involved.
    auto x=[&](float n){return box.x+box.w*n;};
    auto y=[&](float n){return box.y+box.h*n;};
    const float thickness=std::min(box.w,box.h)*0.105f;
    c.stroke(x(0.25f),y(0.51f),x(0.42f),y(0.68f),thickness,bg);
    c.stroke(x(0.42f),y(0.68f),x(0.75f),y(0.32f),thickness,bg);
}
struct Window {
    App& app; SDL_Window* window; int width,height;
    float mx=-1,my=-1;
    ScrollState scrolling;
    std::size_t focus=none,pressed=none,editing=none,popup=none,popup_first=0,cursor=0,capturing=none;
    std::string draft,error,composition;bool selected=false;
    std::uint64_t edit_revision=0;
    std::vector<Motion> hover;
    std::vector<Tween> visual;
    WidgetLayout layout;
    std::vector<bool> laid_out;
    std::vector<Rect> geometry;
    Json snap;
    explicit Window(App& a,SDL_Window* w,int x,int y):app(a),window(w),width(x),height(y),hover(a.widgets().size()),visual(a.widgets().size()){refresh();for(std::size_t i=0;i<visual.size();++i)visual[i].retarget(visual_target(i),0);}
    const Theme& t()const{return app.theme();}
    const Widget& widget(std::size_t i)const{return app.widgets()[i];}
    const Json& value(const Widget& w)const{return app.kernel().state().at(w.state);}
    Rect viewport()const{return {16,60,std::max(1.f,width-32.f),std::max(1.f,height-96.f)};}
    float max_scroll()const{return scrolling.root_maximum();}
    float visual_target(std::size_t i)const{
        const auto& w=widget(i);
        if(w.kind==WidgetKind::Toggle)return value(w).asBool()?1.f:0.f;
        if(w.kind==WidgetKind::Slider||w.kind==WidgetKind::Progress)return std::clamp(static_cast<float>((value(w).asDouble()-w.minimum)/(static_cast<double>(w.maximum)-w.minimum)),0.f,1.f);
        return 0;
    }
    void refresh(){snap=app.snapshot();layout=layout_widgets(app.widgets(),app.kernel().state(),viewport(),t());scrolling.sync(layout,app.widgets().size(),viewport());laid_out.assign(app.widgets().size(),false);geometry.assign(app.widgets().size(),{});for(auto p:layout.placements){laid_out[p.widget]=true;geometry[p.widget]=p.rect;}if(focus!=none&&!laid_out[focus])focus=none;if(popup!=none&&!laid_out[popup])popup=none;if(pressed!=none&&!laid_out[pressed])pressed=none;if(capturing!=none&&!laid_out[capturing])capturing=none;if(editing!=none&&!laid_out[editing]){editing=none;selected=false;composition.clear();if(window)SDL_StopTextInput(window);}for(std::size_t i=0;i<visual.size();++i){float v=visual_target(i);if(v!=visual[i].target)visual[i].retarget(v,t().reduced_motion||(pressed==i&&widget(i).kind==WidgetKind::Slider)?0:t().motion);}}
    Rect rect(std::size_t i)const{if(i>=geometry.size()||!laid_out[i])return {};return scrolling.rect(i);}
    bool enabled(std::size_t i)const{return i<app.widgets().size()&&laid_out[i]&&read_enabled(widget(i),snap);}
    void ensure_visible(std::size_t i){scrolling.ensure_visible(i);}
    void result(const Json& j){error=j["ok"].asBool()?"":j["error"]["message"].asString();refresh();}
    void set(std::size_t i,Json v){result(app.input(widget(i).id,std::move(v),app.kernel().revision()));}
    void toggle(std::size_t i){result(app.activate(widget(i).id));}
    bool close_edit(bool commit){
        if(editing==none)return true;
        if(commit){auto j=app.input(widget(editing).id,draft,edit_revision);result(j);if(!j["ok"].asBool())return false;}
        editing=none;selected=false;composition.clear();if(window)SDL_StopTextInput(window);return true;
    }
    void start_edit(std::size_t i){if(editing==i)return;if(!close_edit(true))return;editing=i;draft=value(widget(i)).asString();cursor=draft.size();selected=false;edit_revision=app.kernel().revision();if(window)SDL_StartTextInput(window);}
    void insert(std::string_view s){
        if(editing==none)return;
        std::string clean;for(unsigned char c:s){if(c>=32&&c!=127)clean+=static_cast<char>(c);else if(widget(editing).kind==WidgetKind::Multiline&&(c=='\n'||c=='\t'))clean+=static_cast<char>(c);}
        if(selected){draft.clear();cursor=0;selected=false;}
        if(draft.size()+clean.size()<=16384){draft.insert(cursor,clean);cursor+=clean.size();}
    }
    void advance(bool backwards){
        popup=none;capturing=none;if(!close_edit(true))return;auto n=app.widgets().size();if(!n)return;
        for(std::size_t j=0;j<n;++j){focus=focus>=n?(backwards?n-1:0):(backwards?(focus+n-1)%n:(focus+1)%n);if(enabled(focus)){ensure_visible(focus);return;}}
        focus=none;
    }
    void change_number(std::size_t i,int delta){
        const auto& w=widget(i);long long cur=value(w).asInt(),lo=w.minimum,hi=w.maximum,step=w.step;
        if(delta<0&&cur==hi&&(hi-lo)%step)cur=lo+((hi-lo)/step)*step;
        else cur=std::clamp(cur+delta*step,lo,hi);
        set(i,static_cast<int>(cur));
    }
    void slider(std::size_t i,float x){
        const auto& w=widget(i);auto r=rect(i);
        double f=std::clamp((x-r.x-12)/std::max(1.f,r.w-24),0.f,1.f);
        long long span=static_cast<long long>(w.maximum)-w.minimum;
        long long val=f>=1?w.maximum:std::min<long long>(w.maximum,static_cast<long long>(w.minimum)+std::llround(f*span/w.step)*w.step);
        set(i,static_cast<int>(val));
    }
    void choose(std::size_t i,int delta){
        const auto& w=widget(i);auto it=std::find(w.options.begin(),w.options.end(),value(w).asString());
        int n=static_cast<int>(w.options.size()), index=it==w.options.end()?0:static_cast<int>(it-w.options.begin());
        set(i,w.options[static_cast<std::size_t>((index+n+delta)%n)]);
    }
    Rect popup_box()const{
        auto r=rect(popup);float h=std::max(29.f,t().row_height)*static_cast<float>(std::min<std::size_t>(8,widget(popup).options.size()));
        float y=std::clamp(r.y+r.h,60.f,std::max(60.f,height-36.f-h));return {r.x,y,r.w,h};
    }
    void activate(std::size_t i,float x){
        const auto& w=widget(i);
        switch(w.kind){
        case WidgetKind::Text:case WidgetKind::Multiline:start_edit(i);break;
        case WidgetKind::Keybind:capturing=i;break;
        case WidgetKind::Slider:slider(i,x);break;
        case WidgetKind::Number:change_number(i,x<rect(i).x+rect(i).w/2?-1:1);break;
        case WidgetKind::Select:popup=i;popup_first=0;break;
        case WidgetKind::Radio:case WidgetKind::Tabs:{
            auto r=rect(i);auto f=std::clamp((x-r.x)/std::max(1.f,r.w),0.f,0.999999f);
            set(i,w.options[static_cast<std::size_t>(f*w.options.size())]);break;}
        default:toggle(i);break;
        }
    }
    std::size_t hit(float x,float y)const{
        if(!viewport().contains(x,y))return none;
        for(auto it=layout.placements.rbegin();it!=layout.placements.rend();++it)if(enabled(it->widget)&&scrolling.clipping(it->widget).w>0&&scrolling.clipping(it->widget).h>0&&scrolling.clipping(it->widget).contains(x,y))return it->widget;
        return none;
    }
    bool animate(float dt){
        bool changed=scrolling.animate(dt,t().motion,t().reduced_motion);auto hot=hit(mx,my);
        for(auto& a:visual){changed|=a.advance(dt,t().reduced_motion);changed|=a.active();}
        for(std::size_t i=0;i<hover.size();++i){float target=i==hot?1.f:0.f;changed|=hover[i].advance(target,dt,t().motion,t().reduced_motion);changed|=hover[i].value!=target;}
        return changed;
    }
    void paint_data(Canvas& c,const Widget& w,Rect r,Rect v){
        const auto& a=value(w);auto ink=color(t().text),muted=color(t().muted);
        c.text(r.x+8,r.y+6,w.label,t().font,ink,true);
        if(w.kind==WidgetKind::Chart){
            float h=std::max(1.f,r.h-45),ww=std::max(1.f,r.w-16);double max=1,min=0;
            const auto n=std::min(a.size(),128u);
            for(unsigned i=0;i<n;++i)if(a[i].isNumeric()&&std::isfinite(a[i].asDouble())){max=std::max(max,a[i].asDouble());min=std::min(min,a[i].asDouble());}
            for(unsigned i=0;i<n;++i)if(a[i].isNumeric()&&std::isfinite(a[i].asDouble())){
                float baseline=r.y+r.h-8-static_cast<float>((0-min)/(max-min))*h;
                float dy=static_cast<float>(a[i].asDouble()/(max-min))*h,bw=ww/static_cast<float>(n);
                c.rounded({r.x+8+i*bw,std::min(baseline,baseline-dy),std::max(1.f,bw-3),std::abs(dy)},3,color(a[i].asDouble()<0?t().danger:t().accent));
            }
            return;
        }
        const float header=t().font+18.f,rowh=t().row_height;
        unsigned first=static_cast<unsigned>(std::max(0.f,std::floor((v.y-r.y-header)/rowh)));
        unsigned last=std::min({a.size(),100000u,first+static_cast<unsigned>(v.h/rowh+3)});
        for(unsigned i=first;i<last;++i){
            float y=r.y+header+i*rowh;if(i%2==0)c.rect({r.x+4,y,r.w-8,rowh},mix(color(t().background),color(t().surface),0.5f));
            const auto& row=a[i];
            if(w.kind==WidgetKind::Table&&row.isArray()&&!row.empty()){
                auto cols=std::min(row.size(),16u);float cw=(r.w-16)/cols;
                for(unsigned j=0;j<cols;++j){c.clip(intersect(v,{r.x+8+j*cw,y,cw-3,rowh}));c.text(r.x+8+j*cw,y+3,display(row[j]),std::max(8,t().font-2),ink);}
                c.clip(v);
            }else{
                float indent=0;std::string text=display(row);
                if(w.kind==WidgetKind::Tree&&row.isObject()&&row["label"].isString()){
                    text=row["label"].asString();if(row["depth"].isInt())indent=std::clamp(row["depth"].asInt(),0,12)*12.f;
                }
                c.text(r.x+8+indent,y+3,text,std::max(8,t().font-2),i==0&&w.kind==WidgetKind::Table?muted:ink);
            }
        }
    }
    void draw(Canvas& c){
        auto bg=color(t().background),surface=color(t().surface),ink=color(t().text),muted=color(t().muted),accent=color(t().accent),border=color(t().border);
        auto v=viewport();c.clear(bg);c.text(16,16,app.title(),26,ink,true);
        for(auto p:layout.placements){
            auto r=scrolling.rect(p.widget),clip=scrolling.clipping(p.widget);if(clip.w<=0||clip.h<=0)continue;
            auto i=p.widget;const auto& w=widget(i);auto k=w.kind;
            c.clip(clip);
            if(is_container(k)){
                if(k!=WidgetKind::Row&&k!=WidgetKind::Column&&k!=WidgetKind::Grid&&k!=WidgetKind::Toolbar){
                    c.outline(r,t().radius,border,surface);float pad=w.layout.padding>=0?w.layout.padding:t().padding;c.text(r.x+pad,r.y+pad,w.label,t().font,ink,true);
                }
            }else if(k==WidgetKind::Icon){c.text(r.x+8,r.y+6,w.asset,t().font+4,accent,true);c.text(r.x+42,r.y+10,w.label,t().font,ink);}
            else if(k==WidgetKind::Image){c.text(r.x+8,r.y+4,w.label,t().font,ink);if(!c.image({r.x+8,r.y+27,std::max(1.f,r.w-16),std::max(1.f,r.h-35)},w.asset))c.text(r.x+8,r.y+32,"Image unavailable",13,muted);}
            else if(k==WidgetKind::Separator)c.line(r.x,r.y+r.h/2,r.x+r.w,r.y+r.h/2,border);
            else if(k==WidgetKind::List||k==WidgetKind::Table||k==WidgetKind::Tree||k==WidgetKind::Chart){c.rounded(r,t().radius,surface);paint_data(c,w,r,clip);}
            else{
                bool on=enabled(i);auto fill=mix(surface,accent,hover[i].value*0.11f);
                c.outline(r,t().radius,i==focus&&on?accent:border,fill,i==focus&&on?t().focus_width:1);
                auto fg=(!on&&is_interactive(k))?muted:ink;
                if(k==WidgetKind::Toggle||k==WidgetKind::Checkbox){
                    const bool checked=value(w).asBool();
                    const float size=22.f,controlWidth=k==WidgetKind::Checkbox?size:38.f;
                    Rect b{r.x+r.w-12-controlWidth,r.y+(r.h-size)*0.5f,controlWidth,size};
                    c.clip(intersect(clip,{r.x+12,r.y,std::max(0.f,b.x-r.x-20),r.h}));
                    c.text(r.x+12,r.y+(r.h-t().font)*0.5f-1,w.label,t().font,fg);
                    c.clip(clip);
                    if(k==WidgetKind::Checkbox)draw_checkbox(c,b,checked,on,t());
                    else{
                        c.rounded(b,11,mix(border,on?accent:mix(surface,accent,0.35f),visual[i].value));
                        c.rounded({b.x+3+16*visual[i].value,b.y+3,16,16},8,mix(fg,bg,visual[i].value));
                    }
                }else if(k==WidgetKind::Slider||k==WidgetKind::Progress){
                    auto n=value(w).asInt();float f=visual[i].value;
                    c.text(r.x+10,r.y+4,w.label+": "+std::to_string(n),std::max(8,t().font-2),fg);
                    Rect track{r.x+12,r.y+r.h-13,std::max(0.f,r.w-24),5};c.rounded(track,3,border);c.rounded({track.x,track.y,track.w*f,5},3,accent);
                    if(k==WidgetKind::Slider)c.rounded({track.x+track.w*f-5,track.y-3,10,11},5,fg);
                }else if(segmented(k)){
                    float cw=r.w/w.options.size();const auto current=value(w).asString();
                    for(std::size_t j=0;j<w.options.size();++j){Rect cell{r.x+j*cw,r.y+20,cw,r.h-20};c.clip(intersect(clip,cell));if(w.options[j]==current)c.rounded(cell,4,accent);c.text(cell.x+5,cell.y+2,w.options[j],std::max(8,t().font-3),w.options[j]==current?bg:fg);}
                    c.clip(clip);c.text(r.x+6,r.y+2,w.label,std::max(8,t().font-4),muted);
                }else if(text_widget(k)){
                    c.text(r.x+10,r.y+3,w.label,std::max(8,t().font-3),muted);
                    std::string str=editing==i?draft:value(w).asString();
                    if(editing==i&&selected)c.rect({r.x+7,r.y+20,r.w-14,r.h-23},mix(surface,accent,0.3f));
                    std::size_t start=0;float y=r.y+20;
                    // Show caret-containing line, clipping long lines horizontally.
                    if(editing==i&&k==WidgetKind::Text){auto boundaries=grapheme_boundaries(std::string_view(str).substr(0,cursor));std::size_t lo=0,hi=boundaries.size()-1;
                        while(lo<hi){auto mid=(lo+hi)/2;auto at=boundaries[mid];if(c.measure(std::string_view(str).substr(at,cursor-at),t().font)>r.w-22)lo=mid+1;else hi=mid;}
                        start=boundaries[lo];}
                    do{
                        auto end=str.find('\n',start);if(end==std::string::npos)end=str.size();
                        c.text(r.x+10,y,std::string_view(str).substr(start,end-start),t().font,fg);
                        if(editing==i&&cursor>=start&&cursor<=end){
                            float xx=r.x+10+c.measure(std::string_view(str).substr(start,cursor-start),t().font);
                            if(!composition.empty()){c.text(xx,y,composition,t().font,accent);float cw=c.measure(composition,t().font);c.line(xx,y+t().font+2,xx+cw,y+t().font+2,accent);}
                            c.line(xx,y,xx,y+t().font+2,accent);
                            if(window){SDL_Rect area{static_cast<int>(r.x),static_cast<int>(y),static_cast<int>(r.w),t().font+5};SDL_SetTextInputArea(window,&area,static_cast<int>(xx-r.x));}
                        }
                        if(end==str.size()||k==WidgetKind::Text)break;
                        start=end+1;y+=t().font+4;
                    }while(y<r.y+r.h);
                }else{
                    std::string label=w.label;
                    if(!w.state.empty())label+=": "+display(value(w));
                    if(k==WidgetKind::Number)label="-   "+label+"   +";
                    if(k==WidgetKind::Select)label+="  v";
                    if(k==WidgetKind::Keybind&&capturing==i)label=w.label+": press a key (Esc cancels)";
                    c.text(r.x+10,r.y+(r.h-t().font)*0.5f-1,label,t().font,fg,k==WidgetKind::Button);
                }
            }
            c.reset_clip();
        }
        for(const auto& reg:layout.scroll_regions){
            float max=scrolling.maximum(reg.widget);auto inner=scrolling.view(reg.widget),clip=scrolling.region_clip(reg.widget);
            if(max>0&&clip.w>0&&clip.h>0){c.clip(clip);float h=std::min(inner.h,std::max(12.f,inner.h*inner.h/reg.content_height));c.rounded({inner.x+inner.w-4,inner.y+(inner.h-h)*scrolling.position(reg.widget)/max,3,h},1.5f,accent);c.reset_clip();}
        }
        if(max_scroll()>0){float h=std::max(18.f,v.h*v.h/layout.height);c.rounded({width-9.f,v.y+(v.h-h)*scrolling.root_offset()/max_scroll(),4,h},2,accent);}
        if(popup!=none){auto box=popup_box();c.outline(box,4,accent,bg);auto& w=widget(popup);
            for(std::size_t j=0;j<8&&popup_first+j<w.options.size();++j){Rect r{box.x,box.y+std::max(29.f,t().row_height)*j,box.w,std::max(29.f,t().row_height)};auto& option=w.options[popup_first+j];c.clip(r);if(r.contains(mx,my))c.rect(r,surface);c.text(r.x+8,r.y+5,option,t().font,option==value(w).asString()?accent:ink);c.reset_clip();}
        }else{
            auto i=hit(mx,my);if(i!=none&&!widget(i).tooltip.empty()){
                auto tip=widget(i).tooltip;c.clip({16,height-33.f,width-32.f,31});c.text(16,height-30.f,tip,13,muted);c.reset_clip();return;
            }
        }
        c.clip({16,height-33.f,width-32.f,31});c.text(16,height-30.f,error.empty()?"Revision "+std::to_string(app.kernel().revision()):error,13,error.empty()?muted:color(t().danger));c.reset_clip();
    }
    bool accessible(std::size_t id,AccessibleAction action,std::string_view argument){
        if(id==0||!enabled(id-1))return false;
        auto i=id-1;const auto& w=widget(i);
        if(!close_edit(true))return false;
        focus=i;ensure_visible(i);
        switch(action){
        case AccessibleAction::Focus:break;
        case AccessibleAction::Activate:
            if(numeric(w.kind))change_number(i,1);
            else if(segmented(w.kind))choose(i,1);
            else activate(i,rect(i).x+rect(i).w/2);
            break;
        case AccessibleAction::Increment:case AccessibleAction::Decrement:
            if(!numeric(w.kind))return false;
            change_number(i,action==AccessibleAction::Increment?1:-1);break;
        case AccessibleAction::SetValue:
            if(w.kind==WidgetKind::Button)return false;
            if(numeric(w.kind)){int n=0;auto p=std::from_chars(argument.data(),argument.data()+argument.size(),n);if(p.ec!=std::errc{}||p.ptr!=argument.data()+argument.size())return false;set(i,n);}
            else if(w.kind==WidgetKind::Checkbox||w.kind==WidgetKind::Toggle){if(argument!="true"&&argument!="false")return false;set(i,argument=="true");}
            else set(i,std::string(argument));
            break;
        }
        SDL_Event wake{};wake.type=SDL_EVENT_USER;SDL_PushEvent(&wake);
        return error.empty();
    }
    bool event(SDL_Event& e){
        if(e.type==SDL_EVENT_MOUSE_MOTION){mx=e.motion.x;my=e.motion.y;if(pressed!=none&&widget(pressed).kind==WidgetKind::Slider&&enabled(pressed))slider(pressed,mx);return true;}
        if(e.type==SDL_EVENT_MOUSE_WHEEL){mx=e.wheel.mouse_x;my=e.wheel.mouse_y;const float wy=e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-e.wheel.y:e.wheel.y;if(popup!=none){auto n=widget(popup).options.size();auto max=n>8?n-8:0;auto offset=static_cast<long long>(popup_first)-(wy>0?1:-1);popup_first=static_cast<std::size_t>(std::clamp(offset,0ll,static_cast<long long>(max)));}else scrolling.wheel(mx,my,-wy*48.f);return true;}
        if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&e.button.button==SDL_BUTTON_LEFT){
            mx=e.button.x;my=e.button.y;
            if(popup!=none){auto b=popup_box();auto p=popup;popup=none;if(b.contains(mx,my)){auto idx=popup_first+static_cast<std::size_t>((my-b.y)/std::max(29.f,t().row_height));if(idx<widget(p).options.size())set(p,widget(p).options[idx]);}return true;}
            pressed=hit(mx,my);if(capturing!=pressed)capturing=none;if(editing!=pressed&&!close_edit(true)){pressed=none;return true;}focus=pressed;
            if(pressed!=none&&widget(pressed).kind==WidgetKind::Slider)slider(pressed,mx);
            return true;
        }
        if(e.type==SDL_EVENT_MOUSE_BUTTON_UP&&e.button.button==SDL_BUTTON_LEFT){
            auto i=hit(e.button.x,e.button.y);if(i!=none&&i==pressed&&widget(i).kind!=WidgetKind::Slider)activate(i,e.button.x);pressed=none;return true;
        }
        if(e.type==SDL_EVENT_TEXT_EDITING&&editing!=none){composition=e.edit.text?e.edit.text:"";return true;}
        if(e.type==SDL_EVENT_TEXT_INPUT&&editing!=none){composition.clear();insert(e.text.text);return true;}
        if(e.type==SDL_EVENT_WINDOW_FOCUS_LOST){pressed=none;popup=none;capturing=none;close_edit(false);return true;}
        if(e.type!=SDL_EVENT_KEY_DOWN)return false;
        auto key=e.key.key;bool ctrl=(e.key.mod&SDL_KMOD_CTRL)!=0;
        if(capturing!=none){
            auto i=capturing;if(key==SDLK_ESCAPE){capturing=none;return true;}
            if(key==SDLK_LCTRL||key==SDLK_RCTRL||key==SDLK_LSHIFT||key==SDLK_RSHIFT||key==SDLK_LALT||key==SDLK_RALT||key==SDLK_LGUI||key==SDLK_RGUI)return true;
            if(e.key.repeat)return true;
            std::string chord;
            if(e.key.mod&SDL_KMOD_CTRL)chord+="Ctrl+";
            if(e.key.mod&SDL_KMOD_SHIFT)chord+="Shift+";
            if(e.key.mod&SDL_KMOD_ALT)chord+="Alt+";
            if(e.key.mod&SDL_KMOD_GUI)chord+="Meta+";
            chord+=SDL_GetKeyName(key);capturing=none;set(i,chord);return true;
        }
        if(key==SDLK_TAB){advance((e.key.mod&SDL_KMOD_SHIFT)!=0);return true;}
        if(editing!=none){
            if(key==SDLK_ESCAPE){close_edit(false);return true;}
            if(key==SDLK_RETURN){if(widget(editing).kind==WidgetKind::Multiline&&!ctrl)insert("\n");else close_edit(true);return true;}
            if(ctrl&&key==SDLK_A){selected=true;return true;}
            if(ctrl&&(key==SDLK_C||key==SDLK_X)){if(selected){SDL_SetClipboardText(draft.c_str());if(key==SDLK_X){draft.clear();cursor=0;selected=false;}}return true;}
            if(ctrl&&key==SDLK_V){char* text=SDL_GetClipboardText();if(text){insert(text);SDL_free(text);}return true;}
            if(key==SDLK_BACKSPACE||key==SDLK_DELETE){
                if(selected){draft.clear();cursor=0;selected=false;}
                else if(key==SDLK_BACKSPACE){auto p=previous_grapheme(draft,cursor);draft.erase(p,cursor-p);cursor=p;}
                else draft.erase(cursor,next_grapheme(draft,cursor)-cursor);
                return true;
            }
            if(key==SDLK_LEFT||key==SDLK_RIGHT||key==SDLK_HOME||key==SDLK_END){
                selected=false;
                if(key==SDLK_LEFT)cursor=previous_grapheme(draft,cursor);else if(key==SDLK_RIGHT)cursor=next_grapheme(draft,cursor);
                else if(key==SDLK_HOME){auto p=cursor?draft.rfind('\n',cursor-1):std::string::npos;cursor=ctrl||p==std::string::npos?0:p+1;}
                else{auto p=draft.find('\n',cursor);cursor=ctrl||p==std::string::npos?draft.size():p;}
                return true;
            }
            return false;
        }
        if(popup!=none&&key==SDLK_ESCAPE){popup=none;return true;}
        if(key==SDLK_PAGEUP||key==SDLK_PAGEDOWN){scrolling.page((key==SDLK_PAGEUP?-1:1)*viewport().h);return true;}
        if(!enabled(focus))return false;
        auto k=widget(focus).kind;
        if(key==SDLK_LEFT||key==SDLK_RIGHT||key==SDLK_UP||key==SDLK_DOWN){
            int delta=key==SDLK_LEFT||key==SDLK_UP?-1:1;
            if(numeric(k)&&(key==SDLK_UP||key==SDLK_DOWN))delta=-delta;
            if(numeric(k))change_number(focus,delta);
            else if(k==WidgetKind::Select||segmented(k))choose(focus,delta);
            else return false;
            return true;
        }
        if(!e.key.repeat&&(key==SDLK_RETURN||key==SDLK_SPACE)){
            if(popup!=none){popup=none;return true;}
            if(text_widget(k))start_edit(focus);
            else if(k==WidgetKind::Keybind)capturing=focus;
            else if(k==WidgetKind::Select){popup=focus;popup_first=0;}
            else if(!numeric(k)&&!segmented(k))toggle(focus);
            return true;
        }
        return false;
    }
};
}
#ifdef BROW_WIDGET_TESTING
int widget_input_smoke_test(){
    App app("Input test");
    Parameter str{"string"};str.max_length=40;Parameter options=str;options.choices={"A","B"};
    app.state("b",false).state("s","").state("pick","A").state("shortcut","K")
       .setter("b.set","Set","b",{"boolean"},"enabled")
       .setter("s.set","Set","s",str).setter("p.set","Set","pick",options).setter("shortcut.set","Set","shortcut",str)
       .checkbox("b","Check","b","b.set")
       .text("s","Text","s","s.set")
       .choice(WidgetKind::Select,"p","Select","pick","p.set",options.choices)
       .keybind("shortcut","Shortcut","shortcut","shortcut.set");
    app.seal();
    Window w(app,nullptr,800,600);
    auto click=[&](float x,float y){
        SDL_Event e{};e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=x;e.button.y=y;w.event(e);
        e.type=SDL_EVENT_MOUSE_BUTTON_UP;w.event(e);
    };
    auto key=[&](SDL_Keycode code){SDL_Event e{};e.type=SDL_EVENT_KEY_DOWN;e.key.key=code;w.event(e);};
    auto a=w.rect(0);click(a.x+4,a.y+4);
    if(!app.kernel().state().at("b").asBool())return 1;
    key(SDLK_TAB);key(SDLK_RETURN);
    SDL_Event input{};input.type=SDL_EVENT_TEXT_INPUT;input.text.text="hello";w.event(input);key(SDLK_RETURN);
    if(app.kernel().state().at("s").asString()!="hello")return 2;
    auto b=w.rect(2);click(b.x+5,b.y+5);
    if(w.popup==none)return 3;
    auto p=w.popup_box();click(p.x+4,p.y+35);
    if(app.kernel().state().at("pick").asString()!="B")return 4;
    auto k=w.rect(3);click(k.x+4,k.y+4);key(SDLK_A);if(app.kernel().state().at("shortcut").asString()=="K")return 5;
    // Software-framebuffer regression: check the actual mark pixels, not font metrics.
    if(!SDL_Init(0))return 6;
    SDL_Surface* surface=SDL_CreateSurface(32,32,SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer=surface?SDL_CreateSoftwareRenderer(surface):nullptr;
    bool centered=renderer!=nullptr;
    if(renderer){
        try{
            Canvas canvas(renderer);
            for(const Theme theme:{Theme{},Theme::light()}){
                const auto bg=color(theme.background);
                canvas.clear(bg);draw_checkbox(canvas,{5,5,22,22},true,true,theme);
                SDL_RenderPresent(renderer);
                int minX=32,maxX=-1,minY=32,maxY=-1,count=0;
                // Stay clear of the rounded outer box corners.
                for(int y=9;y<=22;++y)for(int x=9;x<=22;++x){
                    Uint8 rr=0,gg=0,bb=0,aa=0;
                    if(!SDL_ReadSurfacePixel(surface,x,y,&rr,&gg,&bb,&aa)){centered=false;continue;}
                    if(rr==bg.r&&gg==bg.g&&bb==bg.b){
                        minX=std::min(minX,x);maxX=std::max(maxX,x);
                        minY=std::min(minY,y);maxY=std::max(maxY,y);++count;
                    }
                }
                centered=centered&&count>=12&&count<=70&&
                    std::abs((minX+maxX+1)*0.5f-16.f)<=1.5f&&
                    std::abs((minY+maxY+1)*0.5f-16.f)<=1.5f;
            }
        }catch(...){centered=false;}
        SDL_DestroyRenderer(renderer);
    }
    if(surface)SDL_DestroySurface(surface);
    SDL_Quit();
    return centered?0:7;
}
#endif

int run(App& app,int argc,char** argv){
    try{
        bool agent=false,list_backends=false,show_stats=false;Backend backend=Backend::Auto;unsigned frames=0;std::string screenshot_path;
        for(int i=1;i<argc;++i){std::string arg=argv[i];
            if(arg=="--agent"&&!agent)agent=true;
            else if(arg=="--backend"&&i+1<argc)backend=parse_backend(argv[++i]);
            else if(arg=="--list-backends")list_backends=true;
            else if(arg=="--render-stats")show_stats=true;
            else if(arg=="--frames"&&i+1<argc){auto n=std::stoul(argv[++i]);if(n==0||n>10000)throw std::invalid_argument("invalid frame limit");frames=static_cast<unsigned>(n);}
            else if(arg=="--screenshot"&&screenshot_path.empty()&&i+1<argc)screenshot_path=argv[++i];
            else if(arg=="--theme"&&i+1<argc){
                std::ifstream file(argv[++i],std::ios::binary|std::ios::ate);
                if(!file||file.tellg()<0||file.tellg()>65536)throw std::invalid_argument("cannot read theme (64 KiB limit)");
                auto size=static_cast<std::size_t>(file.tellg());std::string bytes(size,' ');file.seekg(0);
                if(!file.read(bytes.data(),static_cast<std::streamsize>(size)))throw std::invalid_argument("cannot read theme");
                ::Json::CharReaderBuilder builder;builder["rejectDupKeys"]=true;builder["failIfExtra"]=true;
                std::unique_ptr<::Json::CharReader> reader(builder.newCharReader());Json json;std::string errors;
                if(!reader->parse(bytes.data(),bytes.data()+bytes.size(),&json,&errors))throw std::invalid_argument("invalid theme JSON: "+errors);
                app.theme(Theme::from_json(json));
            }else throw std::invalid_argument("Usage: app [--theme FILE.json] [--agent | --screenshot FILE.bmp]");
        }
        if(agent&&!screenshot_path.empty())throw std::invalid_argument("agent and screenshot are mutually exclusive");
        if(list_backends){for(auto& b:available_backends())std::cout<<b<<'\n';return 0;}
        app.seal();
        if(agent){
            std::string line;bool oversize=false;char ch;
            auto flush=[&](){std::cout<<encode(oversize?failure({"FRAME_TOO_LARGE","","Max frame size is 65536 bytes."},app.kernel().revision()):app.request(line))<<std::endl;line.clear();oversize=false;};
            while(std::cin.get(ch)){if(ch=='\n')flush();else if(line.size()<max_frame&&!oversize)line+=ch;else oversize=true;}
            if(!line.empty()||oversize)flush();return 0;
        }
        bool screenshot=!screenshot_path.empty();
        if(screenshot&&backend!=Backend::Auto&&backend!=Backend::Software)throw std::invalid_argument("BMP screenshots use the software backend");
        int width=1000,height=760;
        if(!SDL_Init(screenshot?0:SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
        SDL_Window* window=nullptr;SDL_Surface* surface=nullptr;SDL_Renderer* renderer=nullptr;int rc=0;bool vsync=false;
        try{
            if(screenshot){surface=SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32);if(surface)renderer=SDL_CreateSoftwareRenderer(surface);}
            else {window=SDL_CreateWindow(app.title().c_str(),width,height,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
                if(window){renderer=create_renderer(window,backend);SDL_SetWindowMinimumSize(window,480,320);if(renderer)vsync=SDL_SetRenderVSync(renderer,1);}
            }
            if(!renderer)throw std::runtime_error(SDL_GetError());
            if(show_stats){auto info=renderer_info(renderer);std::cout<<"Renderer: "<<info.renderer<<" GPU: "<<info.gpu_driver<<" Custom shaders: "<<info.custom_shaders<<std::endl;}
            if(!SDL_SetRenderLogicalPresentation(renderer,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX))throw std::runtime_error(SDL_GetError());
            Canvas c(renderer);c.sync_pixel_scale(width,height);Window ui(app,window,width,height);
            std::unique_ptr<NativeAccessibility> accessibility;
            try{accessibility=attach_accessibility(window,[&](std::size_t id,AccessibleAction a,std::string_view value){return ui.accessible(id,a,value);});}
            catch(const std::exception& e){std::cerr<<"Accessibility bridge: "<<e.what()<<'\n';}
            if(show_stats)std::cout<<"Native accessibility: "<<(accessibility?"active":"unavailable")<<std::endl;
            auto draw=[&]{ui.draw(c);if(accessibility)accessibility->update(accessibility_snapshot(app,ui.scrolling,ui.focus,ui.width,ui.height));SDL_RenderPresent(renderer);};
            ui.advance(false);draw();
            if(screenshot){if(!SDL_SaveBMP(surface,screenshot_path.c_str()))throw std::runtime_error(SDL_GetError());}
            else{
                bool running=frames!=1,animating=false;unsigned presented=1;auto prev=SDL_GetTicks();
                while(running){
                    SDL_Event e;bool dirty=false;if(accessibility)accessibility->poll();
                    const auto* mode=animating?SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)):nullptr;
                    const int interval=mode&&mode->refresh_rate>0?std::clamp(static_cast<int>(1000.f/mode->refresh_rate),1,16):8;
                    // VSync paces present itself; sleeping a whole frame first would
                    // often miss the next refresh. Non-VSync renderers use a timer.
                    if(frames?SDL_PollEvent(&e):(animating?(vsync?SDL_PollEvent(&e):SDL_WaitEventTimeout(&e,interval)):(accessibility&&accessibility->needs_poll()?SDL_WaitEventTimeout(&e,30):SDL_WaitEvent(&e)))){
                        do{
                            if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED){running=false;break;}
                            if(e.type==SDL_EVENT_WINDOW_RESIZED||e.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED){
                                SDL_GetWindowSize(window,&ui.width,&ui.height);SDL_SetRenderLogicalPresentation(renderer,ui.width,ui.height,SDL_LOGICAL_PRESENTATION_LETTERBOX);c.sync_pixel_scale(ui.width,ui.height);ui.popup=none;ui.refresh();dirty=true;
                            }
                            SDL_ConvertEventToRenderCoordinates(renderer,&e);dirty=ui.event(e)||dirty||e.type==SDL_EVENT_WINDOW_EXPOSED||e.type==SDL_EVENT_USER;
                        }while(SDL_PollEvent(&e));
                    }
                    auto now=SDL_GetTicks();animating=ui.animate(animating?static_cast<float>(now-prev)/1000.f:0.001f);prev=now;
                    if(running&&(dirty||animating||frames)){
                        const auto before=SDL_GetTicks();draw();if(frames&&++presented>=frames)running=false;
                        if(vsync&&animating){const auto spent=SDL_GetTicks()-before;if(spent<static_cast<Uint64>(interval/2))SDL_Delay(static_cast<Uint32>(std::max(1,interval/2-static_cast<int>(spent))));}
                    }
                }
            }
            if(show_stats){auto st=c.stats();std::cout<<"Glyph uploads: "<<st.glyph_uploads<<" batches: "<<st.glyph_batches<<" atlas pages: "<<st.atlas_pages<<" geometry: "<<st.geometry_calls<<std::endl;}
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=1;}
        if(renderer)SDL_DestroyRenderer(renderer);
        if(surface)SDL_DestroySurface(surface);
        if(window)SDL_DestroyWindow(window);
        SDL_Quit();return rc;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
}
