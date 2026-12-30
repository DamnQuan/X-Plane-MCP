#pragma once
// Camera takeover (XPLMCamera) + terrain probe for AGL clamping.
// Main thread only; called from the dispatcher tick / flight loop.
#include "vecmath.h"

#include "XPLMCamera.h"
#include "XPLMScenery.h"

namespace xpmcp {

struct Angles; // defined in interpolator.h

class CameraController {
public:
    // Creates the terrain probe. Returns false when probes are unavailable
    // (pre-XPLM300 runtime); AGL clamping is then skipped.
    bool init();
    void shutdown();

    bool takeControl();     // idempotent
    void releaseControl();  // idempotent
    bool controlling() const { return controlling_; }

    // Pose to apply on the next camera callback invocation.
    void applyPose(const Vec3& pos, const Angles& ang, double zoom = 1.0);
    // Clamps the pending pose Y above terrain by minAgl meters. Probes are
    // throttled to 5 m of movement or 0.5 s.
    void applyAglClamp(double minAgl);

private:
    static int cameraCallback(XPLMCameraPosition_t* outPos, int isStart, void* ref);

    bool controlling_ = false;
    XPLMProbeRef probe_ = nullptr;

    Vec3 wantPos_;
    double wantYaw_ = 0, wantPitch_ = 0, wantRoll_ = 0, wantZoom_ = 1.0;

    double lastProbeX_ = 0, lastProbeZ_ = 0, lastProbeTime_ = -1e9;
    double terrainY_ = 0;
    bool haveTerrain_ = false;
};

} // namespace xpmcp
