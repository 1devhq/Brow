#include "brow/native_accessibility.hpp"
#include <gio/gio.h>
#include <atspi/atspi-constants.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
namespace brow {
namespace {
constexpr const char* prefix="/org/a11y/atspi/accessible/";
constexpr const char* root_path="/org/a11y/atspi/accessible/root";
constexpr const char* accessible="org.a11y.atspi.Accessible";
constexpr const char* component="org.a11y.atspi.Component";
constexpr const char* action="org.a11y.atspi.Action";
constexpr const char* application="org.a11y.atspi.Application";
constexpr const char* value="org.a11y.atspi.Value";
constexpr const char* xml=R"XML(<node>
<interface name="org.a11y.atspi.Accessible">
<property name="version" type="u" access="read"/><property name="Name" type="s" access="read"/><property name="Description" type="s" access="read"/><property name="Parent" type="(so)" access="read"/><property name="ChildCount" type="i" access="read"/><property name="Locale" type="s" access="read"/><property name="AccessibleId" type="s" access="read"/><property name="HelpText" type="s" access="read"/>
<method name="GetChildAtIndex"><arg type="i" direction="in"/><arg type="(so)" direction="out"/></method>
<method name="GetChildren"><arg type="a(so)" direction="out"/></method><method name="GetIndexInParent"><arg type="i" direction="out"/></method>
<method name="GetRole"><arg type="u" direction="out"/></method><method name="GetRoleName"><arg type="s" direction="out"/></method><method name="GetLocalizedRoleName"><arg type="s" direction="out"/></method><method name="GetState"><arg type="au" direction="out"/></method>
<method name="GetAttributes"><arg type="a{ss}" direction="out"/></method><method name="GetRelationSet"><arg type="a(ua(so))" direction="out"/></method><method name="GetApplication"><arg type="(so)" direction="out"/></method><method name="GetInterfaces"><arg type="as" direction="out"/></method>
</interface>
<interface name="org.a11y.atspi.Component">
<property name="version" type="u" access="read"/>
<method name="GetExtents"><arg type="u" direction="in"/><arg type="(iiii)" direction="out"/></method>
<method name="GetPosition"><arg type="u" direction="in"/><arg type="i" direction="out"/><arg type="i" direction="out"/></method>
<method name="GetSize"><arg type="i" direction="out"/><arg type="i" direction="out"/></method>
<method name="Contains"><arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="in"/><arg type="b" direction="out"/></method>
<method name="GetAccessibleAtPoint"><arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="in"/><arg type="(so)" direction="out"/></method>
<method name="GetLayer"><arg type="u" direction="out"/></method><method name="GetMDIZOrder"><arg type="n" direction="out"/></method><method name="GrabFocus"><arg type="b" direction="out"/></method><method name="GetAlpha"><arg type="d" direction="out"/></method>
<method name="ScrollTo"><arg type="u" direction="in"/><arg type="b" direction="out"/></method>
</interface>
<interface name="org.a11y.atspi.Action">
<property name="version" type="u" access="read"/><property name="NActions" type="i" access="read"/>
<method name="GetName"><arg type="i" direction="in"/><arg type="s" direction="out"/></method><method name="GetLocalizedName"><arg type="i" direction="in"/><arg type="s" direction="out"/></method><method name="GetDescription"><arg type="i" direction="in"/><arg type="s" direction="out"/></method><method name="GetKeyBinding"><arg type="i" direction="in"/><arg type="s" direction="out"/></method><method name="GetActions"><arg type="a(sss)" direction="out"/></method><method name="DoAction"><arg type="i" direction="in"/><arg type="b" direction="out"/></method>
</interface>
<interface name="org.a11y.atspi.Value">
<property name="version" type="u" access="read"/><property name="MinimumValue" type="d" access="read"/><property name="MaximumValue" type="d" access="read"/><property name="MinimumIncrement" type="d" access="read"/><property name="CurrentValue" type="d" access="readwrite"/><property name="Text" type="s" access="read"/>
</interface>
<interface name="org.a11y.atspi.Application">
<property name="ToolkitName" type="s" access="read"/><property name="ToolkitVersion" type="s" access="read"/><property name="Version" type="s" access="read"/><property name="AtspiVersion" type="s" access="read"/><property name="InterfaceVersion" type="u" access="read"/><property name="Id" type="i" access="readwrite"/>
<method name="GetLocale"><arg type="u" direction="in"/><arg type="s" direction="out"/></method><method name="GetApplicationBusAddress"><arg type="s" direction="out"/></method>
</interface></node>)XML";
struct Role {unsigned id;const char* name;};
Role role(WidgetKind k){
    switch(k){
    case WidgetKind::Button:return {ATSPI_ROLE_PUSH_BUTTON,"push button"};
    case WidgetKind::Checkbox:case WidgetKind::Toggle:return {ATSPI_ROLE_CHECK_BOX,"check box"};
    case WidgetKind::Slider:return {ATSPI_ROLE_SLIDER,"slider"};
    case WidgetKind::Number:return {ATSPI_ROLE_SPIN_BUTTON,"spin button"};
    case WidgetKind::Text:case WidgetKind::Multiline:case WidgetKind::Keybind:return {ATSPI_ROLE_TEXT,"text"};
    case WidgetKind::Select:return {ATSPI_ROLE_COMBO_BOX,"combo box"};
    case WidgetKind::Radio:return {ATSPI_ROLE_RADIO_BUTTON,"radio button"};
    case WidgetKind::Tabs:return {ATSPI_ROLE_PAGE_TAB_LIST,"page tab list"};
    case WidgetKind::Progress:return {ATSPI_ROLE_PROGRESS_BAR,"progress bar"};
    case WidgetKind::List:return {ATSPI_ROLE_LIST,"list"};
    case WidgetKind::Table:return {ATSPI_ROLE_TABLE,"table"};
    case WidgetKind::Tree:return {ATSPI_ROLE_TREE,"tree"};
    case WidgetKind::Scroll:return {ATSPI_ROLE_SCROLL_PANE,"scroll pane"};
    case WidgetKind::Dialog:return {ATSPI_ROLE_DIALOG,"dialog"};
    case WidgetKind::Toolbar:return {ATSPI_ROLE_TOOL_BAR,"tool bar"};
    case WidgetKind::Menu:return {ATSPI_ROLE_MENU,"menu"};
    case WidgetKind::Label:return {ATSPI_ROLE_LABEL,"label"};
    case WidgetKind::Separator:return {ATSPI_ROLE_SEPARATOR,"separator"};
    case WidgetKind::Custom:case WidgetKind::Image:case WidgetKind::Chart:case WidgetKind::Icon:return {ATSPI_ROLE_IMAGE,"image"};
    default:return {ATSPI_ROLE_PANEL,"panel"};
    }
}
bool number(const AccessibleNode* n){return n&&(n->kind==WidgetKind::Slider||n->kind==WidgetKind::Number||n->kind==WidgetKind::Progress);}
std::string path(std::size_t id){return id==0?root_path:prefix+std::to_string(id);}
std::size_t id_from(std::string_view p){
    if(p==root_path)return 0;if(!p.starts_with(prefix))return no_widget;p.remove_prefix(std::char_traits<char>::length(prefix));
    std::size_t n=0;auto v=std::from_chars(p.data(),p.data()+p.size(),n);return v.ec==std::errc{}&&v.ptr==p.data()+p.size()?n:no_widget;
}
class AtspiBridge final:public NativeAccessibility{
    SDL_Window* window_;AccessibilityHandler handler_;AccessibilitySnapshot tree_;
    GDBusConnection* connection_=nullptr;GDBusNodeInfo* info_=nullptr;
    std::vector<guint> objects_;std::size_t registered_=0;int app_id_=0;
    std::string bus_;
    const AccessibleNode* node(std::size_t id)const{return id>0&&id<=tree_.nodes.size()?&tree_.nodes[id-1]:nullptr;}
    std::vector<std::size_t> children(std::size_t id)const{
        std::vector<std::size_t> out;for(const auto& n:tree_.nodes)if(n.parent==id&&n.visible)out.push_back(n.id);return out;
    }
    GVariant* ref(std::size_t id)const{return id==no_widget?g_variant_new("(so)","","/org/a11y/atspi/null"):g_variant_new("(so)",bus_.c_str(),path(id).c_str());}
    Rect bounds(std::size_t id,unsigned coords)const{
        auto n=node(id);auto r=n?n->bounds:Rect{0,0,float(tree_.width),float(tree_.height)};
        if(coords==ATSPI_COORD_TYPE_SCREEN){int x=0,y=0;SDL_GetWindowPosition(window_,&x,&y);r.x+=x;r.y+=y;}
        else if(coords==ATSPI_COORD_TYPE_PARENT&&n&&n->parent){if(auto p=node(n->parent)){r.x-=p->bounds.x;r.y-=p->bounds.y;}}
        return r;
    }
    bool perform(std::size_t id,AccessibleAction a,std::string_view v={}){
        auto n=node(id);if(!n||!n->visible||!n->enabled||!handler_)return false;
        if(a==AccessibleAction::Focus&&!n->focusable)return false;
        if(a==AccessibleAction::Activate&&!n->can_activate)return false;
        if(a==AccessibleAction::SetValue&&!n->can_set)return false;
        return handler_(id,a,v);
    }
    static GVariant* empty(const char* type){GVariantBuilder b;g_variant_builder_init(&b,G_VARIANT_TYPE(type));return g_variant_builder_end(&b);}
    GVariant* method(std::size_t id,std::string_view iface,std::string_view name,GVariant* args){
        auto n=node(id);auto child=children(id);
        if(iface==accessible){
            Role r=n?role(n->kind):Role{ATSPI_ROLE_APPLICATION,"application"};
            if(name=="GetRole")return g_variant_new("(u)",r.id);
            if(name=="GetRoleName"||name=="GetLocalizedRoleName")return g_variant_new("(s)",r.name);
            if(name=="GetChildAtIndex"){int j;g_variant_get(args,"(i)",&j);return g_variant_new("(@(so))",ref(j>=0&&static_cast<std::size_t>(j)<child.size()?child[j]:no_widget));}
            if(name=="GetChildren"){GVariantBuilder b;g_variant_builder_init(&b,G_VARIANT_TYPE("a(so)"));for(auto c:child)g_variant_builder_add_value(&b,ref(c));return g_variant_new("(@a(so))",g_variant_builder_end(&b));}
            if(name=="GetIndexInParent"){int index=-1;if(n){auto siblings=children(n->parent);auto it=std::find(siblings.begin(),siblings.end(),id);if(it!=siblings.end())index=static_cast<int>(it-siblings.begin());}return g_variant_new("(i)",index);}
            if(name=="GetApplication")return g_variant_new("(@(so))",ref(0));
            if(name=="GetAttributes")return g_variant_new("(@a{ss})",empty("a{ss}"));
            if(name=="GetRelationSet")return g_variant_new("(@a(ua(so)))",empty("a(ua(so))"));
            if(name=="GetState"){
                guint32 bits[2]{};auto add=[&](unsigned v){if(v<64)bits[v/32]|=1u<<(v%32);};
                if(!n||n->visible)add(ATSPI_STATE_VISIBLE);if(!n||!n->offscreen)add(ATSPI_STATE_SHOWING);
                if(!n||n->enabled){add(ATSPI_STATE_ENABLED);add(ATSPI_STATE_SENSITIVE);}
                if(n){if(n->focusable)add(ATSPI_STATE_FOCUSABLE);if(n->focused)add(ATSPI_STATE_FOCUSED);if(n->checked)add(ATSPI_STATE_CHECKED);if(n->can_set&&(n->kind==WidgetKind::Text||n->kind==WidgetKind::Multiline))add(ATSPI_STATE_EDITABLE);}
                return g_variant_new("(@au)",g_variant_new_fixed_array(G_VARIANT_TYPE_UINT32,bits,2,sizeof(guint32)));
            }
            if(name=="GetInterfaces"){
                GVariantBuilder b;g_variant_builder_init(&b,G_VARIANT_TYPE("as"));g_variant_builder_add(&b,"s",accessible);g_variant_builder_add(&b,"s",component);
                if(!n)g_variant_builder_add(&b,"s",application);if(n&&n->focusable)g_variant_builder_add(&b,"s",action);if(number(n))g_variant_builder_add(&b,"s",value);
                return g_variant_new("(@as)",g_variant_builder_end(&b));
            }
        }else if(iface==component){
            unsigned coords=ATSPI_COORD_TYPE_WINDOW;
            if(name=="GetExtents"||name=="GetPosition")g_variant_get(args,"(u)",&coords);
            if(name=="GetExtents"||name=="GetPosition"||name=="GetSize"){
                auto b=bounds(id,coords);int x=static_cast<int>(b.x),y=static_cast<int>(b.y),w=static_cast<int>(b.w),h=static_cast<int>(b.h);
                if(name=="GetExtents")return g_variant_new("((iiii))",x,y,w,h);if(name=="GetPosition")return g_variant_new("(ii)",x,y);return g_variant_new("(ii)",w,h);
            }
            if(name=="Contains"||name=="GetAccessibleAtPoint"){
                int x,y;g_variant_get(args,"(iiu)",&x,&y,&coords);
                if(name=="Contains")return g_variant_new("(b)",bounds(id,coords).contains(float(x),float(y)));
                auto found=no_widget;for(auto it=child.rbegin();it!=child.rend();++it)if(bounds(*it,coords).contains(float(x),float(y))){found=*it;break;}return g_variant_new("(@(so))",ref(found));
            }
            if(name=="GrabFocus"||name=="ScrollTo")return g_variant_new("(b)",perform(id,AccessibleAction::Focus));
            if(name=="GetLayer")return g_variant_new("(u)",static_cast<unsigned>(ATSPI_LAYER_WIDGET));
            if(name=="GetMDIZOrder")return g_variant_new("(n)",0);
            if(name=="GetAlpha")return g_variant_new("(d)",1.);
        }else if(iface==action){
            if(name=="GetActions"){
                GVariantBuilder b;g_variant_builder_init(&b,G_VARIANT_TYPE("a(sss)"));if(n&&n->can_activate)g_variant_builder_add(&b,"(sss)","activate","Activate control","");return g_variant_new("(@a(sss))",g_variant_builder_end(&b));
            }
            int i=-1;g_variant_get(args,"(i)",&i);bool ok=n&&n->can_activate&&i==0;
            if(name=="DoAction")return g_variant_new("(b)",ok&&perform(id,AccessibleAction::Activate));
            if(name=="GetName"||name=="GetLocalizedName"||name=="GetDescription"||name=="GetKeyBinding")return g_variant_new("(s)",ok&&name!="GetKeyBinding"?"activate":"");
        }else if(iface==application){
            if(name=="GetLocale")return g_variant_new("(s)","C");
            if(name=="GetApplicationBusAddress")return g_variant_new("(s)","");
        }
        return nullptr;
    }
    GVariant* property(std::size_t id,std::string_view iface,std::string_view name){
        auto n=node(id);
        if(name=="version"||name=="InterfaceVersion")return g_variant_new_uint32(1);
        if(iface==accessible){
            if(name=="Name")return g_variant_new_string(n?n->name.c_str():tree_.title.c_str());
            if(name=="Description")return g_variant_new_string(n?n->description.c_str():"");
            if(name=="HelpText")return g_variant_new_string(n?n->description.c_str():"");
            if(name=="Locale")return g_variant_new_string("C");
            if(name=="AccessibleId")return g_variant_new_string(std::to_string(id).c_str());
            if(name=="Parent")return n?ref(n->parent):g_variant_new("(so)","org.a11y.atspi.Registry",root_path);
            if(name=="ChildCount")return g_variant_new_int32(static_cast<int>(children(id).size()));
        }else if(iface==action&&name=="NActions")return g_variant_new_int32(n&&n->can_activate?1:0);
        else if(iface==value&&n){
            if(name=="MinimumValue")return g_variant_new_double(n->minimum);if(name=="MaximumValue")return g_variant_new_double(n->maximum);
            if(name=="MinimumIncrement")return g_variant_new_double(n->step);if(name=="CurrentValue")return g_variant_new_double(std::strtod(n->value.c_str(),nullptr));
            if(name=="Text")return g_variant_new_string(n->value.c_str());
        }else if(iface==application){
            if(name=="Id")return g_variant_new_int32(app_id_);if(name=="ToolkitName")return g_variant_new_string("Brow");
            if(name=="AtspiVersion")return g_variant_new_string("2.1");if(name=="Version"||name=="ToolkitVersion")return g_variant_new_string("0.1");
        }
        return nullptr;
    }
    bool set_property(std::size_t id,std::string_view iface,std::string_view name,GVariant* val){
        if(iface==application&&name=="Id"){app_id_=g_variant_get_int32(val);return true;}
        if(iface==value&&name=="CurrentValue"){double n=g_variant_get_double(val);if(!std::isfinite(n)||std::trunc(n)!=n||n<-2147483648.||n>2147483647.)return false;return perform(id,AccessibleAction::SetValue,std::to_string(static_cast<int>(n)));}
        return false;
    }
    static void method_cb(GDBusConnection*,const gchar*,const gchar* p,const gchar* iface,const gchar* method,GVariant* args,GDBusMethodInvocation* call,gpointer data){
        try{auto* self=static_cast<AtspiBridge*>(data);auto id=id_from(p);if(auto* out=self->method(id,iface,method,args)){g_dbus_method_invocation_return_value(call,out);return;}}
        catch(...){}
        g_dbus_method_invocation_return_error(call,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Unsupported Brow accessibility method");
    }
    static GVariant* get_cb(GDBusConnection*,const gchar*,const gchar* p,const gchar* iface,const gchar* prop,GError** error,gpointer data){
        try{if(auto* out=static_cast<AtspiBridge*>(data)->property(id_from(p),iface,prop))return out;}catch(...){}
        g_set_error_literal(error,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Unsupported Brow accessibility property");return nullptr;
    }
    static gboolean set_cb(GDBusConnection*,const gchar*,const gchar* p,const gchar* iface,const gchar* prop,GVariant* value,GError** error,gpointer data){
        try{if(static_cast<AtspiBridge*>(data)->set_property(id_from(p),iface,prop,value))return TRUE;}catch(...){}
        g_set_error_literal(error,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Brow accessibility value rejected");return FALSE;
    }
    void export_interface(std::size_t id,const char* iface){
        static const GDBusInterfaceVTable vtable{method_cb,get_cb,set_cb,{nullptr}};
        GError* err=nullptr;
        guint reg=g_dbus_connection_register_object(connection_,path(id).c_str(),g_dbus_node_info_lookup_interface(info_,iface),&vtable,this,nullptr,&err);
        if(err){g_error_free(err);}if(reg)objects_.push_back(reg);
    }
    void event(std::size_t id,const char* type,const char* detail,int flag,GVariant* val){
        g_dbus_connection_emit_signal(connection_,nullptr,path(id).c_str(),"org.a11y.atspi.Event.Object",type,g_variant_new("(siiv@a{sv})",detail,flag,0,val,empty("a{sv}")),nullptr);
    }
public:
    AtspiBridge(SDL_Window* w,AccessibilityHandler h,GDBusConnection* c):window_(w),handler_(std::move(h)),connection_(c){
        GError* err=nullptr;info_=g_dbus_node_info_new_for_xml(xml,&err);if(err)g_error_free(err);
        if(!info_)throw std::runtime_error("AT-SPI interface initialization failed");
        bus_=g_dbus_connection_get_unique_name(connection_);
        export_interface(0,accessible);export_interface(0,component);export_interface(0,application);
        // Async: the registry writes Application.Id during the Embed handshake.
        g_dbus_connection_call(connection_,"org.a11y.atspi.Registry",root_path,"org.a11y.atspi.Socket","Embed",g_variant_new("(@(so))",ref(0)),nullptr,G_DBUS_CALL_FLAGS_NONE,2000,nullptr,nullptr,nullptr);
    }
    ~AtspiBridge()override{
        g_dbus_connection_call(connection_,"org.a11y.atspi.Registry",root_path,"org.a11y.atspi.Socket","Unembed",g_variant_new("(@(so))",ref(0)),nullptr,G_DBUS_CALL_FLAGS_NONE,500,nullptr,nullptr,nullptr);
        for(auto reg:objects_)g_dbus_connection_unregister_object(connection_,reg);
        if(info_)g_dbus_node_info_unref(info_);
        g_dbus_connection_close_sync(connection_,nullptr,nullptr);g_object_unref(connection_);
    }
    bool needs_poll()const override{return true;}
    void poll()override{for(int i=0;i<64&&g_main_context_pending(nullptr);++i)g_main_context_iteration(nullptr,FALSE);}
    void update(AccessibilitySnapshot tree)override{
        auto old=std::move(tree_);tree_=std::move(tree);
        for(;registered_<tree_.nodes.size();++registered_){
            auto& n=tree_.nodes[registered_];export_interface(n.id,accessible);export_interface(n.id,component);
            if(n.focusable)export_interface(n.id,action);if(number(&n))export_interface(n.id,value);
        }
        for(std::size_t i=0;i<std::min(old.nodes.size(),tree_.nodes.size());++i){
            auto& a=old.nodes[i];auto& b=tree_.nodes[i];
            if(a.value!=b.value)event(b.id,"PropertyChange","accessible-value",0,g_variant_new_string(b.value.c_str()));
            if(a.focused!=b.focused)event(b.id,"StateChanged","focused",b.focused,g_variant_new_int32(0));
            if(a.checked!=b.checked)event(b.id,"StateChanged","checked",b.checked,g_variant_new_int32(0));
            if(a.visible!=b.visible)event(b.id,"StateChanged","visible",b.visible,g_variant_new_int32(0));
        }
    }
};
}
std::unique_ptr<NativeAccessibility> attach_accessibility(SDL_Window* window,AccessibilityHandler handler){
    if(!window)return {};
    GError* error=nullptr;auto* session=g_bus_get_sync(G_BUS_TYPE_SESSION,nullptr,&error);
    if(error)g_error_free(error);if(!session)return {};
    auto* reply=g_dbus_connection_call_sync(session,"org.a11y.Bus","/org/a11y/bus","org.a11y.Bus","GetAddress",nullptr,G_VARIANT_TYPE("(s)"),G_DBUS_CALL_FLAGS_NONE,1000,nullptr,nullptr);
    g_object_unref(session);if(!reply)return {};
    const gchar* address=nullptr;g_variant_get(reply,"(&s)",&address);
    auto* connection=g_dbus_connection_new_for_address_sync(address,static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT|G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),nullptr,nullptr,nullptr);
    g_variant_unref(reply);if(!connection)return {};
    try{return std::make_unique<AtspiBridge>(window,std::move(handler),connection);}catch(...){g_object_unref(connection);return {};}
}
}
