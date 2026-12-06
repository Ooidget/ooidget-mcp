// The registry, the MCP request handling and the line server, in process. Forwarding runs over fake channels (a
// ChannelCall that hands each line to another registry's channelHandler), so no app and no pipe is needed.
#include "Mcp.h"
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <thread>

using ooidget_ui::mcp::Json;
using ooidget_ui::mcp::Registry;
using ooidget_ui::mcp::Tool;

namespace {
int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::cerr << "FAILED: " << what << "\n";
        ++failures;
    }
}

Tool echo(std::string name = "echo")
{
    Tool t;
    t.name = std::move(name);
    t.description = "Returns its text.";
    t.call = [](const Json& args) { return Json{ { "text", args.value("text", "") } }; };
    return t;
}

Tool failing()
{
    Tool t;
    t.name = "fail";
    t.call = [](const Json&) -> Json { throw std::runtime_error("disk on fire"); };
    return t;
}

Json ask(Registry& r, const Json& request)
{
    const auto reply = ooidget_ui::mcp::handle(r, request);
    return reply ? *reply : Json();
}

Json callTool(Registry& r, const Json& params) { return ask(r, { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" }, { "params", params } }); }

std::string resultText(const Json& reply) { return reply["result"]["content"][0]["text"].get<std::string>(); }

// apps by channel name, each answering with its registry's channelHandler; counts the calls, to see that none loops
struct FakeChannels {
    std::map<std::string, std::function<std::string(const std::string&)>> apps;
    int calls = 0;

    ooidget_ui::mcp::ChannelCall caller()
    {
        return [this](const std::string& channel, const std::string& line, std::string& reply, std::string& err) {
            ++calls;
            const auto app = apps.find(channel);
            if (app == apps.end()) {
                err = "no app '" + channel + "'";
                return false;
            }
            reply = app->second(line);
            return true;
        };
    }
};

void testTools()
{
    Registry r;
    check(ask(r, { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/list" } })["result"]["tools"].empty(), "a new registry has no tools");

    r.add(echo());
    const Json listed = ask(r, { { "id", 2 }, { "method", "tools/list" } })["result"]["tools"];
    check(listed.size() == 1 && listed[0]["name"] == "echo" && listed[0]["inputSchema"]["type"] == "object", "an added tool is listed with its schema");

    Tool again = echo();
    again.description = "Replaced.";
    r.add(again);
    check(r.listOwn().size() == 1 && r.listOwn()[0]["description"] == "Replaced.", "adding a name again replaces the tool");

    const Json called = callTool(r, { { "name", "echo" }, { "arguments", { { "text", "hi" } } } });
    check(called["result"]["isError"] == false && Json::parse(resultText(called))["text"] == "hi", "a call reaches the tool");

    const Json missing = callTool(r, { { "name", "nope" } });
    check(missing["result"]["isError"] == true && resultText(missing).find("no tool 'nope'") != std::string::npos, "an unknown tool is an error result naming it");

    bool refused = false;
    try {
        r.add(echo("tools/list"));
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "the channel's tools/list is not a tool name");
}

void testThrowingTool()
{
    Registry r;
    r.add(failing());
    const Json reply = callTool(r, { { "name", "fail" } });
    check(reply["result"]["isError"] == true && resultText(reply).find("disk on fire") != std::string::npos, "a throwing tool is an error result saying why");
    check(Json::parse(ooidget_ui::mcp::channelHandler(r)(R"({"method":"fail"})")).contains("error"), "a throwing tool is an error over a channel");

    Tool badText = echo("bad-text");
    badText.call = [](const Json&) { return Json{ { "text", "\xff\xfe" } }; };
    r.add(badText);
    check(callTool(r, { { "name", "bad-text" } })["result"]["isError"] == false, "a result that is not UTF-8 is still answered");
}

void testWrongTypedParams()
{
    Registry r;
    r.add(echo());
    check(callTool(r, { { "name", 42 } })["error"]["code"] == -32602, "a name that is not a string is invalid params");
    check(callTool(r, Json::object())["error"]["code"] == -32602, "a call without a name is invalid params");
    check(callTool(r, { { "name", "echo" }, { "arguments", "text" } })["error"]["code"] == -32602, "arguments that are not an object are invalid params");
    check(callTool(r, { { "name", "echo" } })["result"]["isError"] == false, "arguments may be left out");

    const auto version = [&](const Json& asked) { return ask(r, { { "id", 1 }, { "method", "initialize" }, { "params", { { "protocolVersion", asked } } } })["result"]["protocolVersion"]; };
    check(version(42) == "2025-06-18", "a protocolVersion that is not a string gets the newest supported");
    check(version("2025-03-26") == "2025-03-26", "a supported protocolVersion is kept");
    check(version("1999-01-01") == "2025-06-18", "an unsupported protocolVersion gets the newest supported");

    const Json noParams = ask(r, { { "id", 5 }, { "method", "initialize" } });
    check(noParams["result"]["serverInfo"]["name"] == "ooidget" && noParams["result"]["protocolVersion"] == "2025-06-18", "initialize works without params");
    check(noParams["result"]["serverInfo"]["version"] == ooidget_ui::mcp::libraryVersion() && !ooidget_ui::mcp::libraryVersion().empty(), "the version is the library's");
}

void testMethods()
{
    Registry r;
    check(!ooidget_ui::mcp::handle(r, { { "method", "notifications/initialized" } }).has_value(), "a notification gets no reply");
    check(ask(r, { { "id", 6 }, { "method", "nope" } })["error"]["code"] == -32601, "an unknown method is an error");
    check(ask(r, { { "id", 7 }, { "method", "ping" } })["result"].is_object(), "ping answers");
    check(ask(r, { { "id", 8 }, { "method", 3 } })["error"]["code"] == -32600, "a method that is not a string is an invalid request");
}

void testChannelHandler()
{
    Registry app;
    app.add(echo());
    const auto handler = ooidget_ui::mcp::channelHandler(app);
    check(Json::parse(handler(R"({"method":"tools/list"})"))["tools"][0]["name"] == "echo", "a channel lists the app's tools");
    check(Json::parse(handler(R"({"method":"echo","params":{"text":"x"}})"))["text"] == "x", "a channel call reaches the tool");
    check(Json::parse(handler("not json")).contains("error"), "a channel answers bad input with an error");
    check(Json::parse(handler(R"({"method":"nope"})")).contains("error"), "a channel answers an unknown tool with an error");
}

void testForwarding()
{
    FakeChannels channels;
    Registry app(channels.caller());
    app.add(echo("app-echo"));
    channels.apps["app"] = ooidget_ui::mcp::channelHandler(app);

    Registry server(channels.caller());
    server.add(echo());
    server.forward("app");
    server.forward("absent");
    const Json listed = ask(server, { { "id", 1 }, { "method", "tools/list" } })["result"]["tools"];
    check(listed.size() == 2 && listed[1]["name"] == "app-echo", "a forwarded app's tools are listed after the server's own; an absent app adds none");

    const Json called = callTool(server, { { "name", "app-echo" }, { "arguments", { { "text", "far" } } } });
    check(called["result"]["isError"] == false && Json::parse(resultText(called))["text"] == "far", "a forwarded tool is called on its app's channel");
    check(callTool(server, { { "name", "nope" } })["result"]["isError"] == true, "a tool no app has is an error result");

    channels.apps["reserved"] = [](const std::string&) { return R"({"tools":[{"name":"tools/list"},{"name":"echo"},{"name":"other"}]})"; };
    server.forward("reserved");
    const Json all = server.list();
    check(all.size() == 3 && all[2]["name"] == "other", "a forwarded name that is reserved or already taken is skipped");
}

void testForwardingLoop()
{
    // two apps that forward to each other: a request that arrives on a channel is answered by that app's own tools only
    FakeChannels channels;
    Registry a(channels.caller());
    Registry b(channels.caller());
    a.add(echo("a-echo"));
    b.add(echo("b-echo"));
    a.forward("b");
    b.forward("a");
    channels.apps["a"] = ooidget_ui::mcp::channelHandler(a);
    channels.apps["b"] = ooidget_ui::mcp::channelHandler(b);

    check(Json::parse(channels.apps["b"](R"({"method":"a-echo"})")).contains("error") && channels.calls == 0, "a channel does not call through to the apps it forwards");
    check(a.call("b-echo", { { "text", "y" } })["text"] == "y", "a forwarded tool is reached across");
    channels.calls = 0;
    check(a.call("nope", Json::object()).contains("error") && channels.calls == 1, "an unknown name asks each forwarded app once and stops");
}

void testThreads()
{
    // the app adds tools while its channel thread serves them (run under a thread sanitizer to see a race)
    Registry app;
    const auto handler = ooidget_ui::mcp::channelHandler(app);
    std::thread channel([&] {
        for (int i = 0; i < 200; ++i) handler(R"({"method":"tools/list"})");
    });
    for (int i = 0; i < 200; ++i) app.add(echo("t" + std::to_string(i % 10)));
    channel.join();
    check(app.listOwn().size() == 10, "tools added while the channel serves are all there");
}

void testLineServer()
{
    Registry r;
    r.add(echo());
    // pipelined: several requests before any reply is read; replies come one a line, in order; parse errors answered,
    // notifications and empty lines skipped
    std::istringstream in("{\"id\":1,\"method\":\"ping\"}\n"
                          "{\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"echo\",\"arguments\":{\"text\":\"two\"}}}\n\nbad\n"
                          "{\"method\":\"notifications/x\"}\n{\"id\":\"three\",\"method\":\"tools/list\"}\n");
    std::ostringstream out;
    ooidget_ui::mcp::serve(r, in, out);
    std::istringstream lines(out.str());
    std::string first, second, parseError, third, extra;
    check(std::getline(lines, first) && Json::parse(first)["id"] == 1, "serve answers the first request first");
    check(std::getline(lines, second) && Json::parse(second)["id"] == 2 && Json::parse(resultText(Json::parse(second)))["text"] == "two", "serve answers the second next");
    check(std::getline(lines, parseError) && Json::parse(parseError)["error"]["code"] == -32700, "serve answers a parse error in its place");
    check(std::getline(lines, third) && Json::parse(third)["id"] == "three", "serve answers the last request last");
    check(!std::getline(lines, extra), "serve answers nothing else");
}

}

int main()
{
    testTools();
    testThrowingTool();
    testWrongTypedParams();
    testMethods();
    testChannelHandler();
    testForwarding();
    testForwardingLoop();
    testThreads();
    testLineServer();
    if (failures == 0) std::cout << "ooidget-mcp: all checks passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
