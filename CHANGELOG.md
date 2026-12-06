# Changelog

Format: [Keep a Changelog](https://keepachangelog.com); versions follow [Semantic Versioning](https://semver.org).

## [0.1.0] - 2026-12-06

First release.

- `Registry` of tools with MCP (JSON-RPC 2.0) request handling: `initialize`, `ping`, `tools/list`, `tools/call`.
- Tools added in process, or exposed by protocol from a running app over a local channel (`ChannelServer`, `channelHandler`, `Registry::forward`).
- `ooidget_ui_mcp`, the stdio server over the channels named by `--channel`.
- Thread-safe registry; a throwing tool is a tool error; wrong-typed params are `-32602`; apps forwarding to each other do not loop.
- The channel is a Windows named pipe (overlapped I/O, deadlines, line limit); it has not been run on Windows yet. Elsewhere it reports that it is unavailable.
- CTest: unit tests, format check and complexity check; nlohmann/json fetched when not found.
