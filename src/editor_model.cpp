#include "brow/designer.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace brow {
namespace {
Json object(){return Json(::Json::objectValue);}
Json array(){return Json(::Json::arrayValue);}
const std::vector<std::string> palette={"label","button","checkbox","toggle","slider","number","text","multiline","card","row","column","grid","scroll","separator"};
ProjectHandler no_host=[](std::string_view,State&,const Json&)->Error{return {"HOST_UNAVAILABLE","","Run host actions through the C/Rust/Python SDK"};};
void flat(const Json& list,Json& out,const std::string& parent={}){
    for(auto j:list){auto children=j.get("children",Json());j.removeMember("children");if(!parent.empty())j["parent"]=parent;out.append(j);if(children.isArray())flat(children,out,j["id"].asString());}
}
Json* find(Json& list,const std::string& id){for(auto& j:list)if(j["id"].asString()==id)return &j;return nullptr;}
void normalize(Json& project){
    auto& list=project["widgets"];
    Json sorted=array();std::set<std::string> seen;
    // Keep sibling order while always emitting parents before descendants.
    std::function<void(std::string)> add=[&](std::string parent){for(const auto& j:list)if(j.get("parent","").asString()==parent&&seen.insert(j["id"].asString()).second){sorted.append(j);add(j["id"].asString());}};
    add("");if(sorted.size()!=list.size())throw std::invalid_argument("Invalid or cyclic parent");list=std::move(sorted);
}
void valid(const Json& j){(void)build_project(j,no_host);}
bool host_required(const Json& j){for(const auto& a:j["actions"])if(a.get("host",false).asBool())return true;return false;}
void inspect(State& s,const Json& j){
    auto app=build_project(j,no_host);
    Json tree=array();for(const auto& w:app->widgets()){
        int n=0;auto parent=w.parent;while(!parent.empty()){++n;auto it=std::find_if(app->widgets().begin(),app->widgets().end(),[&](const Widget& p){return p.id==parent;});if(it==app->widgets().end())break;parent=it->parent;}
        Json row=object();row["label"]=w.id+" · "+w.label;row["depth"]=n;tree.append(row);
    }
    Json rows=array();const auto snapshot=app->snapshot();for(const auto& a:snapshot["actions"]){Json row=array();row.append(a["id"]);row.append(a["enabled"].asBool()?"Enabled":"Disabled");row.append(a["parameters"].size());rows.append(row);}
    s["tree"]=std::move(tree);s["actions"]=std::move(rows);s["summary"]=std::to_string(app->widgets().size())+" widgets · "+std::to_string(j["state"].size())+" state keys"+(host_required(j)?" · host handlers required":"");
}
void change(State& s,const std::function<void(Json&)>& f,bool rewrite=true){
    try{auto j=parse_json(s["source"].asString(),editor_source_limit);f(j);valid(j);
        if(rewrite){auto text=format_project(j);if(text.size()>editor_source_limit)throw std::invalid_argument("Editor source limit is 16 KiB");s["source"]=std::move(text);}
        inspect(s,j);s["status"]="Project valid";
    }catch(const std::exception& e){s["status"]=e.what();}
}
void select(State& s){
    try{auto j=flatten_project(parse_json(s["source"].asString(),editor_source_limit));const auto id=s["selected"].asString();const auto* w=find(j["widgets"],id);if(!w)throw std::invalid_argument("Unknown widget ID");
        s["label"]=w->get("label",id);s["parent"]=w->get("parent","");s["status"]="Selected "+id;
    }catch(const std::exception& e){s["status"]=e.what();}
}
}
Json flatten_project(Json project){
    valid(project);Json list=array();flat(project["widgets"],list);project["widgets"]=std::move(list);return project;
}
void add_editor_widget(Json& project,std::string kind,std::string parent){
    if(std::find(palette.begin(),palette.end(),kind)==palette.end())throw std::invalid_argument("Unknown palette widget");
    auto j=flatten_project(project);auto& list=j["widgets"];
    if(!parent.empty()&&!find(list,parent))throw std::invalid_argument("Unknown parent ID");
    unsigned n=1;std::string id;do{id=kind+"."+std::to_string(n++);}while(find(list,id)||j["state"].isMember(id)||std::any_of(j["actions"].begin(),j["actions"].end(),[&](const Json& a){return a["id"].asString()==id||a["id"].asString()==id+".set";}));
    Json w=object();w["kind"]=kind;w["id"]=id;w["label"]=kind;if(!parent.empty())w["parent"]=parent;
    const bool button=kind=="button",check=kind=="checkbox"||kind=="toggle",number=kind=="slider"||kind=="number",text=kind=="text"||kind=="multiline";
    if(button||check||number||text){
        Json a=object(),step=object();a["id"]=id+".set";w["action"]=a["id"];step["state"]=id;
        if(button){j["state"][id]=0;step["op"]="increment";}
        else {w["state"]=id;Json schema=object();const auto param=check?"enabled":"value";schema["type"]=check?"boolean":number?"integer":"string";
            if(check)j["state"][id]=false;else if(number){j["state"][id]=0;schema["min"]=0;schema["max"]=100;}else{j["state"][id]="";schema["max_length"]=1024;if(kind=="multiline")schema["multiline"]=true;}
            a["parameters"][param]=schema;step["op"]="parameter";step["parameter"]=param;
        }
        a["steps"]=array();a["steps"].append(step);j["actions"].append(a);
    }
    list.append(w);normalize(j);valid(j);project=std::move(j);
}
void edit_editor_widget(Json& project,std::string id,std::string label,std::string parent){
    auto j=flatten_project(project);auto* w=find(j["widgets"],id);if(!w)throw std::invalid_argument("Unknown widget ID");
    (*w)["label"]=label;if(parent.empty())w->removeMember("parent");else (*w)["parent"]=parent;normalize(j);valid(j);project=std::move(j);
}
void remove_editor_widget(Json& project,std::string id){
    auto j=flatten_project(project);auto& list=j["widgets"];if(!find(list,id))throw std::invalid_argument("Unknown widget ID");
    std::set<std::string> removed{id};for(const auto& w:list)if(removed.contains(w.get("parent","").asString()))removed.insert(w["id"].asString());
    Json kept=array();for(const auto& w:list)if(!removed.contains(w["id"].asString()))kept.append(w);list=std::move(kept);valid(j);project=std::move(j);
}
void move_editor_widget(Json& project,std::string id,int direction){
    auto j=flatten_project(project);auto& list=j["widgets"];auto* w=find(list,id);if(!w)throw std::invalid_argument("Unknown widget ID");
    auto parent=w->get("parent","").asString();std::vector<::Json::ArrayIndex> indices;for(::Json::ArrayIndex i=0;i<list.size();++i)if(list[i].get("parent","").asString()==parent)indices.push_back(i);
    auto it=std::find_if(indices.begin(),indices.end(),[&](auto i){return list[i]["id"].asString()==id;});auto n=std::distance(indices.begin(),it)+direction;
    if(n>=0&&n<static_cast<decltype(n)>(indices.size())){std::swap(list[*it],list[indices[static_cast<std::size_t>(n)]]);normalize(j);valid(j);project=std::move(j);}
}
void drop_editor_widget(Json& project,std::string id,std::string kind,std::string target,DropMode mode){
    auto j=flatten_project(project);auto& list=j["widgets"];std::string parent;
    if(!target.empty()){
        auto* hit=find(list,target);if(!hit)throw std::invalid_argument("Unknown drop target");
        parent=mode==DropMode::Inside?target:hit->get("parent","").asString();
    }
    if(!id.empty()&&id==target)throw std::invalid_argument("Cannot drop onto itself");
    if(id.empty()){
        std::set<std::string> old;for(const auto& w:list)old.insert(w["id"].asString());
        add_editor_widget(j,kind,parent);
        for(const auto& w:j["widgets"])if(!old.contains(w["id"].asString())){id=w["id"].asString();break;}
    }else{
        auto* w=find(list,id);if(!w)throw std::invalid_argument("Unknown dragged widget");
        if(parent.empty())w->removeMember("parent");else (*w)["parent"]=parent;
    }
    auto& all=j["widgets"];Json moved,remaining=array();
    for(const auto& w:all)if(w["id"].asString()==id)moved=w;
    else remaining.append(w);
    Json reordered=array();bool inserted=false;
    for(const auto& w:remaining){
        const bool hit=w["id"].asString()==target;
        if(hit&&mode==DropMode::Before){reordered.append(moved);inserted=true;}
        reordered.append(w);
        if(hit&&mode==DropMode::After){reordered.append(moved);inserted=true;}
    }
    if(!inserted)reordered.append(moved);
    all=std::move(reordered);normalize(j);valid(j);project=std::move(j);
}
std::unique_ptr<App> editor_model(std::string source,std::string status,bool studio){
    if(source.size()>editor_source_limit)throw std::invalid_argument("Editor source limit is 16 KiB");
    State initial{{"source",source},{"status",status},{"summary",""},{"tree",array()},{"actions",array()},{"palette","label"},{"target",""},{"selected",""},{"label",""},{"parent",""},{"command",""},{"internal",false},{"design",true},{"paused",false},{"breakpoint",""}};
    try{inspect(initial,parse_json(source,editor_source_limit));}catch(const std::exception& e){initial["status"]=e.what();}
    auto app=std::make_unique<App>(studio?"Brow Studio — workspace":"Brow Editor");
    for(auto& [id,v]:initial)app->state(id,v);
    Parameter source_schema{"string"};source_schema.max_length=editor_source_limit;source_schema.multiline=true;
    Parameter field{"string"};field.max_length=512;
    Parameter message=source_schema;Parameter choice=field;choice.choices=palette;
    app->setter("source.set","Edit source","source",source_schema).setter("palette.set","Choose widget","palette",choice)
        .setter("target.set","Set palette parent","target",field).setter("selected.set","Select ID","selected",field)
        .setter("label.set","Edit label","label",field).setter("parent.set","Edit parent","parent",field)
        .setter("status.set","Update status","status",message)
        .setter("design.set","Design mode","design",{"boolean"},"enabled").setter("pause.set","Pause actions","paused",{"boolean"},"enabled").setter("breakpoint.set","Breakpoint action ID","breakpoint",field);
    auto action=[&](std::string id,std::function<void(State&)> f){app->action({id,id,Effect::LocalWrite,{},{},[f](State& s,const Json&)->Error{f(s);return {};}});};
    action("validate",[](State& s){change(s,[](Json&){},false);});
    action("format",[](State& s){change(s,[](Json&){});});
    action("add",[](State& s){change(s,[&](Json& j){add_editor_widget(j,s["palette"].asString(),s["target"].asString());});});
    action("select",[](State& s){select(s);});
    action("apply",[](State& s){change(s,[&](Json& j){edit_editor_widget(j,s["selected"].asString(),s["label"].asString(),s["parent"].asString());});});
    action("remove",[](State& s){change(s,[&](Json& j){remove_editor_widget(j,s["selected"].asString());});});
    action("up",[](State& s){change(s,[&](Json& j){move_editor_widget(j,s["selected"].asString(),-1);});});
    action("down",[](State& s){change(s,[&](Json& j){move_editor_widget(j,s["selected"].asString(),1);});});
    action("clear_command",[](State& s){s["command"]="";});
    for(auto cmd:{"save","preview"})action(cmd,[cmd](State& s){change(s,[](Json&){},false);if(s["status"].asString()=="Project valid")s["command"]=cmd;});
    for(auto cmd:{"step","reset_preview"})action(cmd,[cmd](State& s){s["command"]=cmd;});
    action("discard",[](State& s){s["command"]="discard";});
    app->begin(WidgetKind::Toolbar,"toolbar")
        .button("save","Save","save").button("validate","Validate","validate").button("format","Format","format")
        .button("preview","Restart preview","preview").button("discard","Discard & close","discard").end()
        .label("status","Status","status").label("summary","Project","summary")
        .begin(WidgetKind::Toolbar,"debug.toolbar").toggle("design","Design mode","design","design.set").toggle("paused","Pause actions","paused","pause.set").button("step","Step","step").end()
        .text("breakpoint","Breakpoint action ID","breakpoint","breakpoint.set")
        .begin(WidgetKind::Row,"workspace")
            .begin(WidgetKind::Column,"source.column")
                .begin(WidgetKind::Card,"source.card","Project source")
                    .code("source","JSON · Ctrl+Enter to commit","source","source.set")
                .end()
                .begin(WidgetKind::Panel,"semantics","Semantic actions")
                    .begin(WidgetKind::Scroll,"action.scroll").data(WidgetKind::Table,"actions","Action | Enabled | Params","actions").end()
                .end()
            .end()
            .begin(WidgetKind::Column,"tools")
                .begin(WidgetKind::Card,"palette.card","Widget palette")
                    .choice(WidgetKind::Select,"palette","Widget type","palette","palette.set",palette)
                    .text("target","Parent ID (empty = root)","target","target.set").button("add","Add / drag widget","add")
                .end()
                .begin(WidgetKind::Card,"tree.card","Widget hierarchy")
                    .begin(WidgetKind::Scroll,"tree.scroll").data(WidgetKind::Tree,"tree","Widget IDs","tree").end()
                    .text("selected","Widget ID","selected","selected.set").button("select","Load properties","select")
                    .text("label","Label","label","label.set").text("parent","Parent ID","parent","parent.set")
                    .button("apply","Apply properties","apply")
                    .begin(WidgetKind::Row,"move").button("up","Move up","up").button("down","Move down","down").end()
                    .button("remove","Remove subtree","remove")
                .end()
            .end()
        .end()
        .begin_if(WidgetKind::Column,"internal","","internal",true)
            .text("internal.status","Host status","status","status.set",true)
            .button("internal.clear","Clear command","clear_command")
        .end();
    LayoutStyle toolbar;toolbar.responsive_cell=140;app->layout("toolbar",toolbar);
    LayoutStyle source_width;source_width.weight=2;app->layout("source.column",source_width);
    LayoutStyle tools_width;tools_width.weight=1;tools_width.min_width=280;app->layout("tools",tools_width);
    LayoutStyle source_height;source_height.min_height=465;app->layout("source",source_height);
    LayoutStyle scroll;scroll.viewport_height=150;app->layout("action.scroll",scroll).layout("tree.scroll",scroll);
    LayoutStyle workspace;workspace.responsive_cell=280;app->layout("workspace",workspace);
    app->variant("save",Variant::Primary).variant("discard",Variant::Quiet).variant("remove",Variant::Danger);
    app->agent_actions({});app->seal();return app;
}
}
