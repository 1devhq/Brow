#include <gio/gio.h>
#include <chrono>
#include <iostream>
#include <thread>
#include <string>
#include <vector>
struct Ref {std::string bus,path;};
GVariant* call(GDBusConnection* c,const Ref& r,const char* iface,const char* method,GVariant* args=nullptr){return g_dbus_connection_call_sync(c,r.bus.c_str(),r.path.c_str(),iface,method,args,nullptr,G_DBUS_CALL_FLAGS_NONE,1000,nullptr,nullptr);}
std::vector<Ref> children(GDBusConnection* c,const Ref& r){
    std::vector<Ref> out;auto* result=call(c,r,"org.a11y.atspi.Accessible","GetChildren");if(!result)return out;
    GVariantIter* iter=nullptr;g_variant_get(result,"(a(so))",&iter);const char* b;const char* p;
    while(g_variant_iter_loop(iter,"(&s&o)",&b,&p))out.push_back({b,p});
    g_variant_iter_free(iter);g_variant_unref(result);return out;
}
std::string name(GDBusConnection* c,const Ref& r){
    auto* result=call(c,r,"org.freedesktop.DBus.Properties","Get",g_variant_new("(ss)","org.a11y.atspi.Accessible","Name"));if(!result)return {};
    GVariant* val=nullptr;g_variant_get(result,"(v)",&val);
    std::string out=g_variant_is_of_type(val,G_VARIANT_TYPE_STRING)?g_variant_get_string(val,nullptr):"";
    g_variant_unref(val);g_variant_unref(result);return out;
}
bool activate(GDBusConnection* c,const Ref& node,int depth=0){
    if(depth>16)return false;
    if(name(c,node)=="Reset volume"){
        auto* result=call(c,node,"org.a11y.atspi.Action","DoAction",g_variant_new("(i)",0));gboolean ok=FALSE;
        if(result){g_variant_get(result,"(b)",&ok);g_variant_unref(result);}return ok;
    }
    for(auto child:children(c,node))if(activate(c,child,depth+1))return true;return false;
}
int main(){
    auto* session=g_bus_get_sync(G_BUS_TYPE_SESSION,nullptr,nullptr);if(!session)return 1;
    Ref bus{"org.a11y.Bus","/org/a11y/bus"};auto* address=call(session,bus,"org.a11y.Bus","GetAddress");
    g_object_unref(session);if(!address)return 2;
    const char* addr;g_variant_get(address,"(&s)",&addr);
    auto* c=g_dbus_connection_new_for_address_sync(addr,static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT|G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),nullptr,nullptr,nullptr);
    g_variant_unref(address);if(!c)return 3;
    bool ok=false;
    for(int i=0;i<30&&!ok;++i){
        for(auto app:children(c,{"org.a11y.atspi.Registry","/org/a11y/atspi/accessible/root"}))if(name(c,app)=="Brow Widget Gallery"&&activate(c,app)){ok=true;break;}
        if(!ok)std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    g_object_unref(c);std::cout<<"AT-SPI registry and action: "<<(ok?"PASS":"FAIL")<<'\n';return ok?0:4;
}
