#include "brow/effects.hpp"
#include "brow/renderer.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace brow;
int main(int argc,char** argv){
    Backend backend=Backend::Auto;std::string screenshot;
    try{for(int i=1;i<argc;++i){std::string arg=argv[i];if(arg=="--screenshot"&&i+1<argc)screenshot=argv[++i];else if(arg=="--backend"&&i+1<argc)backend=parse_backend(argv[++i]);else throw std::invalid_argument("Usage: brow-effects [--backend auto|vulkan|direct3d12|metal|software|legacy] [--screenshot FILE.bmp]");}}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    constexpr int width=880,height=480;const bool headless=!screenshot.empty();
    if(headless&&backend!=Backend::Auto&&backend!=Backend::Software){std::cerr<<"Screenshots use software rendering.\n";return 1;}
    if(!SDL_Init(headless?0:SDL_INIT_VIDEO))return 1;
    SDL_Window* w=nullptr;SDL_Surface* image=nullptr;SDL_Renderer* r=nullptr;int rc=0;
    try{
        if(headless){image=SDL_CreateSurface(width,height,SDL_PIXELFORMAT_RGBA32);if(image)r=SDL_CreateSoftwareRenderer(image);}
        else{w=SDL_CreateWindow("Brow compositor",width,height,SDL_WINDOW_HIGH_PIXEL_DENSITY|SDL_WINDOW_RESIZABLE);if(w)r=create_renderer(w,backend);}
        if(!r)throw std::runtime_error(SDL_GetError());
        if(!SDL_SetRenderLogicalPresentation(r,width,height,SDL_LOGICAL_PRESENTATION_LETTERBOX))throw std::runtime_error(SDL_GetError());
        if(w)SDL_SetRenderVSync(r,1);
        Canvas c(r);Compositor comp(c);Layer source(r,390,250),scratch(r,390,250),blurred(r,390,250);
        comp.paint(source,[](Canvas& c){
            c.clear({20,27,45});
            for(int i=0;i<390;i+=3){float t=i/390.f;c.rect({float(i),0,3,250},mix({18,46,83},{78,32,106},t));}
            for(int i=0;i<6;++i)c.rounded({20.f+54*i,23.f+float(i%2)*45,65,100},24,mix({26,183,168},{240,132,96},i/5.f));
            c.rounded({32,150,322,70},12,{13,20,40});
            c.text(44,165,"Brow / layer 01",25,{240,248,255},true);
        });
        int radius=12;bool running=true,dirty=true,needs_blur=true;
        while(running){
            if(dirty){
                if(needs_blur){comp.blur(source,scratch,blurred,radius);needs_blur=false;}
                c.sync_pixel_scale(width,height);c.clear({14,18,27});
                c.text(28,20,"Compositor",30,{235,242,255},true);
                c.text(28,75,"Source",17,{177,192,213},true);c.text(458,75,"Blurred layer",17,{177,192,213},true);
                comp.composite(source,{28,108,390,250});comp.composite(blurred,{458,108,390,250});
                c.rounded({480,185,346,90},14,{20,25,38,175});c.text(496,204,"Layer compositing",24,{255,255,255},true);c.text(498,242,"Independent render targets",16,{193,210,228});
                c.text(28,390,"Blur radius: "+std::to_string(radius)+" px",18,{235,242,255},true);
                c.rounded({28,425,390,6},3,{48,61,81});c.rounded({28,425,390*radius/32.f,6},3,{108,224,199});
                c.rounded({21+390*radius/32.f,420,15,16},7,{235,242,255});
                c.text(458,400,"Drag the slider or use arrow keys.",16,{177,192,213});
                if(!SDL_RenderPresent(r))throw std::runtime_error(SDL_GetError());dirty=false;
                if(headless){if(!SDL_SaveBMP(image,screenshot.c_str()))throw std::runtime_error(SDL_GetError());break;}
            }
            SDL_Event e;bool dragging=false;
            if(!SDL_WaitEvent(&e))break;
            do{
                SDL_ConvertEventToRenderCoordinates(r,&e);
                if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED)running=false;
                int next=radius;
                if(e.type==SDL_EVENT_KEY_DOWN){if(e.key.key==SDLK_ESCAPE)running=false;else if(e.key.key==SDLK_LEFT)next--;else if(e.key.key==SDLK_RIGHT)next++;}
                if(e.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&e.button.button==SDL_BUTTON_LEFT&&e.button.y>=410&&e.button.y<=447){dragging=true;next=static_cast<int>((e.button.x-28)*32/390);}
                if(e.type==SDL_EVENT_MOUSE_MOTION&&(dragging||(e.motion.state&SDL_BUTTON_LMASK))&&e.motion.y>=400&&e.motion.y<=455)next=static_cast<int>((e.motion.x-28)*32/390);
                if(e.type==SDL_EVENT_MOUSE_BUTTON_UP)dragging=false;
                if(e.type==SDL_EVENT_WINDOW_EXPOSED||e.type==SDL_EVENT_WINDOW_RESIZED||e.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)dirty=true;
                next=std::clamp(next,0,32);if(next!=radius){radius=next;needs_blur=dirty=true;}
            }while(SDL_PollEvent(&e));
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=1;}
    if(r)SDL_DestroyRenderer(r);if(w)SDL_DestroyWindow(w);if(image)SDL_DestroySurface(image);SDL_Quit();return rc;
}
