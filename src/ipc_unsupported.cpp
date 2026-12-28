#include "brow/ipc.hpp"
#include <stdexcept>

namespace brow {
struct LocalServer::Impl {};
LocalServer::LocalServer(const std::string&) {
    throw std::runtime_error("Live agent IPC is not yet supported on this platform. Use brow-agent for standalone JSONL.");
}
LocalServer::~LocalServer() = default;
void LocalServer::pump(Kernel&,const Session&,bool) {}
bool LocalServer::connected() const { return false; }
}
