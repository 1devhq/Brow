#include "brow/app.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace brow;
int main(){
    int checks=0,failed=0;
    auto check=[&](bool yes,const char* name){++checks;if(!yes){++failed;std::cerr<<"FAIL: "<<name<<'\n';}};
    App app("Widgets");
    Parameter range{"integer",0,100};range.step=5;
    Parameter text{"string"};text.max_length=20;text.multiline=true;
    Parameter choice{"string"};choice.max_length=20;choice.choices={"A","B"};
    brow::Json rows(::Json::arrayValue);for(int i=0;i<1000;++i)rows.append(i);
    app.state("n",50).state("on",false).state("text","init").state("option","A").state("rows",rows)
       .setter("n.set","Number","n",range)
       .setter("on.set","On","on",{"boolean"},"enabled")
       .setter("text.set","Text","text",text)
       .setter("option.set","Option","option",choice)
       .begin(WidgetKind::Card,"card","Card")
          .begin(WidgetKind::Row,"row","Row")
             .slider("slider","Slider","n","n.set",0,100,5)
             .number("number","Number","n","n.set",0,100,5)
          .end()
          .checkbox("check","Check","on","on.set")
          .text("text","Text","text","text.set",true)
          .choice(WidgetKind::Select,"choice","Choice","option","option.set",choice.choices)
       .end()
       .begin_if(WidgetKind::Panel,"conditional","Conditional","on",true).label("hidden","Conditional child").end()
       .data(WidgetKind::List,"list","List","rows")
       .agent_actions(Session{{"n.set","text.set"}});
    app.seal();
    check(app.snapshot()["nodes"].size()==10,"semantic count");
    auto snap=app.snapshot();bool hierarchy=false;
    for(auto& n:snap["nodes"])if(n["id"]=="slider")hierarchy=n["parent"]=="row"&&n["focusable"].asBool()&&n["role"]=="slider";
    check(hierarchy,"parent/focusable/role");
    auto layout=layout_widgets(app.widgets(),app.kernel().state(),{0,0,600,400},app.theme());
    check(layout.placements.size()==8&&layout.height>24000,"large content layout");
    Rect slider{},number{};
    for(auto p:layout.placements){if(app.widgets()[p.widget].id=="slider")slider=p.rect;if(app.widgets()[p.widget].id=="number")number=p.rect;}
    check(slider.y==number.y&&slider.x+slider.w<=number.x&&number.x+number.w<=600,"nested row geometry");
    auto small=layout_widgets(app.widgets(),app.kernel().state(),{0,0,20,400},app.theme());
    bool clean=true;for(auto p:small.placements)clean&=std::isfinite(p.rect.w)&&p.rect.w>=0&&p.rect.h>=0;
    check(clean,"constrained layout");
    check(app.input("slider",55,0)["ok"].asBool(),"slider action");
    check(app.input("number",57,1)["error"]["code"]=="INVALID_VALUE","step");
    check(app.input("slider",105,1)["error"]["code"]=="INVALID_VALUE","range");
    check(app.input("slider",60,0)["error"]["code"]=="STALE_REVISION","stale revision");
    check(app.request(R"({"op":"invoke","expected_rev":1,"call":{"action":"n.set","params":{"value":57}}})")["error"]["code"]=="INVALID_VALUE","agent step validation");
    check(app.activate("check")["ok"].asBool()&&app.kernel().state().at("on").asBool(),"checkbox");
    auto shown=layout_widgets(app.widgets(),app.kernel().state(),{0,0,600,400},app.theme());
    check(shown.placements.size()==10,"conditional layout revealed");
    bool child_visible=false;const auto after=app.snapshot();
    for(const auto& n:after["nodes"])if(n["id"]=="hidden")child_visible=n["visible"].asBool();
    check(child_visible,"semantic visibility inherited");
    check(app.request(R"({"op":"invoke","expected_rev":2,"call":{"action":"on.set","params":{"enabled":false}}})")["error"]["code"]=="CAPABILITY_DENIED","agent allowlist");
    check(app.input("text","two\nlines",2)["ok"].asBool(),"multiline opt in");
    check(app.input("choice","C",3)["error"]["code"]=="INVALID_VALUE","choice validation");
    check(app.input("choice","B",3)["ok"].asBool(),"choice commit");
    check(app.activate("list")["error"]["code"]=="INVALID_WIDGET","passive list");
    try{App bad("bad");bad.begin(WidgetKind::Row,"r");bad.seal();check(false,"unclosed container");}catch(const std::logic_error&){check(true,"unclosed container");}
    try{App bad("bad");bad.state("n",0).setter("set","Set","n",range).slider("s","S","n","set",0,99,5);bad.seal();check(false,"schema mismatch");}catch(const std::invalid_argument&){check(true,"schema mismatch");}
    App modal("Modal");
    modal.state("open",false)
         .action({"open","Open",Effect::LocalWrite,{},{},[](State& s,const brow::Json&)->Error{s["open"]=true;return {};}})
         .action({"close","Close",Effect::LocalWrite,{},{},[](State& s,const brow::Json&)->Error{s["open"]=false;return {};}})
         .button("launcher","Open","open")
         .begin_if(WidgetKind::Dialog,"dialog","Dialog","open",true).button("close","Close","close").end();
    modal.seal();
    check(layout_widgets(modal.widgets(),modal.kernel().state(),{0,0,600,400},modal.theme()).placements.size()==1,"hidden modal");
    check(modal.activate("launcher")["ok"].asBool(),"open modal");
    auto modal_layout=layout_widgets(modal.widgets(),modal.kernel().state(),{0,0,600,400},modal.theme());
    check(modal_layout.placements.size()==2&&modal_layout.placements[0].widget==1,"modal focuses layout");
    bool outside_hidden=false,dialog_visible=false;
    const auto modal_snap=modal.snapshot();
    for(const auto& n:modal_snap["nodes"]){if(n["id"]=="launcher")outside_hidden=!n["visible"].asBool();if(n["id"]=="dialog")dialog_visible=n["modal"].asBool()&&n["visible"].asBool();}
    check(outside_hidden&&dialog_visible,"modal semantic visibility");
    check(modal.activate("close")["ok"].asBool()&&layout_widgets(modal.widgets(),modal.kernel().state(),{0,0,600,400},modal.theme()).placements.size()==1,"close modal");
    std::cout<<checks-failed<<"/"<<checks<<" widget checks passed\n";return failed?1:0;
}
