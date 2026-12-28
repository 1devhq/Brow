#include "brow/ipc.hpp"
#include "brow/protocol.hpp"
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace brow {
struct LocalServer::Impl{
    int listener=-1,client=-1;
    std::string path,in,out;
    dev_t dev=0;ino_t inode=0;
    void disconnect(){if(client>=0)close(client);client=-1;in.clear();out.clear();}
    ~Impl(){
        disconnect();if(listener>=0)close(listener);
        struct stat st{};if(inode&&lstat(path.c_str(),&st)==0&&st.st_dev==dev&&st.st_ino==inode&&S_ISSOCK(st.st_mode))unlink(path.c_str());
    }
};
LocalServer::LocalServer(const std::string&path):impl_(std::make_unique<Impl>()){
    namespace fs=std::filesystem;
    if(path.empty()||path.size()>=sizeof(sockaddr_un::sun_path)||!fs::path(path).is_absolute())throw std::runtime_error("Socket path must be absolute and fit sockaddr_un.");
    const auto parent=fs::path(path).parent_path();
    struct stat p{},st{};
    if(lstat(parent.c_str(),&p)!=0||!S_ISDIR(p.st_mode)||p.st_uid!=geteuid()||(p.st_mode&0077))
        throw std::runtime_error("Socket parent must be a private directory owned by the current user (0700).");
    if(lstat(path.c_str(),&st)==0||errno!=ENOENT)throw std::runtime_error("Socket path already exists or is inaccessible.");
    impl_->path=path;
    impl_->listener=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
    if(impl_->listener<0)throw std::runtime_error(std::string("Cannot create local socket: ")+strerror(errno));
    sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
    const mode_t old=umask(0077);
    const auto rc=bind(impl_->listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr));
    umask(old);
    if(rc!=0)throw std::runtime_error(std::string("Cannot bind local socket: ")+strerror(errno));
    if(lstat(path.c_str(),&st)!=0||!S_ISSOCK(st.st_mode)||st.st_uid!=geteuid())throw std::runtime_error("Socket verification failed.");
    impl_->dev=st.st_dev;impl_->inode=st.st_ino;
    if(chmod(path.c_str(),0600)!=0||listen(impl_->listener,2)!=0)throw std::runtime_error("Cannot activate local socket.");
}
LocalServer::~LocalServer()=default;
bool LocalServer::connected()const{return impl_->client>=0;}
void LocalServer::pump(Kernel&k,const Session&s,bool paused){
    auto&i=*impl_;
    if(i.client<0){
        int fd=accept4(i.listener,nullptr,nullptr,SOCK_NONBLOCK|SOCK_CLOEXEC);
        if(fd>=0){
            ucred cred{};socklen_t size=sizeof(cred);
            if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&size)!=0||cred.uid!=geteuid())close(fd);else i.client=fd;
        }
    }
    if(i.client<0)return;
    // Work is bounded per UI tick. Slow or oversized clients are disconnected.
    char buf[4096];const auto n=recv(i.client,buf,sizeof(buf),0);
    if(n==0){i.disconnect();return;}
    if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){i.disconnect();return;}
    if(n>0)i.in.append(buf,static_cast<std::size_t>(n));
    if(i.in.size()>max_frame+4096||i.out.size()>262144){i.disconnect();return;}
    for(int step=0;step<8;++step){
        auto split=i.in.find('\n');if(split==std::string::npos)break;
        auto frame=i.in.substr(0,split);i.in.erase(0,split+1);
        auto result=paused?failure({"AGENT_PAUSED","","Human has paused agent access."},k.revision()):dispatch(k,s,frame);
        i.out+=encode(result)+'\n';
        if(i.out.size()>262144){i.disconnect();return;}
    }
    if(!i.out.empty()){
        auto sent=send(i.client,i.out.data(),i.out.size(),MSG_NOSIGNAL);
        if(sent>0)i.out.erase(0,static_cast<std::size_t>(sent));
        else if(sent<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)i.disconnect();
    }
}
}
