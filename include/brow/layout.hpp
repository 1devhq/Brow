#pragma once
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace brow {
struct Rect {float x,y,w,h; bool contains(float px,float py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}};
enum class Axis {Horizontal,Vertical};
// Flexible stack with fixed minimum sizes and weights. Space beyond the
// minimums is shared by weight. If too small, minimums shrink proportionally.
struct FlexItem {float minimum=0,weight=1;};
inline std::vector<Rect> flex(Rect bounds,Axis axis,const std::vector<FlexItem>&items,float gap=0,float padding=0){
    if(gap<0||padding<0)throw std::invalid_argument("negative layout spacing");
    if(items.empty())return {};
    for(const auto&i:items)if(i.minimum<0||i.weight<0)throw std::invalid_argument("negative flex item");
    Rect a{bounds.x+padding,bounds.y+padding,std::max(0.f,bounds.w-2*padding),std::max(0.f,bounds.h-2*padding)};
    const float extent=axis==Axis::Horizontal?a.w:a.h;
    gap=items.size()>1?std::min(gap,extent/static_cast<float>(items.size()-1)):0;
    const float available=std::max(0.f,extent-gap*static_cast<float>(items.size()-1));
    float minimum=0,weight=0;for(const auto&i:items){minimum+=i.minimum;weight+=i.weight;}
    const float scale=minimum>available&&minimum>0?available/minimum:1.f;
    const float extra=std::max(0.f,available-minimum);
    float offset=0;std::vector<Rect>out;
    for(const auto&i:items){
        const float length=i.minimum*scale+(weight>0?extra*i.weight/weight:0);
        out.push_back(axis==Axis::Horizontal?Rect{a.x+offset,a.y,length,a.h}:Rect{a.x,a.y+offset,a.w,length});
        offset+=length+gap;
    }
    return out;
}
}
