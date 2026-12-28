#include "brow/project.hpp"
#include <algorithm>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
namespace brow {
namespace {
Json object(){return Json(::Json::objectValue);}
[[noreturn]] void bad(const std::string& msg){throw std::invalid_argument(msg);}
void keys(const Json& j,std::initializer_list<std::string_view> allowed,const char* context){
    if(!j.isObject())bad(std::string(context)+" must be an object");
    for(const auto& k:j.getMemberNames())if(std::find(allowed.begin(),allowed.end(),k)==allowed.end())bad(std::string(context)+": unknown field "+k);
}
std::string str(const Json& j,const char* k,std::string fallback={}){
    if(!j.isMember(k))return fallback;
    if(!j[k].isString())bad(std::string(k)+" must be a string");
    auto v=j[k].asString();if(v.find('\0')!=std::string::npos)bad(std::string(k)+" contains NUL");return v;
}
std::string required(const Json& j,const char* k){auto s=str(j,k);if(s.empty())bad(std::string(k)+" is required");return s;}
int integer(const Json& j,const char* k,int fallback){
    if(!j.isMember(k))return fallback;
    if(!j[k].isInt()||j[k].type()==::Json::realValue)bad(std::string(k)+" must be a 32-bit integer");
    return j[k].asInt();
}
float metric(const Json& j,const char* k,float fallback){
    if(!j.isMember(k))return fallback;
    if(!j[k].isNumeric())bad(std::string(k)+" must be numeric");
    return j[k].asFloat();
}
bool boolean(const Json& j,const char* k,bool fallback){
    if(!j.isMember(k))return fallback;
    if(!j[k].isBool())bad(std::string(k)+" must be boolean");
    return j[k].asBool();
}
std::vector<std::string> strings(const Json& v){
    if(!v.isArray())bad("expected array of strings");
    std::vector<std::string> out;for(const auto& x:v){if(!x.isString())bad("expected string");out.push_back(x.asString());}return out;
}
const std::map<std::string,WidgetKind> kinds={
    {"label",WidgetKind::Label},{"button",WidgetKind::Button},{"toggle",WidgetKind::Toggle},{"checkbox",WidgetKind::Checkbox},
    {"slider",WidgetKind::Slider},{"number",WidgetKind::Number},{"text",WidgetKind::Text},{"multiline",WidgetKind::Multiline},
    {"select",WidgetKind::Select},{"radio",WidgetKind::Radio},{"tabs",WidgetKind::Tabs},{"progress",WidgetKind::Progress},
    {"list",WidgetKind::List},{"table",WidgetKind::Table},{"tree",WidgetKind::Tree},{"chart",WidgetKind::Chart},{"separator",WidgetKind::Separator},
    {"row",WidgetKind::Row},{"column",WidgetKind::Column},{"grid",WidgetKind::Grid},{"panel",WidgetKind::Panel},{"card",WidgetKind::Card},
    {"scroll",WidgetKind::Scroll},{"toolbar",WidgetKind::Toolbar},{"sidebar",WidgetKind::Sidebar},{"menu",WidgetKind::Menu},
    {"dialog",WidgetKind::Dialog},{"icon",WidgetKind::Icon},{"image",WidgetKind::Image},{"keybind",WidgetKind::Keybind}};
Align align(std::string s){if(s=="stretch")return Align::Stretch;if(s=="start")return Align::Start;if(s=="center")return Align::Center;if(s=="end")return Align::End;bad("unknown alignment: "+s);}
LayoutStyle layout(const Json& j){
    keys(j,{"min_width","max_width","weight","min_height","gap","padding","responsive_cell","viewport_height","align","cross_align","justify"},"layout");
    LayoutStyle s; s.min_width=metric(j,"min_width",s.min_width);s.max_width=metric(j,"max_width",s.max_width);
    s.weight=metric(j,"weight",s.weight);s.min_height=metric(j,"min_height",s.min_height);s.gap=metric(j,"gap",s.gap);
    s.padding=metric(j,"padding",s.padding);s.responsive_cell=metric(j,"responsive_cell",s.responsive_cell);s.viewport_height=metric(j,"viewport_height",s.viewport_height);
    s.align=align(str(j,"align","stretch"));s.cross_align=align(str(j,"cross_align","start"));s.justify=align(str(j,"justify","start"));return s;
}
void widgets(App& app,const Json& list,const std::filesystem::path& base,const std::string& parent={},unsigned depth=0){
    if(!list.isArray()||depth>64)bad("widgets must be an array (maximum nesting 64)");
    for(const auto& j:list){
        keys(j,{"kind","id","label","state","action","parent","options","min","max","step","height","columns","tooltip","visible_key","visible_value","asset","variant","layout","children"},"widget");
        auto kind=required(j,"kind");const auto it=kinds.find(kind);if(it==kinds.end())bad("unknown widget kind: "+kind);
        Widget w{};w.kind=it->second;w.id=required(j,"id");w.label=str(j,"label");w.state=str(j,"state");w.action=str(j,"action");
        if(!parent.empty()&&j.isMember("parent"))bad("nested widgets cannot specify parent");
        w.parent=str(j,"parent",parent);w.tooltip=str(j,"tooltip");w.visible_key=str(j,"visible_key");w.visible_value=j.get("visible_value",Json());
        if(j.isMember("options"))w.options=strings(j["options"]);
        w.minimum=integer(j,"min",0);w.maximum=integer(j,"max",100);w.step=integer(j,"step",1);
        w.height=metric(j,"height",0);int cols=integer(j,"columns",2);if(cols<1||cols>32)bad("invalid columns");w.columns=static_cast<unsigned>(cols);
        w.asset=str(j,"asset");if(w.kind==WidgetKind::Image&&!w.asset.empty()&&!base.empty()){auto path=std::filesystem::path(std::u8string(w.asset.begin(),w.asset.end()));if(path.is_relative()){auto utf8=(base/path).u8string();w.asset.assign(utf8.begin(),utf8.end());}}
        if(j.isMember("layout"))w.layout=layout(j["layout"]);
        auto variant=str(j,"variant","default");
        if(variant=="primary")w.variant=Variant::Primary;else if(variant=="quiet")w.variant=Variant::Quiet;else if(variant=="danger")w.variant=Variant::Danger;else if(variant!="default")bad("unknown variant");
        if(w.variant!=Variant::Default&&w.kind!=WidgetKind::Button)bad("variant requires button");
        const auto id=w.id;app.widget(std::move(w));
        if(j.isMember("children")){if(!is_container(it->second))bad("children require a container");widgets(app,j["children"],base,id,depth+1);}
    }
}
Parameter schema(const Json& j){
    keys(j,{"type","min","max","step","max_length","enum","multiline"},"parameter");
    Parameter p;p.type=required(j,"type");p.min=integer(j,"min",0);p.max=integer(j,"max",100);p.step=integer(j,"step",1);
    int length=integer(j,"max_length",1024);if(length<1||length>16384)bad("invalid max_length");p.max_length=static_cast<std::size_t>(length);
    if(j.isMember("enum"))p.choices=strings(j["enum"]);
    p.multiline=boolean(j,"multiline",false);return p;
}
struct Step{std::string op,key,param;Json value;int delta=0;};
Error bound_values(const std::vector<Widget>& ws,const State& values){
    for(const auto& w:ws){if(w.state.empty())continue;const auto it=values.find(w.state);if(it==values.end())return {"INVALID_STATE",w.state,"Missing widget state"};
        if(!widget_value_valid(w,it->second))return {"INVALID_STATE",w.state,"Value violates widget schema: "+w.id,true};
    }return {};
}
}
Json parse_json(std::string_view text,std::size_t limit){
    if(text.empty()||text.size()>limit)bad("JSON size limit exceeded or empty document");
    ::Json::CharReaderBuilder b;b["collectComments"]=false;b["allowComments"]=false;b["allowTrailingCommas"]=false;b["failIfExtra"]=true;b["rejectDupKeys"]=true;b["stackLimit"]=96;
    Json j;std::string error;std::unique_ptr<::Json::CharReader> r(b.newCharReader());
    if(!r->parse(text.data(),text.data()+text.size(),&j,&error))bad("Invalid JSON: "+error);
    return j;
}
Json read_project(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f||f.tellg()<0||f.tellg()>static_cast<std::streamoff>(max_project_size))bad("cannot read project (1 MiB limit)");
    std::string contents(static_cast<std::size_t>(f.tellg()),' ');f.seekg(0);if(!f.read(contents.data(),static_cast<std::streamsize>(contents.size())))bad("cannot read project");
    return parse_json(contents);
}
std::string format_project(const Json& j){::Json::StreamWriterBuilder b;b["indentation"]="  ";b["emitUTF8"]=true;return ::Json::writeString(b,j)+"\n";}
std::unique_ptr<App> build_project(const Json& j,ProjectHandler handler,const std::filesystem::path& asset_base){
    keys(j,{"version","title","state","actions","widgets","theme","theme_state","agent_actions"},"project");
    if(integer(j,"version",0)!=1)bad("unsupported project version");
    if(!j["state"].isObject()||j["state"].size()>4096||!j["actions"].isArray()||j["actions"].size()>4096)bad("project requires state object and actions array (4096 node limit)");
    auto app=std::make_unique<App>(required(j,"title"));
    for(const auto& k:j["state"].getMemberNames())app->state(k,j["state"][k]);
    if(j.isMember("theme"))app->theme(Theme::from_json(j["theme"]));
    if(j.isMember("theme_state"))app->bind_theme(required(j,"theme_state"),Theme::light(),app->theme());
    widgets(*app,j["widgets"],asset_base);
    auto ws=std::make_shared<const std::vector<Widget>>(app->widgets());
    if(auto e=bound_values(*ws,app->kernel().state());e)bad(e.message);
    for(const auto& a:j["actions"]){
        keys(a,{"id","label","parameters","steps","host","disabled_when"},"action");
        Action action;action.id=required(a,"id");action.label=str(a,"label",action.id);
        const auto p=a.get("parameters",object());if(!p.isObject())bad("parameters must be an object");
        for(const auto& name:p.getMemberNames())action.parameters.emplace(name,schema(p[name]));
        const bool host=boolean(a,"host",false);std::vector<Step> steps;
        if(host){if(!handler||a.isMember("steps"))bad("host action requires registered handler and no steps");}
        else{
            const auto& list=a["steps"];if(!list.isArray()||list.size()>64)bad("action requires steps array (max 64)");
            for(const auto& v:list){
                keys(v,{"op","state","value","parameter","delta"},"step");
                Step s;s.op=required(v,"op");s.key=required(v,"state");const auto& state=app->kernel().state();if(!state.contains(s.key))bad("unknown step state: "+s.key);
                if(s.op=="set"){if(!v.isMember("value")||v["value"].type()!=state.at(s.key).type())bad("set value type differs from state");s.value=v["value"];}
                else if(s.op=="parameter"){s.param=required(v,"parameter");auto it=action.parameters.find(s.param);if(it==action.parameters.end())bad("unknown step parameter");const auto& current=state.at(s.key);if((it->second.type=="string"&&!current.isString())||(it->second.type=="integer"&&current.type()!=::Json::intValue)||(it->second.type=="boolean"&&!current.isBool()))bad("parameter type differs from state");}
                else if(s.op=="increment"){if(state.at(s.key).type()!=::Json::intValue||!state.at(s.key).isInt())bad("increment requires 32-bit signed integer state");s.delta=integer(v,"delta",1);}
                else if(s.op=="toggle"){if(!state.at(s.key).isBool())bad("toggle requires boolean state");}
                else bad("unknown step operation: "+s.op);
                steps.push_back(std::move(s));
            }
        }
        if(a.isMember("disabled_when")){
            const auto& d=a["disabled_when"];keys(d,{"state","equals","reason"},"disabled_when");
            auto key=required(d,"state");const auto& state=app->kernel().state();if(!state.contains(key)||!d.isMember("equals")||d["equals"].type()!=state.at(key).type())bad("invalid disabled_when condition");
            auto val=d["equals"];auto reason=str(d,"reason","Condition not met");if(reason.empty())bad("disabled reason cannot be empty");
            action.disabled_reason=[key,val,reason](const State& s){return s.at(key)==val?reason:std::string{};};
        }
        action.mutate=[id=action.id,steps=std::move(steps),host,handler,ws](State& state,const Json& params)->Error {
            if(host){if(auto e=handler(id,state,params);e)return e;}
            else for(const auto& s:steps){
                auto& value=state.at(s.key);
                if(s.op=="set")value=s.value;
                else if(s.op=="parameter")value=params[s.param];
                else if(s.op=="toggle")value=!value.asBool();
                else {long long n=static_cast<long long>(value.asInt())+s.delta;if(n<std::numeric_limits<int>::min()||n>std::numeric_limits<int>::max())return {"OVERFLOW",s.key,"Integer overflow",true};value=static_cast<int>(n);}
            }
            return bound_values(*ws,state);
        };
        app->action(std::move(action));
    }
    Session session;if(j.isMember("agent_actions")){for(const auto& s:strings(j["agent_actions"])){bool found=false;for(const auto& a:j["actions"])if(a["id"].asString()==s)found=true;if(!found)bad("unknown agent action: "+s);session.allowed_actions.insert(s);}}
    app->agent_actions(std::move(session)); // explicit opt-in, even for host callbacks
    app->seal();return app;
}
Json starter_project(std::string title){
    auto j=parse_json(R"JSON({"version":1,"title":"Hello Brow","state":{"count":0,"enabled":true},"actions":[{"id":"increment","steps":[{"op":"increment","state":"count"}],"disabled_when":{"state":"enabled","equals":false,"reason":"Counter disabled"}},{"id":"enabled","parameters":{"enabled":{"type":"boolean"}},"steps":[{"op":"parameter","state":"enabled","parameter":"enabled"}]},{"id":"reset","steps":[{"op":"set","state":"count","value":0}]}],"widgets":[{"kind":"card","id":"counter","label":"Counter","children":[{"kind":"label","id":"count","label":"Count","state":"count"},{"kind":"row","id":"buttons","children":[{"kind":"button","id":"inc","label":"Increment","action":"increment","variant":"primary"},{"kind":"button","id":"reset","label":"Reset","action":"reset"}]},{"kind":"checkbox","id":"enabled","label":"Enable counter","state":"enabled","action":"enabled"}]}],"agent_actions":["increment","enabled","reset"]})JSON");
    j["title"]=std::move(title);return j;
}
}
