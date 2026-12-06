// ooidget_ui::Channel - a local, line-based request channel between a running Ooidget app and its tools (the MCP
// bridge): each request one JSON line, each reply one line. The app serves it on a thread of its own; a client connects,
// sends, reads the reply. By name: a named pipe on Windows (\\.\pipe\<name>); a Unix socket elsewhere (not yet built).
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace ooidget_ui {

class ChannelServer {
public:
    using Handler = std::function<std::string(const std::string& line)>;   // (called on the channel's thread)
    ~ChannelServer() { stop(); }
    bool start(const std::string& name, Handler h);
    void stop();

private:
    void run();
    std::string name_;
    Handler handler_;
    std::thread thread_;
    std::atomic<bool> stopping_{ false };
    void* current_ = nullptr;
};

// one request: its reply, or false (no app serving that name, or it went away) with why in err
bool channelCall(const std::string& name, const std::string& line, std::string& reply, std::string& err, int timeoutMs = 30000);

}
