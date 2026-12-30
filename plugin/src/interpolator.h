#pragma once
// Camera motion tracks. Pure math; no XPLM dependency (unit-testable).
#include <string>
#include <vector>

#include "vecmath.h"

namespace xpmcp {

struct Angles {
    double yaw = 0.0, pitch = 0.0, roll = 0.0;
};

struct Keyframe {
    double t = 0.0;
    Vec3 pos;
    Angles ang;
    double zoom = 1.0; // camera magnification, 1.0 = normal field of view
};

// Keyframe position track: Catmull-Rom through the waypoints, per-channel
// angle interpolation with 180-deg unwrapping. Segments may be eased.
class KeyframeTrack {
public:
    // frames must be sorted by strictly increasing t with size >= 2.
    // easing: "linear" or "smooth" (smoothstep per segment).
    bool build(const std::vector<Keyframe>& frames, const std::string& easing);

    double duration() const { return times_.back(); }

    // Returns false when t exceeds duration (track finished).
    bool sample(double t, Vec3& outPos, Angles& outAng, double& outZoom) const;

private:
    std::vector<double> times_;
    std::vector<Vec3> pos_;
    // Angle channels stored unwrapped per channel so plain spline works.
    std::vector<double> yaw_, pitch_, roll_, zoom_;
    bool smooth_ = false;
};

// Orbit around a center point. sample() computes the camera pose for time t.
struct OrbitMotion {
    enum class Center { Aircraft, Anchor };

    double duration = 0.0;
    double radius = 0.0;
    double elevationDeg = 0.0;
    double heightOffset = 0.0;
    double azimuthStartDeg = 0.0;
    double azimuthRateDegS = 0.0;
    Center center = Center::Aircraft;

    void sample(double t, const Vec3& centerPos, Vec3& outPos, Angles& outAng) const;
};

} // namespace xpmcp
