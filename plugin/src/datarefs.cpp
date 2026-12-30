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

    double lat = 0, lon = 0, alt = 0;
    XPLMLocalToWorld(pos_.x, pos_.y, pos_.z, &lat, &lon, &alt);
    latDeg_ = lat;
    lonDeg_ = lon;
}

double DataRefs::localTimeSec() const {
    return ok_ ? XPLMGetDataf(ltime_) : 0.0;
}

void DataRefs::setLocalTimeSec(double v) {
    if (ok_) XPLMSetDataf(ltime_, static_cast<float>(v));
}

} // namespace xpmcp
