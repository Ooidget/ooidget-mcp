# ooidget-mcp

Ooidget's MCP server. It has no tools of its own: applications and extensions add theirs. Needs only nlohmann/json.

- `ooidget_ui_mcp_core` (library, `Mcp.h`, `Channel.h`): a `Registry` of tools and the MCP (JSON-RPC 2.0) request handling over it.
- `ooidget_ui_mcp` (stdio server): exposes the tools of the apps it is pointed at:
  `ooidget_ui_mcp --channel <name> [--channel <name> ...] [--name <server name>] [--instructions <text>]`

## Adding tools

An extension, for example a baker or an editor, can extend the server in either of two ways.

**By protocol, with no build dependency.** The app serves a channel (`ChannelServer`, `Channel.h`) with the handler
`mcp::channelHandler(registry)`, or its own handler that answers two requests, one JSON object a line:

```
{"method":"tools/list"}                          ->  {"tools":[{"name","description","inputSchema"}, ...]}
{"method":"<tool>","params":{...arguments...}}   ->  the tool's result, an object ({"error":"..."} when it failed)
```

`ooidget_ui_mcp --channel <name>` then lists and calls those tools. An app that is not running adds none; the first app to give
a tool name keeps it.

**In process.** Link `ooidget_ui_mcp_core`, add tools and serve on stdio:

```cpp
ooidget_ui::mcp::Registry registry;
registry.add({ "echo", "Returns its text.", { { "type", "object" } }, [](const auto& args) { return nlohmann::json{ { "text", args.value("text", "") } }; } });
registry.forward("another-app");   // optionally also the tools of a running app
ooidget_ui::mcp::serve(registry, std::cin, std::cout);
```

A transport of your own calls `mcp::handle(registry, request)`.

The channel is a named pipe on Windows. Elsewhere it is not built yet (`channelCall` reports so), so off Windows only the in-process way works.

## Tests

`ooidget_ui_mcp_test` (CTest `mcp`, built when this is the top-level project) checks the registry, the request handling and the line server in process.

Part of the Ooidget project.

## Licence

MIT (`LICENSE`), copyright (c) 2026 Ooidget Contributors.
