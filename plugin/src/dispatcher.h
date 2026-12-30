#pragma once
// Consumes parsed protocol commands on the main thread and owns camera motion
// state. Never blocks: called from the flight loop.
#include <memory>
#include <string>

#include "camera_ctl.h"
#include "datarefs.h"
#include "interpolator.h"
#include "json.h"
#include "net.h"

namespace xpmcp {

struct Config {
    unsigned short port = 51700;
    double minAgl = 3.0;
};

// Loads key=value lines (port, min_agl_m) from the given ini; missing file or
// entries keep defaults.
Config loadConfig(const std::string& iniPath);

class Dispatcher {
public:
    explicit Dispatcher(NetThread& net) : net_(net) {}

    // Initializes datarefs and the terrain probe with the given config.
    void init(const Config& cfg);
    void shutdown();

    // One flight-loop frame: drain inbound requests, advance camera motion.
    void tick(double dt);

    void setEnabled(bool v) { enabled_ = v; }

private:
    void handleRaw(const InMsg& msg);
    void sendOk(const std::string& id, json::Value data, const Addr& to);
    void sendErr(const std::string& id, const char* code, const std::string& message,
                 const Addr& to);

    json::Value statusData();
    // Applies the pending motion pose for this frame; returns the AGL floor.
    bool advanceMotion(double dt, Vec3& outPos, Angles& outAng, double& outZoom, double& outMinAgl);
    void stopMotion();

    NetThread& net_;
    DataRefs refs_;
    CameraController cam_;

    std::unique_ptr<KeyframeTrack> track_;
    std::unique_ptr<OrbitMotion> orbit_;
    double motionT_ = 0.0;
    double trackMinAgl_ = 0.0;
    bool trackHoldLast_ = false;
    Vec3 lastPos_;
    Angles lastAng_;
    double lastZoom_ = 1.0;
    bool havePose_ = false;

    double minAglDefault_ = 3.0;
    unsigned short port_ = 51700;
    bool enabled_ = false;
    struct {
        Vec3 pos;
        double yawDeg = 0, pitchDeg = 0, rollDeg = 0, simTime = 0;
        bool valid = false;
    } anchor_;
};

} // namespace xpmcp
