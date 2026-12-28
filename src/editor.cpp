#include "brow/editor.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace brow {
namespace {
std::string read_text(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f||f.tellg()<0||f.tellg()>static_cast<std::streamoff>(editor_source_limit))throw std::invalid_argument("Cannot open project (editor limit: 16 KiB)");
    std::string s(static_cast<std::size_t>(f.tellg()),' ');f.seekg(0);if(!f.read(s.data(),static_cast<std::streamsize>(s.size())))throw std::runtime_error("Cannot read project");return s;
}
void save_file(const std::filesystem::path& path,const std::string& text,const std::string& original){
    if(read_text(path)!=original)throw std::runtime_error("Project changed on disk. Reopen before saving.");
    auto temp=path;temp+=".brow-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
    if(std::filesystem::exists(temp))throw std::runtime_error("Temporary save path already exists");
    try{
        std::ofstream f(temp,std::ios::binary);if(!f||!(f<<text)||!f.flush())throw std::runtime_error("Could not write temporary project");
        f.close();if(!f)throw std::runtime_error("Could not close temporary project");
        if(read_text(path)!=original)throw std::runtime_error("Project changed during save");
        std::filesystem::rename(temp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(temp,ec);throw;}
}
int run_native(App& app,const std::vector<std::string>& args,const std::function<bool(App&)>& hook={}){
    std::vector<std::string> storage{"brow-editor"};storage.insert(storage.end(),args.begin(),args.end());
    std::vector<char*> argv;for(auto& a:storage)argv.push_back(a.data());argv.push_back(nullptr);
    return run_until(app,static_cast<int>(storage.size()),argv.data(),hook);
}
void host_status(App& app,std::string message){if(message.size()>editor_source_limit)message.resize(editor_source_limit);app.input("internal.status",std::move(message),app.kernel().revision());}
std::filesystem::path utf8_path(const std::string& path){return std::filesystem::path(std::u8string(path.begin(),path.end()));}
std::string utf8(const std::filesystem::path& path){auto s=path.u8string();return {s.begin(),s.end()};}
}
int edit_project_file(const std::filesystem::path& input,bool studio,const std::vector<std::string>& args){
    auto path=std::filesystem::absolute(input);std::string original=read_text(path),source=original,status="Editing "+utf8(path);
    const bool one_shot=std::find(args.begin(),args.end(),"--screenshot")!=args.end()||std::find(args.begin(),args.end(),"--frames")!=args.end();
    for(;;){
        auto editor=editor_model(source,status,studio);
        auto hook=[&](App& app){
            const auto command=app.kernel().state().at("command").asString();
            if(command=="save"){
                try{
                    const auto draft=app.kernel().state().at("source").asString();
                    save_file(path,draft,original);original=draft;host_status(app,"Saved "+utf8(path));
                }catch(const std::exception& e){host_status(app,e.what());}
                app.activate("internal.clear");
            }
            return command=="preview"||command=="discard";
        };
        int rc=run_native(*editor,args,hook);if(rc||one_shot)return rc;
        source=editor->kernel().state().at("source").asString();const auto command=editor->kernel().state().at("command").asString();
        if(command=="discard")return 0;
        if(command=="preview"){
            try{
                auto preview=build_project(parse_json(source),{},path.parent_path());
                int result=run_native(*preview,{});status=result?"Preview exited with error "+std::to_string(result):"Preview closed. Draft preserved.";
            }catch(const std::exception& e){status=e.what();}
            continue;
        }
        if(source==original)return 0;
        status="Unsaved changes. Save, or choose Discard & close.";
    }
}
int studio_workspace(const std::vector<std::string>& args){
    std::string location="brow-project/brow.json",status="Create a project or open a Brow JSON project";
    const bool one_shot=std::find(args.begin(),args.end(),"--screenshot")!=args.end()||std::find(args.begin(),args.end(),"--frames")!=args.end();
    for(;;){
        App studio("Brow Studio");
        Parameter path{"string"};path.max_length=4096;
        studio.state("path",location).state("command","").state("status",status)
            .setter("path.set","Edit project path","path",path);
        for(auto command:{"open","create","quit"})studio.action({command,command,Effect::LocalWrite,{},{},[command](State& s,const Json&)->Error{s["command"]=command;return {};}});
        studio.begin(WidgetKind::Card,"welcome","Brow Studio")
            .label("intro","Native app development")
            .text("path","Project file (.json)","path","path.set")
            .begin(WidgetKind::Toolbar,"tools").button("create","Create project","create").button("open","Open project","open").button("quit","Close Studio","quit").end()
            .label("status","Status","status").end()
            .begin(WidgetKind::Card,"developer","Development tools")
            .label("editor","Widget palette · hierarchy · property editor · JSON source")
            .label("validate","Validation · typed actions · semantic inspector")
            .label("preview","Native interactive preview · save project")
            .end();
        studio.variant("open",Variant::Primary);studio.agent_actions({});
        int rc=run_native(studio,args,[](App& a){return !a.kernel().state().at("command").asString().empty();});if(rc||one_shot)return rc;
        const auto command=studio.kernel().state().at("command").asString();location=studio.kernel().state().at("path").asString();
        if(command.empty()||command=="quit")return 0;
        try{
            auto file=std::filesystem::absolute(utf8_path(location));
            if(command=="create"){
                if(std::filesystem::exists(file))throw std::runtime_error("Project exists; choose Open project.");
                std::filesystem::create_directories(file.parent_path());std::ofstream f(file,std::ios::binary);
                if(!f||!(f<<format_project(starter_project(utf8(file.parent_path().filename()))))||!f.flush())throw std::runtime_error("Cannot create project");
                f.close();if(!f)throw std::runtime_error("Cannot close project");
            }
            rc=edit_project_file(file,true);status=rc?"Editor exited with error "+std::to_string(rc):"Project closed";
        }catch(const std::exception& e){status=e.what();}
    }
}
}
