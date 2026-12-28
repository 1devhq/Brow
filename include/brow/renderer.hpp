#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <string_view>
#include <vector>
namespace brow {
enum class Backend { Auto, Vulkan, Direct3D12, Metal, Software, Legacy };
Backend parse_backend(std::string_view);
std::string_view backend_name(Backend);
struct RendererInfo {std::string renderer,gpu_driver;bool custom_shaders=false;};
RendererInfo renderer_info(SDL_Renderer*);
std::vector<std::string> available_backends();
// Explicit requests never silently fall back to another backend.
// Caller owns the returned renderer; the implicit SDL GPU device belongs to it.
SDL_Renderer* create_renderer(SDL_Window*,Backend);
}
