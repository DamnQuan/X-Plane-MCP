// Unit tests for interpolation math (SDK-independent).
#include <cassert>
#include <cmath>
#include <cstdio>

#include "interpolator.h"

using namespace xpmcp;

static int g_failures = 0;

#define CHECK(cond)                                                                     \
    do {                                                                                \
        if (!(cond)) {                                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);                  \
            ++g_failures;                                                               \
        }                                                                               \
    } while (0)

static bool near(double a, double b, double eps = 1e-9) {
    return std::fabs(a - b) < eps;
}

static void testCatmullRomEndpoints() {
    // With clamped endpoints (p0 == p1, p3 == p2), segment passes through ends.
    const double v = catmullRom(1.0, 1.0, 3.0, 3.0, 0.0);
    CHECK(near(v, 1.0));
    const double v2 = catmullRom(1.0, 1.0, 3.0, 3.0, 1.0);
    CHECK(near(v2, 3.0));
    const double v3 = catmullRom(1.0, 1.0, 3.0, 3.0, 0.5);
    CHECK(near(v3, 2.0));
}

static void testKeyframeTrack() {
    std::vector<Keyframe> frames = {
        {0.0, {0, 0, 0}, {0, 0, 0}},
        {2.0, {100, 10, 0}, {90, -10, 0}},
        {4.0, {200, 20, 0}, {180, -20, 0}},
    };
    KeyframeTrack tr;
    CHECK(tr.build(frames, "smooth"));
    CHECK(near(tr.duration(), 4.0));

    Vec3 p; Angles a; double z = 1.0;
    CHECK(tr.sample(0.0, p, a, z));
    CHECK(near(p.x, 0.0));

    // t=2 lands exactly on the middle keyframe; interior points stay between
    // the endpoints (Catmull-Rom with clamped end tangents is not linear).
    CHECK(tr.sample(2.0, p, a, z));
    CHECK(near(p.x, 100.0));
    CHECK(tr.sample(1.0, p, a, z));
    CHECK(p.x > 0.0 && p.x < 100.0);

    CHECK(tr.sample(4.0, p, a, z));
    CHECK(near(p.x, 200.0));
    CHECK(near(a.yaw, 180.0));

    CHECK(!tr.sample(5.0, p, a, z));  // past end
    CHECK(!tr.sample(-0.5, p, a, z)); // before start
}

static void testKeyframeYawUnwrap() {
    // 350 -> 10 should interpolate the short way (through 0), i.e. not sweep
    // backwards through 180.
    std::vector<Keyframe> frames = {
        {0.0, {0, 0, 0}, {350, 0, 0}},
        {1.0, {0, 0, 0}, {10, 0, 0}},
    };
    KeyframeTrack tr;
    CHECK(tr.build(frames, "linear"));
    Vec3 p; Angles a; double z = 1.0;
    CHECK(tr.sample(0.5, p, a, z));
    CHECK(near(std::fmod(a.yaw, 360.0), 0.0, 45.0));
}

static void testOrbitAtZero() {
    OrbitMotion o;
    o.duration = 10;
    o.radius = 100.0;
    o.azimuthStartDeg = 0.0;
    o.azimuthRateDegS = 0.0;
    o.elevationDeg = 0.0;
    Vec3 center{500.0, 100.0, 500.0};
    Vec3 p; Angles a; double z = 1.0;
    o.sample(0.0, center, p, a);
    // Azimuth 0 = due north = -z direction, same altitude.
    CHECK(near(p.x, center.x));
    CHECK(near(p.z, center.z - 100.0));
    CHECK(near(p.y, center.y));
    // Camera looks back at the center: facing south (yaw 180).
    CHECK(near(a.yaw, 180.0));
    CHECK(near(a.pitch, 0.0));
}

static void testOrbitElevation() {
    OrbitMotion o;
    o.duration = 10;
    o.radius = 100.0;
    o.elevationDeg = 90.0; // straight above
    Vec3 center{0.0, 100.0, 0.0};
    Vec3 p; Angles a; double z = 1.0;
    o.sample(0.0, center, p, a);
    CHECK(near(p.y, center.y + 100.0, 1e-6));
    CHECK(near(a.pitch, -90.0, 1e-6));
}

static void testZoomInterpolation() {
    std::vector<Keyframe> zoomFrames = {
        {0.0, {0, 0, 0}, {0, 0, 0}, 1.0},
        {1.0, {0, 0, 0}, {0, 0, 0}, 0.25},
    };
    KeyframeTrack ztr;
    CHECK(ztr.build(zoomFrames, "linear"));
    Vec3 p; Angles a; double z = -1;
    CHECK(ztr.sample(0.0, p, a, z) && near(z, 1.0));
    CHECK(ztr.sample(0.5, p, a, z) && near(z, 0.625));
    CHECK(ztr.sample(1.0, p, a, z) && near(z, 0.25));
    // Missing zoom defaults to 1.0 throughout.
    std::vector<Keyframe> noZoom = {
        {0.0, {0, 0, 0}, {0, 0, 0}},
        {1.0, {0, 0, 0}, {0, 0, 0}},
    };
    KeyframeTrack ztr2;
    CHECK(ztr2.build(noZoom, "linear"));
    CHECK(ztr2.sample(0.5, p, a, z) && near(z, 1.0));
}

static void testEasing() {
    // Two frames -> clamped Catmull-Rom curve: f(u) = 50u + 150u^2 - 100u^3.
    std::vector<Keyframe> frames = {
        {0.0, {0, 0, 0}, {0, 0, 0}},
        {1.0, {100, 0, 0}, {0, 0, 0}},
    };
    KeyframeTrack lin, sm;
    CHECK(lin.build(frames, "linear"));
    CHECK(sm.build(frames, "smooth"));
    Vec3 p; Angles a; double z = 1.0;
    lin.sample(0.25, p, a, z);
    CHECK(near(p.x, 20.3125));
    sm.sample(0.25, p, a, z); // smoothstep(0.25) = 0.15625
    CHECK(near(p.x, 11.0931396484375));
    lin.sample(0.5, p, a, z);
    CHECK(near(p.x, 50.0));
}

int main() {
    testCatmullRomEndpoints();
    testKeyframeTrack();
    testKeyframeYawUnwrap();
    testOrbitAtZero();
    testOrbitElevation();
    testZoomInterpolation();
    testEasing();
    if (g_failures == 0) {
        std::printf("test_vecmath: all passed\n");
        return 0;
    }
    std::printf("test_vecmath: %d failures\n", g_failures);
    return 1;
}
