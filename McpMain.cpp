// ooidget_ui_mcp: Ooidget's MCP server on stdio (JSON-RPC 2.0, one message a line). It has no tools of its own: it serves
// those of the running apps named by --channel (each answers tools/list and the calls on its channel, see Mcp.h).
//   ooidget_ui_mcp --channel <name> [--channel <name> ...] [--name <server name>] [--instructions <text>]
// A program that wants its own tools in process links ooidget_ui_mcp_core instead and calls Registry::add and serve.
#include "Mcp.h"
#include <iostream>
#include <string>

int main(int argc, char** argv)
{
    ooidget_ui::mcp::Registry registry;
    ooidget_ui::mcp::ServerInfo info;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        const bool hasValue = i + 1 < argc;
        if (flag == "--channel" && hasValue) registry.forward(argv[++i]);
        else if (flag == "--name" && hasValue) info.name = argv[++i];
        else if (flag == "--instructions" && hasValue) info.instructions = argv[++i];
        else {
            std::cerr << "usage: ooidget_ui_mcp --channel <name> [--channel <name> ...] [--name <name>] [--instructions <text>]\n";
            return 2;
        }
    }
    registry.setInfo(info);
    std::ios::sync_with_stdio(false);
    ooidget_ui::mcp::serve(registry, std::cin, std::cout);
    return 0;
}
