cmake_minimum_required(VERSION 3.15)
project(x-plane-mcp VERSION 0.1.0 LANGUAGES CXX)

option(XP_MCP_BUILD_LOGIC_TESTS "Build SDK-independent logic unit tests" ON)

if(XP_MCP_BUILD_LOGIC_TESTS)
    enable_testing()
endif()

add_subdirectory(plugin)
