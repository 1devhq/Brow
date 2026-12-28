#pragma once
#include "brow/ui.hpp"
#include <functional>
#include <span>
#include <vector>
namespace brow {
// Target texture owned by the caller; must be destroyed before its renderer.
class Layer {
    SDL_Renderer* renderer_=nullptr;SDL_Texture* texture_=nullptr;
    int width_=0,height_=0;
    friend class Compositor;
public:
    Layer(SDL_Renderer*,int width,int height);
    ~Layer();
    Layer(const Layer&)=delete;Layer& operator=(const Layer&)=delete;
    int width()const{return width_;}int height()const{return height_;}
};
// Developer-provided compiled fragment program. SDL GPU renderer contract:
// sampler 0 is the layer texture, optional uniform block is slot 0.
struct FragmentProgram {
    SDL_GPUShaderFormat format=SDL_GPU_SHADERFORMAT_INVALID;
    std::vector<Uint8> code;
    std::string entrypoint="main";
    bool uniform_block=false;
};
class Compositor {
    Canvas& canvas_;SDL_Renderer* renderer_;
    struct Impl;std::unique_ptr<Impl> impl_;
    void validate(const Layer&)const;
public:
    explicit Compositor(Canvas&);
    ~Compositor();
    Compositor(const Compositor&)=delete;Compositor& operator=(const Compositor&)=delete;
    unsigned shader_compilations()const;
    void paint(Layer&,const std::function<void(Canvas&)>&);
    void composite(const Layer&,Rect destination,float opacity=1);
    // Separable 9-tap Gaussian approximation for opaque content.
    // Scratch/output must have the same size and must not alias source.
    void blur(const Layer& source,Layer& scratch,Layer& output,int radius=8);
    // Throws on unsupported backend or shader failure. No silent no-op.
    void shade(const Layer&,Rect,const FragmentProgram&,std::span<const std::byte> uniforms={});
};
}
