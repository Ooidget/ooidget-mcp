#include "Channel.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace ooidget_ui {

#ifdef _WIN32
namespace {
std::wstring pipeOf(const std::string& name) { return L"\\\\.\\pipe\\" + std::wstring(name.begin(), name.end()); }
bool readLine(HANDLE h, std::string& out)
{
    out.clear();
    char buf[4096];
    for (;;) {
        DWORD n = 0;
        if (!ReadFile(h, buf, sizeof buf, &n, nullptr) || n == 0) return !out.empty();
        out.append(buf, n);
        if (const size_t nl = out.find('\n'); nl != std::string::npos) {
            out.resize(nl);
            return true;
        }
    }
}
bool writeAll(HANDLE h, const std::string& s)
{
    for (size_t off = 0; off < s.size();) {
        DWORD n = 0;
        if (!WriteFile(h, s.data() + off, (DWORD)(s.size() - off), &n, nullptr) || n == 0) return false;
        off += n;
    }
    return true;
}
}

bool ChannelServer::start(const std::string& name, Handler h)
{
    stop();
    name_ = name;
    handler_ = std::move(h);
    stopping_ = false;
    thread_ = std::thread([this] { run(); });
    return true;
}

void ChannelServer::run()
{
    while (!stopping_) {
        HANDLE p = CreateNamedPipeW(pipeOf(name_).c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 1 << 20, 1 << 20, 0, nullptr);
        if (p == INVALID_HANDLE_VALUE) {
            Sleep(200);
            continue;
        }
        current_ = p;
        const bool ok = ConnectNamedPipe(p, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED;
        if (ok && !stopping_) {
            std::string line;
            while (!stopping_ && readLine(p, line)) {   // (a client may send several requests on one connection)
                const std::string reply = handler_ ? handler_(line) : std::string("{}");
                if (!writeAll(p, reply + "\n")) break;
            }
        }
        current_ = nullptr;
        DisconnectNamedPipe(p);
        CloseHandle(p);
    }
}

void ChannelServer::stop()
{
    if (!thread_.joinable()) return;
    stopping_ = true;
    // (wake a server blocked waiting for a client: connect to it once)
    HANDLE h = CreateFileW(pipeOf(name_).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (current_) CancelIoEx((HANDLE)current_, nullptr);
    thread_.join();
}

bool channelCall(const std::string& name, const std::string& line, std::string& reply, std::string& err, int timeoutMs)
{
    const std::wstring pn = pipeOf(name);
    HANDLE h = CreateFileW(pn.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY && WaitNamedPipeW(pn.c_str(), (DWORD)timeoutMs))
        h = CreateFileW(pn.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = "no Ooidget app is serving '" + name + "'";
        return false;
    }
    const bool ok = writeAll(h, line + "\n") && readLine(h, reply);
    CloseHandle(h);
    if (!ok) err = "the app went away";
    return ok;
}
#else
bool ChannelServer::start(const std::string&, Handler) { return false; }   // (a Unix socket: not yet built)
void ChannelServer::run() {}
void ChannelServer::stop() {}
bool channelCall(const std::string& name, const std::string&, std::string&, std::string& err, int)
{
    err = "no channel on this platform yet ('" + name + "')";
    return false;
}
#endif

}
