#pragma once
#include "vecmath.h"

#include "XPLMDataAccess.h"

namespace xpmcp {

// Cached aircraft DataRefs. Main thread only.
class DataRefs {
public:
    void init();
    bool ok() const { return ok_; }

    Vec3 aircraftLocalPos() const { return pos_; }
    void refresh(); // re-read cached values (once per tick)

    double pitchDeg() const { return pitchDeg_; }
    double rollDeg() const { return rollDeg_; }
    double headingDeg() const { return headingDeg_; }
    double aglM() const { return aglM_; }
    double elevationFt() const { return elevationFt_; }
    double latDeg() const { return latDeg_; }
    double lonDeg() const { return lonDeg_; }
    double localTimeSec() const;
    double zuluTimeSec() const { return zuluSec_; }

    void setLocalTimeSec(double v);

private:
    XPLMDataRef x_ = nullptr, y_ = nullptr, z_ = nullptr;
    XPLMDataRef theta_ = nullptr, phi_ = nullptr, psi_ = nullptr;
    XPLMDataRef yagl_ = nullptr, elev_ = nullptr, ltime_ = nullptr;
    XPLMDataRef zulutime_ = nullptr;
    XPLMDataRef usesystime_ = nullptr;
    bool ok_ = false;

    Vec3 pos_;
    double zuluSec_ = 0.0;
    double pitchDeg_ = 0, rollDeg_ = 0, headingDeg_ = 0;
    double aglM_ = 0, elevationFt_ = 0, latDeg_ = 0, lonDeg_ = 0;
};

} // namespace xpmcp
