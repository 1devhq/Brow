#include "brow/studio.hpp"
namespace brow {
Kernel studio_model(){
    Kernel k;
    k.add_state("workspace",Json("Wrob prototype"));
    k.add_state("motion",Json(65));
    k.add_state("reduced",Json(false));
    k.add_state("runs",Json(0));
    k.add_state("activity",Json("Ready"));
    k.add_node({"workspace.name","textbox","Workspace name","workspace",{"workspace.rename"},false});
    k.add_node({"motion.speed","slider","Animation intensity","motion",{"motion.set"},true});
    k.add_node({"motion.reduce","switch","Reduce motion","reduced",{"motion.reduce"},true});
    k.add_node({"demo.run","button","Run sample action","runs",{"demo.run"},true});
    k.add_node({"demo.reset","button","Reset workspace","",{"demo.reset"},true});
    k.add_node({"demo.status","status","Last action","activity",{},true});
    k.add_action({"workspace.rename","Rename workspace",Effect::LocalWrite,{{"name",{"string",0,0,64,{}}}}, {},[](State&s,const Json&p)->Error{
        if(p["name"].asString().empty())return {"EMPTY_NAME","workspace.name","Name must not be empty.",true};
        s["workspace"]=p["name"];s["activity"]="Workspace renamed";return {};
    }});
    k.add_action({"motion.set","Set animation intensity",Effect::LocalWrite,{{"value",{"integer",0,100,0,{}}}},[](const State&s){return s.at("reduced").asBool()?"reduce_motion_enabled":"";},[](State&s,const Json&p)->Error{s["motion"]=p["value"].asInt();s["activity"]="Animation intensity updated";return {};}});
    k.add_action({"motion.reduce","Set reduced motion",Effect::LocalWrite,{{"enabled",{"boolean",0,0,0,{}}}}, {},[](State&s,const Json&p)->Error{s["reduced"]=p["enabled"];s["activity"]="Motion preference updated";return {};}});
    k.add_action({"demo.run","Run sample action",Effect::LocalWrite,{},[](const State&s){return s.at("runs").asInt()>=999?"run_limit_reached":"";},[](State&s,const Json&)->Error{s["runs"]=s.at("runs").asInt()+1;s["activity"]="Sample action completed";return {};}});
    k.add_action({"demo.reset","Reset workspace",Effect::LocalWrite,{}, {},[](State&s,const Json&)->Error{s["workspace"]="Wrob prototype";s["motion"]=65;s["reduced"]=false;s["runs"]=0;s["activity"]="Workspace reset";return {};}});
    // Demonstrates fail-closed policy without any external side-effect handler.
    k.add_action({"demo.external","External action (not implemented)",Effect::External,{}, {},[](State&,const Json&)->Error{return {"UNIMPLEMENTED","","External actions are disabled."};}});
    k.seal();return k;
}
Session studio_session(){return {{"workspace.rename","motion.set","motion.reduce","demo.run","demo.reset"}};}
}
