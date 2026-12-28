#include "brow/native_accessibility.hpp"
namespace brow {
std::unique_ptr<NativeAccessibility> attach_accessibility(SDL_Window*,AccessibilityHandler){return {};}
}
