#include "brow/app.hpp"
int main(int argc,char** argv){
    brow::App app("My first Brow app");
    app.state("count",0).state("locked",false)
       .action({"increment","Increment",brow::Effect::LocalWrite,{},
          [](const brow::State& s){return s.at("locked").asBool()||s.at("count").asInt()>=100?"locked_or_limit":"";},
          [](brow::State& s,const brow::Json&)->brow::Error{s["count"]=s.at("count").asInt()+1;return {};}})
       .action({"lock","Lock counter",brow::Effect::LocalWrite,{{"enabled",{"boolean"}}},{},
          [](brow::State& s,const brow::Json& p)->brow::Error{s["locked"]=p["enabled"];return {};}})
       .label("count.display","Count","count")
       .button("count.increment","Increment","increment")
       .toggle("count.lock","Lock counter","locked","lock");
    return brow::run(app,argc,argv);
}
