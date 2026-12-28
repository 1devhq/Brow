#include "brow/effects.hpp"
#include "brow/renderer.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
using namespace brow;
int main(int argc,char** argv){
    if(argc<2||argc>4){std::cerr<<"Usage: brow-gpu-tests shader-file [backend] [spirv|dxil|msl|metallib]\n";return 1;}
    if(!SDL_Init(SDL_INIT_VIDEO)){std::cerr<<SDL_GetError()<<'\n';return 2;}
    auto* w=SDL_CreateWindow("Brow GPU conformance",96,96,SDL_WINDOW_HIDDEN);
    auto backend=argc>=3?parse_backend(argv[2]):Backend::Vulkan;
    auto* r=w?create_renderer(w,backend):nullptr;int rc=0;
    if(!r){std::cerr<<SDL_GetError()<<'\n';rc=3;}
    else try{
        std::ifstream input(argv[1],std::ios::binary);
        FragmentProgram p;p.format=SDL_GPU_SHADERFORMAT_SPIRV;
        if(argc==4){std::string format=argv[3];if(format=="dxil")p.format=SDL_GPU_SHADERFORMAT_DXIL;else if(format=="msl"){p.format=SDL_GPU_SHADERFORMAT_MSL;p.entrypoint="main0";}else if(format=="metallib"){p.format=SDL_GPU_SHADERFORMAT_METALLIB;p.entrypoint="main0";}else if(format!="spirv")throw std::invalid_argument("unknown shader format");}p.code.assign(std::istreambuf_iterator<char>(input),{});
        if(p.code.empty())throw std::runtime_error("shader file missing");
        Canvas c(r);Compositor comp(c);Layer src(r,64,64),out(r,64,64);
        comp.paint(src,[](Canvas& a){a.clear({255,0,0,255});});
        comp.paint(out,[&](Canvas& a){a.clear({0,0,0,255});comp.shade(src,{0,0,64,64},p);});
        comp.paint(out,[&](Canvas& a){a.clear({0,0,0,255});comp.shade(src,{0,0,64,64},p);});
        if(comp.shader_compilations()!=1)rc=6;
        comp.paint(out,[&](Canvas&){
            SDL_Rect area{30,30,1,1};auto* result=SDL_RenderReadPixels(r,&area);
            Uint8 rr=0,g=0,b=0,a=0;
            if(!result||!SDL_ReadSurfacePixel(result,0,0,&rr,&g,&b,&a)||g<150||rr>70||b<20||b>100)rc=4;
            if(result)SDL_DestroySurface(result);
        });
        c.clear({0,0,0,255});comp.composite(out,{0,0,64,64});SDL_RenderPresent(r);
        std::cout<<"GPU: "<<renderer_info(r).gpu_driver<<" shader result "<<rc<<'\n';
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=5;}
    if(r)SDL_DestroyRenderer(r);if(w)SDL_DestroyWindow(w);SDL_Quit();return rc;
}
