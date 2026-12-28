#include "brow/effects.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace brow {
namespace {
void require(bool condition){if(!condition)throw std::runtime_error(SDL_GetError());}
SDL_FRect frect(Rect b){return {b.x,b.y,b.w,b.h};}
}
Layer::Layer(SDL_Renderer* r,int w,int h):renderer_(r),width_(w),height_(h){
    if(!r||w<1||h<1||w>4096||h>4096||static_cast<long long>(w)*h>16777216)throw std::invalid_argument("invalid layer dimensions");
    texture_=SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,w,h);if(!texture_)throw std::runtime_error(SDL_GetError());
    SDL_SetTextureBlendMode(texture_,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(texture_,SDL_SCALEMODE_LINEAR);
}
Layer::~Layer(){if(texture_)SDL_DestroyTexture(texture_);}
struct Compositor::Impl{
    unsigned compilations=0;
#if SDL_VERSION_ATLEAST(3,4,0)
    struct Entry{
        FragmentProgram program;
        SDL_GPUDevice* device=nullptr;SDL_GPUShader* shader=nullptr;SDL_GPURenderState* state=nullptr;
        ~Entry(){if(state)SDL_DestroyGPURenderState(state);if(shader)SDL_ReleaseGPUShader(device,shader);}
    };
    std::vector<std::unique_ptr<Entry>> entries;
#endif
};
Compositor::Compositor(Canvas& c):canvas_(c),renderer_(c.native_renderer()),impl_(std::make_unique<Impl>()){}
Compositor::~Compositor()=default;
unsigned Compositor::shader_compilations()const{return impl_->compilations;}
void Compositor::validate(const Layer& l)const{if(l.renderer_!=renderer_||!l.texture_)throw std::invalid_argument("layer belongs to another renderer");}
void Compositor::paint(Layer& l,const std::function<void(Canvas&)>& draw){
    validate(l);auto* previous=SDL_GetRenderTarget(renderer_);
    if(previous==l.texture_)throw std::invalid_argument("recursive layer target");
    const float scale=canvas_.pixel_scale();
    SDL_Rect clip{};bool clipped=SDL_RenderClipEnabled(renderer_);SDL_GetRenderClipRect(renderer_,&clip);
    require(SDL_SetRenderTarget(renderer_,l.texture_));
    auto restore=[&]{SDL_SetRenderTarget(renderer_,previous);SDL_SetRenderClipRect(renderer_,clipped?&clip:nullptr);canvas_.set_pixel_scale(scale);};
    try{require(SDL_SetRenderLogicalPresentation(renderer_,l.width_,l.height_,SDL_LOGICAL_PRESENTATION_DISABLED));require(SDL_SetRenderClipRect(renderer_,nullptr));canvas_.set_pixel_scale(1);draw(canvas_);restore();}catch(...){restore();throw;}
}
void Compositor::composite(const Layer& l,Rect dst,float opacity){
    validate(l);if(SDL_GetRenderTarget(renderer_)==l.texture_)throw std::invalid_argument("layer feedback");
    if(!std::isfinite(opacity))throw std::invalid_argument("invalid opacity");
    auto r=frect(dst);require(SDL_SetTextureAlphaMod(l.texture_,static_cast<Uint8>(std::lround(std::clamp(opacity,0.f,1.f)*255))));
    const bool ok=SDL_RenderTexture(renderer_,l.texture_,nullptr,&r);
    SDL_SetTextureAlphaMod(l.texture_,255);require(ok);
}
void Compositor::blur(const Layer& source,Layer& scratch,Layer& output,int radius){
    validate(source);validate(scratch);validate(output);
    if(&source==&scratch||&source==&output||&scratch==&output||source.width()!=scratch.width()||source.width()!=output.width()||source.height()!=scratch.height()||source.height()!=output.height()||radius<0||radius>32)throw std::invalid_argument("invalid blur layers or radius");
    // Integer weights sum to 255 and each tap uses GPU texture blending.
    constexpr int weights[9]={7,17,31,45,55,45,31,17,7};
    auto pass=[&](const Layer& from,Layer& to,bool horizontal){
        paint(to,[&](Canvas& c){
            c.clear({0,0,0,255});auto* tex=from.texture_;const float w=static_cast<float>(from.width()),h=static_cast<float>(from.height());
            require(SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_ADD));
            auto reset=[&]{SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);SDL_SetTextureAlphaMod(tex,255);};
            try{
                for(int i=0;i<9;++i){
                    float d=std::round((i-4)*radius/4.f);d=std::clamp(d,-(horizontal?w:h)+1,(horizontal?w:h)-1);
                    require(SDL_SetTextureAlphaMod(tex,static_cast<Uint8>(weights[i])));
                    SDL_FRect src{0,0,w,h},dst{horizontal?d:0,horizontal?0:d,w,h};
                    require(SDL_RenderTexture(renderer_,tex,&src,&dst));
                    // Replicate the nearest edge pixel instead of darkening the boundary.
                    if(d!=0){
                        if(horizontal){src={d>0?0:w-1,0,1,h};dst={d>0?0:w+d,0,std::abs(d),h};}
                        else{src={0,d>0?0:h-1,w,1};dst={0,d>0?0:h+d,w,std::abs(d)};}
                        require(SDL_RenderTexture(renderer_,tex,&src,&dst));
                    }
                }
                reset();
            }catch(...){reset();throw;}
        });
    };
    if(radius==0){paint(output,[&](Canvas& c){c.clear({0,0,0,255});composite(source,{0,0,float(source.width()),float(source.height())});});return;}
    pass(source,scratch,true);pass(scratch,output,false);
}
void Compositor::shade(const Layer& l,Rect dst,const FragmentProgram& p,std::span<const std::byte> uniforms){
    validate(l);if(SDL_GetRenderTarget(renderer_)==l.texture_)throw std::invalid_argument("shader feedback");
    if(p.code.empty()||p.code.size()>4*1024*1024||p.entrypoint.empty()||p.entrypoint.size()>128||uniforms.size()>4096||p.uniform_block!=!uniforms.empty())throw std::invalid_argument("invalid fragment program");
#if SDL_VERSION_ATLEAST(3,4,0)
    auto* gpu=SDL_GetGPURendererDevice(renderer_);
    if(!gpu||!(SDL_GetGPUShaderFormats(gpu)&p.format))throw std::runtime_error("fragment program unsupported by active renderer");
    SDL_GPURenderState* state=nullptr;
    for(const auto& e:impl_->entries)if(e->program.format==p.format&&e->program.code==p.code&&e->program.entrypoint==p.entrypoint&&e->program.uniform_block==p.uniform_block){state=e->state;break;}
    if(!state){
        auto e=std::make_unique<Impl::Entry>();e->program=p;e->device=gpu;
        SDL_GPUShaderCreateInfo desc{};desc.code=p.code.data();desc.code_size=p.code.size();desc.entrypoint=p.entrypoint.c_str();desc.format=p.format;desc.stage=SDL_GPU_SHADERSTAGE_FRAGMENT;desc.num_samplers=1;desc.num_uniform_buffers=p.uniform_block?1:0;
        e->shader=SDL_CreateGPUShader(gpu,&desc);if(!e->shader)throw std::runtime_error(SDL_GetError());
        SDL_GPURenderStateCreateInfo info{};info.fragment_shader=e->shader;
        e->state=SDL_CreateGPURenderState(renderer_,&info);if(!e->state)throw std::runtime_error(SDL_GetError());
        state=e->state;if(impl_->entries.size()>=8)impl_->entries.erase(impl_->entries.begin());
        impl_->entries.push_back(std::move(e));++impl_->compilations;
    }
    auto reset=[&]{SDL_SetGPURenderState(renderer_,nullptr);SDL_FlushRenderer(renderer_);};
    try{if(p.uniform_block)require(SDL_SetGPURenderStateFragmentUniforms(state,0,uniforms.data(),static_cast<Uint32>(uniforms.size())));require(SDL_SetGPURenderState(renderer_,state));composite(l,dst);reset();}catch(...){reset();throw;}
#else
    (void)dst;throw std::runtime_error("custom fragment programs require SDL 3.4");
#endif
}
}
