#include "Mcp.h"
#include "Channel.h"
#include <algorithm>
#include <iostream>

namespace ooidget_ui::mcp {

namespace {
Json errorReply(const Json& id, int code, const std::string& message) { return { { "jsonrpc", "2.0" }, { "id", id }, { "error", { { "code", code }, { "message", message } } } }; }

Json describe(const Tool& t) { return { { "name", t.name }, { "description", t.description }, { "inputSchema", t.inputSchema } }; }

Json params(const Json& request) { return request.contains("params") && request["params"].is_object() ? request["params"] : Json::object(); }
}

void Registry::add(Tool tool)
{
    const auto same = std::find_if(tools_.begin(), tools_.end(), [&](const Tool& t) { return t.name == tool.name; });
    if (same != tools_.end()) *same = std::move(tool);
    else tools_.push_back(std::move(tool));
}

void Registry::forward(std::string channel)
{
    if (std::find(channels_.begin(), channels_.end(), channel) == channels_.end()) channels_.push_back(std::move(channel));
}

std::vector<Json> Registry::askChannel(const std::string& channel, std::string& err)
{
    std::string reply;
    if (!channelCall(channel, Json{ { "method", "tools/list" } }.dump(), reply, err)) return {};
    const Json r = Json::parse(reply, nullptr, false);
    if (r.is_discarded() || !r.contains("tools") || !r["tools"].is_array()) {
        err = "'" + channel + "' did not answer tools/list";
        return {};
    }
    return r["tools"].get<std::vector<Json>>();
}

Json Registry::collectForwarded()
{
    Json found = Json::array();
    forwarded_.clear();
    for (const auto& channel : channels_) {
        std::string err;   // (an app that is not running has no tools to list: not an error for the others)
        for (const auto& t : askChannel(channel, err)) {
            if (!t.contains("name") || !t["name"].is_string()) continue;
            const std::string name = t["name"].get<std::string>();
            const bool taken = std::any_of(tools_.begin(), tools_.end(), [&](const Tool& own) { return own.name == name; }) || forwarded_.count(name);
            if (taken) continue;
            forwarded_.emplace(name, channel);
            found.push_back(t);
        }
    }
    return found;
}

Json Registry::listOwn() const
{
    Json all = Json::array();
    for (const auto& t : tools_) all.push_back(describe(t));
    return all;
}

Json Registry::list()
{
    Json all = listOwn();
    for (auto& t : collectForwarded()) all.push_back(std::move(t));
    return all;
}

Json Registry::call(const std::string& name, const Json& arguments)
{
    for (const auto& t : tools_)
        if (t.name == name) return t.call ? t.call(arguments) : Json{ { "error", "tool '" + name + "' has no implementation" } };
    if (!forwarded_.count(name)) collectForwarded();
    const auto owner = forwarded_.find(name);
    if (owner == forwarded_.end()) return { { "error", "no tool '" + name + "'" } };
    std::string reply, err;
    if (!channelCall(owner->second, Json{ { "method", name }, { "params", arguments } }.dump(), reply, err)) return { { "error", err } };
    const Json r = Json::parse(reply, nullptr, false);
    return r.is_object() ? r : Json{ { "error", "bad reply from '" + owner->second + "'" } };
}

std::function<std::string(const std::string&)> channelHandler(Registry& registry)
{
    return [&registry](const std::string& line) {
        const Json request = Json::parse(line, nullptr, false);
        if (!request.is_object() || !request.contains("method") || !request["method"].is_string()) return Json{ { "error", "not a request" } }.dump();
        const std::string method = request["method"].get<std::string>();
        if (method == "tools/list") return Json{ { "tools", registry.listOwn() } }.dump();
        return registry.call(method, params(request)).dump();
    };
}

std::optional<Json> handle(Registry& registry, const Json& request)
{
    if (!request.is_object() || !request.contains("method") || !request["method"].is_string()) return errorReply(nullptr, -32600, "not a request");
    if (!request.contains("id")) return std::nullopt;   // (a notification: nothing to answer)
    const std::string method = request["method"].get<std::string>();
    Json reply = { { "jsonrpc", "2.0" }, { "id", request["id"] } };
    if (method == "initialize") {
        const ServerInfo& info = registry.info();
        Json result = { { "protocolVersion", params(request).value("protocolVersion", "2025-06-18") },
                        { "capabilities", { { "tools", Json::object() } } },
                        { "serverInfo", { { "name", info.name }, { "version", info.version } } } };
        if (!info.instructions.empty()) result["instructions"] = info.instructions;
        reply["result"] = std::move(result);
    } else if (method == "tools/list") {
        reply["result"] = { { "tools", registry.list() } };
    } else if (method == "tools/call") {
        const Json p = params(request);
        const Json args = p.contains("arguments") && p["arguments"].is_object() ? p["arguments"] : Json::object();
        const Json res = registry.call(p.value("name", ""), args);
        reply["result"] = { { "content", Json::array({ { { "type", "text" }, { "text", res.dump(1) } } }) }, { "isError", res.contains("error") } };
    } else if (method == "ping") {
        reply["result"] = Json::object();
    } else {
        return errorReply(request["id"], -32601, "no method " + method);
    }
    return reply;
}

void serve(Registry& registry, std::istream& in, std::ostream& out)
{
    for (std::string line; std::getline(in, line);) {
        if (line.empty()) continue;
        const Json request = Json::parse(line, nullptr, false);
        const std::optional<Json> reply = request.is_discarded() ? std::optional<Json>(errorReply(nullptr, -32700, "parse error")) : handle(registry, request);
        if (reply) out << reply->dump() << "\n" << std::flush;
    }
}

}
