#include "Channel.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace ooidget_ui {

#ifdef _WIN32
// (Windows only, and not yet run on Windows by this repository's CI: see the README.)
namespace {
constexpr size_t kMaxLine = 16u << 20;   // longer lines are refused
constexpr DWORD kServerIdleMs = 30000;   // a connected client that sends nothing for this long is dropped
constexpr DWORD kPipeBuffer = 1 << 20;
constexpr ULONGLONG kNever = ~ULONGLONG(0);

// the pipe's wide name from the UTF-8 name (not a byte-by-byte widening)
std::wstring pipeOf(const std::string& name)
{
    std::wstring wide(name.size(), L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, name.data(), (int)name.size(), wide.data(), (int)wide.size());
    wide.resize(n > 0 ? n : 0);
    return L"\\\\.\\pipe\\" + wide;
}

struct Event {
    HANDLE h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Event() { CloseHandle(h); }
};

DWORD remainingMs(ULONGLONG deadline)
{
    if (deadline == kNever) return INFINITE;
    const ULONGLONG now = GetTickCount64();
    return now >= deadline ? 0 : (DWORD)(deadline - now);
}

// Waits for an overlapped operation until it completes, the deadline passes or `stop` is signalled; the operation is
// cancelled and reaped in the last two cases (the buffers must outlive it), and false is returned.
bool awaitIo(HANDLE h, OVERLAPPED& ov, HANDLE stop, ULONGLONG deadline, DWORD& n)
{
    const HANDLE events[2] = { ov.hEvent, stop };
    const DWORD r = WaitForMultipleObjects(stop ? 2 : 1, events, FALSE, remainingMs(deadline));
    if (r == WAIT_OBJECT_0) return GetOverlappedResult(h, &ov, &n, FALSE) != 0;
    CancelIoEx(h, &ov);
    GetOverlappedResult(h, &ov, &n, TRUE);
    return false;
}

bool transfer(HANDLE h, bool write, void* buf, DWORD size, HANDLE stop, ULONGLONG deadline, DWORD& n)
{
    Event done;
    OVERLAPPED ov{};
    ov.hEvent = done.h;
    const BOOL started = write ? WriteFile(h, buf, size, nullptr, &ov) : ReadFile(h, buf, size, nullptr, &ov);
    if (!started && GetLastError() != ERROR_IO_PENDING) return false;
    return awaitIo(h, ov, stop, deadline, n);
}

bool writeAll(HANDLE h, std::string s, HANDLE stop, ULONGLONG deadline)
{
    for (size_t off = 0; off < s.size();) {
        DWORD n = 0;
        if (!transfer(h, true, s.data() + off, (DWORD)(s.size() - off), stop, deadline, n) || n == 0) return false;
        off += n;
    }
    return true;
}

// Lines from one connection; bytes read past a newline wait for the next call.
class LineReader {
public:
    LineReader(HANDLE h, HANDLE stop) : h_(h), stop_(stop) {}
    // false at the end of the stream (a last line without its newline is not a line), at the deadline, when stopped,
    // and for a line over kMaxLine
    bool next(std::string& line, ULONGLONG deadline)
    {
        for (;;) {
            if (const size_t nl = pending_.find('\n'); nl != std::string::npos) {
                line.assign(pending_, 0, nl);
                pending_.erase(0, nl + 1);
                return true;
            }
            char buf[4096];
            DWORD n = 0;
            if (pending_.size() > kMaxLine || !transfer(h_, false, buf, sizeof buf, stop_, deadline, n) || n == 0) return false;
            pending_.append(buf, n);
        }
    }

private:
    HANDLE h_, stop_;
    std::string pending_;
};

HANDLE createInstance(const std::string& name, bool first)
{
    const DWORD open = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0);
    return CreateNamedPipeW(pipeOf(name).c_str(), open, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, kPipeBuffer, kPipeBuffer, 0, nullptr);
}

bool awaitClient(HANDLE pipe, HANDLE stop)
{
    Event done;
    OVERLAPPED ov{};
    ov.hEvent = done.h;
    if (ConnectNamedPipe(pipe, &ov)) return true;
    const DWORD why = GetLastError();
    if (why == ERROR_PIPE_CONNECTED) return true;   // (the client was quicker than we were)
    DWORD n = 0;
    return why == ERROR_IO_PENDING && awaitIo(pipe, ov, stop, kNever, n);
}

HANDLE connect(const std::wstring& pipe, int timeoutMs)
{
    const auto open = [&] { return CreateFileW(pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr); };
    HANDLE h = open();
    if (h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY && WaitNamedPipeW(pipe.c_str(), (DWORD)timeoutMs)) h = open();
    return h;
}
}

bool ChannelServer::start(const std::string& name, Handler h)
{
    stop();
    // (the first instance is made here, not on the thread: a name another process already serves fails now, not silently)
    HANDLE first = createInstance(name, true);
    if (first == INVALID_HANDLE_VALUE) return false;
    name_ = name;
    handler_ = std::move(h);
    stopping_ = false;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread_ = std::thread([this, first] { run(first); });
    return true;
}

void ChannelServer::run(void* firstInstance)
{
    HANDLE pipe = (HANDLE)firstInstance;
    while (!stopping_) {
        if (!pipe) pipe = createInstance(name_, false);
        if (pipe == INVALID_HANDLE_VALUE) {
            pipe = nullptr;
            WaitForSingleObject((HANDLE)stopEvent_, 200);   // (retry soon, but leave at once when stopped)
            continue;
        }
        if (awaitClient(pipe, (HANDLE)stopEvent_)) {
            LineReader lines(pipe, (HANDLE)stopEvent_);
            std::string line;
            while (!stopping_ && lines.next(line, GetTickCount64() + kServerIdleMs)) {   // (a client may send several requests on one connection)
                std::string reply = "{}";
                try {
                    if (handler_) reply = handler_(line);
                } catch (...) {
                    reply = R"({"error":"the app's handler failed"})";
                }
                if (!writeAll(pipe, reply + "\n", (HANDLE)stopEvent_, GetTickCount64() + kServerIdleMs)) break;
            }
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        pipe = nullptr;
    }
    if (pipe) CloseHandle(pipe);
}

void ChannelServer::stop()
{
    if (!thread_.joinable()) return;
    stopping_ = true;
    SetEvent((HANDLE)stopEvent_);   // (ends a connect or read the thread waits in, whenever it gets there)
    thread_.join();
    CloseHandle((HANDLE)stopEvent_);
    stopEvent_ = nullptr;
}

bool channelCall(const std::string& name, const std::string& line, std::string& reply, std::string& err, int timeoutMs)
{
    const ULONGLONG deadline = GetTickCount64() + (ULONGLONG)timeoutMs;
    HANDLE h = connect(pipeOf(name), timeoutMs);
    if (h == INVALID_HANDLE_VALUE) {
        err = "no Ooidget app is serving '" + name + "'";
        return false;
    }
    LineReader lines(h, nullptr);
    const bool ok = writeAll(h, line + "\n", nullptr, deadline) && lines.next(reply, deadline);
    CloseHandle(h);
    if (!ok) err = "the app went away or did not answer in " + std::to_string(timeoutMs) + " ms";
    return ok;
}
#else
// No channel off Windows yet (a Unix socket would be the way): say so rather than pretend.
bool ChannelServer::start(const std::string&, Handler) { return false; }
void ChannelServer::run(void*) {}
void ChannelServer::stop() {}
bool channelCall(const std::string& name, const std::string&, std::string&, std::string& err, int)
{
    err = "channels exist on Windows only; no app can be reached on '" + name + "' from this platform";
    return false;
}
#endif

}
