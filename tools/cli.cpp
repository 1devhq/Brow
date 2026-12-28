#include "brow/project.hpp"
#include "brow/protocol.hpp"
#ifdef BROW_CLI_GUI
#include "brow/editor.hpp"
#endif
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
void help(){std::cout<<"Brow CLI 0.1.0\n"
    "  brow new DIRECTORY          Scaffold a counter project\n"
    "  brow validate PROJECT       Validate project and bindings\n"
    "  brow inspect PROJECT        Print semantic snapshot\n"
    "  brow invoke PROJECT ACTION [PARAMS_JSON] [--preview]\n"
    "  brow run PROJECT [renderer options]\n"
    "  brow render PROJECT FILE.bmp\n"
    "  brow editor PROJECT [renderer options]\n"
    "  brow studio [PROJECT]\n";}
brow::ProjectHandler stub=[](std::string_view,brow::State&,const brow::Json&)->brow::Error{return {"HOST_UNAVAILABLE","","Use the language SDK to run host actions."};};
bool requires_host(const brow::Json& j){for(const auto& a:j["actions"])if(a.get("host",false).asBool())return true;return false;}
}
int main(int argc,char** argv){
    try{
        if(argc<2||std::string_view(argv[1])=="--help"){help();return 0;}
        const std::string cmd=argv[1];if(cmd=="--version"){std::cout<<"Brow 0.1.0 (ABI 1)\n";return 0;}
#ifdef BROW_CLI_GUI
        if(cmd=="studio"&&argc==2)return brow::studio_workspace();
#endif
        if(argc<3)throw std::invalid_argument("Missing project or directory. See brow --help");
        std::filesystem::path path=std::filesystem::u8path(argv[2]);
        if(cmd=="new"){
            if(argc!=3)throw std::invalid_argument("Usage: brow new DIRECTORY");
            if(std::filesystem::exists(path))throw std::runtime_error("Directory already exists; choose a new directory.");
            if(!std::filesystem::create_directories(path))throw std::runtime_error("Could not create directory");
            auto name=path.filename().u8string();auto project=brow::starter_project(std::string(name.begin(),name.end()));
            std::ofstream f(path/"brow.json",std::ios::binary);if(!f||!(f<<brow::format_project(project))||!f.flush())throw std::runtime_error("Cannot write project");
            std::cout<<"Created "<<path/"brow.json"<<'\n';return 0;
        }
#ifdef BROW_CLI_GUI
        if(cmd=="editor"||cmd=="studio"){
            std::vector<std::string> opts;for(int i=3;i<argc;++i)opts.emplace_back(argv[i]);return brow::edit_project_file(path,cmd=="studio",opts);
        }
#endif
        auto project=brow::read_project(path);auto base=std::filesystem::absolute(path).parent_path();
        if(cmd=="validate"||cmd=="inspect"||cmd=="invoke"){
            auto app=brow::build_project(project,stub,base);
            if(cmd=="validate"){if(argc!=3)throw std::invalid_argument("Usage: brow validate PROJECT");std::cout<<"Valid: "<<app->widgets().size()<<" widgets"<<(requires_host(project)?" (host handlers required for execution)":"")<<'\n';return 0;}
            if(cmd=="inspect"){if(argc!=3)throw std::invalid_argument("Usage: brow inspect PROJECT");std::cout<<brow::format_project(app->snapshot());return 0;}
            if(argc<4||argc>6)throw std::invalid_argument("Usage: brow invoke PROJECT ACTION [PARAMS_JSON] [--preview]");
            brow::Json q(::Json::objectValue);q["op"]="invoke";q["expected_rev"]=0;q["call"]["action"]=argv[3];q["call"]["params"]=brow::Json(::Json::objectValue);
            bool params=false;for(int i=4;i<argc;++i){if(std::string_view(argv[i])=="--preview")q["preview"]=true;else{if(params)throw std::invalid_argument("Duplicate params");q["call"]["params"]=brow::parse_json(argv[i]);params=true;}}
            auto result=app->request(brow::encode(q));std::cout<<brow::format_project(result);return result["ok"].asBool()?0:2;
        }
#ifdef BROW_CLI_GUI
        if(cmd=="run"||cmd=="render"){
            auto app=brow::build_project(project,{},base);std::vector<std::string> store{"brow"};
            if(cmd=="render"){if(argc!=4)throw std::invalid_argument("Usage: brow render PROJECT FILE.bmp");store.emplace_back("--screenshot");store.emplace_back(argv[3]);}else for(int i=3;i<argc;++i)store.emplace_back(argv[i]);
            std::vector<char*> args;for(auto& v:store)args.push_back(v.data());args.push_back(nullptr);return brow::run(*app,static_cast<int>(store.size()),args.data());
        }
#else
        if(cmd=="run"||cmd=="render"||cmd=="editor"||cmd=="studio")throw std::runtime_error("This build excludes the GUI. Reconfigure with BROW_BUILD_GUI=ON.");
#endif
        throw std::invalid_argument("Unknown command: "+cmd);
    }catch(const std::exception& e){std::cerr<<"brow: "<<e.what()<<'\n';return 1;}
}
