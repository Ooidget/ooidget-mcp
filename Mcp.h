// Ooidget's MCP server as a library: a registry of tools, and the MCP (JSON-RPC 2.0) request handling over it.
// The server has no tools of its own. An application or an extension adds them in two ways:
//   in process  - link this library, `Registry::add` a tool, `serve` (or `handle` requests from its own transport);
//   by protocol - the app serves a channel (Channel.h) answering {"method":"tools/list"} and {"method":<tool>,"params":<args>},
//                 and `Registry::forward` (or ooidget_ui_mcp --channel <name>) exposes its tools, with no build dependency.
//
// Threads: every Registry member may be called from any thread (a mutex guards its state). Tools are called on the caller's
// thread with no lock held - the channel's thread when an app serves channelHandler - so a tool that touches the app's state
// must synchronise with the app itself, and may call back into the registry. handle and serve hold no state of their own.
#pragma once
#include <functional>
#include <iosfwd>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ooidget_ui::mcp {

using Json = nlohmann::json;

// this library's version (CMake's project version)
std::string_view libraryVersion();

struct Tool {
    std::string name;   // any name but "tools/list", which the channel protocol keeps for itself
    std::string description;
    Json inputSchema = { { "type", "object" }, { "properties", Json::object() } };
    // the result, an object; {"error": "..."} when it failed. A tool that throws is answered as {"error": <what>}.
    std::function<Json(const Json& arguments)> call;
};

struct ServerInfo {
    std::string name = "ooidget";
    std::string version{ libraryVersion() };
    std::string instructions;   // shown to the agent on connect (optional)
};

// Sends one request line to the app serving `channel` and gives its reply line, or false with why in err. Channel.h's
// channelCall by default; a registry can be given another (a test's fake apps, another transport).
using ChannelCall = std::function<bool(const std::string& channel, const std::string& line, std::string& reply, std::string& err)>;

class Registry {
public:
    Registry();
    explicit Registry(ChannelCall channelCall);

    void add(Tool tool);   // replaces a tool of the same name; std::invalid_argument for an empty or reserved name
    void forward(std::string channel);   // the tools an app serves on this channel (asked when listed and when an unknown name is called)
    void setInfo(ServerInfo info);
    ServerInfo info() const;

    Json list();   // MCP tools/list entries: this registry's tools, then each forwarded app's
    Json listOwn() const;   // this registry's own tools only (what an app answers on its channel)
    // A tool's result. An unknown tool, or an app that is not there, is {"error": "..."} - a tool error the agent can read,
    // not a protocol error, since the usual cause (an app that is not running) is one the agent can act on.
    Json call(const std::string& name, const Json& arguments);
    // Like call, but this registry's own tools only: what a channel answers, so that apps forwarding to each other never
    // call each other in a circle.
    Json callOwn(const std::string& name, const Json& arguments);

private:
    std::optional<std::function<Json(const Json&)>> ownTool(const std::string& name) const;
    std::optional<std::string> ownerOf(const std::string& name) const;
    bool isOwn(const std::string& name) const;   // (the lock held)
    std::vector<Json> askChannel(const std::string& channel, std::string& err) const;
    Json collectForwarded();   // asks every channel, remembers who has which tool (the first to give a name keeps it), returns their entries
    Json callForwarded(const std::string& name, const Json& arguments);

    const ChannelCall channelCall_;
    mutable std::mutex mutex_;
    std::vector<Tool> tools_;
    std::vector<std::string> channels_;
    std::map<std::string, std::string> forwarded_;   // tool name -> channel, as last listed
    ServerInfo info_;
};

// The handler an app gives its ChannelServer to serve a registry's own tools to ooidget_ui_mcp (or any Registry::forward):
// {"method":"tools/list"} answers {"tools":[...]}; {"method":<tool>,"params":<args>} answers the tool's result (callOwn).
std::function<std::string(const std::string& line)> channelHandler(Registry& registry);

// The reply to one request, or nothing for a notification (a request without an id). Wrong-typed params are -32602;
// anything that throws while answering is -32603.
std::optional<Json> handle(Registry& registry, const Json& request);

// One request a line from `in`, one reply a line to `out`, in order, until `in` ends.
void serve(Registry& registry, std::istream& in, std::ostream& out);

}
