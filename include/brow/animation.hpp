#pragma once
#include <algorithm>
#include <cmath>
namespace brow {
enum class Easing { Linear, EaseOutCubic, EaseInOutCubic };
inline float ease(Easing e,float t){
    t=std::clamp(t,0.f,1.f);
    if(e==Easing::EaseOutCubic){float r=1-t;return 1-r*r*r;}
    if(e==Easing::EaseInOutCubic){if(t<0.5f)return 4*t*t*t;float r=-2*t+2;return 1-r*r*r/2;}
    return t;
}
struct Tween {
    float value=0,start=0,target=0,elapsed=0,duration=0;
    Easing easing=Easing::EaseOutCubic;
    void retarget(float to,float seconds,Easing curve=Easing::EaseOutCubic){
        if(to==target&&elapsed<duration&&seconds>0)return;
        if(!std::isfinite(to))return;
        start=value;target=to;elapsed=0;duration=std::isfinite(seconds)?std::max(0.f,seconds):0;easing=curve;
        if(duration==0)value=target;
    }
    bool advance(float dt,bool reduced=false){
        float before=value;
        if(reduced||duration<=0){elapsed=duration;value=target;}
        else if(std::isfinite(dt)&&dt>0){elapsed=std::min(duration,elapsed+dt);value=start+(target-start)*ease(easing,elapsed/duration);if(elapsed==duration)value=target;}
        return before!=value;
    }
    bool active()const{return elapsed<duration;}
};
struct Spring {
    float value=0,velocity=0;
    bool advance(float target,float dt,float seconds,bool reduced=false){
        float before=value;
        if(!std::isfinite(target))return false;
        if(reduced||seconds<=0){value=target;velocity=0;return before!=value;}
        if(!std::isfinite(dt)||dt<=0)return false;
        // Analytic critically damped spring, independent of frame rate.
        const float omega=4.6f/std::max(seconds,0.001f),x=value-target,b=velocity+omega*x,z=std::exp(-omega*dt);
        value=target+(x+b*dt)*z;velocity=(velocity-omega*b*dt)*z;
        if(std::abs(value-target)<0.001f&&std::abs(velocity)<0.01f){value=target;velocity=0;}
        return before!=value;
    }
};
}
