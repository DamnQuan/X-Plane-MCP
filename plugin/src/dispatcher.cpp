#include "dispatcher.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "XPLMGraphics.h"
#include "XPLMUtilities.h"
#include "log.h"

namespace xpmcp {

namespace {

constexpr int kProtocolVersion = 1;
constexpr const char* kPluginVersion = "0.1.0";

// Limits mirror protocol/protocol.json.
constexpr double kOrbitDurationMin = 0.5, kOrbitDurationMax = 600.0;
constexpr double kOrbitRadiusMin = 5.0, kOrbitRadiusMax = 5000.0;
constexpr double kOrbitElevMin = -80.0, kOrbitElevMax = 80.0;
constexpr double kOrbitOffsetMin = -2000.0, kOrbitOffsetMax = 2000.0;
constexpr double kOrbitAzimStartMin = -360.0, kOrbitAzimStartMax = 360.0;
constexpr double kOrbitRateMin = -90.0, kOrbitRateMax = 90.0;
constexpr double kFrameRollMax = 60.0;
constexpr double kZoomMin = 0.2, kZoomMax = 5.0;
constexpr double kShotDurationMax = 600.0;
constexpr double kMinAglMax = 100.0;
constexpr double kTimeOfDayMax = 86399.0;
constexpr size_t kMarkNameMax = 120;

struct ValErr {
    bool fail = false;
    const char* code = "INVALID_PARAMS";
    std::string msg;
};

// Reads a number param. Optional params fall back to def.
double numParam(const json::Value& params, const char* key, double def, bool required,
                double lo, double hi, ValErr& err) {
    const json::Value& v = params.at(key);
    if (v.type != json::Type::Number) {
        if (required && !v.isNumber()) {
            if (v.isNull()) {
                err = {true, "INVALID_PARAMS", std::string("missing param ") + key};
            } else {
                err = {true, "INVALID_PARAMS", std::string("param ") + key + " must be a number"};
            }
        }
        return def;
    }
    if (v.number < lo || v.number > hi) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "param %s out of range [%g, %g]", key, lo, hi);
        err = {true, "OUT_OF_RANGE", buf};
        return def;
    }
    return v.number;
}

} // namespace

// Loads key=value lines from the ini.
Config loadConfig(const std::string& path) {
    Config cfg;
    std::ifstream f(path);
    if (!f) return cfg;
    std::string line;
    while (std::getline(f, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key == "port") {
            const int v = std::atoi(val.c_str());
            if (v > 0 && v < 65536) cfg.port = static_cast<unsigned short>(v);
        } else if (key == "min_agl_m") {
            const double v = std::atof(val.c_str());
            if (v >= 0.0) cfg.minAgl = v;
        }
    }
    return cfg;
}

void Dispatcher::init(const Config& cfg) {
    port_ = cfg.port;
    minAglDefault_ = cfg.minAgl;
    if (minAglDefault_ > kMinAglMax) minAglDefault_ = kMinAglMax;

    refs_.init();
    cam_.init();
    enabled_ = true;
    logf("dispatcher init: port=%u min_agl=%.1fm datarefs_ok=%d", port_, minAglDefault_,
         refs_.ok() ? 1 : 0);
}

void Dispatcher::shutdown() {
    stopMotion();
    cam_.shutdown();
    enabled_ = false;
}

void Dispatcher::sendOk(const std::string& id, json::Value data, const Addr& to) {
    json::Value resp = json::Value::makeObject();
    resp.set("v", json::Value::makeInt(kProtocolVersion));
    resp.set("id", json::Value::makeString(id));
    resp.set("ok", json::Value::makeBool(true));
    resp.set("data", std::move(data));
    net_.outbound.push(OutMsg{json::dump(resp), to});
}

void Dispatcher::sendErr(const std::string& id, const char* code, const std::string& message,
                         const Addr& to) {
    json::Value errObj = json::Value::makeObject();
    errObj.set("code", json::Value::makeString(code));
    errObj.set("message", json::Value::makeString(message));
    json::Value resp = json::Value::makeObject();
    resp.set("v", json::Value::makeInt(kProtocolVersion));
    resp.set("id", json::Value::makeString(id));
    resp.set("ok", json::Value::makeBool(false));
    resp.set("error", std::move(errObj));
    net_.outbound.push(OutMsg{json::dump(resp), to});
}

