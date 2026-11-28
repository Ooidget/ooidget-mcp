# ooidget-mcp: Ooidget's MCP server - ooidget_ui_mcp, the stdio server agents talk to - and the channel and tool table it shares
# with the editor (ooidget_ui_studio_core: a running editor's tools, and Ooidget Bake's tools, by name).
# Built on ooidget-bake (and so ooidget-native): from OOIDGET_BAKE_DIR (../ooidget-bake beside it) unless the project has them.
cmake_minimum_required(VERSION 3.22)
project(ooidget_ui_mcp LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

set(OOIDGET_BAKE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ooidget-bake" CACHE PATH "ooidget-bake's checkout")
if(NOT TARGET ooidget_ui_tools)
    if(NOT EXISTS "${OOIDGET_BAKE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "ooidget-bake not found at ${OOIDGET_BAKE_DIR} (set OOIDGET_BAKE_DIR)")
    endif()
    add_subdirectory("${OOIDGET_BAKE_DIR}" "${CMAKE_BINARY_DIR}/ooidget-bake")
endif()

add_library(ooidget_ui_studio_core STATIC Channel.cpp Tools.cpp)
target_include_directories(ooidget_ui_studio_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ooidget_ui_studio_core PUBLIC ooidget_ui ooidget_ui_tools)
add_executable(ooidget_ui_mcp McpMain.cpp)
target_link_libraries(ooidget_ui_mcp PRIVATE ooidget_ui_studio_core)
if(MSVC)
    target_compile_options(ooidget_ui_studio_core PRIVATE /utf-8)
    target_compile_options(ooidget_ui_mcp PRIVATE /utf-8)
endif()
