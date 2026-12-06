# ooidget-mcp: Ooidget's MCP server. ooidget_ui_mcp_core is the library (a registry of tools and the MCP request handling, plus the
# local channel an app serves its tools on); ooidget_ui_mcp is the stdio server that exposes the tools of the apps named by --channel.
# Nothing else is needed but nlohmann/json: an application or an extension (a baker, an editor) adds its tools by linking the library
# or by serving a channel.
cmake_minimum_required(VERSION 3.22)
project(ooidget_ui_mcp LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT TARGET nlohmann_json::nlohmann_json)
    find_package(nlohmann_json 3 REQUIRED)
endif()

add_library(ooidget_ui_mcp_core STATIC Channel.cpp Mcp.cpp)
add_library(ooidget::mcp ALIAS ooidget_ui_mcp_core)
target_include_directories(ooidget_ui_mcp_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ooidget_ui_mcp_core PUBLIC nlohmann_json::nlohmann_json)
add_executable(ooidget_ui_mcp McpMain.cpp)
target_link_libraries(ooidget_ui_mcp PRIVATE ooidget_ui_mcp_core)
if(MSVC)
    target_compile_options(ooidget_ui_mcp_core PRIVATE /utf-8)
    target_compile_options(ooidget_ui_mcp PRIVATE /utf-8)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_executable(ooidget_ui_mcp_test tests/McpTest.cpp)
    target_link_libraries(ooidget_ui_mcp_test PRIVATE ooidget_ui_mcp_core)
    add_test(NAME mcp COMMAND ooidget_ui_mcp_test)
endif()
