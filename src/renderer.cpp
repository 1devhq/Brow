#include "brow/renderer.hpp"
#include <stdexcept>
namespace brow {
Backend parse_backend(std::string_view s){
    if(s=="auto")return Backend::Auto;if(s=="vulkan")return Backend::Vulkan;
    if(s=="direct3d12"||s=="d3d12")return Backend::Direct3D12;if(s=="metal")return Backend::Metal;
    if(s=="software")return Backend::Software;if(s=="legacy")return Backend::Legacy;
    throw std::invalid_argument("unknown backend: "+std::string(s));
}
std::string_view backend_name(Backend b){
    switch(b){case Backend::Auto:return "auto";case Backend::Vulkan:return "vulkan";case Backend::Direct3D12:return "direct3d12";case Backend::Metal:return "metal";case Backend::Software:return "software";case Backend::Legacy:return "legacy";}return "unknown";
}
RendererInfo renderer_info(SDL_Renderer* r){
    RendererInfo out;if(!r)return out;if(const char* n=SDL_GetRendererName(r))out.renderer=n;
#if SDL_VERSION_ATLEAST(3,4,0)
    if(auto* gpu=SDL_GetGPURendererDevice(r)){if(const char* n=SDL_GetGPUDeviceDriver(gpu))out.gpu_driver=n;out.custom_shaders=SDL_GetGPUShaderFormats(gpu)!=0;}
#endif
    return out;
}
std::vector<std::string> available_backends(){
    std::vector<std::string> out;
    for(int i=0;i<SDL_GetNumGPUDrivers();++i)if(const char* n=SDL_GetGPUDriver(i))out.push_back(std::string("gpu: ")+n);
    for(int i=0;i<SDL_GetNumRenderDrivers();++i)if(const char* n=SDL_GetRenderDriver(i))out.push_back(std::string("renderer: ")+n);
    return out;
}
SDL_Renderer* create_renderer(SDL_Window* window,Backend b){
    if(b==Backend::Software)return SDL_CreateRenderer(window,"software");
    if(b==Backend::Legacy)return SDL_CreateRenderer(window,nullptr);
#if SDL_VERSION_ATLEAST(3,4,0)
    if(b==Backend::Auto){
        if(auto* r=SDL_CreateGPURenderer(nullptr,window))return r;
        SDL_ClearError();return SDL_CreateRenderer(window,nullptr);
    }
    // The hint selects the device for the implicit GPU renderer. Verify the
    // selected API, since explicit backend selection must fail honestly.
    const char* previous=SDL_GetHint(SDL_HINT_GPU_DRIVER);
    const bool had=previous!=nullptr;const std::string saved=had?previous:"";
    const std::string requested(backend_name(b));
    SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER,requested.c_str(),SDL_HINT_OVERRIDE);
    auto* r=SDL_CreateGPURenderer(nullptr,window);
    const std::string error=r?"":SDL_GetError();
    if(had)SDL_SetHintWithPriority(SDL_HINT_GPU_DRIVER,saved.c_str(),SDL_HINT_OVERRIDE);else SDL_ResetHint(SDL_HINT_GPU_DRIVER);
    if(!r){SDL_SetError("%s",error.c_str());return nullptr;}
    if(renderer_info(r).gpu_driver!=requested){SDL_DestroyRenderer(r);SDL_SetError("Requested GPU backend unavailable: %s",requested.c_str());return nullptr;}
    return r;
#else
    if(b==Backend::Auto)return SDL_CreateRenderer(window,nullptr);
    SDL_SetError("Explicit GPU backends require SDL 3.4 or later");return nullptr;
#endif
}
}
