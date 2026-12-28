#pragma once
#include <SDL3/SDL.h>
#include "brow/layout.hpp"
#include <memory>
#include <string>
#include <string_view>
namespace brow {
struct Color {unsigned char r,g,b,a=255;};
Color mix(Color a,Color b,float t);
struct Motion {
    float value=0;
    bool advance(float target,float dt,float seconds,bool reduce=false);
};
struct TextMetrics {float width=0;std::size_t glyph_count=0;bool has_rtl=false;};
struct RenderStats {unsigned glyph_uploads=0,glyph_batches=0,atlas_pages=0,geometry_calls=0;};
class Canvas {
public:
    explicit Canvas(SDL_Renderer*);
    ~Canvas();
    Canvas(const Canvas&)=delete;
    Canvas&operator=(const Canvas&)=delete;
    // Rasterize at display density while preserving logical layout coordinates.
    void set_pixel_scale(float);
    float pixel_scale() const;
    SDL_Renderer* native_renderer() const;
    void sync_pixel_scale(int logical_width,int logical_height);
    RenderStats stats() const;
    void reset_stats();
    void clear(Color);
    void rect(Rect,Color);
    void rounded(Rect,float radius,Color);
    void outline(Rect,float radius,Color border,Color fill,float thickness=1);
    void line(float x1,float y1,float x2,float y2,Color);
    void stroke(float x1,float y1,float x2,float y2,float thickness,Color);
    void text(float x,float y,std::string_view,int size,Color,bool bold=false,bool mono=false);
    TextMetrics text_metrics(std::string_view,int size,bool bold=false,bool mono=false);
    float measure(std::string_view,int size,bool bold=false,bool mono=false);
    bool image(Rect,std::string_view bmp_path);
    void clip(Rect);void reset_clip();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
