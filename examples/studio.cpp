#include "brow/ui.hpp"
#include "brow/studio.hpp"
#include "brow/ipc.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace brow;
namespace {
constexpr Color bg{12,15,20}, surface{18,23,30}, card{21,27,36}, raised{28,35,46},
    line{43,54,69}, ink{238,244,253}, muted{151,166,188}, dim{112,128,151}, mint{124,235,200},
    cyan{102,180,255}, dark{9,22,21}, red{247,126,138};
struct Layout{
    Rect field,slider,toggle,run,reset,pause,left,right;
    float col,top;
    Layout(float w,float h){
        float margin=40;top=158;float gap=22;
        auto columns=flex({margin,top,w-margin*2,h-top-50},Axis::Horizontal,{{0,0.60f},{0,0.40f}},gap);
        left=columns[0];right=columns[1];col=left.w;
        field={left.x+24,top+83,col-48,48};
        slider={left.x+24,top+212,col-48,36};
        toggle={left.x+col-86,top+276,61,32};
        run={left.x+24,top+403,col-48,48};
        reset={w-146,24,106,40};
        pause={w-308,24,148,40};
    }
};
class Studio{
    Kernel model=studio_model();
    Session session=studio_session();
    std::unique_ptr<LocalServer> server;
    bool paused=false,editing=false,dragging=false,selectAll=false;
    float mouseX=-100,mouseY=-100;
    std::string draft,error,focused="demo.run";
    std::uint64_t editRev=0;
    Motion switchAnim,sliderAnim,runPulse;
    std::map<std::string,Motion> hover;
    bool active=false;
    static Rect narrow(Rect r,float m){return {r.x+m,r.y+m,r.w-2*m,r.h-2*m};}
    void invoke(const std::string&id,brow::Json params=brow::Json(::Json::objectValue),std::uint64_t expected=UINT64_MAX){
        if(expected==UINT64_MAX)expected=model.revision();
        const auto r=model.invoke(expected,{id,std::move(params)},session);
        if(r["ok"].asBool()){error.clear();if(id=="demo.run")runPulse.value=1.0f;}
        else error=r["error"]["message"].asString();
    }
    void set_slider(const Layout&l,float x){
        if(model.state().at("reduced").asBool())return;
        int value=std::clamp(static_cast<int>(std::lround((x-l.slider.x)/l.slider.w*100)),0,100);
        brow::Json p(::Json::objectValue);p["value"]=value;invoke("motion.set",p);
    }
    void edit(SDL_Window*w){draft=model.state().at("workspace").asString();editRev=model.revision();editing=true;selectAll=false;SDL_StartTextInput(w);}
    void finish(SDL_Window*w,bool save){
        if(!editing)return;
        if(save){brow::Json p(::Json::objectValue);p["name"]=draft;invoke("workspace.rename",p,editRev);}
        editing=false;selectAll=false;SDL_StopTextInput(w);
    }
    void toggle_motion(){brow::Json p(::Json::objectValue);p["enabled"]=!model.state().at("reduced").asBool();invoke("motion.reduce",p);}
    bool button(Canvas&c,Rect r,std::string_view id,std::string_view label,bool primary=false){
        const bool hot=r.contains(mouseX,mouseY);
        const auto val=hover[std::string(id)].value;
        Color fill=primary?mix(mint,{172,255,227},val):mix(raised,{42,53,68},val);
        c.outline(r,10,focused==id?mint:(primary?fill:line),fill,focused==id?2:1);
        float tx=r.x+(r.w-c.measure(label,15,true))/2;
        c.text(tx,r.y+(r.h-17)/2-1,label,15,primary?dark:ink,true);
        return hot;
    }
    void heading(Canvas&c,float x,float y,std::string_view label,std::string_view help){
        c.text(x,y,label,17,ink,true);
        if(!help.empty())c.text(x,y+26,help,13,muted);
    }
    void card_box(Canvas& c,Rect r){c.outline(r,16,line,surface);}
public:
    explicit Studio(const std::string& socket){
        if(!socket.empty())server=std::make_unique<LocalServer>(socket);
        sliderAnim.value=model.state().at("motion").asInt()/100.f;
    }
    bool connected()const{return server&&server->connected();}
    bool tick(float dt,const Layout&l){
        const auto oldrev=model.revision();bool before=connected();
        if(server)server->pump(model,session,paused);
        const bool reduced=model.state().at("reduced").asBool();
        float intensity=model.state().at("motion").asInt()/100.f;
        const float duration=0.12f+0.40f*intensity;
        bool changed=false;
        changed|=switchAnim.advance(reduced?1.f:0.f,dt,duration,reduced);
        changed|=sliderAnim.advance(intensity,dt,duration,reduced);
        changed|=runPulse.advance(0.f,dt,0.45f,reduced);
        for(const auto&[id,r]:std::vector<std::pair<std::string,Rect>>{{"demo.run",l.run},{"demo.reset",l.reset},{"agent.pause",l.pause},{"workspace.name",l.field},{"motion.reduce",l.toggle}}){
            changed|=hover[id].advance(r.contains(mouseX,mouseY)?1.f:0.f,dt,0.18f,reduced);
        }
        active=changed;
        return changed||model.revision()!=oldrev||before!=connected();
    }
    bool animating()const{return active;}
    void draw(Canvas&c,float w,float h,const Layout&l){
        const auto&s=model.state();const bool reduced=s.at("reduced").asBool();
        c.clear(bg);
        c.rect({0,0,w,88},surface);c.line(0,87,w,87,line);
        // Original mark: two overlapping blocks.
        c.rounded({40,25,39,39},12,mint);c.rounded({49,34,21,21},5,dark);
        c.rounded({53,38,17,17},4,mint);
        c.text(91,25,"Brow",25,ink,true);
        c.text(171,38,"STUDIO",11,muted,false,true);
        if(server)button(c,l.pause,"agent.pause",paused?"Resume agent":"Pause agent");else{
            c.rounded({l.pause.x,l.pause.y,l.pause.w,l.pause.h},10,raised);
            c.rounded({l.pause.x+12,l.pause.y+16,8,8},4,dim);
            c.text(l.pause.x+27,l.pause.y+10,"IPC off",14,muted,true);
        }
        button(c,l.reset,"demo.reset","Reset");
        c.text(40,106,"Workspace",28,ink,true);
        c.text(237,118,"Change state through the interface or the agent protocol.",13,muted);
        card_box(c,l.left);card_box(c,l.right);
        const float x=l.left.x+24,y=l.top;
        heading(c,x,y+24,"Workspace name","User data · committed with Enter.");
        const auto fieldBorder=focused=="workspace.name"?mint:mix(line,cyan,hover["workspace.name"].value*0.45f);
        c.outline(l.field,10,fieldBorder,bg,focused=="workspace.name"?2:1);
        c.clip(narrow(l.field,10));
        if(editing&&selectAll)c.rounded({l.field.x+12,l.field.y+10,std::min(l.field.w-24,c.measure(draft,17,true)+6),27},4,raised);
        c.text(l.field.x+14,l.field.y+12,editing?draft:s.at("workspace").asString(),17,ink,true);c.reset_clip();
        if(editing){float pos=std::min(l.field.x+l.field.w-14,l.field.x+14+c.measure(draft,17,true));c.line(pos,l.field.y+13,pos,l.field.y+35,mint);}
        c.line(x,y+158,l.left.x+l.left.w-24,y+158,line);
        heading(c,x,y+178,"Animation intensity","Controls the speed of visual transitions.");
        c.text(l.slider.x+l.slider.w-44,y+179,std::to_string(s.at("motion").asInt())+"%",15,reduced?dim:mint,true);
        Rect track{l.slider.x,l.slider.y+15,l.slider.w,6};
        c.rounded(track,3,raised);
        c.rounded({track.x,track.y,track.w*sliderAnim.value,track.h},3,reduced?dim:mint);
        c.rounded({track.x+track.w*sliderAnim.value-9,track.y-6,18,18},9,reduced?dim:ink);
        if(focused=="motion.speed"){
            c.outline({track.x+track.w*sliderAnim.value-12,track.y-9,24,24},12,mint,bg,1);
            c.rounded({track.x+track.w*sliderAnim.value-9,track.y-6,18,18},9,reduced?dim:ink);
        }
        heading(c,x,y+266,"Reduce motion","Disable transitions immediately.");
        c.rounded(l.toggle,16,mix(raised,mint,switchAnim.value));
        c.rounded({l.toggle.x+4+29*switchAnim.value,l.toggle.y+4,24,24},12,mix(muted,dark,switchAnim.value));
        if(focused=="motion.reduce")c.outline({l.toggle.x-3,l.toggle.y-3,l.toggle.w+6,l.toggle.h+6},19,mint,surface,1),c.rounded(l.toggle,16,mix(raised,mint,switchAnim.value)),c.rounded({l.toggle.x+4+29*switchAnim.value,l.toggle.y+4,24,24},12,mix(muted,dark,switchAnim.value));
        c.line(x,y+330,l.left.x+l.left.w-24,y+330,line);
        c.text(x,y+346,"Sample action",17,ink,true);
        c.text(x,y+371,"Runs a local action through the shared kernel.",13,muted);
        if(s.at("runs").asInt()<999)button(c,l.run,"demo.run","Run sample action",true);
        else{c.rounded(l.run,10,raised);c.text(l.run.x+16,l.run.y+12,"Run limit reached · reset workspace",15,muted,true);}
        c.text(x,y+468,error.empty()?s.at("activity").asString():error,13,error.empty()?muted:red);

        // Live semantic inspector. Uses the same state and revision as the controls.
        const float rx=l.right.x+24,rw=l.right.w-48;
        c.text(rx,y+24,"Semantic inspector",17,ink,true);
        c.text(rx,y+50,"State exposed to an agent, not screen pixels.",13,muted);
        c.outline({rx,y+87,rw,106},12,line,bg);
        c.text(rx+17,y+101,"REVISION",11,muted,false,true);
        c.text(rx+17,y+119,std::to_string(model.revision()),45,ink,true);
        c.text(rx+rw-99,y+101,"ACTIONS RUN",11,muted,false,true);
        std::string count=std::to_string(s.at("runs").asInt());
        c.text(rx+rw-17-c.measure(count,32,true),y+128,count,32,mix(mint,ink,runPulse.value),true);

        c.text(rx,y+215,"COMPONENT ID",11,muted,false,true);c.text(rx+rw-77,y+215,"ROLE",11,muted,false,true);
        const auto snapshot=model.snapshot(session);
        float rowY=y+241;
        for(const auto&node:snapshot["nodes"]){
            c.line(rx,rowY-4,rx+rw,rowY-4,line);
            c.text(rx,rowY+6,node["id"].asString(),13,ink,false,true);
            const auto role=node["role"].asString();
            c.text(rx+rw-c.measure(role,12,false,true),rowY+8,role,12,muted,false,true);
            rowY+=34;
        }
        c.rounded({rx,y+457,rw,37},8,raised);
        c.rounded({rx+12,y+470,10,10},5,server&&!paused&&connected()?mint:dim);
        c.text(rx+30,y+466,server?(paused?"Agent paused":connected()?"Agent connected":"Waiting for agent"):"Headless protocol available",13,muted);
        c.text(40,h-29,"Brow 0.1  /  Native SDL renderer",12,dim,false,true);
        std::string right=server?"Local IPC enabled":"Agent IPC is opt-in";
        c.text(w-40-c.measure(right,12,false,true),h-29,right,12,dim,false,true);
    }
    bool event(const SDL_Event&e,SDL_Window*w,const Layout&l){
        if(e.type==SDL_EVENT_MOUSE_MOTION){mouseX=e.motion.x;mouseY=e.motion.y;if(dragging)set_slider(l,mouseX);return true;}
        if(e.type==SDL_EVENT_MOUSE_BUTTON_UP&&e.button.button==SDL_BUTTON_LEFT){dragging=false;return true;}
        if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&e.button.button==SDL_BUTTON_LEFT){
            mouseX=e.button.x;mouseY=e.button.y;
            if(l.field.contains(mouseX,mouseY)){focused="workspace.name";if(!editing)edit(w);return true;}
            finish(w,false);
            if(l.slider.contains(mouseX,mouseY)){focused="motion.speed";dragging=!model.state().at("reduced").asBool();set_slider(l,mouseX);}
            else if(l.toggle.contains(mouseX,mouseY)){focused="motion.reduce";toggle_motion();}
            else if(l.run.contains(mouseX,mouseY)){focused="demo.run";if(model.state().at("runs").asInt()<999)invoke("demo.run");}
            else if(l.reset.contains(mouseX,mouseY)){focused="demo.reset";invoke("demo.reset");}
            else if(server&&l.pause.contains(mouseX,mouseY)){focused="agent.pause";paused=!paused;}
            return true;
        }
        if(e.type==SDL_EVENT_TEXT_INPUT&&editing){std::string add=e.text.text;if(selectAll){draft.clear();selectAll=false;}if(draft.size()+add.size()<=64)draft+=add;return true;}
        if(e.type==SDL_EVENT_KEY_DOWN){
            auto key=e.key.key;
            if(editing){
                if(key==SDLK_RETURN){finish(w,true);return true;}
                if(key==SDLK_ESCAPE){finish(w,false);return true;}
                if(key==SDLK_BACKSPACE&&selectAll){draft.clear();selectAll=false;return true;}
                if(key==SDLK_BACKSPACE&&!draft.empty()){std::size_t n=draft.size()-1;while(n>0&&(static_cast<unsigned char>(draft[n])&0xc0)==0x80)--n;draft.erase(n);return true;}
                if(key==SDLK_A&&(e.key.mod&SDL_KMOD_CTRL)){selectAll=true;return true;}
            }
            if(key==SDLK_TAB){finish(w,false);std::vector<std::string>order={"workspace.name","motion.speed","motion.reduce","demo.run","demo.reset"};if(server)order.push_back("agent.pause");
                auto it=std::find(order.begin(),order.end(),focused);int i=it==order.end()?0:static_cast<int>(it-order.begin());i=(i+(e.key.mod&SDL_KMOD_SHIFT?-1:1)+static_cast<int>(order.size()))%static_cast<int>(order.size());focused=order[i];return true;}
            if((key==SDLK_LEFT||key==SDLK_RIGHT)&&focused=="motion.speed"&&!model.state().at("reduced").asBool()){
                brow::Json p(::Json::objectValue);p["value"]=std::clamp(model.state().at("motion").asInt()+(key==SDLK_LEFT?-5:5),0,100);invoke("motion.set",p);return true;}
            if(key==SDLK_RETURN||key==SDLK_SPACE){
                if(focused=="workspace.name")edit(w);
                else if(focused=="motion.reduce")toggle_motion();
                else if(focused=="demo.run"||focused=="demo.reset")invoke(focused);
                else if(focused=="agent.pause"&&server)paused=!paused;
                return true;
            }
        }
        return false;
    }
};
}
int brow_studio_demo_main(int argc,char**argv){
    std::string socket,screenshot;
    for(int i=1;i<argc;++i){const std::string arg=argv[i];if(arg=="--agent-socket"&&i+1<argc)socket=argv[++i];else if(arg=="--screenshot"&&i+1<argc)screenshot=argv[++i];else{std::cerr<<"Usage: brow-studio [--agent-socket ABSOLUTE_PATH] [--screenshot FILE.bmp]\n";return 1;}}
    if(!screenshot.empty()){
        if(!SDL_Init(0)){std::cerr<<SDL_GetError()<<'\n';return 1;}
        SDL_Surface*surface=SDL_CreateSurface(1280,760,SDL_PIXELFORMAT_RGBA32);
        if(!surface)return 1;SDL_Renderer*r=SDL_CreateSoftwareRenderer(surface);if(!r){SDL_DestroySurface(surface);return 1;}
        int rc=0;try{Studio studio("");Canvas c(r);studio.draw(c,1280,760,Layout(1280,760));SDL_RenderPresent(r);if(!SDL_SaveBMP(surface,screenshot.c_str()))rc=1;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';rc=1;}
        SDL_DestroyRenderer(r);SDL_DestroySurface(surface);SDL_Quit();return rc;
    }
    if(!SDL_Init(SDL_INIT_VIDEO)){std::cerr<<SDL_GetError()<<'\n';return 1;}
    SDL_Window*w=nullptr;SDL_Renderer*r=nullptr;
    if(!SDL_CreateWindowAndRenderer("Brow Studio",1280,760,SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY,&w,&r)){std::cerr<<SDL_GetError()<<'\n';SDL_Quit();return 1;}
    SDL_SetWindowMinimumSize(w,1000,710);SDL_SetRenderVSync(r,1);
    int rc=0;
    try{
        Studio studio(socket);Canvas c(r);bool running=true,dirty=true;Uint64 prev=SDL_GetTicks();int width=1280,height=760;
        while(running){
            SDL_GetWindowSize(w,&width,&height);
            SDL_SetRenderLogicalPresentation(r,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX);
            c.sync_pixel_scale(width,height);
            Layout layout(static_cast<float>(width),static_cast<float>(height));
            SDL_Event e;
            const auto handle=[&](SDL_Event& ev){
                if(ev.type==SDL_EVENT_QUIT||ev.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED)running=false;
                else{SDL_ConvertEventToRenderCoordinates(r,&ev);dirty=studio.event(ev,w,layout)||dirty||ev.type==SDL_EVENT_WINDOW_EXPOSED||ev.type==SDL_EVENT_WINDOW_RESIZED||ev.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;}
            };
            if(!dirty&&!studio.animating()&&SDL_WaitEventTimeout(&e,32))handle(e);
            while(SDL_PollEvent(&e))handle(e);
            const Uint64 now=SDL_GetTicks();float dt=static_cast<float>(now-prev)/1000.f;prev=now;
            dirty=studio.tick(dt,layout)||dirty;if(dirty){studio.draw(c,width,height,layout);SDL_RenderPresent(r);dirty=false;}
            if(studio.animating())SDL_Delay(1);
        }
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';rc=1;}
    SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();return rc;
}

#ifndef BROW_STUDIO_EMBEDDED
int main(int argc,char** argv){return brow_studio_demo_main(argc,argv);}
#endif
