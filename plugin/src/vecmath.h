#pragma once
// Coordinate conventions follow X-Plane local scenery space:
// +x east, +y up (meters MSL), +z south. Angles are degrees; yaw is measured
// clockwise from north (matching sim/flightmodel/position/psi).
#include <cmath>

namespace xpmcp {

inline constexpr double kDeg2Rad = 0.017453292519943295;
inline constexpr double kRad2Deg = 57.29577951308232;

inline double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline double lerp(double a, double b, double u) { return a + (b - a) * u; }

inline double smoothstep(double u) {
    u = clampd(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}

// Rewrites target to the angle within 180 deg of previous, so that
// interpolation never crosses the long way around the circle.
inline double unwrapDeg(double target, double prev) {
    double d = target - prev;
    d = std::fmod(d + 180.0, 360.0);
    if (d < 0.0) d += 360.0;
    return prev + (d - 180.0);
}

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
    Vec3() = default;
    Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
};

// Uniform Catmull-Rom spline segment between p1 and p2, tangents derived from
// p0 and p3. u in [0,1]. Clamp neighbors to the track ends for zero tangents.
inline double catmullRom(double p0, double p1, double p2, double p3, double u) {
    const double u2 = u * u, u3 = u2 * u;
    return 0.5 * ((2.0 * p1) + (-p0 + p2) * u +
                  (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * u2 +
                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * u3);
}

inline Vec3 catmullRom(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, double u) {
    return {catmullRom(p0.x, p1.x, p2.x, p3.x, u),
            catmullRom(p0.y, p1.y, p2.y, p3.y, u),
            catmullRom(p0.z, p1.z, p2.z, p3.z, u)};
}

// Yaw (deg, clockwise from north) of the direction from -> to.
inline double yawDegBetween(const Vec3& from, const Vec3& to) {
    const double dx = to.x - from.x, dz = to.z - from.z;
    if (dx == 0.0 && dz == 0.0) return 0.0;
    return std::atan2(dx, -dz) * kRad2Deg;
}

// Pitch (deg) of the direction from -> to. Negative = looking down.
inline double pitchDegBetween(const Vec3& from, const Vec3& to) {
    const double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    const double horiz = std::sqrt(dx * dx + dz * dz);
    return std::atan2(dy, horiz) * kRad2Deg;
}

} // namespace xpmcp
