#pragma once
#include "brow/app.hpp"
#include "brow/animation.hpp"
#include <algorithm>
#include <vector>
namespace brow {
inline Rect clip_rect(Rect a,Rect b){
    float x=std::max(a.x,b.x),y=std::max(a.y,b.y);
    return {x,y,std::max(0.f,std::min(a.x+a.w,b.x+b.w)-x),std::max(0.f,std::min(a.y+a.h,b.y+b.h)-y)};
}
// Keeps nested offsets independent, while resolving clipping and hit testing
// from the same immutable layout. Wheel deltas bubble only at boundaries.
class ScrollState {
    struct Slot {Rect rect{},view{};std::size_t parent=no_widget;bool present=false,region=false;float content=0,target=0;Spring motion;};
    std::vector<Slot> slots_;
    Rect root_{};float root_content_=0,root_target_=0;Spring root_motion_;
    Slot& slot(std::size_t i){return slots_[i];}
    const Slot& slot(std::size_t i)const{return slots_[i];}
    float clamp_root(float v)const{return std::clamp(v,0.f,std::max(0.f,root_content_-root_.h));}
    float clamp_slot(std::size_t i,float v)const{return std::clamp(v,0.f,std::max(0.f,slot(i).content-slot(i).view.h));}
    float offset(std::size_t parent)const{float d=root_motion_.value;while(parent!=no_widget){d+=slot(parent).motion.value;parent=slot(parent).parent;}return d;}
public:
    void sync(const WidgetLayout& layout,std::size_t count,Rect root){
        slots_.resize(count);root_=root;root_content_=layout.height;
        root_target_=clamp_root(root_target_);root_motion_.value=clamp_root(root_motion_.value);
        for(auto& s:slots_){s.present=false;s.region=false;}
        for(auto p:layout.placements){auto& s=slot(p.widget);s.rect=p.rect;s.parent=p.scroll_parent;s.present=true;}
        for(auto r:layout.scroll_regions){auto& s=slot(r.widget);s.region=true;s.view=r.viewport;s.content=r.content_height;s.target=clamp_slot(r.widget,s.target);s.motion.value=clamp_slot(r.widget,s.motion.value);}
        for(auto& s:slots_)if(s.present&&!s.region){s.target=0;s.motion={};}
    }
    bool present(std::size_t i)const{return i<slots_.size()&&slot(i).present;}
    bool region(std::size_t i)const{return present(i)&&slot(i).region;}
    Rect rect(std::size_t i)const{if(!present(i))return {};auto r=slot(i).rect;r.y-=offset(slot(i).parent);return r;}
    Rect view(std::size_t i)const{if(!region(i))return {};auto r=slot(i).view;r.y-=offset(slot(i).parent);return r;}
    Rect clipping(std::size_t i)const{
        if(!present(i))return {};
        Rect r=clip_rect(rect(i),root_);
        for(auto p=slot(i).parent;p!=no_widget;p=slot(p).parent)r=clip_rect(r,view(p));
        return r;
    }
    Rect region_clip(std::size_t i)const{return clip_rect(view(i),clipping(i));}
    float root_maximum()const{return std::max(0.f,root_content_-root_.h);}
    float root_offset()const{return root_motion_.value;}
    float maximum(std::size_t i)const{return region(i)?std::max(0.f,slot(i).content-slot(i).view.h):0;}
    float position(std::size_t i)const{return region(i)?slot(i).motion.value:0;}
    void wheel(float x,float y,float delta){
        if(!std::isfinite(delta)||!root_.contains(x,y))return;
        // Preorder placement indexes are declaration order; innermost visible
        // scroll region wins, then leftover delta bubbles to ancestors.
        std::size_t i=no_widget;
        for(std::size_t j=slots_.size();j-->0;)if(region(j)&&region_clip(j).w>0&&region_clip(j).h>0&&region_clip(j).contains(x,y)){i=j;break;}
        while(i!=no_widget&&std::abs(delta)>0.001f){
            auto& s=slot(i);float before=s.target;s.target=clamp_slot(i,before+delta);delta-=s.target-before;i=s.parent;
        }
        root_target_=clamp_root(root_target_+delta);
    }
    void jump(std::size_t region_id,float value){
        if(!std::isfinite(value))return;
        if(region_id==no_widget){root_target_=clamp_root(value);root_motion_={root_target_,0};}
        else if(region(region_id)){auto& s=slot(region_id);s.target=clamp_slot(region_id,value);s.motion={s.target,0};}
    }
    void page(float delta){root_target_=clamp_root(root_target_+delta);}
    void page_from(std::size_t i,int direction){
        if(present(i)&&slot(i).parent!=no_widget){
            auto p=slot(i).parent;float delta=direction*view(p).h;
            while(p!=no_widget&&std::abs(delta)>0.001f){auto& s=slot(p);float before=s.target;s.target=clamp_slot(p,before+delta);delta-=s.target-before;p=s.parent;}
            page(delta);return;
        }
        page(direction*root_.h);
    }
    void ensure_visible(std::size_t i){
        if(!present(i))return;
        root_motion_={root_target_,0};
        for(auto& s:slots_)if(s.region)s.motion={s.target,0};
        auto adjust=[](Rect r,Rect v){if(r.y<v.y)return r.y-v.y;if(r.y+r.h>v.y+v.h)return r.h>v.h?r.y-v.y:r.y+r.h-v.y-v.h;return 0.f;};
        for(auto p=slot(i).parent;p!=no_widget;p=slot(p).parent){
            auto& s=slot(p);s.target=clamp_slot(p,s.motion.value+adjust(rect(i),view(p)));s.motion={s.target,0};
        }
        root_target_=clamp_root(root_motion_.value+adjust(rect(i),root_));root_motion_={root_target_,0};
    }
    bool animate(float dt,float seconds,bool reduced){
        auto step=[&](Spring& s,float target,float max){bool moved=s.advance(target,dt,seconds,reduced);if(s.value<0||s.value>max){s.value=std::clamp(s.value,0.f,max);s.velocity=0;}return moved||s.value!=target||s.velocity!=0;};
        bool active=step(root_motion_,root_target_,root_maximum());
        for(std::size_t i=0;i<slots_.size();++i)if(region(i))active|=step(slot(i).motion,slot(i).target,maximum(i));
        return active;
    }
};
}
