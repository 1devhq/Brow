#include "brow/editor.hpp"
#include <iostream>
int main(int argc,char** argv){
    try{
        if(argc<2||std::string_view(argv[1])=="--help"){std::cout<<"Usage: brow-editor PROJECT.json [native renderer options]\n";return argc<2?1:0;}
        std::vector<std::string> flags;for(int i=2;i<argc;++i)flags.emplace_back(argv[i]);
        return brow::edit_project_file(std::filesystem::u8path(argv[1]),false,flags);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
