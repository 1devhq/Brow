#include "brow/native_accessibility.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <oleacc.h>
#include <iostream>
int main(){
    if(!SDL_Init(SDL_INIT_VIDEO))return 77;
    auto* w=SDL_CreateWindow("Brow native accessibility test",300,200,SDL_WINDOW_HIDDEN);
    if(!w){SDL_Quit();return 77;}
    int rc=0;bool clicked=false;
    try{
        auto bridge=brow::attach_accessibility(w,[&](std::size_t id,brow::AccessibleAction action,std::string_view){clicked=id==1&&action==brow::AccessibleAction::Activate;return clicked;});
        if(!bridge)rc=1;
        else{
            brow::AccessibilitySnapshot model;model.title="Brow MSAA";model.width=300;model.height=200;model.focus=1;
            brow::AccessibleNode n;n.id=1;n.name="Test button";n.kind=brow::WidgetKind::Button;n.enabled=n.visible=n.focused=n.focusable=n.can_activate=true;n.offscreen=false;n.bounds={8,8,100,50};model.nodes.push_back(n);bridge->update(std::move(model));
            auto hwnd=static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(w),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
            IAccessible* accessible=nullptr;
            if(FAILED(AccessibleObjectFromWindow(hwnd,OBJID_CLIENT,IID_IAccessible,reinterpret_cast<void**>(&accessible)))||!accessible)rc=2;
            else{
                LONG count=0;if(FAILED(accessible->get_accChildCount(&count))||count!=1)rc=3;
                VARIANT child;VariantInit(&child);child.vt=VT_I4;child.lVal=1;BSTR name=nullptr;
                if(FAILED(accessible->get_accName(child,&name))||!name||std::wstring_view(name)!=L"Test button")rc=4;
                SysFreeString(name);if(FAILED(accessible->accDoDefaultAction(child))||!clicked)rc=5;accessible->Release();
            }
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';rc=6;}
    SDL_DestroyWindow(w);SDL_Quit();std::cout<<"MSAA bridge: "<<rc<<'\n';return rc;
}
