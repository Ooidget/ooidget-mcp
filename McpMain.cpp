// ooidget_ui_mcp: Ooidget's MCP server (stdio, JSON-RPC 2.0, one message a line). Its tools are ooidget_ui::tools: the editor's
// (forwarded to the open editor, so an agent's authoring shows live) and the image tools (run here).
#include "Tools.h"
#include <iostream>
#include <string>

using json = nlohmann::json;

int main()
{
    std::ios::sync_with_stdio(false);
    for (std::string line; std::getline(std::cin, line);) {
        if (line.empty()) continue;
        json q = json::parse(line, nullptr, false);
        if (q.is_discarded() || !q.contains("method")) continue;
        const std::string m = q["method"];
        if (!q.contains("id")) continue;   // (a notification: nothing to answer)
        json r = { { "jsonrpc", "2.0" }, { "id", q["id"] } };
        if (m == "initialize")
            r["result"] = { { "protocolVersion", q["params"].value("protocolVersion", "2025-06-18") }, { "capabilities", { { "tools", json::object() } } },
                            { "serverInfo", { { "name", "ooidget-ui" }, { "version", "0.1.0" } } },
                            { "instructions", "Ooidget: author interface components live in the editor (open it first), render them with the baker, compare images." } };
        else if (m == "tools/list") r["result"] = { { "tools", ooidget_ui::tools::list() } };
        else if (m == "tools/call") {
            const json res = ooidget_ui::tools::call(q["params"].value("name", ""), q["params"].value("arguments", json::object()));
            r["result"] = { { "content", json::array({ { { "type", "text" }, { "text", res.dump(1) } } }) }, { "isError", res.contains("error") } };
        } else if (m == "ping") r["result"] = json::object();
        else r["error"] = { { "code", -32601 }, { "message", "no method " + m } };
        std::cout << r.dump() << "\n" << std::flush;
    }
    return 0;
}
