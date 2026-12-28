#include "brow/native_accessibility.hpp"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <oleacc.h>
#include <commctrl.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace brow {
namespace {
BSTR wide(std::string_view text){
    if(text.empty())return SysAllocStringLen(nullptr,0);
    int n=MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(n<=0)return nullptr;
    BSTR out=SysAllocStringLen(nullptr,n);
    if(out)MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),out,n);return out;
}
std::string narrow(BSTR s){
    if(!s)return {};
    const int len=static_cast<int>(SysStringLen(s));int n=WideCharToMultiByte(CP_UTF8,0,s,len,nullptr,0,nullptr,nullptr);
    std::string out(static_cast<std::size_t>(std::max(0,n)),' ');if(n>0)WideCharToMultiByte(CP_UTF8,0,s,len,out.data(),n,nullptr,nullptr);return out;
}
LONG role(WidgetKind k){
    switch(k){
    case WidgetKind::Button:return ROLE_SYSTEM_PUSHBUTTON;
    case WidgetKind::Checkbox:case WidgetKind::Toggle:return ROLE_SYSTEM_CHECKBUTTON;
    case WidgetKind::Slider:return ROLE_SYSTEM_SLIDER;
    case WidgetKind::Number:return ROLE_SYSTEM_SPINBUTTON;
    case WidgetKind::Text:case WidgetKind::Multiline:case WidgetKind::Keybind:return ROLE_SYSTEM_TEXT;
    case WidgetKind::Select:return ROLE_SYSTEM_COMBOBOX;
    case WidgetKind::Radio:return ROLE_SYSTEM_RADIOBUTTON;
    case WidgetKind::Tabs:return ROLE_SYSTEM_PAGETABLIST;
    case WidgetKind::Progress:return ROLE_SYSTEM_PROGRESSBAR;
    case WidgetKind::List:return ROLE_SYSTEM_LIST;
    case WidgetKind::Tree:return ROLE_SYSTEM_OUTLINE;
    case WidgetKind::Table:return ROLE_SYSTEM_TABLE;
    case WidgetKind::Scroll:return ROLE_SYSTEM_PANE;
    case WidgetKind::Toolbar:return ROLE_SYSTEM_TOOLBAR;
    case WidgetKind::Menu:return ROLE_SYSTEM_MENUPOPUP;
    case WidgetKind::Dialog:return ROLE_SYSTEM_DIALOG;
    case WidgetKind::Custom:case WidgetKind::Icon:case WidgetKind::Image:case WidgetKind::Chart:return ROLE_SYSTEM_GRAPHIC;
    case WidgetKind::Separator:return ROLE_SYSTEM_SEPARATOR;
    case WidgetKind::Label:return ROLE_SYSTEM_STATICTEXT;
    default:return ROLE_SYSTEM_GROUPING;
    }
}
struct Model {HWND hwnd=nullptr;AccessibilitySnapshot tree;AccessibilityHandler handle;};
class Provider final:public IAccessible {
    std::atomic<ULONG> refs_{1};std::shared_ptr<Model> model_;
    const AccessibleNode* node(VARIANT child)const{
        if(child.vt!=VT_I4||child.lVal<=0||static_cast<std::size_t>(child.lVal)>model_->tree.nodes.size())return nullptr;
        return &model_->tree.nodes[static_cast<std::size_t>(child.lVal)-1];
    }
    static bool root(VARIANT child){return child.vt==VT_I4&&child.lVal==CHILDID_SELF;}
    static void integer(VARIANT* p,LONG n){VariantInit(p);p->vt=VT_I4;p->lVal=n;}
    static HRESULT str(BSTR* p,std::string_view v){if(!p)return E_POINTER;*p=wide(v);return *p?S_OK:E_OUTOFMEMORY;}
    RECT bounds(const AccessibleNode* n)const{
        RECT client{};if(!model_->hwnd||!GetClientRect(model_->hwnd,&client))return {};
        if(n){
            const auto& b=n->bounds;double sx=(client.right-client.left)/static_cast<double>(std::max(1,model_->tree.width)),sy=(client.bottom-client.top)/static_cast<double>(std::max(1,model_->tree.height));
            client={static_cast<LONG>(std::floor(b.x*sx)),static_cast<LONG>(std::floor(b.y*sy)),static_cast<LONG>(std::ceil((b.x+b.w)*sx)),static_cast<LONG>(std::ceil((b.y+b.h)*sy))};
        }
        POINT a{client.left,client.top},b{client.right,client.bottom};ClientToScreen(model_->hwnd,&a);ClientToScreen(model_->hwnd,&b);return {a.x,a.y,b.x,b.y};
    }
    HRESULT invoke(VARIANT child,AccessibleAction a,std::string_view v={}){
        auto n=node(child);if(!n||!n->visible||!n->enabled||!model_->handle)return E_INVALIDARG;
        if(a==AccessibleAction::Focus&&!n->focusable)return S_FALSE;
        if(a==AccessibleAction::Activate&&!n->can_activate)return S_FALSE;
        if(a==AccessibleAction::SetValue&&!n->can_set)return S_FALSE;
        try{return model_->handle(n->id,a,v)?S_OK:S_FALSE;}catch(...){return E_FAIL;}
    }
public:
    explicit Provider(std::shared_ptr<Model> m):model_(std::move(m)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
        if(!out)return E_POINTER;*out=nullptr;if(iid==IID_IUnknown||iid==IID_IDispatch||iid==IID_IAccessible){*out=static_cast<IAccessible*>(this);AddRef();return S_OK;}return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
    ULONG STDMETHODCALLTYPE Release()override{auto n=--refs_;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* p)override{if(!p)return E_POINTER;*p=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo**)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE Invoke(DISPID,REFIID,LCID,WORD,DISPPARAMS*,VARIANT*,EXCEPINFO*,UINT*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE get_accParent(IDispatch** p)override{
        if(!p)return E_POINTER;*p=nullptr;if(!model_->hwnd)return S_FALSE;
        return AccessibleObjectFromWindow(model_->hwnd,OBJID_WINDOW,IID_IDispatch,reinterpret_cast<void**>(p));
    }
    HRESULT STDMETHODCALLTYPE get_accChildCount(LONG* p)override{if(!p)return E_POINTER;*p=static_cast<LONG>(model_->tree.nodes.size());return S_OK;}
    HRESULT STDMETHODCALLTYPE get_accChild(VARIANT child,IDispatch** p)override{if(!p)return E_POINTER;*p=nullptr;return node(child)?S_FALSE:E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE get_accName(VARIANT child,BSTR* p)override{if(root(child))return str(p,model_->tree.title);auto n=node(child);return n?str(p,n->name):E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE get_accValue(VARIANT child,BSTR* p)override{auto n=node(child);if(!p)return E_POINTER;*p=nullptr;if(root(child))return S_FALSE;return n?str(p,n->value):E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT child,BSTR* p)override{auto n=node(child);if(!p)return E_POINTER;*p=nullptr;if(root(child))return S_FALSE;return n?str(p,n->description):E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE get_accRole(VARIANT child,VARIANT* p)override{if(!p)return E_POINTER;auto n=node(child);if(!n&&!root(child))return E_INVALIDARG;integer(p,n?role(n->kind):ROLE_SYSTEM_CLIENT);return S_OK;}
    HRESULT STDMETHODCALLTYPE get_accState(VARIANT child,VARIANT* p)override{
        if(!p)return E_POINTER;auto n=node(child);if(!n&&!root(child))return E_INVALIDARG;LONG state=0;
        if(n){if(!n->visible)state|=STATE_SYSTEM_INVISIBLE;if(n->offscreen)state|=STATE_SYSTEM_OFFSCREEN;if(!n->enabled)state|=STATE_SYSTEM_UNAVAILABLE;if(n->focusable)state|=STATE_SYSTEM_FOCUSABLE;if(n->focused)state|=STATE_SYSTEM_FOCUSED;if(n->checked)state|=STATE_SYSTEM_CHECKED;if(n->read_only)state|=STATE_SYSTEM_READONLY;}
        else if(!model_->hwnd)state|=STATE_SYSTEM_UNAVAILABLE;
        integer(p,state);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT,BSTR* p)override{if(!p)return E_POINTER;*p=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR* p,VARIANT,LONG* id)override{if(!p||!id)return E_POINTER;*p=nullptr;*id=0;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT,BSTR* p)override{if(!p)return E_POINTER;*p=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT* p)override{if(!p)return E_POINTER;VariantInit(p);if(model_->tree.focus)integer(p,static_cast<LONG>(model_->tree.focus));return S_OK;}
    HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT* p)override{if(!p)return E_POINTER;VariantInit(p);return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT child,BSTR* p)override{
        if(!p)return E_POINTER;*p=nullptr;auto n=node(child);if(!n||!n->can_activate)return S_FALSE;
        return str(p,n->kind==WidgetKind::Toggle||n->kind==WidgetKind::Checkbox?"Toggle":n->kind==WidgetKind::Text||n->kind==WidgetKind::Multiline?"Edit":"Activate");
    }
    HRESULT STDMETHODCALLTYPE accSelect(LONG flags,VARIANT child)override{return flags&SELFLAG_TAKEFOCUS?invoke(child,AccessibleAction::Focus):S_FALSE;}
    HRESULT STDMETHODCALLTYPE accLocation(LONG* x,LONG* y,LONG* w,LONG* h,VARIANT child)override{
        if(!x||!y||!w||!h)return E_POINTER;auto n=node(child);if(!n&&!root(child))return E_INVALIDARG;
        auto b=bounds(n);*x=b.left;*y=b.top;*w=b.right-b.left;*h=b.bottom-b.top;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accNavigate(LONG dir,VARIANT start,VARIANT* p)override{
        if(!p)return E_POINTER;VariantInit(p);LONG count=static_cast<LONG>(model_->tree.nodes.size()),next=0;
        if(root(start)){if(dir==NAVDIR_FIRSTCHILD)next=1;else if(dir==NAVDIR_LASTCHILD)next=count;}
        else if(node(start)){if(dir==NAVDIR_NEXT)next=start.lVal+1;else if(dir==NAVDIR_PREVIOUS)next=start.lVal-1;}
        if(next<1||next>count)return S_FALSE;integer(p,next);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accHitTest(LONG x,LONG y,VARIANT* p)override{
        if(!p)return E_POINTER;VariantInit(p);
        for(auto it=model_->tree.nodes.rbegin();it!=model_->tree.nodes.rend();++it)if(!it->offscreen){auto b=bounds(&*it);if(x>=b.left&&x<b.right&&y>=b.top&&y<b.bottom){integer(p,static_cast<LONG>(it->id));return S_OK;}}
        auto b=bounds(nullptr);if(x>=b.left&&x<b.right&&y>=b.top&&y<b.bottom)integer(p,CHILDID_SELF);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT child)override{return invoke(child,AccessibleAction::Activate);}
    HRESULT STDMETHODCALLTYPE put_accName(VARIANT,BSTR)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE put_accValue(VARIANT child,BSTR val)override{return invoke(child,AccessibleAction::SetValue,narrow(val));}
};
constexpr UINT_PTR subclass_id=0x42524f57;
LRESULT CALLBACK subclass(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR, DWORD_PTR data){
    auto* provider=reinterpret_cast<Provider*>(data);
    if(msg==WM_GETOBJECT&&static_cast<LONG>(lp)==OBJID_CLIENT)return LresultFromObject(IID_IAccessible,wp,provider);
    return DefSubclassProc(hwnd,msg,wp,lp);
}
class Bridge final:public NativeAccessibility {
    std::shared_ptr<Model> model_=std::make_shared<Model>();Provider* provider_=nullptr;bool com_=false;
public:
    Bridge(HWND hwnd,AccessibilityHandler handler){
        const HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);com_=SUCCEEDED(hr);
        model_->hwnd=hwnd;model_->handle=std::move(handler);provider_=new Provider(model_);
        if(!SetWindowSubclass(hwnd,subclass,subclass_id,reinterpret_cast<DWORD_PTR>(provider_))){provider_->Release();provider_=nullptr;if(com_)CoUninitialize();throw std::runtime_error("MSAA window subclass failed");}
    }
    ~Bridge()override{
        RemoveWindowSubclass(model_->hwnd,subclass,subclass_id);model_->handle={};model_->hwnd=nullptr;model_->tree={};
        if(provider_)provider_->Release();if(com_)CoUninitialize();
    }
    void update(AccessibilitySnapshot tree)override{
        auto old=std::move(model_->tree);model_->tree=std::move(tree);auto& now=model_->tree;
        if(old.nodes.size()!=now.nodes.size())NotifyWinEvent(EVENT_OBJECT_REORDER,model_->hwnd,OBJID_CLIENT,CHILDID_SELF);
        for(std::size_t i=0;i<std::min(old.nodes.size(),now.nodes.size());++i){
            auto& a=old.nodes[i];auto& b=now.nodes[i];auto id=static_cast<LONG>(b.id);
            if(a.value!=b.value)NotifyWinEvent(EVENT_OBJECT_VALUECHANGE,model_->hwnd,OBJID_CLIENT,id);
            if(a.visible!=b.visible)NotifyWinEvent(b.visible?EVENT_OBJECT_SHOW:EVENT_OBJECT_HIDE,model_->hwnd,OBJID_CLIENT,id);
            if(a.checked!=b.checked||a.enabled!=b.enabled)NotifyWinEvent(EVENT_OBJECT_STATECHANGE,model_->hwnd,OBJID_CLIENT,id);
        }
        if(now.focus!=old.focus&&now.focus)NotifyWinEvent(EVENT_OBJECT_FOCUS,model_->hwnd,OBJID_CLIENT,static_cast<LONG>(now.focus));
    }
};
}
std::unique_ptr<NativeAccessibility> attach_accessibility(SDL_Window* window,AccessibilityHandler handler){
    if(!window)return {};
    auto hwnd=static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
    if(!hwnd)return {};
    return std::make_unique<Bridge>(hwnd,std::move(handler));
}
}
