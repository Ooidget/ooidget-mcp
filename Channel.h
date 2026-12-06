// ooidget_ui::Channel - a local, line-based request channel between a running Ooidget app and its tools (the MCP
// bridge): each request one JSON line, each reply one line. The app serves it on a thread of its own; a client connects,
// sends, reads the reply. A channel is a named pipe (\\.\pipe\<name>) and exists on Windows only: elsewhere
// ChannelServer::start returns false and channelCall always fails, saying so (the in-process way of Mcp.h works everywhere).
//
// Lines are UTF-8, at most 16 MiB; a connection may carry several requests, answered in order. A server drops a client
// that is silent for 30 s, and refuses remote clients.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace ooidget_ui {

class ChannelServer {
public:
    using Handler = std::function<std::string(const std::string& line)>;   // (called on the channel's thread; should not throw)
    ~ChannelServer() { stop(); }
    // false when the channel cannot be served: another process already serves this name, or the platform has none
    bool start(const std::string& name, Handler h);
    void stop();   // returns once the thread has ended, even if a client is connected or none ever came

private:
    void run(void* firstInstance);
    std::string name_;
    Handler handler_;
    std::thread thread_;
    std::atomic<bool> stopping_{ false };
    void* stopEvent_ = nullptr;   // signalled by stop to end a connect or read in progress
};

// one request: its reply, or false (no app serving that name, it went away, or no reply in time) with why in err
bool channelCall(const std::string& name, const std::string& line, std::string& reply, std::string& err, int timeoutMs = 30000);

}
