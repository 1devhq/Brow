#include "brow/brow.h"
#include "brow/project.hpp"
#include "brow/protocol.hpp"
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>

struct brow_app {std::unique_ptr<brow::App> impl;std::thread::id owner=std::this_thread::get_id();bool busy=false;};
struct brow_action_result {brow::Json patch=brow::Json(::Json::objectValue);std::string error;};
namespace {
thread_local std::string last_error;
int fail(const char* message) noexcept {try{last_error=message?message:"Unknown error";}catch(...){}return -1;}
template<class F> int guard(F&& f) noexcept{
    try{last_error.clear();return f();}catch(const std::exception& e){return fail(e.what());}catch(...){return fail("Unknown Brow exception");}
}
void require(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
void check(brow_app* a){require(a&&a->impl,"null app");require(a->owner==std::this_thread::get_id(),"app must be used on its creator thread");require(!a->busy,"reentrant app call is not allowed");}
struct Busy{brow_app& a;explicit Busy(brow_app& app):a(app){a.busy=true;}~Busy(){a.busy=false;}};
brow::Json state_json(const brow::State& state){brow::Json j(::Json::objectValue);for(const auto& [k,v]:state)j[k]=v;return j;}
void output(char** out,const brow::Json& j){
    auto s=brow::encode(j);auto* value=static_cast<char*>(std::malloc(s.size()+1));if(!value)throw std::bad_alloc();
    std::memcpy(value,s.c_str(),s.size()+1);*out=value;
}
template<class F> int query(brow_app* a,char** out,F&& f) noexcept {
    if(out)*out=nullptr;
    return guard([&]{require(out,"null output");check(a);Busy busy(*a);output(out,f(*a->impl));return 0;});
}
std::string_view checked_string(const char* p,std::size_t limit){
    require(p,"null string");std::size_t n=0;while(n<=limit&&p[n])++n;if(n>limit)throw std::invalid_argument("string exceeds Brow size limit");return {p,n};
}
}
extern "C" {
uint32_t brow_abi_version(void){return BROW_ABI_VERSION;}
uint32_t brow_features(void){
#ifdef BROW_ABI_GUI
    return BROW_FEATURE_GUI;
#else
    return 0;
#endif
}
const char* brow_last_error(void){return last_error.c_str();}
void brow_string_free(char* value){std::free(value);}
int brow_app_create(const char* project_json,brow_action_fn cb,void* user,brow_app** out){
    if(out)*out=nullptr;
    return guard([&]{
        require(out,"null output");auto project=brow::parse_json(checked_string(project_json,brow::max_project_size));
        brow::ProjectHandler handler;
        if(cb)handler=[cb,user](std::string_view id,brow::State& state,const brow::Json& params)->brow::Error{
            brow_action_result result;auto action=std::string(id);auto s=brow::encode(state_json(state)),p=brow::encode(params);
            const int rc=cb(user,action.c_str(),s.c_str(),p.c_str(),&result);
            if(rc||!result.error.empty())return {"HOST_REJECTED",action,result.error.empty()?"Host rejected action":result.error,true};
            for(const auto& k:result.patch.getMemberNames()){
                if(!state.contains(k)||state.at(k).type()!=result.patch[k].type())return {"SCHEMA_VIOLATION",k,"Host patch changed unknown key or state type",true};
                state.at(k)=result.patch[k];
            }return {};
        };
        auto a=std::make_unique<brow_app>();a->impl=brow::build_project(project,std::move(handler));*out=a.release();return 0;
    });
}
int brow_app_destroy(brow_app* a){return guard([&]{if(a){check(a);delete a;}return 0;});}
int brow_app_snapshot(brow_app* a,char** out){return query(a,out,[](auto& app){return app.snapshot();});}
int brow_app_state(brow_app* a,char** out){return query(a,out,[](auto& app){return state_json(app.kernel().state());});}
int brow_app_request(brow_app* a,const char* frame,char** out){return query(a,out,[&](auto& app){return app.request(checked_string(frame,brow::max_frame));});}
int brow_app_activate(brow_app* a,const char* id,char** out){return query(a,out,[&](auto& app){return app.activate(std::string(checked_string(id,128)));});}
int brow_app_input(brow_app* a,const char* id,const char* value,uint64_t expected,char** out){
    return query(a,out,[&](auto& app){return app.input(std::string(checked_string(id,128)),brow::parse_json(checked_string(value,brow::max_frame),brow::max_frame),expected);});
}
int brow_app_run(brow_app* a,int argc,const char* const* args){
    return guard([&]{check(a);Busy busy(*a);require(argc>=0&&argc<=128&&(!argc||args),"invalid argument list");
#ifdef BROW_ABI_GUI
        std::vector<std::string> storage{"brow"};for(int i=0;i<argc;++i)storage.emplace_back(checked_string(args[i],65536));
        std::vector<char*> argv;for(auto& s:storage)argv.push_back(s.data());argv.push_back(nullptr);
        return brow::run(*a->impl,static_cast<int>(storage.size()),argv.data());
#else
        return fail("Brow was built without native GUI support");
#endif
    });
}
int brow_action_set_patch(brow_action_result* r,const char* patch){
    return guard([&]{require(r,"null action result");try{auto value=brow::parse_json(checked_string(patch,brow::max_project_size));require(value.isObject(),"patch must be an object");r->patch=std::move(value);return 0;}
        catch(const std::exception& e){r->error=e.what();throw;}});
}
int brow_action_reject(brow_action_result* r,const char* message){
    return guard([&]{require(r,"null action result");r->error=checked_string(message,4096);if(r->error.empty())r->error="Host rejected action";return 0;});
}
}
