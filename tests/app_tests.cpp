#include "brow/app.hpp"
#include <iostream>
int main(){
    brow::App app("Test");
    app.state("value",false)
       .action({"set","Set",brow::Effect::LocalWrite,{{"enabled",{"boolean"}}},{},
         [](brow::State& s,const brow::Json& p)->brow::Error{s["value"]=p["enabled"];return {};}})
       .label("status","Value","value").toggle("toggle","Toggle","value","set");
    app.seal();
    if(app.snapshot()["nodes"].size()!=2)return 1;
    if(!app.activate("toggle")["ok"].asBool()||!app.kernel().state().at("value").asBool())return 2;
    if(!app.request(R"({"op":"invoke","expected_rev":1,"call":{"action":"set","params":{"enabled":false}}})")["ok"].asBool())return 3;
    if(app.kernel().state().at("value").asBool()||app.kernel().revision()!=2)return 4;
    if(app.activate("status")["ok"].asBool())return 5;
    std::cout<<"App API checks passed\n";
}
