# ooidget-mcp: Ooidget's MCP server. ooidget_ui_mcp_core is the library (a registry of tools and the MCP request handling, plus the
# local channel an app serves its tools on); ooidget_ui_mcp is the stdio server that exposes the tools of the apps named by --channel.
# Nothing else is needed but nlohmann/json: an application or an extension adds its tools by linking the library or by serving a
# channel. (The ooidget_ui* names are legacy; code that links them depends on them.)
cmake_minimum_required(VERSION 3.22)
project(ooidget_ui_mcp VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Tests are built and registered with CTest by default only when this is the top-level project; a parent that adds it as
# a subproject turns them on with -DOOIDGET_MCP_TESTS=ON.
option(OOIDGET_MCP_TESTS "Build ooidget-mcp's tests and register them with CTest" ${PROJECT_IS_TOP_LEVEL})

# nlohmann/json: the parent's target, else an installed package, else fetched (pinned to the v3.11.3 commit)
if(NOT TARGET nlohmann_json::nlohmann_json)
    find_package(nlohmann_json 3 QUIET)
endif()
if(NOT TARGET nlohmann_json::nlohmann_json)
    include(FetchContent)
    FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG 9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

add_library(ooidget_ui_mcp_core STATIC Channel.cpp Mcp.cpp)
add_library(ooidget::mcp ALIAS ooidget_ui_mcp_core)
target_include_directories(ooidget_ui_mcp_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ooidget_ui_mcp_core PUBLIC nlohmann_json::nlohmann_json)
# the version, defined once (project() above): what initialize reports by default
target_compile_definitions(ooidget_ui_mcp_core PRIVATE OOIDGET_MCP_VERSION="${PROJECT_VERSION}")
add_executable(ooidget_ui_mcp McpMain.cpp)
target_link_libraries(ooidget_ui_mcp PRIVATE ooidget_ui_mcp_core)
if(MSVC)
    target_compile_options(ooidget_ui_mcp_core PRIVATE /utf-8)
    target_compile_options(ooidget_ui_mcp PRIVATE /utf-8)
endif()

# CTest: the test program, and the code's own checks (tests/analysis.cmake) - the C++ formatted, and no more functions over
# lizard's complexity limits than tests/complexity.baseline (a ratchet: lowered when one is split, never raised)
if(OOIDGET_MCP_TESTS)
    enable_testing()
    add_executable(ooidget_ui_mcp_test tests/McpTest.cpp)
    target_link_libraries(ooidget_ui_mcp_test PRIVATE ooidget_ui_mcp_core)
    if(MSVC)
        target_compile_options(ooidget_ui_mcp_test PRIVATE /utf-8)
    endif()
    add_test(NAME ooidget_mcp_test COMMAND ooidget_ui_mcp_test)
    set_tests_properties(ooidget_mcp_test PROPERTIES TIMEOUT 120)
    foreach(check format complexity)
        add_test(NAME ooidget_mcp_${check}_check COMMAND "${CMAKE_COMMAND}" "-DCHECK=${check}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/analysis.cmake")
        set_tests_properties(ooidget_mcp_${check}_check PROPERTIES TIMEOUT 900)
    endforeach()
endif()
