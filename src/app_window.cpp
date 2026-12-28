#include "brow/app.hpp"
#include "brow/designer.hpp"
#include "brow/effects.hpp"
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
Color contrasting(Color bg){
    auto channel=[](float v){v/=255.f;return v<=0.04045f?v/12.92f:std::pow((v+0.055f)/1.055f,2.4f);};
    float lum=0.2126f*channel(bg.r)+0.7152f*channel(bg.g)+0.0722f*channel(bg.b);
    return lum>0.179f?Color{13,17,22}:Color{255,255,255};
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
    std::size_t focus=none,pressed=none,editing=none,popup=none,popup_first=0,popup_choice=0,capturing=none;
    std::size_t drag_scroll=none,previous_modal_focus=none;bool dragging_scroll=false,modal_active=false;float drag_origin=0,drag_value=0,saved_root_scroll=0;
    std::string error,composition;TextBuffer editor;Canvas* canvas=nullptr;std::size_t visual_text_start=0;
    std::uint64_t edit_revision=0;
    int ime_offset_x=0;
    std::function<Json(std::string,std::optional<Json>,std::uint64_t)> dispatch;
    std::vector<Motion> hover,press_motion;
    std::vector<Tween> visual;
    WidgetLayout layout;
    std::vector<bool> laid_out,enabled_cache;
    Json snap,layout_key;int last_width=-1,last_height=-1;
    explicit Window(App& a,SDL_Window* w,int x,int y):app(a),window(w),width(x),height(y),hover(a.widgets().size()),press_motion(a.widgets().size()),visual(a.widgets().size()){refresh();for(std::size_t i=0;i<visual.size();++i)visual[i].retarget(visual_target(i),0);}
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
    void refresh(){
        app.update_theme(!window||SDL_GetSystemTheme()!=SDL_SYSTEM_THEME_LIGHT);
        snap=app.snapshot();Json key(::Json::arrayValue);key.append(t().to_json());
        // Only layout-affecting state belongs in the cache key. Slider changes,
        // text edits, and value-only updates no longer reflow the whole tree.
        for(const auto& w:app.widgets()){
            if(!w.visible_key.empty()){auto it=app.kernel().state().find(w.visible_key);key.append(it!=app.kernel().state().end()&&it->second==w.visible_value);}
            if(w.kind==WidgetKind::List||w.kind==WidgetKind::Table||w.kind==WidgetKind::Tree)key.append(app.kernel().state().at(w.state).size());
        }
        if(key!=layout_key||last_width!=width||last_height!=height){
            layout=layout_widgets(app.widgets(),app.kernel().state(),viewport(),t());
            bool new_modal=std::any_of(layout.placements.begin(),layout.placements.end(),[&](auto p){return widget(p.widget).kind==WidgetKind::Dialog;});
            if(new_modal&&!modal_active){saved_root_scroll=scrolling.root_offset();previous_modal_focus=focus;}
            scrolling.sync(layout,app.widgets().size(),viewport());
            if(new_modal&&!modal_active){scrolling.jump(none,0);focus=none;}
            else if(!new_modal&&modal_active){scrolling.jump(none,saved_root_scroll);focus=previous_modal_focus;}
            modal_active=new_modal;
            laid_out.assign(app.widgets().size(),false);for(auto p:layout.placements)laid_out[p.widget]=true;
            layout_key=std::move(key);last_width=width;last_height=height;
        }
        std::map<std::string,bool> enabled_actions;for(const auto& a:snap["actions"])enabled_actions[a["id"].asString()]=a["enabled"].asBool();
        enabled_cache.assign(app.widgets().size(),false);for(std::size_t i=0;i<enabled_cache.size();++i)enabled_cache[i]=laid_out[i]&&is_interactive(widget(i).kind)&&enabled_actions[widget(i).action];
        if(focus!=none&&!enabled(focus))focus=none;
        if(modal_active&&focus==none){for(std::size_t i=0;i<enabled_cache.size();++i)if(enabled(i)){focus=i;ensure_visible(i);break;}}
        if(popup!=none&&!enabled(popup))popup=none;
        if(pressed!=none&&!enabled(pressed))pressed=none;
        if(capturing!=none&&!enabled(capturing))capturing=none;
        if(editing!=none&&!enabled(editing)){editing=none;composition.clear();if(window)SDL_StopTextInput(window);}
        for(std::size_t i=0;i<visual.size();++i){float v=visual_target(i);if(v!=visual[i].target)visual[i].retarget(v,t().reduced_motion||(pressed==i&&widget(i).kind==WidgetKind::Slider)?0:t().motion);}
    }
    Rect rect(std::size_t i)const{return scrolling.rect(i);}
    bool enabled(std::size_t i)const{return i<enabled_cache.size()&&enabled_cache[i];}
    void ensure_visible(std::size_t i){scrolling.ensure_visible(i);}
    void result(const Json& j){error=j["ok"].asBool()?"":j["error"]["message"].asString();refresh();}
    Json input_value(std::size_t i,Json v,std::uint64_t rev){return dispatch?dispatch(widget(i).id,std::move(v),rev):app.input(widget(i).id,std::move(v),rev);}
    void set(std::size_t i,Json v){result(input_value(i,std::move(v),app.kernel().revision()));}
    void toggle(std::size_t i){result(dispatch?dispatch(widget(i).id,std::nullopt,app.kernel().revision()):app.activate(widget(i).id));}
    bool close_edit(bool commit){
        if(editing==none)return true;
        if(commit&&editor.text()!=value(widget(editing)).asString()){auto j=input_value(editing,editor.text(),edit_revision);result(j);if(!j["ok"].asBool())return false;}
        editing=none;composition.clear();if(window)SDL_StopTextInput(window);return true;
    }
    void start_edit(std::size_t i){if(editing==i)return;if(!close_edit(true))return;editing=i;editor.reset(value(widget(i)).asString());visual_text_start=0;edit_revision=app.kernel().revision();if(window)SDL_StartTextInput(window);}
    void insert(std::string_view s){
        if(editing==none)return;
        std::string clean;for(unsigned char c:s){if(c>=32&&c!=127)clean+=static_cast<char>(c);else if(widget(editing).kind==WidgetKind::Multiline&&(c=='\n'||c=='\t'))clean+=static_cast<char>(c);}
        editor.insert(clean);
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
        if(value(w).asInt()!=val)set(i,static_cast<int>(val));
    }
    void choose(std::size_t i,int delta){
        const auto& w=widget(i);auto it=std::find(w.options.begin(),w.options.end(),value(w).asString());
        int n=static_cast<int>(w.options.size()), index=it==w.options.end()?0:static_cast<int>(it-w.options.begin());
        set(i,w.options[static_cast<std::size_t>((index+n+delta)%n)]);
    }
    float popup_row()const{return std::max({29.f,t().row_height,float(t().font+10)});}
    std::size_t popup_rows()const{return static_cast<std::size_t>(std::clamp(std::floor(viewport().h/popup_row()),1.f,8.f));}
    Rect popup_box()const{
        auto r=rect(popup);float h=popup_row()*static_cast<float>(std::min(popup_rows(),widget(popup).options.size()));
        auto v=viewport();float y=r.y+r.h+h<=v.y+v.h?r.y+r.h:std::max(v.y,r.y-h);
        return {r.x,std::clamp(y,v.y,std::max(v.y,v.y+v.h-h)),r.w,h};
    }
    void open_popup(std::size_t i){
        popup=i;const auto& opts=widget(i).options;auto found=std::find(opts.begin(),opts.end(),value(widget(i)).asString());
        popup_choice=found==opts.end()?0:static_cast<std::size_t>(found-opts.begin());
        popup_first=popup_choice>=popup_rows()?popup_choice-popup_rows()+1:0;
    }
    void popup_move(int delta){
        auto n=widget(popup).options.size();popup_choice=static_cast<std::size_t>(std::clamp(static_cast<long long>(popup_choice)+delta,0ll,static_cast<long long>(n-1)));
        if(popup_choice<popup_first)popup_first=popup_choice;
        else if(popup_choice>=popup_first+popup_rows())popup_first=popup_choice-popup_rows()+1;
    }
    void select_popup(){auto p=popup;auto choice=popup_choice;popup=none;set(p,widget(p).options[choice]);}
    struct Bar{Rect track,thumb;float max;std::size_t id;};
    Bar bar(std::size_t id)const{
        auto v=viewport();float max=scrolling.root_maximum(),pos=scrolling.root_offset();
        if(id!=none){v=scrolling.view(id);max=scrolling.maximum(id);pos=scrolling.position(id);}
        Rect track{id==none?float(width-12):v.x+v.w-7,v.y,id==none?8.f:7.f,v.h};
        float h=v.h<=0?0:std::min(v.h,std::max(16.f,v.h*v.h/(v.h+max)));
        return {track,{track.x+1,track.y+(max>0?(v.h-h)*pos/max:0),track.w-2,h},max,id};
    }
    bool start_scroll_drag(float x,float y){
        auto start=[&](Bar b,Rect clip){
            auto hitbox=intersect({b.track.x-4,b.track.y,b.track.w+8,b.track.h},clip);
            if(b.max<=0||hitbox.w<=0||hitbox.h<=0||!hitbox.contains(x,y))return false;
            float gap=b.track.h-b.thumb.h;
            if(gap<=0)return false;
            dragging_scroll=true;drag_scroll=b.id;drag_origin=y;
            if(y<b.thumb.y||y>b.thumb.y+b.thumb.h){float fraction=(y-b.track.y-b.thumb.h/2)/gap;scrolling.jump(b.id,fraction*b.max);}
            drag_value=b.id==none?scrolling.root_offset():scrolling.position(b.id);return true;
        };
        if(start(bar(none),{float(width-16),viewport().y,16,viewport().h}))return true;
        for(auto it=layout.scroll_regions.begin();it!=layout.scroll_regions.end();++it)if(start(bar(it->widget),scrolling.region_clip(it->widget)))return true;
        return false;
    }
    void drag_bar(float y){
        auto b=bar(drag_scroll);float span=b.track.h-b.thumb.h;if(span>0)scrolling.jump(drag_scroll,drag_value+(y-drag_origin)*b.max/span);
    }
    void activate(std::size_t i,float x){
        const auto& w=widget(i);
        switch(w.kind){
        case WidgetKind::Text:case WidgetKind::Multiline:start_edit(i);break;
        case WidgetKind::Keybind:capturing=i;break;
        case WidgetKind::Slider:slider(i,x);break;
        case WidgetKind::Number:change_number(i,x<rect(i).x+rect(i).w/2?-1:1);break;
        case WidgetKind::Select:open_popup(i);break;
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
        for(std::size_t i=0;i<hover.size();++i){float target=i==hot?1.f:0.f;changed|=hover[i].advance(target,dt,t().motion,t().reduced_motion);changed|=hover[i].value!=target;float down=i==pressed?1.f:0.f;changed|=press_motion[i].advance(down,dt,t().motion*0.55f,t().reduced_motion);changed|=press_motion[i].value!=down;}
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
        const float header=t().font+18.f,rowh=std::max(t().row_height,float(t().font+6));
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
            }else if(k==WidgetKind::Custom){
                c.outline(r,t().radius,border,surface);c.text(r.x+10,r.y+6,w.label,t().font,ink,true);
                Rect area{r.x+10,r.y+t().font+14,std::max(0.f,r.w-20),std::max(0.f,r.h-t().font-24)};
                c.clip(intersect(clip,area));
                if(area.w>0&&area.h>0)try{if(auto* painter=app.custom_painter(w.id))(*painter)(c,area,app.kernel().state(),t());}
                catch(const std::exception&){c.clip(clip);c.text(r.x+10,area.y,"Custom painter failed",13,color(t().danger));}
            }else if(k==WidgetKind::Icon){c.text(r.x+8,r.y+6,w.asset,t().font+4,accent,true);c.text(r.x+42,r.y+10,w.label,t().font,ink);}
            else if(k==WidgetKind::Image){c.text(r.x+8,r.y+4,w.label,t().font,ink);if(!c.image({r.x+8,r.y+27,std::max(1.f,r.w-16),std::max(1.f,r.h-35)},w.asset))c.text(r.x+8,r.y+32,"Image unavailable",13,muted);}
            else if(k==WidgetKind::Separator)c.line(r.x,r.y+r.h/2,r.x+r.w,r.y+r.h/2,border);
            else if(k==WidgetKind::List||k==WidgetKind::Table||k==WidgetKind::Tree||k==WidgetKind::Chart){c.rounded(r,t().radius,surface);paint_data(c,w,r,clip);}
            else{
                bool on=enabled(i);auto fill=mix(surface,accent,hover[i].value*0.11f+press_motion[i].value*0.13f);
                auto fg=(!on&&is_interactive(k))?muted:ink,edge=border;
                if(k==WidgetKind::Button){
                    if(on&&(w.variant==Variant::Primary||w.variant==Variant::Danger)){
                        auto base=w.variant==Variant::Danger?color(t().danger):accent;
                        fill=mix(base,bg,press_motion[i].value*0.18f);fg=contrasting(fill);edge=fill;
                    }else if(w.variant==Variant::Quiet){fill=mix(bg,surface,hover[i].value+press_motion[i].value);edge=fill;}
                }
                c.outline(r,t().radius,i==focus&&on?accent:edge,fill,i==focus&&on?t().focus_width:1);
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
                    std::string str=editing==i?editor.text():value(w).asString();
                    const auto cursor=editor.cursor();
                    std::size_t start=0;float y=r.y+20;
                    // Show caret-containing line, clipping long lines horizontally.
                    if(editing==i&&k==WidgetKind::Text){auto boundaries=grapheme_boundaries(std::string_view(str).substr(0,cursor));std::size_t lo=0,hi=boundaries.size()-1;
                        while(lo<hi){auto mid=(lo+hi)/2;auto at=boundaries[mid];if(c.measure(std::string_view(str).substr(at,cursor-at),t().font)>r.w-22)lo=mid+1;else hi=mid;}
                        start=boundaries[lo];}
                    if(editing==i&&k==WidgetKind::Multiline){
                        auto line=static_cast<std::size_t>(std::count(str.begin(),str.begin()+static_cast<std::ptrdiff_t>(cursor),'\n'));
                        auto visible=static_cast<std::size_t>(std::max(1.f,std::floor((r.h-20)/(t().font+4))));
                        if(line>=visible){for(std::size_t j=0;j<line-visible+1;++j){auto next=str.find('\n',start);if(next==std::string::npos)break;start=next+1;}}
                    }
                    if(editing==i)visual_text_start=start;
                    do{
                        auto end=str.find('\n',start);if(end==std::string::npos)end=str.size();
                        if(editing==i&&editor.has_selection()){
                            auto [a,b]=editor.selection();auto l=std::max(a,start),rr=std::min(b,end);
                            if(l<rr){float x1=c.measure(std::string_view(str).substr(start,l-start),t().font,false,w.json_highlight),x2=c.measure(std::string_view(str).substr(start,rr-start),t().font,false,w.json_highlight);c.rect({r.x+10+x1,y,std::max(1.f,x2-x1),float(t().font+3)},mix(surface,accent,0.38f));}
                        }
                        auto line=std::string_view(str).substr(start,end-start);
                        if(w.json_highlight){
                            for(auto token:json_spans(line)){
                                Color tone=fg;
                                switch(token.kind){
                                case JsonToken::Key:tone=accent;break;
                                case JsonToken::String:tone=mix(fg,{104,193,125},0.65f);break;
                                case JsonToken::Number:tone=mix(fg,{243,173,95},0.65f);break;
                                case JsonToken::Literal:tone=mix(fg,{153,122,243},0.65f);break;
                                case JsonToken::Punctuation:tone=muted;break;
                                case JsonToken::Invalid:tone=color(t().danger);break;
                                default:break;
                                }
                                float xx=r.x+10+c.measure(line.substr(0,token.start),t().font,false,true);
                                c.text(xx,y,line.substr(token.start,token.length),t().font,tone,false,true);
                            }
                        }else c.text(r.x+10,y,line,t().font,fg);
                        if(editing==i&&cursor>=start&&cursor<=end){
                            float xx=r.x+10+c.measure(std::string_view(str).substr(start,cursor-start),t().font,false,w.json_highlight);
                            if(!composition.empty()){c.text(xx,y,composition,t().font,accent);float cw=c.measure(composition,t().font);c.line(xx,y+t().font+2,xx+cw,y+t().font+2,accent);}
                            c.line(xx,y,xx,y+t().font+2,accent);
                            if(window){SDL_Rect area{static_cast<int>(r.x)+ime_offset_x,static_cast<int>(y),static_cast<int>(r.w),t().font+5};SDL_SetTextInputArea(window,&area,static_cast<int>(xx-r.x));}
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
                    float x=k==WidgetKind::Button?std::max(r.x+8,r.x+(r.w-c.measure(label,t().font,true))*0.5f):r.x+10;
                    c.text(x,r.y+(r.h-t().font)*0.5f-1,label,t().font,fg,k==WidgetKind::Button);
                }
            }
            c.reset_clip();
        }
        for(const auto& reg:layout.scroll_regions){
            auto b=bar(reg.widget);auto clip=scrolling.region_clip(reg.widget);
            if(b.max>0&&clip.w>0&&clip.h>0){c.clip(clip);c.rounded(b.track,3,mix(bg,border,0.3f));c.rounded(b.thumb,3,mix(border,accent,0.6f));c.reset_clip();}
        }
        if(max_scroll()>0){auto b=bar(none);c.rounded(b.track,4,mix(bg,border,0.3f));c.rounded(b.thumb,4,mix(border,accent,0.7f));}
        if(popup!=none){auto box=popup_box();c.outline(box,t().radius,accent,bg);auto& w=widget(popup);
            for(std::size_t j=0;j<popup_rows()&&popup_first+j<w.options.size();++j){
                Rect r{box.x,box.y+popup_row()*j,box.w,popup_row()};auto& option=w.options[popup_first+j];c.clip(r);
                if(popup_first+j==popup_choice||r.contains(mx,my))c.rounded({r.x+3,r.y+2,r.w-6,r.h-4},4,surface);
                c.text(r.x+10,r.y+(r.h-t().font)*0.5f-1,option,t().font,option==value(w).asString()?accent:ink);c.reset_clip();
            }
        }else{
            auto i=hit(mx,my);if(i!=none&&!widget(i).tooltip.empty()){
                auto tip=widget(i).tooltip;c.clip({16,height-33.f,width-32.f,31});c.text(16,height-30.f,tip,13,muted);c.reset_clip();return;
            }
        }
        c.clip({16,height-33.f,width-32.f,31});c.text(16,height-30.f,error.empty()?"Revision "+std::to_string(app.kernel().revision()):error,13,error.empty()?muted:color(t().danger));c.reset_clip();
    }
    void mouse_caret(float x,float y,bool extend){
        if(editing==none||!canvas)return;
        const auto& str=editor.text();auto r=rect(editing);std::size_t start=std::min(visual_text_start,str.size());
        if(widget(editing).kind==WidgetKind::Multiline){
            auto row=static_cast<int>(std::max(0.f,(y-r.y-20)/(t().font+4)));
            for(int j=0;j<row;++j){auto p=str.find('\n',start);if(p==std::string::npos)break;start=p+1;}
        }
        auto end=str.find('\n',start);if(end==std::string::npos)end=str.size();
        auto line=std::string_view(str).substr(start,end-start);auto bs=grapheme_boundaries(line);
        std::size_t lo=0,hi=bs.size()-1;float local=std::max(0.f,x-r.x-10);
        while(lo<hi){auto mid=(lo+hi)/2;float a=canvas->measure(line.substr(0,bs[mid]),t().font,false,widget(editing).json_highlight),b=canvas->measure(line.substr(0,bs[mid+1]),t().font,false,widget(editing).json_highlight);if(local>(a+b)*0.5f)lo=mid+1;else hi=mid;}
        editor.move(start+bs[lo],extend);
    }
    bool accessible(std::size_t id,AccessibleAction action,std::string_view argument){
        if(id==0||!enabled(id-1))return false;
        auto i=id-1;const auto& w=widget(i);
        if(!close_edit(true))return false;
        error.clear();focus=i;ensure_visible(i);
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
        if(e.type==SDL_EVENT_MOUSE_MOTION){mx=e.motion.x;my=e.motion.y;if(dragging_scroll){drag_bar(my);return true;}if(pressed!=none&&widget(pressed).kind==WidgetKind::Slider&&enabled(pressed))slider(pressed,mx);else if(pressed!=none&&pressed==editing)mouse_caret(mx,my,true);return true;}
        if(e.type==SDL_EVENT_MOUSE_WHEEL){mx=e.wheel.mouse_x;my=e.wheel.mouse_y;const float wy=e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-e.wheel.y:e.wheel.y;if(popup!=none){auto n=widget(popup).options.size();auto max=n>popup_rows()?n-popup_rows():0;auto offset=static_cast<long long>(popup_first)-(wy>0?1:wy<0?-1:0);popup_first=static_cast<std::size_t>(std::clamp(offset,0ll,static_cast<long long>(max)));}else scrolling.wheel(mx,my,-wy*48.f);return true;}
        if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&e.button.button==SDL_BUTTON_LEFT){
            mx=e.button.x;my=e.button.y;
            if(popup!=none){auto b=popup_box();auto p=popup;popup=none;if(b.contains(mx,my)){auto idx=popup_first+static_cast<std::size_t>((my-b.y)/popup_row());if(idx<widget(p).options.size())set(p,widget(p).options[idx]);}return true;}
            if(start_scroll_drag(mx,my)){pressed=none;return true;}
            pressed=hit(mx,my);if(capturing!=pressed)capturing=none;if(editing!=pressed&&!close_edit(true)){pressed=none;return true;}focus=pressed;
            if(pressed!=none&&widget(pressed).kind==WidgetKind::Slider)slider(pressed,mx);
            else if(pressed!=none&&text_widget(widget(pressed).kind)){start_edit(pressed);mouse_caret(mx,my,(SDL_GetModState()&SDL_KMOD_SHIFT)!=0);if(e.button.clicks>=2)editor.select_all();}
            return true;
        }
        if(e.type==SDL_EVENT_MOUSE_BUTTON_UP&&e.button.button==SDL_BUTTON_LEFT){
            if(dragging_scroll){dragging_scroll=false;return true;}
            auto i=hit(e.button.x,e.button.y);if(i!=none&&i==pressed&&widget(i).kind!=WidgetKind::Slider)activate(i,e.button.x);pressed=none;return true;
        }
        if(e.type==SDL_EVENT_TEXT_EDITING&&editing!=none){composition=e.edit.text?e.edit.text:"";return true;}
        if(e.type==SDL_EVENT_TEXT_INPUT&&editing!=none){composition.clear();insert(e.text.text);return true;}
        if(e.type==SDL_EVENT_WINDOW_FOCUS_LOST){dragging_scroll=false;pressed=none;popup=none;capturing=none;close_edit(true);return true;}
        if(e.type==SDL_EVENT_SYSTEM_THEME_CHANGED){refresh();return true;}
        if(e.type!=SDL_EVENT_KEY_DOWN)return false;
        auto key=e.key.key;bool ctrl=(e.key.mod&SDL_KMOD_CTRL)!=0;
#ifdef __APPLE__
        ctrl=ctrl||(e.key.mod&SDL_KMOD_GUI)!=0;
#endif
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
            if(ctrl&&key==SDLK_A){editor.select_all();return true;}
            if(ctrl&&key==SDLK_Z){if(e.key.mod&SDL_KMOD_SHIFT)editor.redo();else editor.undo();return true;}
            if(ctrl&&key==SDLK_Y){editor.redo();return true;}
            if(ctrl&&(key==SDLK_C||key==SDLK_X)){if(editor.has_selection()){SDL_SetClipboardText(editor.selected_text().c_str());if(key==SDLK_X)editor.erase(true);}return true;}
            if(ctrl&&key==SDLK_V){char* text=SDL_GetClipboardText();if(text){insert(text);SDL_free(text);}return true;}
            if(key==SDLK_BACKSPACE||key==SDLK_DELETE){editor.erase(key==SDLK_BACKSPACE);return true;}
            const bool extend=(e.key.mod&SDL_KMOD_SHIFT)!=0;
            if(key==SDLK_LEFT||key==SDLK_RIGHT){editor.horizontal(key==SDLK_LEFT?-1:1,extend);return true;}
            if(key==SDLK_UP||key==SDLK_DOWN){editor.vertical(key==SDLK_UP?-1:1,extend);return true;}
            if(key==SDLK_HOME||key==SDLK_END){if(key==SDLK_HOME)editor.home(ctrl,extend);else editor.end(ctrl,extend);return true;}
            return false;
        }
        if(popup!=none){
            if(key==SDLK_ESCAPE){popup=none;return true;}
            if(key==SDLK_DOWN||key==SDLK_UP||key==SDLK_HOME||key==SDLK_END){popup_move(key==SDLK_DOWN?1:key==SDLK_UP?-1:key==SDLK_HOME?-1000:1000);return true;}
            if(!e.key.repeat&&(key==SDLK_RETURN||key==SDLK_SPACE)){select_popup();return true;}
        }
        if(key==SDLK_PAGEUP||key==SDLK_PAGEDOWN){scrolling.page_from(focus,key==SDLK_PAGEUP?-1:1);return true;}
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
            else if(k==WidgetKind::Select){open_popup(focus);}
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

