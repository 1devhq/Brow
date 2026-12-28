#include "brow/native_accessibility.hpp"
#import <AppKit/AppKit.h>
#include <algorithm>
#include <memory>
namespace {
struct MacModel {
    __weak NSView* view=nil;
    __weak NSWindow* window=nil;
    brow::AccessibilitySnapshot tree;
    brow::AccessibilityHandler handle;
};
NSString* ns(std::string_view s){return [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding]?:@"";}
NSString* ax_role(brow::WidgetKind k){
    using K=brow::WidgetKind;
    switch(k){
    case K::Button:return NSAccessibilityButtonRole;
    case K::Toggle:case K::Checkbox:return NSAccessibilityCheckBoxRole;
    case K::Text:case K::Keybind:return NSAccessibilityTextFieldRole;
    case K::Multiline:return NSAccessibilityTextAreaRole;
    case K::Slider:return NSAccessibilitySliderRole;
    case K::Number:return NSAccessibilityIncrementorRole;
    case K::Select:return NSAccessibilityPopUpButtonRole;
    case K::Radio:return NSAccessibilityRadioGroupRole;
    case K::Tabs:return NSAccessibilityTabGroupRole;
    case K::Progress:return NSAccessibilityProgressIndicatorRole;
    case K::List:return NSAccessibilityListRole;
    case K::Tree:return NSAccessibilityOutlineRole;
    case K::Table:return NSAccessibilityTableRole;
    case K::Scroll:return NSAccessibilityScrollAreaRole;
    case K::Custom:case K::Image:case K::Icon:case K::Chart:return NSAccessibilityImageRole;
    case K::Toolbar:return NSAccessibilityToolbarRole;
    case K::Separator:return NSAccessibilitySplitterRole;
    case K::Label:return NSAccessibilityStaticTextRole;
    default:return NSAccessibilityGroupRole;
    }
}
const brow::AccessibleNode* node(const std::shared_ptr<MacModel>& m,std::size_t i){return m&&i>0&&i<=m->tree.nodes.size()?&m->tree.nodes[i-1]:nullptr;}
}
@interface BrowAXElement : NSAccessibilityElement {
@public
    std::weak_ptr<MacModel> model;
    std::size_t index;
}
@end
@implementation BrowAXElement
- (BOOL)isAccessibilityElement { return YES; }
- (BOOL)isAccessibilityFocused { auto m=model.lock();auto n=node(m,index);return n&&n->focused; }
- (BOOL)isAccessibilityEnabled { auto m=model.lock();auto n=node(m,index);return n&&n->enabled; }
- (NSString*)accessibilityIdentifier { return [NSString stringWithFormat:@"brow.widget.%zu",index]; }
- (NSString*)accessibilityRole { auto m=model.lock();auto n=node(m,index);return n?ax_role(n->kind):NSAccessibilityUnknownRole; }
- (NSString*)accessibilityLabel { auto m=model.lock();auto n=node(m,index);return n?ns(n->name):@""; }
- (NSString*)accessibilityHelp { auto m=model.lock();auto n=node(m,index);return n?ns(n->description):@""; }
- (id)accessibilityValue {
    auto m=model.lock();auto n=node(m,index);if(!n)return nil;
    if(n->kind==brow::WidgetKind::Checkbox||n->kind==brow::WidgetKind::Toggle)return @(n->checked?1:0);
    if(n->kind==brow::WidgetKind::Slider||n->kind==brow::WidgetKind::Number||n->kind==brow::WidgetKind::Progress)return @([ns(n->value) doubleValue]);
    return ns(n->value);
}
- (NSRect)accessibilityFrame {
    auto m=model.lock();auto n=node(m,index);if(!n||n->offscreen||!m->view||!m->window)return NSZeroRect;
    auto view=m->view;auto bounds=view.bounds;float sx=bounds.size.width/std::max(1,m->tree.width),sy=bounds.size.height/std::max(1,m->tree.height);
    auto b=n->bounds;NSRect r=NSMakeRect(b.x*sx,view.isFlipped?b.y*sy:bounds.size.height-(b.y+b.h)*sy,b.w*sx,b.h*sy);
    return [m->window convertRectToScreen:[view convertRect:r toView:nil]];
}
- (BOOL)accessibilityPerformPress {
    auto m=model.lock();auto n=node(m,index);return n&&n->can_activate&&m->handle&&m->handle(index,brow::AccessibleAction::Activate,{});
}
- (BOOL)accessibilityPerformIncrement {
    auto m=model.lock();auto n=node(m,index);return n&&n->can_set&&m->handle&&m->handle(index,brow::AccessibleAction::Increment,{});
}
- (BOOL)accessibilityPerformDecrement {
    auto m=model.lock();auto n=node(m,index);return n&&n->can_set&&m->handle&&m->handle(index,brow::AccessibleAction::Decrement,{});
}
- (void)setAccessibilityFocused:(BOOL)value{
    auto m=model.lock();auto n=node(m,index);if(value&&n&&n->focusable&&n->enabled&&m->handle)m->handle(index,brow::AccessibleAction::Focus,{});
}
- (void)setAccessibilityValue:(id)value{
    auto m=model.lock();auto n=node(m,index);if(!n||!n->can_set||!m->handle)return;
    NSString* text=[value isKindOfClass:[NSString class]]?value:[value description];
    if(n->kind==brow::WidgetKind::Checkbox||n->kind==brow::WidgetKind::Toggle)text=[text boolValue]?@"true":@"false";
    const char* utf8=[text UTF8String];if(utf8)m->handle(index,brow::AccessibleAction::SetValue,utf8);
}
@end
namespace brow {
namespace {
class MacBridge final:public NativeAccessibility{
    std::shared_ptr<MacModel> model_=std::make_shared<MacModel>();
    __strong NSMutableArray<BrowAXElement*>* elements_=[NSMutableArray array];
    __strong NSArray* previous_children_=nil;BOOL previous_element_=NO;
public:
    MacBridge(NSWindow* window,AccessibilityHandler handler){
        model_->window=window;model_->view=window.contentView;model_->handle=std::move(handler);
        previous_children_=model_->view.accessibilityChildren;previous_element_=model_->view.isAccessibilityElement;
        model_->view.accessibilityElement=NO;
    }
    ~MacBridge()override{
        model_->view.accessibilityChildren=previous_children_;model_->view.accessibilityElement=previous_element_;
        model_->handle={};model_.reset();
    }
    void update(AccessibilitySnapshot tree)override{
        auto old=std::move(model_->tree);model_->tree=std::move(tree);auto& now=model_->tree;
        while(elements_.count<now.nodes.size()){
            auto* e=[[BrowAXElement alloc] init];e->index=elements_.count+1;e->model=model_;[elements_ addObject:e];
        }
        NSMutableArray* roots=[NSMutableArray array];
        NSMutableArray<NSMutableArray*>* children=[NSMutableArray arrayWithCapacity:now.nodes.size()];
        for(std::size_t i=0;i<now.nodes.size();++i)[children addObject:[NSMutableArray array]];
        for(const auto& n:now.nodes){
            auto* e=elements_[n.id-1];
            if(!n.visible){e.accessibilityChildren=@[];e.accessibilityParent=nil;continue;}
            if(n.parent&&now.nodes[n.parent-1].visible){auto* parent=elements_[n.parent-1];e.accessibilityParent=parent;[children[n.parent-1] addObject:e];}
            else{e.accessibilityParent=model_->view;[roots addObject:e];}
        }
        for(const auto& n:now.nodes){auto* e=elements_[n.id-1];e.accessibilityChildren=children[n.id-1];}
        model_->view.accessibilityChildren=roots;
        bool changed=old.nodes.size()!=now.nodes.size();
        for(std::size_t i=0;i<std::min(old.nodes.size(),now.nodes.size());++i){
            const auto& a=old.nodes[i];const auto& b=now.nodes[i];
            if(a.visible!=b.visible)changed=true;
            if(a.value!=b.value||a.checked!=b.checked)NSAccessibilityPostNotification(elements_[i],NSAccessibilityValueChangedNotification);
        }
        if(changed)NSAccessibilityPostNotification(model_->view,NSAccessibilityLayoutChangedNotification);
        if(now.focus&&now.focus!=old.focus)NSAccessibilityPostNotification(elements_[now.focus-1],NSAccessibilityFocusedUIElementChangedNotification);
    }
};
}
std::unique_ptr<NativeAccessibility> attach_accessibility(SDL_Window* window,AccessibilityHandler handler){
    if(!window)return {};
    NSWindow* native=(__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,nullptr);
    if(!native||!native.contentView)return {};
    return std::make_unique<MacBridge>(native,std::move(handler));
}
}
