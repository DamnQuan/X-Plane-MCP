# X-Plane plugin target. The X-Plane C++ SDK is NOT vendored in this repo; it
# must be extracted at <repo>/SDK (see README.md) or provided via XP_SDK_DIR.
set(XP_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../SDK" CACHE PATH
    "Path to the X-Plane SDK root (contains CHeaders/ and Libraries/)")

if(NOT EXISTS "${XP_SDK_DIR}/CHeaders/XPLM/XPLMDefs.h")
    message(FATAL_ERROR
        "X-Plane SDK not found at '${XP_SDK_DIR}'.\n"
        "Download the XPSDK from https://developer.x-plane.com/ and extract it to"
        " <repo>/SDK, or pass -DXP_SDK_DIR=<path>.")
endif()

# SDK-independent core; also linked into the logic unit tests.
set(XP_MCP_CORE_SOURCES
    src/json.cpp
    src/interpolator.cpp
)

add_library(xpmcp_plugin MODULE
    ${XP_MCP_CORE_SOURCES}
    src/log.cpp
    src/net.cpp
    src/datarefs.cpp
    src/camera_ctl.cpp
    src/dispatcher.cpp
    src/xplugin_main.cpp
)

target_include_directories(xpmcp_plugin PRIVATE
    src
    "${XP_SDK_DIR}/CHeaders/XPLM"
    "${XP_SDK_DIR}/CHeaders/Wrappers"
    "${XP_SDK_DIR}/CHeaders/Widgets"
)
target_compile_features(xpmcp_plugin PRIVATE cxx_std_17)
target_compile_definitions(xpmcp_plugin PRIVATE
    XPLM200=1 XPLM210=1 XPLM300=1 XPLM301=1 XPLM400=1)

set_target_properties(xpmcp_plugin PROPERTIES PREFIX "")

if(WIN32)
    target_compile_definitions(xpmcp_plugin PRIVATE IBM=1 _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(xpmcp_plugin PRIVATE
        "${XP_SDK_DIR}/Libraries/Win/XPLM_64.lib"
        "${XP_SDK_DIR}/Libraries/Win/XPWidgets_64.lib")
    set_target_properties(xpmcp_plugin PROPERTIES OUTPUT_NAME "win" SUFFIX ".xpl")
    if(MSVC)
        target_compile_options(xpmcp_plugin PRIVATE /EHsc)
    elseif(MINGW)
        target_link_libraries(xpmcp_plugin PRIVATE ws2_32)
    endif()
elseif(APPLE)
    target_compile_definitions(xpmcp_plugin PRIVATE APL=4)
    target_link_libraries(xpmcp_plugin PRIVATE
        "${XP_SDK_DIR}/Libraries/Mac/XPLM.framework"
        "${XP_SDK_DIR}/Libraries/Mac/XPWidgets.framework")
    set_target_properties(xpmcp_plugin PROPERTIES OUTPUT_NAME "mac" SUFFIX ".xpl")
else()
    target_compile_definitions(xpmcp_plugin PRIVATE LIN=2)
    target_link_libraries(xpmcp_plugin PRIVATE
        "${XP_SDK_DIR}/Libraries/Lin/XPLM_64.so"
        "${XP_SDK_DIR}/Libraries/Lin/XPWidgets_64.so")
    set_target_properties(xpmcp_plugin PROPERTIES OUTPUT_NAME "lin" SUFFIX ".xpl")
endif()

if(XP_MCP_BUILD_LOGIC_TESTS)
    foreach(t IN ITEMS test_json test_vecmath)
        add_executable(${t} tests/${t}.cpp ${XP_MCP_CORE_SOURCES})
        target_include_directories(${t} PRIVATE src)
        target_compile_features(${t} PRIVATE cxx_std_17)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
endif()
