// The registry and the MCP request handling, in process: no app, no channel.
#include "Mcp.h"
#include <cstdlib>
#include <iostream>
#include <sstream>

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

Tool echo()
{
    Tool t;
    t.name = "echo";
    t.description = "Returns its text.";
    t.call = [](const Json& args) { return Json{ { "text", args.value("text", "") } }; };
    return t;
}

Json ask(Registry& r, const Json& request)
{
    const auto reply = ooidget_ui::mcp::handle(r, request);
    return reply ? *reply : Json();
}
}

int main()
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

    const Json called = ask(r, { { "id", 3 }, { "method", "tools/call" }, { "params", { { "name", "echo" }, { "arguments", { { "text", "hi" } } } } } });
    check(called["result"]["isError"] == false && Json::parse(called["result"]["content"][0]["text"].get<std::string>())["text"] == "hi", "a call reaches the tool");

    const Json missing = ask(r, { { "id", 4 }, { "method", "tools/call" }, { "params", { { "name", "nope" } } } });
    check(missing["result"]["isError"] == true, "an unknown tool is an error result, not a crash");

    const Json noParams = ask(r, { { "id", 5 }, { "method", "initialize" } });
    check(noParams["result"]["serverInfo"]["name"] == "ooidget" && noParams["result"]["protocolVersion"].is_string(), "initialize works without params");

    check(!ooidget_ui::mcp::handle(r, { { "method", "notifications/initialized" } }).has_value(), "a notification gets no reply");
    check(ask(r, { { "id", 6 }, { "method", "nope" } })["error"]["code"] == -32601, "an unknown method is an error");
    check(ask(r, { { "id", 7 }, { "method", "ping" } })["result"].is_object(), "ping answers");

    // a registry served over a channel answers its own tools only
    Registry app;
    app.add(echo());
    const auto handler = ooidget_ui::mcp::channelHandler(app);
    check(Json::parse(handler(R"({"method":"tools/list"})"))["tools"][0]["name"] == "echo", "a channel lists the app's tools");
    check(Json::parse(handler(R"({"method":"echo","params":{"text":"x"}})"))["text"] == "x", "a channel call reaches the tool");
    check(Json::parse(handler("not json")).contains("error"), "a channel answers bad input with an error");

    // a line server: one reply a line, parse errors answered, notifications and empty lines skipped
    std::istringstream in("{\"id\":1,\"method\":\"ping\"}\n\nbad\n{\"method\":\"notifications/x\"}\n");
    std::ostringstream out;
    ooidget_ui::mcp::serve(r, in, out);
    std::istringstream lines(out.str());
    std::string a, b, extra;
    check(std::getline(lines, a) && Json::parse(a)["id"] == 1, "serve answers a request");
    check(std::getline(lines, b) && Json::parse(b)["error"]["code"] == -32700, "serve answers a parse error");
    check(!std::getline(lines, extra), "serve answers nothing else");

    // a forwarded channel that nobody serves adds no tools and breaks nothing
    Registry forwarding;
    forwarding.add(echo());
    forwarding.forward("no-such-app");
    check(forwarding.list().size() == 1, "an absent app lists nothing");
    check(forwarding.call("other", Json::object()).contains("error"), "a tool of an absent app is an error");

    if (failures == 0) std::cout << "ooidget-mcp: all checks passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
