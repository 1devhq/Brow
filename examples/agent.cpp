#include "brow/studio.hpp"
#include "brow/protocol.hpp"
#include <iostream>
int main(){
    auto model=brow::studio_model();auto session=brow::studio_session();
    // Bounded reader: do not allocate arbitrary-size lines from an agent.
    std::string line;bool oversize=false;char c;
    while(std::cin.get(c)){
        if(c=='\n'){
            auto result=oversize?brow::failure({"FRAME_TOO_LARGE","","Max frame size is 65536 bytes."},model.revision()):brow::dispatch(model,session,line);
            std::cout<<brow::encode(result)<<'\n'<<std::flush;line.clear();oversize=false;
        }else if(line.size()<brow::max_frame&&!oversize)line+=c;else oversize=true;
    }
    if(!line.empty()||oversize)std::cout<<brow::encode(oversize?brow::failure({"FRAME_TOO_LARGE","","Max frame size is 65536 bytes."},model.revision()):brow::dispatch(model,session,line))<<'\n';
}
