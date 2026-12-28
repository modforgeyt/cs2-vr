// Tests for MirvVrPose.h: how a controller lies in the hand, and which way the gun in it points.
#include "check.h"
#include "../src/AfxHookSource2/MirvVrPose.h"

using namespace AfxVrPose;

static void About(float x, float y, float z, float degrees, float q[4]) {
    const float a = 0.5f * degrees * kDegree, s = sinf(a);
    q[0] = x * s; q[1] = y * s; q[2] = z * s; q[3] = cosf(a);
}
static void Mul(const float p[4], const float q[4], float o[4]) {
    o[0] = p[3] * q[0] + p[0] * q[3] + p[1] * q[2] - p[2] * q[1];
    o[1] = p[3] * q[1] - p[0] * q[2] + p[1] * q[3] + p[2] * q[0];
    o[2] = p[3] * q[2] + p[0] * q[1] - p[1] * q[0] + p[2] * q[3];
    o[3] = p[3] * q[3] - p[0] * q[0] - p[1] * q[1] - p[2] * q[2];
}
static float Apart(const V3 & a, const V3 & b) { return acosf(MirvVrFigure::Clamp(MirvVrFigure::Dot(a, b), -1.0f, 1.0f)) / kDegree; }

static void TestAngles() {
    check::Case("the angle between the handle and the aim is measured, however the hand is turned");
    for (int turned = 0; turned < 5; turned++) {
        float base[4], tilt[4], aim[4];
        About(0.0f, 1.0f, 0.0f, 70.0f * (float)turned, base);
        About(1.0f, 0.0f, 0.0f, -45.0f, tilt);
        Mul(base, tilt, aim);
        CHECK(fabsf(AimFromHandle(base, aim) - 45.0f) < 0.1f);
    }
    check::Case("a gun stands 76 degrees off the handle, whatever the controller's aim does");
    for (float apart = 40.0f; apart <= 90.0f; apart += 5.0f) {
        float grip[4] = { 0, 0, 0, 1 }, aim[4], down[4], gun[4];
        About(1, 0, 0, -apart, aim);                  // ahead of a handle that lies along -z is down
        Handle h;
        for (int i = 0; i < 25; i++) h.See(grip, aim);
        CHECK(h.known && !h.rebuilt && fabsf(h.apart - apart) < 0.1f);
        About(1, 0, 0, -h.Down(), down);
        Mul(aim, down, gun);
        CHECK(fabsf(Apart(FromQuat(gun).z * -1.0f, Vec(0, 0, -1)) - kGunFromHandle) < 0.2f);
    }
}

static void TestHandle() {
    check::Case("it is kept once it is known, and starts anew with another controller");
    float grip[4] = { 0, 0, 0, 1 }, aim[4], other[4];
    About(1, 0, 0, -45.0f, aim);
    About(1, 0, 0, -60.0f, other);
    Handle h;
    CHECK(fabsf(h.Down() - 31.0f) < 0.01f);           // a Quest's, until it is known
    for (int i = 0; i < 10; i++) h.See(grip, aim);
    CHECK(!h.known);
    for (int i = 0; i < 19; i++) h.See(grip, other);
    CHECK(!h.known);
    h.See(grip, other); h.See(grip, other);
    CHECK(h.known && fabsf(h.apart - 60.0f) < 0.1f);
    for (int i = 0; i < 30; i++) h.See(grip, aim);
    CHECK(fabsf(h.apart - 60.0f) < 0.1f);
    h.Forget();
    CHECK(!h.known);

    check::Case("a runtime that gives the aim for the grip gets a hand made from the aim");
    Handle same;
    for (int i = 0; i < 25; i++) same.See(aim, aim);
    CHECK(same.known && same.rebuilt && fabsf(same.Down() - 31.0f) < 0.01f);
    const float where[3] = { 1.0f, 1.2f, -0.4f }, level[4] = { 0, 0, 0, 1 };
    float at[2][3], made[2][4];
    for (int r = 0; r < 2; r++) {
        HandleOfAim(1 == r, where, level, at[r], made[r]);
        float size = 0;
        for (int k = 0; k < 4; k++) size += made[r][k] * made[r][k];
        CHECK(fabsf(size - 1.0f) < 1e-4f);
        const float apart = AimFromHandle(made[r], level);
        CHECK(apart > 43.0f && apart < 47.0f);
        CHECK(fabsf(at[r][0] - where[0]) < 0.10f && fabsf(at[r][1] - where[1]) < 0.10f && fabsf(at[r][2] - where[2]) < 0.10f);
        // The thumb is up and ahead of the hand, not under it.
        const V3 thumb = FromQuat(made[r]).z * -1.0f;
        CHECK(thumb.y > 0.5f && thumb.z < -0.5f);
    }
    CHECK(fabsf((at[0][0] - where[0]) + (at[1][0] - where[0])) < 1e-5f);     // one the mirror of the other

    check::Case("nonsense from a runtime turns no gun over");
    CHECK(Handle::Below(0.0f) <= 50.0f && Handle::Below(180.0f) >= -20.0f);
    const float bad[4] = { 0, 0, 0, NAN };
    Handle n;
    for (int i = 0; i < 25; i++) n.See(bad, aim);
    CHECK(!n.known && fabsf(n.Down() - 31.0f) < 0.01f);
}

static void RunTests() { TestAngles(); TestHandle(); }
CHECK_MAIN()
