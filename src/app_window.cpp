#include "brow/app.hpp"
#include "brow/ui.hpp"
#include "brow/protocol.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
namespace brow {
namespace {
constexpr Color bg{16,20,27}, panel{32,40,52}, ink{238,244,253}, muted{150,165,185}, accent{124,235,200};
Rect bounds(std::size_t i,int width){return {24,76+static_cast<float>(i)*52,std::max(1.f,width-48.f),44};}
bool enabled(const Widget& w,const Json& snap){
    for(const auto& a:snap["actions"])if(a["id"].asString()==w.action)return a["enabled"].asBool();
    return false;
}
void draw(App& app,Canvas& c,int width,int height,std::size_t focus,const std::string& error){
    c.clear(bg);c.text(24,20,app.title(),26,ink,true);
    const auto snap=app.snapshot();
    for(std::size_t i=0;i<app.widgets().size();++i){
        const auto& w=app.widgets()[i];auto r=bounds(i,width);
        if(r.y+r.h>height-36)break;
        const bool active=enabled(w,snap);
        c.outline(r,8,i==focus&&active?accent:panel,panel);
        std::string label=w.label;
        if(!w.state.empty()){
            const auto& v=app.kernel().state().at(w.state);
            label+=": "+(v.isString()?v.asString():encode(v));
        }
        c.clip({r.x+8,r.y,r.w-16,r.h});c.text(r.x+12,r.y+11,label,17,w.kind==WidgetKind::Label||active?ink:muted);c.reset_clip();
    }
    c.text(24,height-28,error.empty()?"Revision "+std::to_string(app.kernel().revision()):error,13,muted);
}
}
int run(App& app,int argc,char** argv){
    try{
        app.seal();
        if(argc==2&&std::string(argv[1])=="--agent"){
            std::string line;while(std::getline(std::cin,line))std::cout<<encode(app.request(line))<<std::endl;return 0;
        }
        bool screenshot=argc==3&&std::string(argv[1])=="--screenshot";
        if(argc!=1&&!screenshot)throw std::invalid_argument("Usage: app [--agent | --screenshot FILE.bmp]");
        if(app.widgets().size()>18)throw std::invalid_argument("Prototype window supports up to 18 widgets");
        int width=640,height=std::max(320,120+static_cast<int>(app.widgets().size())*52);
        if(!SDL_Init(screenshot?0:SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
        SDL_Window* window=nullptr;SDL_Surface* surface=nullptr;SDL_Renderer* renderer=nullptr;
        int rc=0;
        try{
            if(screenshot){surface=SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32);if(surface)renderer=SDL_CreateSoftwareRenderer(surface);}
            else if(SDL_CreateWindowAndRenderer(app.title().c_str(),width,height,SDL_WINDOW_HIGH_PIXEL_DENSITY,&window,&renderer)){SDL_SetRenderVSync(renderer,1);}
            if(!renderer)throw std::runtime_error(SDL_GetError());
            if(!SDL_SetRenderLogicalPresentation(renderer,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX))throw std::runtime_error(SDL_GetError());
            Canvas c(renderer);std::size_t focus=app.widgets().size();std::string error;
            auto advance=[&](bool reverse){
                const auto n=app.widgets().size();if(!n)return;
                auto snap=app.snapshot();
                for(std::size_t j=0;j<n;++j){focus=focus>=n?(reverse?n-1:0):(reverse?(focus+n-1)%n:(focus+1)%n);if(enabled(app.widgets()[focus],snap))return;}
                focus=n;
            };
            auto activate=[&](){if(focus>=app.widgets().size())return;auto result=app.activate(app.widgets()[focus].id);error=result["ok"].asBool()?"":result["error"]["message"].asString();};
            advance(false);draw(app,c,width,height,focus,error);SDL_RenderPresent(renderer);
            if(screenshot){if(!SDL_SaveBMP(surface,argv[2]))throw std::runtime_error(SDL_GetError());}
            else{
                SDL_Event e;bool running=true;
                while(running&&SDL_WaitEvent(&e)){
                    if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED)break;
                    SDL_ConvertEventToRenderCoordinates(renderer,&e);
                    if(e.type==SDL_EVENT_MOUSE_BUTTON_UP&&e.button.button==SDL_BUTTON_LEFT){
                        auto snap=app.snapshot();
                        for(std::size_t i=0;i<app.widgets().size();++i)if(bounds(i,width).contains(e.button.x,e.button.y)&&enabled(app.widgets()[i],snap)){focus=i;activate();break;}
                    }else if(e.type==SDL_EVENT_KEY_DOWN&&!e.key.repeat){
                        if(e.key.key==SDLK_TAB)advance((e.key.mod&SDL_KMOD_SHIFT)!=0);
                        else if(e.key.key==SDLK_RETURN||e.key.key==SDLK_SPACE){if(focus<app.widgets().size()&&enabled(app.widgets()[focus],app.snapshot()))activate();}
                        else if(e.key.key==SDLK_ESCAPE)running=false;
                    }
                    draw(app,c,width,height,focus,error);SDL_RenderPresent(renderer);
                }
            }
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=1;}
        if(renderer)SDL_DestroyRenderer(renderer);if(surface)SDL_DestroySurface(surface);if(window)SDL_DestroyWindow(window);SDL_Quit();return rc;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
}
