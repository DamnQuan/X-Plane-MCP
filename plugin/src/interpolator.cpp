#include "interpolator.h"

namespace xpmcp {

bool KeyframeTrack::build(const std::vector<Keyframe>& frames, const std::string& easing) {
    if (frames.size() < 2) return false;
    smooth_ = (easing == "smooth");

    times_.clear(); pos_.clear(); yaw_.clear(); pitch_.clear(); roll_.clear(); zoom_.clear();
    for (const Keyframe& f : frames) {
        times_.push_back(f.t);
        pos_.push_back(f.pos);
        const double prevYaw = yaw_.empty() ? f.ang.yaw : yaw_.back();
        yaw_.push_back(unwrapDeg(f.ang.yaw, prevYaw));
        pitch_.push_back(f.ang.pitch);
        roll_.push_back(f.ang.roll);
        zoom_.push_back(f.zoom);
    }
    return true;
}

bool KeyframeTrack::sample(double t, Vec3& outPos, Angles& outAng, double& outZoom) const {
    const size_t n = times_.size();
    if (n < 2 || t > times_.back() || t < times_.front()) return false;

    size_t i = 0;
    while (i + 2 < n && t > times_[i + 1]) ++i;
    const double dt = times_[i + 1] - times_[i];
    const double u = dt > 0.0 ? clampd((t - times_[i]) / dt, 0.0, 1.0) : 0.0;
    const double ue = smooth_ ? smoothstep(u) : u;

    const Vec3& p0 = pos_[i > 0 ? i - 1 : 0];
    const Vec3& p1 = pos_[i];
    const Vec3& p2 = pos_[i + 1];
    const Vec3& p3 = pos_[i + 2 < n ? i + 2 : n - 1];
    outPos = catmullRom(p0, p1, p2, p3, ue);

    const size_t a = i > 0 ? i - 1 : 0;
    const size_t b = i + 2 < n ? i + 2 : n - 1;
    outAng.yaw = catmullRom(yaw_[a], yaw_[i], yaw_[i + 1], yaw_[b], ue);
    outAng.pitch = catmullRom(pitch_[a], pitch_[i], pitch_[i + 1], pitch_[b], ue);
    outAng.roll = catmullRom(roll_[a], roll_[i], roll_[i + 1], roll_[b], ue);
    outZoom = catmullRom(zoom_[a], zoom_[i], zoom_[i + 1], zoom_[b], ue);
    return true;
}

void OrbitMotion::sample(double t, const Vec3& centerPos, Vec3& outPos, Angles& outAng) const {
    const double az = (azimuthStartDeg + azimuthRateDegS * t) * kDeg2Rad;
    const double el = elevationDeg * kDeg2Rad;
    // Azimuth is clockwise from north: +x east, +z south.
    const Vec3 dir(std::sin(az) * std::cos(el), std::sin(el), -std::cos(az) * std::cos(el));
    outPos = centerPos + dir * radius + Vec3(0.0, heightOffset, 0.0);
    outAng.yaw = yawDegBetween(outPos, centerPos);
    outAng.pitch = pitchDegBetween(outPos, centerPos);
    outAng.roll = 0.0;
}

} // namespace xpmcp