namespace {
struct DesignerPane {
    App& editor;SDL_Window* window;Canvas& canvas;Compositor compositor;
    std::filesystem::path base;
    std::unique_ptr<App> model;std::unique_ptr<Window> preview;
    std::unique_ptr<Layer> left_layer,right_layer;
    PreviewDebugger debugger;
    std::string observed,diagnostic,drag_id,drag_kind,selected;
    bool seen=false,valid=false,right_focus=false,dragging=false;
    float mouse_x=0,mouse_y=0,origin_x=0,origin_y=0;
    int full_w,full_h,left_w,right_w,preview_h;
    DesignerPane(App& e,SDL_Window* w,Canvas& c,int width,int height,std::filesystem::path path)
        :editor(e),window(w),canvas(c),compositor(c),base(std::move(path)){resize(width,height);}
    void resize(int width,int height){
        full_w=width;full_h=height;left_w=std::max(1,width*57/100);right_w=std::max(1,width-left_w);preview_h=std::max(1,height-190);
        left_layer.reset();right_layer.reset();
        if(preview){preview->width=right_w;preview->height=preview_h;preview->ime_offset_x=left_w;preview->refresh();}
    }
    bool design()const{return editor.kernel().state().at("design").asBool();}
    std::string draft(const Window& ui)const{
        if(ui.editing!=none&&ui.widget(ui.editing).id=="source")return ui.editor.text();
        return editor.kernel().state().at("source").asString();
    }
    bool sync(Window& ui,bool force=false){
        auto source=draft(ui);if(!force&&seen&&observed==source)return false;seen=true;observed=source;
        try{
            auto next=build_project(parse_json(source,editor_source_limit),[](std::string_view,State&,const Json&)->Error{return {"HOST_UNAVAILABLE","","Run host actions through the SDK"};},base);
            if(preview&&preview->editing!=none&&window)SDL_StopTextInput(window);
            preview.reset();model=std::move(next);preview=std::make_unique<Window>(*model,window,right_w,preview_h);
            preview->canvas=&canvas;preview->ime_offset_x=left_w;
            preview->dispatch=[this](std::string id,std::optional<Json> v,std::uint64_t rev){
                debugger.paused=editor.kernel().state().at("paused").asBool();debugger.breakpoint=editor.kernel().state().at("breakpoint").asString();
                return debugger.dispatch(*model,std::move(id),std::move(v),rev);
            };
            debugger.clear();valid=true;diagnostic.clear();
        }catch(const std::exception& e){valid=false;diagnostic=e.what();}
        return true;
    }
    std::size_t target(float x,float y)const{
        if(!preview||!valid||x<left_w||y<0||y>=preview_h)return none;
        for(auto it=preview->layout.placements.rbegin();it!=preview->layout.placements.rend();++it)
            if(preview->scrolling.clipping(it->widget).contains(x-left_w,y))return it->widget;
        return none;
    }
    void choose(Window& ui,const std::string& id){
        selected=id;editor.input("selected",id,editor.kernel().revision());editor.activate("select");ui.refresh();
    }
    void drop(Window& ui){
        if(!valid||!preview)return;
        auto i=target(mouse_x,mouse_y);std::string dst;DropMode mode=DropMode::Inside;
        if(i!=none){
            const auto& w=preview->widget(i);dst=w.id;auto box=preview->rect(i);
            if(!is_container(w.kind)||mouse_y<box.y+box.h*.23f||mouse_y>box.y+box.h*.77f)mode=mouse_y<box.y+box.h*.5f?DropMode::Before:DropMode::After;
        }
        try{
            if(!ui.close_edit(true))return;
            auto source=editor.kernel().state().at("source").asString();auto j=parse_json(source,editor_source_limit);
            drop_editor_widget(j,drag_id,drag_kind,dst,mode);auto formatted=format_project(j);
            if(formatted.size()>editor_source_limit)throw std::invalid_argument("Editor source limit exceeded");
            auto result=editor.input("source",formatted,editor.kernel().revision());if(!result["ok"].asBool())throw std::runtime_error(result["error"]["message"].asString());
            editor.activate("validate");ui.refresh();sync(ui);
        }catch(const std::exception& e){editor.input("internal.status",std::string(e.what()),editor.kernel().revision());ui.refresh();}
    }
    bool event(Window& ui,SDL_Event& e){
        if(e.type==SDL_EVENT_MOUSE_MOTION){mouse_x=e.motion.x;mouse_y=e.motion.y;if(!drag_id.empty()||!drag_kind.empty()){
            if(std::abs(mouse_x-origin_x)+std::abs(mouse_y-origin_y)>7)dragging=true;
            if(dragging)return true;
        }}
        if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&e.button.button==SDL_BUTTON_LEFT){
            mouse_x=origin_x=e.button.x;mouse_y=origin_y=e.button.y;drag_id.clear();drag_kind.clear();dragging=false;
            bool right=mouse_x>=left_w&&mouse_y<preview_h;
            if(right!=right_focus){if(right){if(!ui.close_edit(true))return true;sync(ui);}else if(preview&&!preview->close_edit(true))return true;right_focus=right;}
            if(right&&design()){
                auto i=target(mouse_x,mouse_y);if(i!=none){drag_id=preview->widget(i).id;choose(ui,drag_id);}return true;
            }
            if(!right&&design()){
                auto i=ui.hit(mouse_x,mouse_y);if(i!=none&&ui.widget(i).id=="add")drag_kind=editor.kernel().state().at("palette").asString();
            }
        }
        if(e.type==SDL_EVENT_MOUSE_BUTTON_UP&&e.button.button==SDL_BUTTON_LEFT){
            mouse_x=e.button.x;mouse_y=e.button.y;
            if(dragging){if(mouse_x>=left_w&&mouse_y<preview_h)drop(ui);dragging=false;drag_id.clear();drag_kind.clear();ui.pressed=none;return true;}
            drag_id.clear();drag_kind.clear();
        }
        if(e.type==SDL_EVENT_WINDOW_FOCUS_LOST){dragging=false;drag_id.clear();drag_kind.clear();if(preview)preview->event(e);return ui.event(e);}
        bool mouse=e.type==SDL_EVENT_MOUSE_MOTION||e.type==SDL_EVENT_MOUSE_BUTTON_DOWN||e.type==SDL_EVENT_MOUSE_BUTTON_UP||e.type==SDL_EVENT_MOUSE_WHEEL;
        float x=e.type==SDL_EVENT_MOUSE_WHEEL?e.wheel.mouse_x:e.type==SDL_EVENT_MOUSE_MOTION?e.motion.x:mouse_x;
        float y=e.type==SDL_EVENT_MOUSE_WHEEL?e.wheel.mouse_y:e.type==SDL_EVENT_MOUSE_MOTION?e.motion.y:mouse_y;
        if(mouse&&(x>=left_w||(preview&&!design()&&preview->pressed!=none&&e.type!=SDL_EVENT_MOUSE_BUTTON_DOWN))){
            if(!preview||(y>=preview_h&&preview->pressed==none))return true;
            if(design()&&e.type!=SDL_EVENT_MOUSE_WHEEL)return true;
            if(!valid)return true;
            if(e.type==SDL_EVENT_MOUSE_MOTION)e.motion.x-=left_w;else if(e.type==SDL_EVENT_MOUSE_WHEEL)e.wheel.mouse_x-=left_w;else e.button.x-=left_w;
            return preview->event(e);
        }
        if(!mouse&&right_focus&&preview&&!design()&&valid)return preview->event(e);
        return ui.event(e);
    }
    bool commands(Window& ui){
        auto cmd=editor.kernel().state().at("command").asString();
        if(cmd=="step"||cmd=="preview"||cmd=="reset_preview"){
            if(cmd=="step"&&preview){preview->result(debugger.step(*model));}
            else if(cmd!="step")sync(ui,true);
            editor.activate("internal.clear");ui.refresh();return true;
        }return false;
    }
    bool animate(float dt){return preview&&preview->animate(dt);}
    void draw(Window& ui){
        sync(ui);
        if(!left_layer)left_layer=std::make_unique<Layer>(canvas.native_renderer(),left_w,full_h);
        if(!right_layer)right_layer=std::make_unique<Layer>(canvas.native_renderer(),right_w,preview_h);
        compositor.paint(*left_layer,[&](Canvas& c){ui.draw(c);});
        if(preview)compositor.paint(*right_layer,[&](Canvas& c){
            preview->draw(c);
            if(design()){
                auto outline=[&](Rect r,Color col){if(r.w<=0||r.h<=0)return;c.line(r.x,r.y,r.x+r.w,r.y,col);c.line(r.x,r.y,r.x,r.y+r.h,col);c.line(r.x+r.w,r.y,r.x+r.w,r.y+r.h,col);c.line(r.x,r.y+r.h,r.x+r.w,r.y+r.h,col);};
                for(const auto& p:preview->layout.placements)if(preview->widget(p.widget).id==selected)outline(preview->scrolling.clipping(p.widget),{124,235,200});
                if(dragging){auto i=target(mouse_x,mouse_y);if(i!=none)outline(preview->scrolling.clipping(i),{102,180,255});}
            }
        });
        canvas.clear({16,20,27});compositor.composite(*left_layer,{0,0,float(left_w),float(full_h)});
        if(preview)compositor.composite(*right_layer,{float(left_w),0,float(right_w),float(preview_h)});
        canvas.line(float(left_w),0,float(left_w),float(full_h),{62,76,92});
        auto x=float(left_w)+12,y=float(preview_h)+12;
        canvas.clip({float(left_w),float(preview_h),float(right_w),190});
        canvas.text(x,y,design()?"DESIGN  ·  Drag palette or widgets":"LIVE PREVIEW  ·  Interact with controls",14,{124,235,200},true);
        canvas.text(x,y+25,!valid?"Draft invalid; showing last valid preview":debugger.pending()?"Paused before action — Step to commit":"Debugger: revision "+std::to_string(model?model->kernel().revision():0),13,{238,244,253});
        if(!valid)canvas.text(x,y+49,diagnostic,12,{247,126,138});
        else if(!debugger.events().empty()){
            const auto& ev=debugger.events().back();canvas.text(x,y+49,ev.action+"  "+std::to_string(ev.before)+" → "+std::to_string(ev.after)+(ev.result["ok"].asBool()?"  OK":"  rejected"),13,{238,244,253});
            if(!ev.result["ok"].asBool())canvas.text(x,y+71,ev.result["error"]["message"].asString(),12,{247,126,138});
            canvas.text(x,y+93,encode(ev.changes),12,{151,166,188},false,true);
            canvas.text(x,y+117,"Trace: "+std::to_string(debugger.events().size())+" actions",12,{151,166,188});
        }
        if(valid&&model){Json state(::Json::objectValue);for(const auto& [k,v]:model->kernel().state())state[k]=v;canvas.text(x,y+140,"State: "+encode(state),12,{151,166,188},false,true);}
        canvas.reset_clip();
        if(dragging){auto label=drag_id.empty()?drag_kind:drag_id;auto r=Rect{std::clamp(mouse_x+10,0.f,std::max(0.f,float(full_w)-180)),std::clamp(mouse_y+10,0.f,std::max(0.f,float(full_h)-32)),180,32};canvas.rounded(r,7,{40,67,83});canvas.text(r.x+8,r.y+7,label,14,{238,244,253});}
    }
};
}
#ifdef BROW_WIDGET_TESTING
int designer_input_smoke_test(){
    if(!SDL_Init(0))return 1;
    auto* surface=SDL_CreateSurface(1440,850,SDL_PIXELFORMAT_RGBA32);
    auto* renderer=surface?SDL_CreateSoftwareRenderer(surface):nullptr;
    int rc=0;
    try{
        if(!renderer)throw std::runtime_error("software renderer unavailable");
        Canvas canvas(renderer);auto editor=editor_model(format_project(starter_project()));
        DesignerPane pane(*editor,nullptr,canvas,1440,850,{});
        Window ui(*editor,nullptr,pane.left_w,pane.full_h);ui.canvas=&canvas;
        pane.draw(ui);
        auto rect_for=[&](const std::string& id){for(std::size_t i=0;i<pane.model->widgets().size();++i)if(pane.model->widgets()[i].id==id)return pane.preview->rect(i);throw std::runtime_error("missing widget");};
        auto mouse=[&](Uint32 type,float x,float y){SDL_Event e{};e.type=type;if(type==SDL_EVENT_MOUSE_MOTION){e.motion.x=x;e.motion.y=y;}else{e.button.button=SDL_BUTTON_LEFT;e.button.x=x;e.button.y=y;}pane.event(ui,e);};
        auto count=rect_for("count"),inc=rect_for("inc");
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,pane.left_w+count.x+8,count.y+8);
        mouse(SDL_EVENT_MOUSE_MOTION,pane.left_w+inc.x+8,inc.y+2);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP,pane.left_w+inc.x+8,inc.y+2);
        auto flat=flatten_project(parse_json(editor->kernel().state().at("source").asString()));
        bool moved=false;for(const auto& w:flat["widgets"])if(w["id"].asString()=="count")moved=w["parent"].asString()=="buttons";
        if(!moved)throw std::runtime_error("drag did not reorder/reparent widget");
        editor->input("design",false,editor->kernel().revision());editor->input("paused",true,editor->kernel().revision());ui.refresh();
        inc=rect_for("inc");
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN,pane.left_w+inc.x+8,inc.y+8);mouse(SDL_EVENT_MOUSE_BUTTON_UP,pane.left_w+inc.x+8,inc.y+8);
        if(!pane.debugger.pending()||pane.model->kernel().state().at("count").asInt()!=0)throw std::runtime_error("pause failed");
        editor->activate("step");pane.commands(ui);
        if(pane.model->kernel().state().at("count").asInt()!=1)throw std::runtime_error("step failed");
        editor->input("source","{",editor->kernel().revision());pane.draw(ui);
        if(pane.valid||!pane.preview)throw std::runtime_error("last valid preview was lost");
        if(!SDL_RenderPresent(renderer))throw std::runtime_error(SDL_GetError());
    }catch(const std::exception& e){std::cerr<<"Designer input: "<<e.what()<<'\n';rc=2;}
    if(renderer)SDL_DestroyRenderer(renderer);if(surface)SDL_DestroySurface(surface);SDL_Quit();return rc;
}
#endif
static int run_impl(App&,int,char**,const std::function<bool(App&)>&,const std::filesystem::path*);
int run(App& app,int argc,char** argv){return run_until(app,argc,argv,{});}
int run_until(App& app,int argc,char** argv,const std::function<bool(App&)>& host){return run_impl(app,argc,argv,host,nullptr);}
int run_designer(App& app,int argc,char** argv,const std::function<bool(App&)>& host,const std::filesystem::path& base){return run_impl(app,argc,argv,host,&base);}

