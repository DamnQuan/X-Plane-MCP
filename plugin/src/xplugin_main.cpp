// Plugin entry point: X-Plane lifecycle hooks and the flight loop that ties
// the network thread to the dispatcher. Runs on the main thread.
#include <cstdio>
#include <memory>
#include <string>

#include "XPLMProcessing.h"
#include "XPLMUtilities.h"

#include "dispatcher.h"
#include "log.h"
#include "net.h"

namespace {

std::unique_ptr<xpmcp::NetThread> g_net;
std::unique_ptr<xpmcp::Dispatcher> g_disp;

float flightLoop(float elapsedSinceLastCall, float, int, void*) {
    if (g_disp) g_disp->tick(elapsedSinceLastCall);
    return -1.0f; // next frame
}

} // namespace

PLUGIN_API int XPluginStart(char* outName, char* outSig, char* outDesc) {
    std::snprintf(outName, 255, "X-Plane-MCP");
    std::snprintf(outSig, 255, "dev.quanquan.x-plane-mcp");
    std::snprintf(outDesc, 255,
                  "MCP bridge: camera choreography, status queries, replay anchors, shot marks");
    return 1;
}

PLUGIN_API void XPluginStop() {
    if (g_disp) g_disp->shutdown();
    g_disp.reset();
    if (g_net) g_net->stop();
    g_net.reset();
}

PLUGIN_API int XPluginEnable() {
    char sysPath[512];
    XPLMGetSystemPath(sysPath);
    const std::string iniPath =
        std::string(sysPath) + "Resources/plugins/X-Plane-MCP/xpmcp.ini";
    const xpmcp::Config cfg = xpmcp::loadConfig(iniPath);

    g_net = std::make_unique<xpmcp::NetThread>();
    g_disp = std::make_unique<xpmcp::Dispatcher>(*g_net);

    std::string err;
    if (!g_net->start(cfg.port, &err)) {
        xpmcp::logf("ERROR: network start failed (port %u): %s", cfg.port, err.c_str());
        g_disp.reset();
        g_net.reset();
        return 0;
    }

    g_disp->init(cfg);
    XPLMRegisterFlightLoopCallback(&flightLoop, -1.0f, nullptr);
    xpmcp::logf("enabled, UDP listening on port %u", cfg.port);
    return 1;
}

PLUGIN_API void XPluginDisable() {
    XPLMUnregisterFlightLoopCallback(&flightLoop, nullptr);
    if (g_disp) g_disp->shutdown();
    g_disp.reset();
    if (g_net) g_net->stop();
    g_net.reset();
}

PLUGIN_API void XPluginReceiveMessage(int inFromWho, int inMessage, void* inParam) {
    (void)inFromWho;
    (void)inMessage;
    (void)inParam;
}
