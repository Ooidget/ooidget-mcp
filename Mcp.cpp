#include "Mcp.h"
#include "Channel.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

namespace ooidget_ui::mcp {

namespace {
// The protocol versions this server speaks, newest first; initialize answers the client's if it is one of them, else the newest.
constexpr std::array<std::string_view, 3> supportedProtocols = { "2025-06-18", "2025-03-26", "2024-11-05" };

// A request whose params have the wrong types (JSON-RPC -32602)
struct InvalidParams : std::invalid_argument { using std::invalid_argument::invalid_argument; };

// ... and one for a method this server does not have (-32601)
struct UnknownMethod : std::runtime_error { using std::runtime_error::runtime_error; };

// (a string that is not UTF-8 - a tool's text, a forwarded app's reply - is replaced, not thrown at)
std::string dump(const Json& j, int indent = -1) { return j.dump(indent, ' ', false, Json::error_handler_t::replace); }

Json errorReply(const Json& id, int code, const std::string& message) { return { { "jsonrpc", "2.0" }, { "id", id }, { "error", { { "code", code }, { "message", message } } } }; }

Json describe(const Tool& t) { return { { "name", t.name }, { "description", t.description }, { "inputSchema", t.inputSchema } }; }

Json params(const Json& request) { return request.contains("params") && request["params"].is_object() ? request["params"] : Json::object(); }

Json toolError(const std::string& why) { return { { "error", why } }; }

// Runs a tool; whatever it throws is its error result (it must not take down the app's channel thread or the server).
Json invoke(const std::string& name, const std::function<Json(const Json&)>& call, const Json& arguments)
{
    if (!call) return toolError("tool '" + name + "' has no implementation");
    try {
        return call(arguments);
    } catch (const std::exception& e) {
        return toolError("tool '" + name + "' failed: " + e.what());
    } catch (...) {
        return toolError("tool '" + name + "' failed");
    }
}
}

std::string_view libraryVersion() { return OOIDGET_MCP_VERSION; }

Registry::Registry() : Registry([](const std::string& channel, const std::string& line, std::string& reply, std::string& err) { return channelCall(channel, line, reply, err); }) {}

Registry::Registry(ChannelCall call) : channelCall_(std::move(call)) {}

void Registry::add(Tool tool)
{
    if (tool.name.empty() || tool.name == "tools/list") throw std::invalid_argument("'" + tool.name + "' is not a usable tool name");
    const std::lock_guard lock(mutex_);
    const auto same = std::find_if(tools_.begin(), tools_.end(), [&](const Tool& t) { return t.name == tool.name; });
    if (same != tools_.end()) *same = std::move(tool);
    else tools_.push_back(std::move(tool));
}

void Registry::forward(std::string channel)
{
    const std::lock_guard lock(mutex_);
    if (std::find(channels_.begin(), channels_.end(), channel) == channels_.end()) channels_.push_back(std::move(channel));
}

void Registry::setInfo(ServerInfo info)
{
    const std::lock_guard lock(mutex_);
    info_ = std::move(info);
}

ServerInfo Registry::info() const
{
    const std::lock_guard lock(mutex_);
    return info_;
}

std::optional<std::function<Json(const Json&)>> Registry::ownTool(const std::string& name) const
{
    const std::lock_guard lock(mutex_);
    const auto found = std::find_if(tools_.begin(), tools_.end(), [&](const Tool& t) { return t.name == name; });
    if (found == tools_.end()) return std::nullopt;
    return found->call;
}

std::optional<std::string> Registry::ownerOf(const std::string& name) const
{
    const std::lock_guard lock(mutex_);
    const auto owner = forwarded_.find(name);
    if (owner == forwarded_.end()) return std::nullopt;
    return owner->second;
}

std::vector<Json> Registry::askChannel(const std::string& channel, std::string& err) const
{
    std::string reply;
    if (!channelCall_(channel, Json{ { "method", "tools/list" } }.dump(), reply, err)) return {};
    const Json r = Json::parse(reply, nullptr, false);
    if (r.is_discarded() || !r.is_object() || !r.contains("tools") || !r["tools"].is_array()) {
        err = "'" + channel + "' did not answer tools/list";
        return {};
    }
    return r["tools"].get<std::vector<Json>>();
}

Json Registry::collectForwarded()
{
    // (the channels are asked with no lock held: an app may be slow, and may call back into this registry)
    std::vector<std::string> channels;
    std::vector<std::string> own;
    {
        const std::lock_guard lock(mutex_);
        channels = channels_;
        for (const auto& t : tools_) own.push_back(t.name);
    }
    Json found = Json::array();
    std::map<std::string, std::string> owners;
    for (const auto& channel : channels) {
        std::string err;   // (an app that is not running has no tools to list: not an error for the others)
        for (const auto& t : askChannel(channel, err)) {
            if (!t.is_object() || !t.contains("name") || !t["name"].is_string()) continue;
            const std::string name = t["name"].get<std::string>();
            const bool taken = name == "tools/list" || std::find(own.begin(), own.end(), name) != own.end() || owners.count(name);
            if (taken) continue;
            owners.emplace(name, channel);
            found.push_back(t);
        }
    }
    const std::lock_guard lock(mutex_);
    forwarded_ = std::move(owners);
    return found;
}

Json Registry::listOwn() const
{
    const std::lock_guard lock(mutex_);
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

Json Registry::callOwn(const std::string& name, const Json& arguments)
{
    const auto tool = ownTool(name);
    return tool ? invoke(name, *tool, arguments) : toolError("no tool '" + name + "'");
}

Json Registry::callForwarded(const std::string& name, const Json& arguments)
{
    auto channel = ownerOf(name);
    if (!channel) {
        collectForwarded();
        channel = ownerOf(name);
    }
    if (!channel) return toolError("no tool '" + name + "'");
    std::string reply, err;
    if (!channelCall_(*channel, dump(Json{ { "method", name }, { "params", arguments } }), reply, err)) return toolError(err);
    const Json r = Json::parse(reply, nullptr, false);
    return r.is_object() ? r : toolError("bad reply from '" + *channel + "'");
}

Json Registry::call(const std::string& name, const Json& arguments)
{
    if (const auto tool = ownTool(name)) return invoke(name, *tool, arguments);
    return callForwarded(name, arguments);
}

std::function<std::string(const std::string&)> channelHandler(Registry& registry)
{
    return [&registry](const std::string& line) {
        const Json request = Json::parse(line, nullptr, false);
        if (!request.is_object() || !request.contains("method") || !request["method"].is_string()) return dump(toolError("not a request"));
        const std::string method = request["method"].get<std::string>();
        try {
            if (method == "tools/list") return dump(Json{ { "tools", registry.listOwn() } });
            return dump(registry.callOwn(method, params(request)));
        } catch (const std::exception& e) {
            return dump(toolError(e.what()));
        }
    };
}

namespace {
Json initializeResult(Registry& registry, const Json& request)
{
    const ServerInfo info = registry.info();
    const Json asked = params(request).value("protocolVersion", Json());
    const bool known = asked.is_string() && std::find(supportedProtocols.begin(), supportedProtocols.end(), asked.get<std::string>()) != supportedProtocols.end();
    Json result = { { "protocolVersion", known ? asked.get<std::string>() : std::string(supportedProtocols.front()) },
                    { "capabilities", { { "tools", Json::object() } } },
                    { "serverInfo", { { "name", info.name }, { "version", info.version } } } };
    if (!info.instructions.empty()) result["instructions"] = info.instructions;
    return result;
}

Json toolsCallResult(Registry& registry, const Json& request)
{
    const Json p = params(request);
    if (!p.contains("name") || !p["name"].is_string()) throw InvalidParams("tools/call needs a string 'name'");
    if (p.contains("arguments") && !p["arguments"].is_object()) throw InvalidParams("'arguments' must be an object");
    const Json args = p.contains("arguments") ? p["arguments"] : Json::object();
    const Json res = registry.call(p["name"].get<std::string>(), args);
    return { { "content", Json::array({ { { "type", "text" }, { "text", dump(res, 1) } } }) }, { "isError", res.contains("error") } };
}

Json answer(Registry& registry, const Json& request, const std::string& method)
{
    if (method == "initialize") return initializeResult(registry, request);
    if (method == "tools/list") return { { "tools", registry.list() } };
    if (method == "tools/call") return toolsCallResult(registry, request);
    if (method == "ping") return Json::object();
    throw UnknownMethod("no method " + method);
}
}

std::optional<Json> handle(Registry& registry, const Json& request)
{
    if (!request.is_object() || !request.contains("method") || !request["method"].is_string()) return errorReply(nullptr, -32600, "not a request");
    if (!request.contains("id")) return std::nullopt;   // (a notification: nothing to answer)
    const std::string method = request["method"].get<std::string>();
    try {
        return Json{ { "jsonrpc", "2.0" }, { "id", request["id"] }, { "result", answer(registry, request, method) } };
    } catch (const InvalidParams& e) {
        return errorReply(request["id"], -32602, e.what());
    } catch (const UnknownMethod& e) {
        return errorReply(request["id"], -32601, e.what());
    } catch (const std::exception& e) {
        return errorReply(request["id"], -32603, e.what());
    }
}

void serve(Registry& registry, std::istream& in, std::ostream& out)
{
    for (std::string line; std::getline(in, line);) {
        if (line.empty()) continue;
        const Json request = Json::parse(line, nullptr, false);
        const std::optional<Json> reply = request.is_discarded() ? std::optional<Json>(errorReply(nullptr, -32700, "parse error")) : handle(registry, request);
        if (reply) out << dump(*reply) << "\n" << std::flush;
    }
}

}
