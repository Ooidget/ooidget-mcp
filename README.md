# ooidget-mcp

An [MCP](https://modelcontextprotocol.io) server for Ooidget applications, as a C++ library and a stdio program. It has no
tools of its own: applications and extensions add theirs, in process or by serving a local channel.

- `ooidget_ui_mcp_core` (library, `Mcp.h`, `Channel.h`): a `Registry` of tools and the MCP (JSON-RPC 2.0) request handling over it.
- `ooidget_ui_mcp` (stdio server): exposes the tools of the apps it is pointed at:
  `ooidget_ui_mcp --channel <name> [--channel <name> ...] [--name <server name>] [--instructions <text>]`

(The `ooidget_ui*` names are legacy; code that links them depends on them.)

## Where it fits

Independent of the rest of the Ooidget stack: it needs no other Ooidget repository. How the repositories relate is described in
[ARCHITECTURE.md](https://github.com/Ooidget/ooidget-spec/blob/main/ARCHITECTURE.md).

## Requirements

- A C++20 compiler (GCC, Clang, MSVC) and CMake 3.22 or newer.
- [nlohmann/json](https://github.com/nlohmann/json) 3: the parent project's target, an installed package, or else fetched
  by CMake (needs network and git).
- To run the code checks: `clang-format` and [lizard](https://github.com/terryyin/lizard) (`pip install lizard`).

## Build and test

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests are the registry, the request handling and the line server, run in process with fake apps (no pipe needed), plus
two checks of the code itself: it is formatted as `clang-format` writes it (`.clang-format`), and no more functions exceed
lizard's limits (complexity 15, 150 lines) than `tests/complexity.baseline` allows. As a subproject the tests are off;
`-DOOIDGET_MCP_TESTS=ON` registers them.

The channel is a named pipe and exists on Windows only; that code is written against the Win32 API but has not been run
yet. Elsewhere `ChannelServer::start` returns false and `channelCall` fails, saying so, so off Windows only the in-process
way below works.

## Usage

An extension can add tools in either of two ways.

**By protocol, with no build dependency.** The app serves a channel (`ChannelServer`, `Channel.h`) with the handler
`mcp::channelHandler(registry)`, or its own handler that answers two requests, one JSON object a line:

```
{"method":"tools/list"}                          ->  {"tools":[{"name","description","inputSchema"}, ...]}
{"method":"<tool>","params":{...arguments...}}   ->  the tool's result, an object ({"error":"..."} when it failed)
```

`ooidget_ui_mcp --channel <name>` then lists and calls those tools. An app that is not running adds none; the first app to
give a tool name keeps it. A channel answers its own tools only, so apps that forward to each other never call in a circle.

**In process.** Link `ooidget_ui_mcp_core`, add tools and serve on stdio:

```cpp
ooidget_ui::mcp::Registry registry;
registry.add({ "echo", "Returns its text.", { { "type", "object" } }, [](const auto& args) { return nlohmann::json{ { "text", args.value("text", "") } }; } });
registry.forward("another-app");   // optionally also the tools of a running app
ooidget_ui::mcp::serve(registry, std::cin, std::cout);
```

A transport of your own calls `mcp::handle(registry, request)`.

Errors: a request whose params have the wrong types is `-32602`; anything that throws while answering is `-32603`; a tool
that throws, an unknown tool and an app that is not running are tool errors (`isError`), which the agent can read and act on.

## Thread rules

Every `Registry` member may be called from any thread; a mutex guards its state and is never held while a tool runs or a
channel is asked. Tools run on the caller's thread: for an app serving `channelHandler`, the channel's thread, so a tool that
touches the app's state must synchronise with the app itself. `handle` and `serve` hold no state of their own, so one
registry can be served from several transports.

## Licence

MIT (`LICENSE`), copyright (c) 2026 Ooidget Contributors. Contributing: `CONTRIBUTING.md`; security: `SECURITY.md`; changes: `CHANGELOG.md`.
