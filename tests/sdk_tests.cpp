#include "brow/editor.hpp"
#include "brow/protocol.hpp"
#include <iostream>
#include <stdexcept>
#define CHECK(x) do{if(!(x))throw std::runtime_error("line "+std::to_string(__LINE__)+": " #x);}while(0)
using namespace brow;
int main(){
    try{
        auto j=starter_project();auto app=build_project(j);
        CHECK(app->widgets().size()==6);
        CHECK(app->activate("inc")["ok"].asBool());CHECK(app->kernel().state().at("count").asInt()==1);
        CHECK(app->input("enabled",false,0)["error"]["code"].asString()=="STALE_REVISION");
        CHECK(app->input("enabled",false,1)["ok"].asBool());CHECK(!app->activate("inc")["ok"].asBool());
        auto deny=j;deny.removeMember("agent_actions");auto local=build_project(deny);
        CHECK(!local->request(R"({"op":"invoke","expected_rev":0,"call":{"action":"increment"}})")["ok"].asBool());CHECK(local->activate("inc")["ok"].asBool());
        try{(void)parse_json(R"({"a":1,"a":2})");throw std::runtime_error("accepted duplicate");}catch(const std::invalid_argument&){}
        const auto original=j;add_editor_widget(j,"slider","counter");CHECK(build_project(j)->widgets().size()==7);
        edit_editor_widget(j,"slider.1","Volume","buttons");CHECK(build_project(j)->widgets().back().label!="");
        move_editor_widget(j,"slider.1",-1);auto changed=build_project(j);CHECK(changed->widgets().size()==7);
        try{edit_editor_widget(j,"counter","Cycle","buttons");throw std::runtime_error("accepted cycle");}catch(const std::invalid_argument&){}
        remove_editor_widget(j,"buttons");CHECK(build_project(j)->widgets().size()==3);
        auto editor=editor_model(format_project(original));CHECK(editor->snapshot()["ok"].asBool());
        CHECK(editor->activate("validate")["ok"].asBool());CHECK(editor->kernel().state().at("status").asString()=="Project valid");
        CHECK(editor->input("palette","checkbox",editor->kernel().revision())["ok"].asBool());CHECK(editor->activate("add")["ok"].asBool());
        CHECK(build_project(parse_json(editor->kernel().state().at("source").asString()))->widgets().size()==7);
        CHECK(editor->activate("preview")["ok"].asBool());CHECK(editor->kernel().state().at("command").asString()=="preview");
        CHECK(editor->input("source","{",editor->kernel().revision())["ok"].asBool());CHECK(editor->activate("validate")["ok"].asBool());CHECK(editor->kernel().state().at("status").asString()!="Project valid");
        std::cout<<"Project, layout palette and editor model: PASS\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