json::Value Dispatcher::statusData() {
    refs_.refresh();
    json::Value ac = json::Value::makeObject();
    ac.set("x", json::Value::makeNumber(refs_.aircraftLocalPos().x));
    ac.set("y", json::Value::makeNumber(refs_.aircraftLocalPos().y));
    ac.set("z", json::Value::makeNumber(refs_.aircraftLocalPos().z));
    ac.set("lat", json::Value::makeNumber(refs_.latDeg()));
    ac.set("lon", json::Value::makeNumber(refs_.lonDeg()));
    ac.set("elevation_ft", json::Value::makeNumber(refs_.elevationFt()));
    ac.set("pitch_deg", json::Value::makeNumber(refs_.pitchDeg()));
    ac.set("roll_deg", json::Value::makeNumber(refs_.rollDeg()));
    ac.set("heading_deg", json::Value::makeNumber(refs_.headingDeg()));

    json::Value data = json::Value::makeObject();
    data.set("protocol", json::Value::makeInt(kProtocolVersion));
    data.set("plugin", json::Value::makeString(kPluginVersion));
    data.set("enabled", json::Value::makeBool(enabled_));
    data.set("camera_control",
             json::Value::makeString(cam_.controlling() ? "plugin" : "none"));
    data.set("aircraft", std::move(ac));
    data.set("agl_m", json::Value::makeNumber(refs_.aglM()));
    data.set("sim_time_sec", json::Value::makeNumber(refs_.localTimeSec()));
    return data;
}

void Dispatcher::stopMotion() {
    track_.reset();
    orbit_.reset();
    motionT_ = 0.0;
    trackHoldLast_ = false;
    havePose_ = false;
    cam_.releaseControl();
}

bool Dispatcher::advanceMotion(double dt, Vec3& outPos, Angles& outAng, double& outZoom,
                               double& outMinAgl) {
    outMinAgl = minAglDefault_;
    outZoom = 1.0;
    if (track_) {
        motionT_ += dt;
        Vec3 p;
        Angles a;
        double z = 1.0;
        if (track_->sample(motionT_, p, a, z)) {
            lastPos_ = p;
            lastAng_ = a;
            lastZoom_ = z;
            havePose_ = true;
            outMinAgl = trackMinAgl_;
            outPos = p;
            outAng = a;
            outZoom = z;
            return true;
        }
        if (trackHoldLast_ && havePose_) {
            outPos = lastPos_;
            outAng = lastAng_;
            outZoom = lastZoom_;
            outMinAgl = trackMinAgl_;
            return true;
        }
        track_.reset();
        trackHoldLast_ = false;
        havePose_ = false;
        cam_.releaseControl();
        return false;
    }
    if (orbit_) {
        motionT_ += dt;
        if (motionT_ > orbit_->duration) {
            orbit_.reset();
            motionT_ = 0.0;
            havePose_ = false;
            cam_.releaseControl();
            return false;
        }
        refs_.refresh();
        const Vec3 center = (orbit_->center == OrbitMotion::Center::Anchor && anchor_.valid)
                                ? anchor_.pos
                                : refs_.aircraftLocalPos();
        Vec3 p;
        Angles a;
        orbit_->sample(motionT_, center, p, a);
        lastPos_ = p;
        lastAng_ = a;
        lastZoom_ = 1.0;
        havePose_ = true;
        outPos = p;
        outAng = a;
        outZoom = 1.0;
        return true;
    }
    return false;
}

void Dispatcher::tick(double dt) {
    if (!enabled_) return;

    std::vector<InMsg> msgs;
    net_.inbound.drain(msgs);
    for (const InMsg& m : msgs) handleRaw(m);

    Vec3 pos;
    Angles ang;
    double zoom = 1.0, minAgl = minAglDefault_;
    if (advanceMotion(dt, pos, ang, zoom, minAgl)) {
        cam_.takeControl();
        cam_.applyPose(pos, ang, zoom);
        cam_.applyAglClamp(minAgl);
    }
}

