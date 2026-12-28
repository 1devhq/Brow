#include "brow/ipc.hpp"
#include "brow/studio.hpp"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <filesystem>
int main(){
    char dir[]="/tmp/brow-ipc-test-XXXXXX";
    if(!mkdtemp(dir))return 77;
    std::string path=std::string(dir)+"/agent.sock";
    int rc=0,fd=-1;
    try{
        brow::LocalServer server(path);auto k=brow::studio_model();auto session=brow::studio_session();
        fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
        if(fd<0)throw std::runtime_error("client socket unavailable");
        sockaddr_un address{};address.sun_family=AF_UNIX;std::memcpy(address.sun_path,path.c_str(),path.size()+1);
        if(connect(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address)))throw std::runtime_error("socket connection failed");
        std::string request="{\"op\":\"invoke\",\"expected_rev\":0,\"call\":{\"action\":\"demo.run\"}}\n";
        if(send(fd,request.data(),request.size(),MSG_NOSIGNAL)!=static_cast<ssize_t>(request.size()))throw std::runtime_error("send failed");
        server.pump(k,session,false);
        char response[8192];auto n=recv(fd,response,sizeof(response),MSG_DONTWAIT);
        if(n<=0||std::string(response,n).find("\"ok\":true")==std::string::npos||k.revision()!=1)rc=1;
        request="{\"op\":\"snapshot\"}\n";send(fd,request.data(),request.size(),MSG_NOSIGNAL);
        server.pump(k,session,true);n=recv(fd,response,sizeof(response),MSG_DONTWAIT);
        if(n<=0||std::string(response,n).find("AGENT_PAUSED")==std::string::npos)rc=1;
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';std::string m=e.what();rc=m.find("Operation not permitted")!=std::string::npos||m.find("Permission denied")!=std::string::npos?77:1;}
    if(fd>=0)close(fd);std::filesystem::remove_all(dir);return rc;
}
