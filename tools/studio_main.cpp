#include "brow/editor.hpp"
#include <iostream>
int brow_studio_demo_main(int,char**);
int main(int argc,char** argv){
    try{
        for(int i=1;i<argc;++i)if(std::string_view(argv[i])=="--agent-socket")return brow_studio_demo_main(argc,argv);
        if(argc>1&&std::string_view(argv[1])=="--help"){std::cout<<"Usage: brow-studio [PROJECT.json] [native renderer options]\nThe original demo is brow-studio-demo.\n";return 0;}
        const bool project=argc>1&&argv[1][0]!='-';
        std::vector<std::string> flags;for(int i=project?2:1;i<argc;++i)flags.emplace_back(argv[i]);
        return project?brow::edit_project_file(std::filesystem::u8path(argv[1]),true,flags):brow::studio_workspace(flags);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
