// Ooidget's tools as MCP tools: one definition, served by ooidget_ui_mcp and registered by any app that wants them (the application).
// The editor tools run in the open editor (over its channel, "ooidget-studio": the agent's edits shown live); image
// tools run wherever they are called (headless).
#pragma once
#include <nlohmann/json.hpp>
#include <string>

namespace ooidget_ui::tools {

nlohmann::json list();                                    // (MCP tools/list: name, description, inputSchema)
bool isStudioTool(const std::string& name);
// a tool's result (an object; "error" when it failed). The editor tools go to the running editor; image tools run here
nlohmann::json call(const std::string& name, const nlohmann::json& args);

}