void Dispatcher::handleRaw(const InMsg& msg) {
    std::string err;
    json::Value env = json::parse(msg.data, &err);
    if (env.isNull()) {
        sendErr("", "PARSE_ERROR", err, msg.from);
        return;
    }
    if (!env.isObject()) {
        sendErr("", "PARSE_ERROR", "envelope must be an object", msg.from);
        return;
    }
    if (env.at("v").intOr(0) != kProtocolVersion) {
        sendErr(env.at("id").strOr(""), "UNSUPPORTED_VERSION",
                "protocol version must be " + std::to_string(kProtocolVersion), msg.from);
        return;
    }
    const json::Value& idV = env.at("id");
    if (!idV.isString() || idV.string.empty() || idV.string.size() > 128) {
        sendErr("", "PARSE_ERROR", "id must be a 1..128 char string", msg.from);
        return;
    }
    const json::Value& typeV = env.at("type");
    if (!typeV.isString()) {
        sendErr(idV.string, "PARSE_ERROR", "type must be a string", msg.from);
        return;
    }
    const json::Value& params = env.at("params");
    if (!params.isNull() && !params.isObject()) {
        sendErr(idV.string, "PARSE_ERROR", "params must be an object", msg.from);
        return;
    }
    const std::string id = idV.string;
    const std::string type = typeV.string;
    const json::Value emptyParams = json::Value::makeObject();
    const json::Value& p = params.isNull() ? emptyParams : params;

    ValErr verr;

    if (type == "status.query") {
        sendOk(id, statusData(), msg.from);
        return;
    }

    if (!enabled_) {
        sendErr(id, "NOT_READY", "plugin disabled", msg.from);
        return;
    }

    if (type == "camera.take_control") {
        cam_.takeControl();
        json::Value data = json::Value::makeObject();
        data.set("camera_control", json::Value::makeString("plugin"));
        sendOk(id, std::move(data), msg.from);
        return;
    }
    if (type == "camera.release_control") {
        stopMotion();
        sendOk(id, json::Value::makeObject(), msg.from);
        return;
    }
    if (type == "camera.stop") {
        stopMotion();
        sendOk(id, json::Value::makeObject(), msg.from);
        return;
    }
    if (type == "camera.orbit") {
        OrbitMotion o;
        o.duration = numParam(p, "duration_sec", 0, true, kOrbitDurationMin, kOrbitDurationMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        o.radius = numParam(p, "radius_m", 0, true, kOrbitRadiusMin, kOrbitRadiusMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        o.elevationDeg = numParam(p, "elevation_deg", 0, false, kOrbitElevMin, kOrbitElevMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        o.heightOffset = numParam(p, "height_offset_m", 0, false, kOrbitOffsetMin, kOrbitOffsetMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        o.azimuthStartDeg = numParam(p, "azimuth_start_deg", 0, false, kOrbitAzimStartMin, kOrbitAzimStartMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        o.azimuthRateDegS = numParam(p, "azimuth_rate_deg_s", 0, false, kOrbitRateMin, kOrbitRateMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        const std::string center = p.at("center").strOr("aircraft");
        if (center != "aircraft" && center != "anchor") {
            return sendErr(id, "INVALID_PARAMS", "center must be \"aircraft\" or \"anchor\"", msg.from);
        }
        if (center == "anchor" && !anchor_.valid) {
            return sendErr(id, "NOT_READY", "no anchor set (replay.set_anchor)", msg.from);
        }
        o.center = center == "anchor" ? OrbitMotion::Center::Anchor : OrbitMotion::Center::Aircraft;
        track_.reset();
        orbit_ = std::make_unique<OrbitMotion>(o);
        motionT_ = 0.0;
        json::Value data = json::Value::makeObject();
        data.set("duration_sec", json::Value::makeNumber(o.duration));
        sendOk(id, std::move(data), msg.from);
        return;
    }
    if (type == "camera.keyframe.play") {
        const json::Value& framesV = p.at("frames");
        if (!framesV.isArray()) {
            return sendErr(id, "INVALID_PARAMS", "frames must be an array", msg.from);
        }
        if (framesV.array.size() < 2 || framesV.array.size() > 64) {
            return sendErr(id, "INVALID_PARAMS", "frames must contain 2..64 keyframes", msg.from);
        }
        std::vector<Keyframe> frames;
        double prevT = -1e18;
        for (const json::Value& fv : framesV.array) {
            if (!fv.isObject()) {
                return sendErr(id, "INVALID_PARAMS", "each frame must be an object", msg.from);
            }
            const json::Value& tV = fv.at("t");
            if (!tV.isNumber() || tV.number < 0) {
                return sendErr(id, "INVALID_PARAMS", "frame.t must be a number >= 0", msg.from);
            }
            if (tV.number <= prevT) {
                return sendErr(id, "INVALID_PARAMS", "frame.t must be strictly increasing", msg.from);
            }
            prevT = tV.number;
            const json::Value& posV = fv.at("pos");
            if (!posV.isArray() || posV.array.size() != 3 ||
                posV.array[0].type != json::Type::Number ||
                posV.array[1].type != json::Type::Number ||
                posV.array[2].type != json::Type::Number) {
                return sendErr(id, "INVALID_PARAMS", "frame.pos must be [x, y, z] numbers", msg.from);
            }
            Keyframe kf;
            kf.t = tV.number;
            kf.pos = {posV.array[0].number, posV.array[1].number, posV.array[2].number};
            kf.ang.yaw = fv.at("yaw_deg").numOr(0.0);
            kf.ang.pitch = fv.at("pitch_deg").numOr(0.0);
            kf.ang.roll = fv.at("roll_deg").numOr(0.0);
            kf.zoom = fv.at("zoom").numOr(1.0);
            if (std::fabs(kf.ang.roll) > kFrameRollMax) {
                return sendErr(id, "OUT_OF_RANGE", "frame.roll_deg out of range [-60, 60]", msg.from);
            }
            if (kf.zoom < kZoomMin || kf.zoom > kZoomMax) {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "frame.zoom out of range [%g, %g]", kZoomMin, kZoomMax);
                return sendErr(id, "OUT_OF_RANGE", buf, msg.from);
            }
            frames.push_back(kf);
        }
        if (frames.back().t > kShotDurationMax) {
            return sendErr(id, "OUT_OF_RANGE", "total duration exceeds 600 s", msg.from);
        }
        const std::string easing = p.at("easing").strOr("smooth");
        if (easing != "linear" && easing != "smooth") {
            return sendErr(id, "INVALID_PARAMS", "easing must be \"linear\" or \"smooth\"", msg.from);
        }
        const double minAgl = numParam(p, "min_agl_m", minAglDefault_, false, 0.0, kMinAglMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        const bool holdLast = p.at("hold_last").boolOr(false);

        track_ = std::make_unique<KeyframeTrack>();
        if (!track_->build(frames, easing)) {
            track_.reset();
            return sendErr(id, "INTERNAL", "track build failed", msg.from);
        }
        orbit_.reset();
        motionT_ = 0.0;
        trackMinAgl_ = minAgl;
        trackHoldLast_ = holdLast;
        cam_.takeControl();
        json::Value data = json::Value::makeObject();
        data.set("frames", json::Value::makeInt(static_cast<long long>(frames.size())));
        data.set("duration_sec", json::Value::makeNumber(frames.back().t));
        sendOk(id, std::move(data), msg.from);
        return;
    }
    if (type == "env.set_time") {
        const double t = numParam(p, "time_sec", 0, true, 0.0, kTimeOfDayMax, verr);
        if (verr.fail) return sendErr(id, verr.code, verr.msg, msg.from);
        refs_.setLocalTimeSec(t);
        sendOk(id, json::Value::makeObject(), msg.from);
        return;
    }
    if (type == "replay.set_anchor") {
        refs_.refresh();
        anchor_.pos = refs_.aircraftLocalPos();
        anchor_.yawDeg = refs_.headingDeg();
        anchor_.pitchDeg = refs_.pitchDeg();
        anchor_.rollDeg = refs_.rollDeg();
        anchor_.simTime = refs_.localTimeSec();
        anchor_.valid = true;
        json::Value data = json::Value::makeObject();
        data.set("lat", json::Value::makeNumber(refs_.latDeg()));
        data.set("lon", json::Value::makeNumber(refs_.lonDeg()));
        data.set("sim_time_sec", json::Value::makeNumber(anchor_.simTime));
        sendOk(id, std::move(data), msg.from);
        return;
    }
    if (type == "replay.get_anchor") {
        if (!anchor_.valid) {
            return sendErr(id, "NOT_READY", "no anchor set", msg.from);
        }
        double lat = 0, lon = 0, alt = 0;
        XPLMLocalToWorld(anchor_.pos.x, anchor_.pos.y, anchor_.pos.z, &lat, &lon, &alt);
        json::Value data = json::Value::makeObject();
        data.set("lat", json::Value::makeNumber(lat));
        data.set("lon", json::Value::makeNumber(lon));
        data.set("sim_time_sec", json::Value::makeNumber(anchor_.simTime));
        sendOk(id, std::move(data), msg.from);
        return;
    }
    if (type == "shot.mark") {
        const json::Value& nameV = p.at("name");
        if (!nameV.isString() || nameV.string.empty() || nameV.string.size() > kMarkNameMax) {
            return sendErr(id, "INVALID_PARAMS", "name must be a 1..120 char string", msg.from);
        }
        refs_.refresh();
        logf("XPMCP mark %s @ sim_time=%.1f", nameV.string.c_str(), refs_.localTimeSec());
        sendOk(id, json::Value::makeObject(), msg.from);
        return;
    }

    sendErr(id, "UNKNOWN_METHOD", "unknown method: " + type, msg.from);
}

} // namespace xpmcp
