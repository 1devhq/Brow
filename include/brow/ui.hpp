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
class Canvas {
public:
    explicit Canvas(SDL_Renderer*);
    ~Canvas();
    Canvas(const Canvas&)=delete;
    Canvas&operator=(const Canvas&)=delete;
    void clear(Color);
    void rect(Rect,Color);
    void rounded(Rect,float radius,Color);
    void outline(Rect,float radius,Color border,Color fill,float thickness=1);
    void line(float x1,float y1,float x2,float y2,Color);
    void stroke(float x1,float y1,float x2,float y2,float thickness,Color);
    void text(float x,float y,std::string_view,int size,Color,bool bold=false,bool mono=false);
    float measure(std::string_view,int size,bool bold=false,bool mono=false);
    bool image(Rect,std::string_view bmp_path);
    void clip(Rect);void reset_clip();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
