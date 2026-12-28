#include "brow/app.hpp"
#include "brow/protocol.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace brow {
namespace {
const char* role(WidgetKind k){
    switch(k){
    case WidgetKind::Label:return "label";case WidgetKind::Button:return "button";
    case WidgetKind::Toggle:return "switch";case WidgetKind::Checkbox:return "checkbox";
    case WidgetKind::Slider:return "slider";case WidgetKind::Number:return "spinbutton";
    case WidgetKind::Text:case WidgetKind::Multiline:return "textbox";
    case WidgetKind::Select:return "combobox";case WidgetKind::Radio:return "radiogroup";
    case WidgetKind::Tabs:return "tablist";case WidgetKind::Progress:return "progressbar";
    case WidgetKind::List:return "list";case WidgetKind::Table:return "table";
    case WidgetKind::Tree:return "tree";case WidgetKind::Chart:return "chart";
    case WidgetKind::Separator:return "separator";case WidgetKind::Dialog:return "dialog";case WidgetKind::Icon:return "img";case WidgetKind::Image:case WidgetKind::Custom:return "img";case WidgetKind::Keybind:return "textbox";case WidgetKind::Toolbar:return "toolbar";
    case WidgetKind::Sidebar:return "navigation";case WidgetKind::Menu:return "menu";
    default:return "group";
    }
}
bool integer(WidgetKind k){return k==WidgetKind::Slider||k==WidgetKind::Number||k==WidgetKind::Progress;}
bool boolean(WidgetKind k){return k==WidgetKind::Toggle||k==WidgetKind::Checkbox;}
bool choice_kind(WidgetKind k){return k==WidgetKind::Select||k==WidgetKind::Radio||k==WidgetKind::Tabs;}
bool text_kind(WidgetKind k){return k==WidgetKind::Text||k==WidgetKind::Multiline||k==WidgetKind::Keybind;}
bool data_kind(WidgetKind k){return k==WidgetKind::List||k==WidgetKind::Table||k==WidgetKind::Tree||k==WidgetKind::Chart;}
bool exact_int(const Json& v){return (v.type()==::Json::intValue||v.type()==::Json::uintValue)&&v.isInt();}
const char* parameter(WidgetKind k){return boolean(k)?"enabled":"value";}
bool valid_value(const Widget& w,const Json& v){
    if(boolean(w.kind))return v.isBool();
    if(integer(w.kind))return exact_int(v)&&v.asInt()>=w.minimum&&v.asInt()<=w.maximum;
    if(text_kind(w.kind)||choice_kind(w.kind)){
        if(!v.isString())return false;
        return !choice_kind(w.kind)||std::find(w.options.begin(),w.options.end(),v.asString())!=w.options.end();
    }
    if(data_kind(w.kind))return v.isArray();
    return true;
}
}
bool widget_value_valid(const Widget& w,const Json& v){return valid_value(w,v);}
bool is_container(WidgetKind k){
    return k==WidgetKind::Row||k==WidgetKind::Column||k==WidgetKind::Grid||k==WidgetKind::Panel||
           k==WidgetKind::Card||k==WidgetKind::Scroll||k==WidgetKind::Toolbar||k==WidgetKind::Sidebar||k==WidgetKind::Menu||k==WidgetKind::Dialog;
}
bool is_interactive(WidgetKind k){return k==WidgetKind::Button||boolean(k)||k==WidgetKind::Slider||k==WidgetKind::Number||text_kind(k)||choice_kind(k);}
Theme Theme::light(){Theme t;t.background=0xf1f5f9;t.surface=0xffffff;t.border=0xb2bdcc;t.text=0x172234;t.muted=0x475569;t.accent=0x087e65;t.danger=0xbb2538;return t;}
App::App(std::string title):title_(std::move(title)) {}
App& App::state(std::string key,Json value){kernel_.add_state(std::move(key),std::move(value));return *this;}
App& App::action(Action a){auto id=a.id;auto params=a.parameters;kernel_.add_action(std::move(a));action_parameters_.emplace(id,std::move(params));session_.allowed_actions.insert(id);return *this;}
App& App::setter(std::string id,std::string caption,std::string state,Parameter schema,std::string param){
    if(!kernel_.state().contains(state))throw std::invalid_argument("setter requires registered state");
    auto handler=[state,param](State& s,const Json& p)->Error{
        if(!s.contains(state))return {"INVALID_STATE",state,"Unknown state"};
        s.at(state)=p[param];return {};
    };
    return action({std::move(id),std::move(caption),Effect::LocalWrite,{{std::move(param),std::move(schema)}},{},std::move(handler)});
}
App& App::widget(Widget w){
    if(sealed_)throw std::logic_error("app sealed");
    if(widgets_.size()>=4096)throw std::invalid_argument("widget limit");
    if(w.parent.empty()&&!parents_.empty())w.parent=parents_.back();
    if(!w.parent.empty()){const auto* p=find(w.parent);if(!p||!is_container(p->kind))throw std::invalid_argument("invalid widget parent");unsigned depth=0;while(p){if(++depth>64)throw std::invalid_argument("widget nesting limit");p=p->parent.empty()?nullptr:find(p->parent);}}
    if(w.label.empty())w.label=w.id;
    if(w.kind==WidgetKind::Dialog&&(!w.parent.empty()||w.visible_key.empty()))throw std::invalid_argument("dialog must be a conditional root");
    if((w.kind==WidgetKind::Icon||w.kind==WidgetKind::Image)&&w.asset.empty())throw std::invalid_argument("missing visual asset");
    if(!std::isfinite(w.height)||w.height<0||w.height>10000||!w.columns||w.columns>32)throw std::invalid_argument("invalid widget geometry");
    if(is_interactive(w.kind)&&w.action.empty())throw std::invalid_argument("interactive widget requires action");
    if(!is_interactive(w.kind)&&!w.action.empty())throw std::invalid_argument("passive widget cannot bind action");
    if((boolean(w.kind)||integer(w.kind)||text_kind(w.kind)||choice_kind(w.kind)||data_kind(w.kind))&&w.state.empty())throw std::invalid_argument("widget requires state");
    if(integer(w.kind)&&(w.minimum>=w.maximum||w.step<=0))throw std::invalid_argument("invalid numeric bounds");
    if(choice_kind(w.kind)){
        std::set<std::string> unique(w.options.begin(),w.options.end());
        if(unique.empty()||unique.size()!=w.options.size()||unique.contains("")||unique.size()>128)throw std::invalid_argument("invalid options");
    }
    kernel_.add_node({w.id,role(w.kind),w.label,w.state,w.action.empty()?std::vector<std::string>{}:std::vector<std::string>{w.action},false,w.parent,is_interactive(w.kind),w.tooltip,w.visible_key,w.visible_value,w.kind==WidgetKind::Dialog});
    widgets_.push_back(std::move(w));return *this;
}
App& App::label(std::string id,std::string caption,std::string state){return widget({WidgetKind::Label,std::move(id),std::move(caption),std::move(state),{}});}
App& App::button(std::string id,std::string caption,std::string action){return widget({WidgetKind::Button,std::move(id),std::move(caption),{},std::move(action)});}
App& App::toggle(std::string id,std::string caption,std::string state,std::string action){return widget({WidgetKind::Toggle,std::move(id),std::move(caption),std::move(state),std::move(action)});}
App& App::checkbox(std::string id,std::string caption,std::string state,std::string action){return widget({WidgetKind::Checkbox,std::move(id),std::move(caption),std::move(state),std::move(action)});}
App& App::slider(std::string id,std::string caption,std::string state,std::string action,int min,int max,int step){Widget w{WidgetKind::Slider,std::move(id),std::move(caption),std::move(state),std::move(action)};w.minimum=min;w.maximum=max;w.step=step;return widget(std::move(w));}
App& App::number(std::string id,std::string caption,std::string state,std::string action,int min,int max,int step){Widget w{WidgetKind::Number,std::move(id),std::move(caption),std::move(state),std::move(action)};w.minimum=min;w.maximum=max;w.step=step;return widget(std::move(w));}
App& App::text(std::string id,std::string caption,std::string state,std::string action,bool multiline){return widget({multiline?WidgetKind::Multiline:WidgetKind::Text,std::move(id),std::move(caption),std::move(state),std::move(action)});}
App& App::code(std::string id,std::string caption,std::string state,std::string action){Widget w{WidgetKind::Multiline,std::move(id),std::move(caption),std::move(state),std::move(action)};w.json_highlight=true;return widget(std::move(w));}
App& App::choice(WidgetKind kind,std::string id,std::string caption,std::string state,std::string action,std::vector<std::string> options){if(!choice_kind(kind))throw std::invalid_argument("not a choice");Widget w{kind,std::move(id),std::move(caption),std::move(state),std::move(action)};w.options=std::move(options);return widget(std::move(w));}
App& App::progress(std::string id,std::string caption,std::string state,int min,int max){Widget w{WidgetKind::Progress,std::move(id),std::move(caption),std::move(state),{}};w.minimum=min;w.maximum=max;return widget(std::move(w));}
App& App::data(WidgetKind kind,std::string id,std::string caption,std::string state){if(!data_kind(kind))throw std::invalid_argument("not a data widget");return widget({kind,std::move(id),std::move(caption),std::move(state),{}});}
App& App::begin(WidgetKind kind,std::string id,std::string caption,unsigned columns){if(!is_container(kind))throw std::invalid_argument("not a container");Widget w{kind,id,std::move(caption),{}, {}};w.columns=columns;widget(std::move(w));parents_.push_back(std::move(id));return *this;}
App& App::begin_if(WidgetKind kind,std::string id,std::string caption,std::string key,Json value,unsigned columns){if(!is_container(kind)||key.empty())throw std::invalid_argument("invalid conditional container");Widget w{kind,id,std::move(caption),{}, {}};w.visible_key=std::move(key);w.visible_value=std::move(value);w.columns=columns;widget(std::move(w));parents_.push_back(std::move(id));return *this;}
App& App::end(){if(parents_.empty())throw std::logic_error("unmatched end");parents_.pop_back();return *this;}
App& App::icon(std::string id,std::string caption,std::string glyph){Widget w{WidgetKind::Icon,std::move(id),std::move(caption),{}, {}};w.asset=std::move(glyph);return widget(std::move(w));}
App& App::image(std::string id,std::string caption,std::string path,float height){Widget w{WidgetKind::Image,std::move(id),std::move(caption),{}, {}};w.asset=std::move(path);w.height=height;return widget(std::move(w));}
App& App::custom(std::string id,std::string caption,float height,CustomPainter painter,std::string state){
    if(!painter||height<24)throw std::invalid_argument("custom widget requires painter and height");
    Widget w{WidgetKind::Custom,id,std::move(caption),std::move(state),{}};w.height=height;
    widget(std::move(w));custom_painters_.emplace(std::move(id),std::move(painter));return *this;
}
const CustomPainter* App::custom_painter(const std::string& id)const{auto it=custom_painters_.find(id);return it==custom_painters_.end()?nullptr:&it->second;}
App& App::keybind(std::string id,std::string caption,std::string state,std::string action){return widget({WidgetKind::Keybind,std::move(id),std::move(caption),std::move(state),std::move(action)});}
App& App::theme(Theme t){t.validate();theme_state_.clear();theme_=t;if(force_reduced_)theme_.reduced_motion=true;return *this;}
Theme Theme::high_contrast(){Theme t;t.background=0x050505;t.surface=0x101010;t.border=0xeeeeee;t.text=0xffffff;t.muted=0xd9d9d9;t.accent=0xffd900;t.danger=0xff8383;t.focus_width=3;t.radius=4;t.reduced_motion=true;return t;}
App& App::bind_theme(std::string state,Theme light,Theme dark){
    if(sealed_)throw std::logic_error("app sealed");
    if(!kernel_.state().contains(state)||!kernel_.state().at(state).isString())throw std::invalid_argument("theme binding requires string state");
    light.validate();dark.validate();theme_state_=std::move(state);light_theme_=light;dark_theme_=dark;update_theme(true);return *this;
}
void App::update_theme(bool system_dark){
    if(!theme_state_.empty()){const auto& v=kernel_.state().at(theme_state_);const auto name=v.isString()?v.asString():"System";theme_=(name=="Light"||(name!="Dark"&&!system_dark))?light_theme_:dark_theme_;}
    if(force_reduced_)theme_.reduced_motion=true;
}
void App::reduce_motion(bool enabled){force_reduced_=enabled;theme_.reduced_motion=enabled;}
App& App::variant(std::string id,Variant v){
    if(sealed_)throw std::logic_error("app sealed");
    auto it=std::find_if(widgets_.begin(),widgets_.end(),[&](const Widget& w){return w.id==id;});
    if(it==widgets_.end()||it->kind!=WidgetKind::Button||static_cast<unsigned>(v)>static_cast<unsigned>(Variant::Danger))throw std::invalid_argument("invalid button variant");
    it->variant=v;return *this;
}
App& App::layout(std::string id,LayoutStyle style){
    if(sealed_)throw std::logic_error("app sealed");
    auto it=std::find_if(widgets_.begin(),widgets_.end(),[&](const Widget& w){return w.id==id;});
    if(it==widgets_.end())throw std::invalid_argument("unknown layout widget");
    it->layout=style;return *this;
}
App& App::agent_actions(Session s){if(sealed_)throw std::logic_error("app sealed");agent_=std::move(s);explicit_agent_=true;return *this;}
const Widget* App::find(const std::string& id)const{auto it=std::find_if(widgets_.begin(),widgets_.end(),[&](const Widget& w){return w.id==id;});return it==widgets_.end()?nullptr:&*it;}
void App::seal(){
    if(sealed_)return;
    (void)layout_widgets(widgets_,kernel_.state(),{0,0,1000,760},theme_);
    if(!parents_.empty())throw std::logic_error("unclosed container");
    for(const auto& w:widgets_)if(w.kind==WidgetKind::Custom&&!custom_painter(w.id))throw std::invalid_argument("missing custom painter");
    for(const auto& w:widgets_)if(!w.state.empty()){
        auto it=kernel_.state().find(w.state);
        if(it==kernel_.state().end()||!valid_value(w,it->second))throw std::invalid_argument("invalid widget state: "+w.id);
    }
    for(const auto& w:widgets_)if(is_interactive(w.kind)){
        auto it=action_parameters_.find(w.action);
        if(it==action_parameters_.end())throw std::invalid_argument("missing widget action: "+w.id);
        const auto& params=it->second;
        if(w.kind==WidgetKind::Button){if(!params.empty())throw std::invalid_argument("button action takes no parameters");continue;}
        const auto p=params.find(parameter(w.kind));
        if(params.size()!=1||p==params.end())throw std::invalid_argument("invalid widget action parameters: "+w.id);
        const auto& v=p->second;
        if(boolean(w.kind)&&v.type!="boolean")throw std::invalid_argument("boolean parameter required");
        if(integer(w.kind)&&(v.type!="integer"||v.min!=w.minimum||v.max!=w.maximum||v.step!=w.step))throw std::invalid_argument("numeric action bounds must match widget");
        if((text_kind(w.kind)||choice_kind(w.kind))&&v.type!="string")throw std::invalid_argument("string parameter required");
        if(choice_kind(w.kind)&&std::set<std::string>(v.choices.begin(),v.choices.end())!=std::set<std::string>(w.options.begin(),w.options.end()))throw std::invalid_argument("choice action options must match widget");
        if(w.kind==WidgetKind::Multiline&&!v.multiline)throw std::invalid_argument("multiline parameter must opt in");
    }
    kernel_.seal();sealed_=true;
    if(!explicit_agent_)agent_=session_; // preserves v0.1 behaviour
}
Json App::snapshot()const{return kernel_.snapshot(session_);}
Json App::request(std::string_view frame){return dispatch(kernel_,agent_,frame);}
bool App::enabled(const Widget& w)const{if(!is_interactive(w.kind))return false;const auto snap=snapshot();for(const auto& a:snap["actions"])if(a["id"].asString()==w.action)return a["enabled"].asBool();return false;}
Json App::activate(const std::string& id){
    const auto* w=find(id);
    if(!w||!is_interactive(w->kind))return failure({"INVALID_WIDGET",id,"Widget is not interactive."},kernel_.revision());
    if(!sealed_)return failure({"NOT_READY",id,"Seal app first."},kernel_.revision());
    if(boolean(w->kind))return input(id,!kernel_.state().at(w->state).asBool(),kernel_.revision());
    if(w->kind!=WidgetKind::Button)return failure({"VALUE_REQUIRED",id,"Provide a widget value."},kernel_.revision());
    return kernel_.invoke(kernel_.revision(),{w->action,Json(::Json::objectValue)},session_);
}
Json App::input(const std::string& id,Json value,std::uint64_t expected){
    const auto* w=find(id);
    if(!sealed_)return failure({"NOT_READY",id,"Seal app first."},kernel_.revision());
    if(!w||!is_interactive(w->kind)||w->kind==WidgetKind::Button||!valid_value(*w,value))return failure({"INVALID_VALUE",id,"Value violates widget schema."},kernel_.revision());
    if((w->kind==WidgetKind::Slider||w->kind==WidgetKind::Number)&&value.asInt()!=w->maximum&&(static_cast<long long>(value.asInt())-w->minimum)%w->step!=0)return failure({"INVALID_VALUE",id,"Value is not on a valid step."},kernel_.revision());
    Json p(::Json::objectValue);p[parameter(w->kind)]=std::move(value);
    return kernel_.invoke(expected,{w->action,p},session_);
}
}
