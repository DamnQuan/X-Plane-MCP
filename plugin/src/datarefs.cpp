#include "datarefs.h"

#include <cmath>

#include "XPLMDataAccess.h"
#include "XPLMGraphics.h"
#include "log.h"

namespace xpmcp {

void DataRefs::init() {
    x_ = XPLMFindDataRef("sim/flightmodel/position/local_x");
    y_ = XPLMFindDataRef("sim/flightmodel/position/local_y");
    z_ = XPLMFindDataRef("sim/flightmodel/position/local_z");
    theta_ = XPLMFindDataRef("sim/flightmodel/position/theta");
    phi_ = XPLMFindDataRef("sim/flightmodel/position/phi");
    psi_ = XPLMFindDataRef("sim/flightmodel/position/psi");
    yagl_ = XPLMFindDataRef("sim/flightmodel/position/y_agl");
    elev_ = XPLMFindDataRef("sim/flightmodel/position/elevation");
    ltime_ = XPLMFindDataRef("sim/time/local_time_sec");
    zulutime_ = XPLMFindDataRef("sim/time/zulu_time_sec");
    usesystime_ = XPLMFindDataRef("sim/time/use_system_time");
    ok_ = x_ && y_ && z_ && theta_ && phi_ && psi_ && yagl_ && elev_ && ltime_;
    if (!ok_) logf("ERROR: required aircraft datarefs not found");
}

void DataRefs::refresh() {
    if (!ok_) return;
    pos_ = {XPLMGetDatad(x_), XPLMGetDatad(y_), XPLMGetDatad(z_)};
    pitchDeg_ = XPLMGetDataf(theta_);
    rollDeg_ = XPLMGetDataf(phi_);
    headingDeg_ = XPLMGetDataf(psi_);
    aglM_ = XPLMGetDataf(yagl_);
    elevationFt_ = XPLMGetDataf(elev_) * 3.28083989501312;
    zuluSec_ = zulutime_ ? XPLMGetDataf(zulutime_) : 0.0;

    double lat = 0, lon = 0, alt = 0;
    XPLMLocalToWorld(pos_.x, pos_.y, pos_.z, &lat, &lon, &alt);
    latDeg_ = lat;
    lonDeg_ = lon;
}

double DataRefs::localTimeSec() const {
    return ok_ ? XPLMGetDataf(ltime_) : 0.0;
}

void DataRefs::setLocalTimeSec(double v) {
    // XP12: with sim/time/use_system_time enabled the sim continuously
    // overwrites the clock from the host clock, stomping any write. Disable
    // the sync first. local_time_sec is read-only derived; write zulu using
    // the live local-zulu offset (timezone + DST policy, not solar time).
    if (usesystime_ && XPLMCanWriteDataRef(usesystime_)) {
        XPLMSetDatai(usesystime_, 0);
    }
    refresh();
    double offset = localTimeSec() - zuluSec_;
    offset = std::fmod(offset + 129600.0, 86400.0) - 43200.0; // wrap to (-12h, +12h]
    double zulu = std::fmod(v - offset, 86400.0);
    if (zulu < 0.0) zulu += 86400.0;
    if (zulutime_ && XPLMCanWriteDataRef(zulutime_)) {
        XPLMSetDataf(zulutime_, static_cast<float>(zulu));
    } else if (ok_) {
        // Legacy fallback (pre-XP12 behaviour).
        XPLMSetDataf(ltime_, static_cast<float>(v));
    }
}

} // namespace xpmcp
