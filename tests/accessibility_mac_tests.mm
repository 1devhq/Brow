#include "brow/native_accessibility.hpp"
#import <AppKit/AppKit.h>
#include <iostream>
int main(){
    @autoreleasepool{
        if(!SDL_Init(SDL_INIT_VIDEO))return 77;
        auto* w=SDL_CreateWindow("Brow native accessibility test",300,200,SDL_WINDOW_HIDDEN);
        if(!w){SDL_Quit();return 77;}
        int rc=0;bool clicked=false;
        try{
            auto bridge=brow::attach_accessibility(w,[&](std::size_t id,brow::AccessibleAction action,std::string_view){clicked=id==1&&action==brow::AccessibleAction::Activate;return clicked;});
            if(!bridge)rc=1;
            else{
                brow::AccessibilitySnapshot model;model.title="Brow AX";model.width=300;model.height=200;model.focus=1;
                brow::AccessibleNode n;n.id=1;n.name="Test button";n.kind=brow::WidgetKind::Button;n.visible=n.enabled=n.focused=n.focusable=n.can_activate=true;n.offscreen=false;n.bounds={8,8,100,50};model.nodes.push_back(n);bridge->update(std::move(model));
                NSWindow* native=(__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(w),SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,nullptr);
                NSArray* kids=native.contentView.accessibilityChildren;if(kids.count!=1)rc=2;
                else{NSAccessibilityElement* element=kids[0];if(![element.accessibilityLabel isEqualToString:@"Test button"])rc=3;if(![element accessibilityPerformPress]||!clicked)rc=4;}
            }
        }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=5;}
        SDL_DestroyWindow(w);SDL_Quit();std::cout<<"AppKit AX bridge: "<<rc<<'\n';return rc;
    }
}
