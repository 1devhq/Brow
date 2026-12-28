#include "brow/app.hpp"
#include "brow/ui.hpp"
#include <cmath>
#include <string>
using namespace brow;
int main(int argc,char** argv){
    App app("Brow Widget Gallery");
    Parameter range{"integer",0,100};range.step=5;
    Parameter str{"string"};str.max_length=160;
    Parameter notes=str;notes.max_length=2048;notes.multiline=true;
    Parameter choices=str;choices.choices={"System","Light","Dark"};
    brow::Json rows(::Json::arrayValue),tree(::Json::arrayValue),bars(::Json::arrayValue),list(::Json::arrayValue);
    for(int i=0;i<80;++i){
        brow::Json row(::Json::arrayValue);row.append("Process "+std::to_string(i+1));row.append(i*3);row.append("Ready");rows.append(row);
        list.append("Item "+std::to_string(i+1));
    }
    for(int i=0;i<6;++i){brow::Json row(::Json::objectValue);row["label"]="Node "+std::to_string(i+1);row["depth"]=i%3;tree.append(row);}
    for(int n:{2,6,12,-5,10,18,-3,16})bars.append(n);
    app.state("volume",50).state("enabled",true).state("check",false).state("name","Brow")
       .state("dialog",false).state("shortcut","Ctrl+K").state("notes","Type here").state("choice","System").state("radio","System").state("tab","Light")
       .state("rows",rows).state("list",list).state("tree",tree).state("chart",bars)
       .setter("shortcut.set","Set shortcut","shortcut",str)
       .action({"dialog.open","Open dialog",Effect::LocalWrite,{},{},[](State& s,const brow::Json&)->Error{s["dialog"]=true;return {};}})
       .action({"dialog.close","Close dialog",Effect::LocalWrite,{},{},[](State& s,const brow::Json&)->Error{s["dialog"]=false;return {};}})
       .setter("volume.set","Set volume","volume",range)
       .setter("enabled.set","Toggle","enabled",{"boolean"},"enabled")
       .setter("check.set","Check","check",{"boolean"},"enabled")
       .setter("name.set","Set name","name",str)
       .setter("notes.set","Set notes","notes",notes)
       .setter("choice.set","Choose","choice",choices)
       .setter("radio.set","Radio","radio",choices)
       .setter("tab.set","Tab","tab",choices)
       .action({"reset","Reset volume",Effect::LocalWrite,{},{},[](State& s,const brow::Json&)->Error{s["volume"]=50;return {};}})
       .begin(WidgetKind::Toolbar,"toolbar","Tools")
          .button("reset.button","Reset volume","reset")
          .label("status","Current volume","volume")
          .button("dialog.open.button","Open modal","dialog.open")
       .end()
       .begin(WidgetKind::Grid,"gallery","Gallery",2)
          .begin(WidgetKind::Card,"controls","Controls")
             .toggle("enable","Enabled","enabled","enabled.set")
             .checkbox("check","Checkbox","check","check.set")
             .slider("slider","Volume","volume","volume.set",0,100,5)
             .number("number","Level","volume","volume.set",0,100,5)
             .progress("progress","Progress","volume")
          .end()
          .begin(WidgetKind::Card,"inputs","Inputs")
             .icon("example.icon","Keyboard shortcuts","*")
             .keybind("keybind","Shortcut","shortcut","shortcut.set")
             .text("name","Name","name","name.set")
             .text("notes","Notes (Ctrl+Enter commits)","notes","notes.set",true)
             .choice(WidgetKind::Select,"select","Theme preference","choice","choice.set",choices.choices)
             .choice(WidgetKind::Radio,"radio","Radio group","radio","radio.set",choices.choices)
             .choice(WidgetKind::Tabs,"tabs","Tab selection","tab","tab.set",choices.choices)
             .begin_if(WidgetKind::Panel,"panel.system","System page","tab","System").label("system.info","Follow system preference").end()
             .begin_if(WidgetKind::Panel,"panel.light","Light page","tab","Light").label("light.info","Light appearance selected").end()
             .begin_if(WidgetKind::Panel,"panel.dark","Dark page","tab","Dark").label("dark.info","Dark appearance selected").end()
          .end()
          .begin(WidgetKind::Card,"chart.card","Chart")
             .data(WidgetKind::Chart,"chart","Sample values","chart")
             .custom("signal.preview","Custom signal preview",100,[](Canvas& c,Rect r,const State& state,const Theme& theme){
                 auto rgb=[](unsigned n){return Color{static_cast<unsigned char>(n>>16),static_cast<unsigned char>(n>>8),static_cast<unsigned char>(n)};};
                 float amplitude=state.at("volume").asFloat()/100.f;
                 c.line(r.x,r.y+r.h/2,r.x+r.w,r.y+r.h/2,rgb(theme.border));
                 float x=r.x,y=r.y+r.h/2;
                 for(int i=1;i<=48;++i){float nx=r.x+r.w*i/48.f,ny=r.y+r.h/2+std::sin(i*0.43f)*r.h*0.42f*amplitude;c.stroke(x,y,nx,ny,1.6f,rgb(theme.accent));x=nx;y=ny;}
             },"volume")
             .data(WidgetKind::Tree,"tree","Tree (read only)","tree")
          .end()
          .begin(WidgetKind::Card,"table.card","Data")
             .begin(WidgetKind::Scroll,"process.scroll","Processes")
                .data(WidgetKind::Table,"table","Processes / ID / Status","rows")
             .end()
          .end()
       .end()
       .begin(WidgetKind::Scroll,"list.scroll","Items").data(WidgetKind::List,"list","List","list").end()
       .begin_if(WidgetKind::Dialog,"dialog","Example dialog","dialog",true)
          .label("dialog.text","Only this modal receives input.")
          .button("dialog.close.button","Close dialog","dialog.close")
       .end();
    app.bind_theme("choice").variant("reset.button",Variant::Quiet).variant("dialog.open.button",Variant::Primary);
    LayoutStyle toolbar;toolbar.responsive_cell=150;app.layout("toolbar",toolbar);
    LayoutStyle grid;grid.responsive_cell=380;grid.gap=14;app.layout("gallery",grid);
    LayoutStyle status;status.weight=2;app.layout("status",status);
    LayoutStyle scroll;scroll.viewport_height=280;app.layout("process.scroll",scroll).layout("list.scroll",scroll);
    return run(app,argc,argv);
}
