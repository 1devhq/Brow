#pragma once
#include "brow/core.hpp"
#include <memory>
namespace brow {
// Optional Linux local IPC; constructor rejects unsupported platforms.
// No network listener, no external actions.
class LocalServer {
public:
    explicit LocalServer(const std::string& path);
    ~LocalServer();
    LocalServer(const LocalServer&)=delete;
    LocalServer& operator=(const LocalServer&)=delete;
    void pump(Kernel&,const Session&,bool paused);
    bool connected() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
