#include "camera_ctl.h"

#include <chrono>
#include <cmath>

#include "XPLMCamera.h"
#include "XPLMScenery.h"
#include "interpolator.h"
#include "log.h"

namespace xpmcp {

int CameraController::cameraCallback(XPLMCameraPosition_t* outPos, int isStart, void* ref) {
    (void)isStart;
    auto* self = static_cast<CameraController*>(ref);
    outPos->x = self->wantPos_.x;
    outPos->y = self->wantPos_.y;
    outPos->z = self->wantPos_.z;
    outPos->pitch = static_cast<float>(self->wantPitch_);
    outPos->heading = static_cast<float>(self->wantYaw_);
    outPos->roll = static_cast<float>(self->wantRoll_);
    outPos->zoom = static_cast<float>(self->wantZoom_);
    return 1; // keep control
}

bool CameraController::init() {
    probe_ = XPLMCreateProbe(xplm_ProbeY);
    return probe_ != nullptr;
}

void CameraController::shutdown() {
    releaseControl();
    if (probe_) {
        XPLMDestroyProbe(probe_);
        probe_ = nullptr;
    }
}

bool CameraController::takeControl() {
    if (controlling_) return true;
    XPLMControlCamera(xplm_ControlCameraForever, &CameraController::cameraCallback, this);
    controlling_ = true;
    return true;
}

void CameraController::releaseControl() {
    if (!controlling_) return;
    XPLMDontControlCamera();
    controlling_ = false;
}

void CameraController::applyPose(const Vec3& pos, const Angles& ang, double zoom) {
    wantPos_ = pos;
    wantYaw_ = ang.yaw;
    wantPitch_ = ang.pitch;
    wantRoll_ = ang.roll;
    wantZoom_ = zoom;
}

void CameraController::applyAglClamp(double minAgl) {
    if (!probe_ || minAgl <= 0.0) return;

    const double now = std::chrono::duration<double>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    const double dx = wantPos_.x - lastProbeX_;
    const double dz = wantPos_.z - lastProbeZ_;
    if (haveTerrain_ && dx * dx + dz * dz < 25.0 && now - lastProbeTime_ < 0.5) {
        if (wantPos_.y < terrainY_ + minAgl) wantPos_.y = terrainY_ + minAgl;
        return;
    }

    XPLMProbeInfo_t info {};
    info.structSize = sizeof(info);
    const XPLMProbeResult result = XPLMProbeTerrainXYZ(
        probe_, static_cast<float>(wantPos_.x), static_cast<float>(wantPos_.y + 5000.0),
        static_cast<float>(wantPos_.z), &info);
    if (result == xplm_ProbeHitTerrain) {
        terrainY_ = info.locationY;
        haveTerrain_ = true;
    }
    lastProbeX_ = wantPos_.x;
    lastProbeZ_ = wantPos_.z;
    lastProbeTime_ = now;
    if (haveTerrain_ && wantPos_.y < terrainY_ + minAgl) {
        wantPos_.y = terrainY_ + minAgl;
    }
}

} // namespace xpmcp