static int run_impl(App& app,int argc,char** argv,const std::function<bool(App&)>& host,const std::filesystem::path* designer_base){
    try{
        bool agent=false,list_backends=false,show_stats=false,no_vsync=false;Backend backend=Backend::Auto;unsigned frames=0;std::string screenshot_path;
        for(int i=1;i<argc;++i){std::string arg=argv[i];
            if(arg=="--help"){std::cout<<"Usage: application [--backend auto|vulkan|direct3d12|metal|software|legacy] [--theme FILE.json] [--high-contrast] [--reduce-motion] [--render-stats] [--frames N] [--no-vsync]\n       application --agent | --screenshot FILE.bmp | --list-backends\n";return 0;}
            else if(arg=="--agent"&&!agent)agent=true;
            else if(arg=="--backend"&&i+1<argc)backend=parse_backend(argv[++i]);
            else if(arg=="--list-backends")list_backends=true;
            else if(arg=="--render-stats")show_stats=true;
            else if(arg=="--no-vsync")no_vsync=true;
            else if(arg=="--reduce-motion")app.reduce_motion(true);
            else if(arg=="--high-contrast")app.theme(Theme::high_contrast());
            else if(arg=="--frames"&&i+1<argc){std::string number=argv[++i];std::size_t used=0;auto n=std::stoul(number,&used);if(used!=number.size()||n==0||n>10000)throw std::invalid_argument("invalid frame limit");frames=static_cast<unsigned>(n);}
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
        if(screenshot&&frames)throw std::invalid_argument("frame limit is for live rendering");
        if(screenshot&&backend!=Backend::Auto&&backend!=Backend::Software)throw std::invalid_argument("BMP screenshots use the software backend");
        int width=designer_base?1440:1000,height=designer_base?850:760;
        if(!SDL_Init(screenshot?0:SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
        SDL_Window* window=nullptr;SDL_Surface* surface=nullptr;SDL_Renderer* renderer=nullptr;int rc=0;bool vsync=false;
        try{
            if(screenshot){surface=SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32);if(surface)renderer=SDL_CreateSoftwareRenderer(surface);}
            else {window=SDL_CreateWindow(app.title().c_str(),width,height,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
                if(window){renderer=create_renderer(window,backend);SDL_SetWindowMinimumSize(window,designer_base?980:480,designer_base?600:320);if(renderer){const bool set=SDL_SetRenderVSync(renderer,no_vsync?0:1);vsync=!no_vsync&&set;}}
            }
            if(!renderer)throw std::runtime_error(SDL_GetError());
            if(show_stats){auto info=renderer_info(renderer);std::cout<<"Renderer: "<<info.renderer<<" GPU: "<<info.gpu_driver<<" Custom shaders: "<<info.custom_shaders<<" VSync: "<<vsync<<std::endl;}
            if(!SDL_SetRenderLogicalPresentation(renderer,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX))throw std::runtime_error(SDL_GetError());
            Canvas c(renderer);c.sync_pixel_scale(width,height);Window ui(app,window,designer_base?width*57/100:width,height);ui.canvas=&c;
            std::unique_ptr<DesignerPane> designer;if(designer_base)designer=std::make_unique<DesignerPane>(app,window,c,width,height,*designer_base);
            std::unique_ptr<NativeAccessibility> accessibility;
            try{accessibility=attach_accessibility(window,[&](std::size_t id,AccessibleAction a,std::string_view value){return ui.accessible(id,a,value);});}
            catch(const std::exception& e){std::cerr<<"Accessibility bridge: "<<e.what()<<'\n';}
            if(show_stats)std::cout<<"Native accessibility: "<<(accessibility?"active":"unavailable")<<std::endl;
            std::vector<double> timings;
            auto draw=[&]{auto start=SDL_GetPerformanceCounter();if(designer)designer->draw(ui);else ui.draw(c);if(accessibility)accessibility->update(accessibility_snapshot(app,ui.scrolling,ui.focus,ui.width,ui.height));if(!SDL_RenderPresent(renderer))throw std::runtime_error(SDL_GetError());
                if(show_stats&&frames)timings.push_back(1000.*(SDL_GetPerformanceCounter()-start)/SDL_GetPerformanceFrequency());
            };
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
                            if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED){if(host&&!ui.close_edit(true)){dirty=true;continue;}running=false;break;}
                            if(e.type==SDL_EVENT_WINDOW_RESIZED||e.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED||e.type==SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED){
                                SDL_GetWindowSize(window,&width,&height);SDL_SetRenderLogicalPresentation(renderer,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX);c.sync_pixel_scale(width,height);if(designer)designer->resize(width,height);ui.width=designer?designer->left_w:width;ui.height=height;ui.popup=none;ui.refresh();dirty=true;
                            }
                            SDL_ConvertEventToRenderCoordinates(renderer,&e);dirty=(designer?designer->event(ui,e):ui.event(e))||dirty||e.type==SDL_EVENT_WINDOW_EXPOSED||e.type==SDL_EVENT_USER;
                        }while(SDL_PollEvent(&e));
                    }
                    if(running&&designer){dirty=designer->commands(ui)||dirty;}
                    if(running&&host){auto revision=app.kernel().revision();if(host(app))running=false;if(revision!=app.kernel().revision()){ui.refresh();dirty=true;}}
                    auto now=SDL_GetTicks();float dt=animating?static_cast<float>(now-prev)/1000.f:0.001f;animating=ui.animate(dt);if(designer)animating=designer->animate(dt)||animating;prev=now;
                    if(running&&(dirty||animating||frames)){
                        const auto before=SDL_GetTicks();draw();if(frames&&++presented>=frames)running=false;
                        if(vsync&&animating){const auto spent=SDL_GetTicks()-before;if(spent<static_cast<Uint64>(interval/2))SDL_Delay(static_cast<Uint32>(std::max(1,interval/2-static_cast<int>(spent))));}
                    }
                }
            }
            if(show_stats){auto st=c.stats();std::cout<<"Glyph uploads: "<<st.glyph_uploads<<" batches: "<<st.glyph_batches<<" atlas pages: "<<st.atlas_pages<<" geometry: "<<st.geometry_calls<<std::endl;}
            if(!timings.empty()){
                std::sort(timings.begin(),timings.end());double total=0;for(double ms:timings)total+=ms;
                auto percentile=[&](double q){
                    const double pos=q*(timings.size()-1);
                    const auto lo=static_cast<std::size_t>(pos);
                    const auto hi=std::min(lo+1,timings.size()-1);
                    return std::lerp(timings[lo],timings[hi],pos-lo);
                };
                std::cout<<"Draw+present wall time (ms): mean "<<total/timings.size()<<" p50 "<<percentile(0.50)<<" p95 "<<percentile(0.95)<<" (includes startup, no GPU timestamp queries)\n";
            }
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=1;}
        if(renderer)SDL_DestroyRenderer(renderer);
        if(surface)SDL_DestroySurface(surface);
        if(window)SDL_DestroyWindow(window);
        SDL_Quit();return rc;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
}
