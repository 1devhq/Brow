#pragma once
#include "brow/accessibility.hpp"
#include <SDL3/SDL.h>
#include <functional>
#include <memory>
namespace brow {
using AccessibilityHandler=std::function<bool(std::size_t id,AccessibleAction,std::string_view value)>;
class NativeAccessibility {
public:
    virtual ~NativeAccessibility()=default;
    virtual void update(AccessibilitySnapshot)=0;
    virtual bool needs_poll()const{return false;}
    virtual void poll(){}
};
// Null on unsupported platforms. Native bridge must not outlive its window.
std::unique_ptr<NativeAccessibility> attach_accessibility(SDL_Window*,AccessibilityHandler);
}
