// Ooidget's MCP server as a library: a registry of tools, and the MCP (JSON-RPC 2.0) request handling over it.
// The server has no tools of its own. An application or an extension adds them in two ways:
//   in process  - link this library, `Registry::add` a tool, `serve` (or `handle` requests from its own transport);
//   by protocol - the app serves a channel (Channel.h) answering {"method":"tools/list"} and {"method":<tool>,"params":<args>},
//                 and `Registry::forward` (or ooidget_ui_mcp --channel <name>) exposes its tools, with no build dependency.
#pragma once
#include <functional>
#include <iosfwd>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace ooidget_ui::mcp {

using Json = nlohmann::json;

struct Tool {
    std::string name;
    std::string description;
    Json inputSchema = { { "type", "object" }, { "properties", Json::object() } };
    std::function<Json(const Json& arguments)> call;   // the result, an object; {"error": "..."} when it failed
};

struct ServerInfo {
    std::string name = "ooidget";
    std::string version = "0.1.0";
    std::string instructions;   // shown to the agent on connect (optional)
};

class Registry {
public:
    void add(Tool tool);                       // replaces a tool of the same name
    void forward(std::string channel);         // the tools an app serves on this channel (asked when listed and when an unknown name is called)
    void setInfo(ServerInfo info) { info_ = std::move(info); }
    const ServerInfo& info() const { return info_; }

    Json list();                               // MCP tools/list entries: this registry's tools, then each forwarded app's
    Json listOwn() const;                      // this registry's own tools only (what an app answers on its channel)
    Json call(const std::string& name, const Json& arguments);   // {"error": "..."} for an unknown tool or an app that is not there

private:
    std::vector<Json> askChannel(const std::string& channel, std::string& err);
    Json collectForwarded();   // asks every channel, remembers who has which tool (the first to give a name keeps it), returns their entries

    std::vector<Tool> tools_;
    std::vector<std::string> channels_;
    std::map<std::string, std::string> forwarded_;   // tool name -> channel, as last listed
    ServerInfo info_;
};

// The handler an app gives its ChannelServer to serve a registry's own tools to ooidget_ui_mcp (or any Registry::forward):
// {"method":"tools/list"} answers {"tools":[...]}; {"method":<tool>,"params":<args>} answers the tool's result.
std::function<std::string(const std::string& line)> channelHandler(Registry& registry);

// The reply to one request, or nothing for a notification (a request without an id).
std::optional<Json> handle(Registry& registry, const Json& request);

// One request a line from `in`, one reply a line to `out`, until `in` ends.
void serve(Registry& registry, std::istream& in, std::ostream& out);

}
