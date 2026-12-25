// Tests for MirvVrPlay.h, most of them against a pretend game: a camera that answers some
// frames late, a gun that kicks, and a hand that shakes.
#include <string.h>
#include <vector>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrPlay.h"

using namespace AfxVrPlay;

struct Noise {
    unsigned s = 12345;
    float Next() { s = s * 1103515245u + 12345u; return (float)((s >> 16) & 0x7fff) / 16383.5f - 1.0f; }
};

// The game: counts go in, and come out as a camera `lag` frames later, with the kick on top.
struct Game {
    double raw = 0.0;            // the aim the bullets use
    float gain = -0.0275f;
    int lag = 2;
    float kick = 0.0f;
    std::vector<double> shown;
    float Camera() const {
        int i = (int)shown.size() - 1 - lag;
        return (float)((i >= 0 ? shown[(size_t)i] : 0.0) + kick);
    }
    void Counts(int n) { raw += n * (double)gain; shown.push_back(raw); }
};

static void TestSteady() {
    check::Case("a still hand gives a still aim, whatever the delay");
    for (int lag = 0; lag <= 5; lag++) {
        Game g; g.lag = lag;
        SteadyAim a; HandFilter f; Noise n;
        double worst = 0.0, travelled = 0.0, before = 0.0;
        for (int i = 0; i < 800; i++) {
            // 8 Hz tremor of a quarter of a degree and tracking noise on top of it
            float hand = 20.0f + 0.25f * sinf((float)i * 6.2832f * 8.0f / 80.0f) + 0.05f * n.Next();
            g.Counts(a.Step(f.Step(hand, 1.0f / 80.0f), g.Camera(), g.gain, true));
            if (i > 200) {
                worst = fmax(worst, fabs(g.raw - 20.0));
                travelled += fabs(g.raw - before);
            }
            before = g.raw;
        }
        CHECK(worst < 0.3);                       // no bigger than the tremor itself
        CHECK(travelled / 600.0 < 0.09);          // and calmer: the raw hand moves 0.1 a frame
    }
}

static void TestSweep() {
    check::Case("a fast sweep is followed at once and does not overshoot");
    for (int lag = 1; lag <= 4; lag++) {
        Game g; g.lag = lag;
        SteadyAim a; HandFilter f;
        double behind = 0.0, over = 0.0;
        for (int i = 0; i < 400; i++) {
            float hand = i < 100 ? 0.0f : (i < 130 ? (float)(i - 100) * 3.0f : 90.0f);   // 240 degrees a second
            g.Counts(a.Step(f.Step(hand, 1.0f / 80.0f), g.Camera(), g.gain, true));
            behind = fmax(behind, fabs((double)hand - g.raw));
            if (i > 130) over = fmax(over, g.raw - 90.0);
        }
        CHECK(behind < 3.5);                      // about a frame of the hand's own speed
        CHECK(over < 0.15);
        CHECK_NEAR(g.raw, 90.0, 0.05);
        CHECK(a.lag >= lag - 2 && a.lag <= lag + 1);
    }
}

static void TestRecoil() {
    check::Case("recoil is shown and never pulled against");
    Game g; g.lag = 2;
    SteadyAim a;
    double most = 0.0; float seen = 0.0f;
    int sinceShot = 1000;
    for (int i = 0; i < 700; i++) {
        bool firing = i >= 200 && i < 400;
        if (firing) { g.kick += 0.06f; sinceShot = 0; } else { g.kick *= 0.9f; sinceShot++; }
        g.Counts(a.Step(10.0f, g.Camera(), g.gain, sinceShot > 60));
        if (i > 100) most = fmax(most, fabs(g.raw - 10.0));
        seen = fmaxf(seen, a.kick);
    }
    CHECK(most < 0.05);        // a twelve degree climb moved the aim under it not at all
    CHECK(seen > 10.0f);       // and the gun shows it
    CHECK_NEAR(a.kick, 0.0, 0.1);
}

static void TestDrift() {
    check::Case("what goes wrong slowly is put right, and a respawn at once");
    Game g; SteadyAim a;
    for (int i = 0; i < 300; i++) {
        g.Counts(a.Step(30.0f, g.Camera(), g.gain, true));
        if (100 == i) { g.raw += 2.0; }          // the game lost some counts
    }
    CHECK_NEAR(g.raw, 30.0, 0.1);
    for (size_t i = 0; i < g.shown.size(); i++) g.shown[i] -= 120.0;
    g.raw -= 120.0;
    for (int i = 0; i < 120; i++) g.Counts(a.Step(30.0f, g.Camera(), g.gain, true));
    CHECK_NEAR(g.raw, 30.0, 0.1);

    // Across the back, where yaw wraps.
    Game w; SteadyAim b;
    for (int i = 0; i < 400; i++) {
        float hand = AfxVrMath::NormalizeDegrees(170.0f + (float)(i > 200 ? 200 : i) * 0.2f);
        w.Counts(b.Step(hand, AfxVrMath::NormalizeDegrees(w.Camera()), w.gain, true));
    }
    CHECK_NEAR(AfxVrMath::NormalizeDegrees((float)w.raw), -150.0, 0.1);
}

static void TestWrongWorth() {
    check::Case("a count worth something else is found out and learned");
    const float truth[] = { 0.5f, 0.8f, 1.6f };
    for (int t = 0; t < 3; t++) {
        Game g; g.gain = -0.0275f * truth[t];
        SteadyAim a;
        double late = 0.0;
        for (int i = 0; i < 3200; i++) {
            float phase = (float)(i % 200);
            float up = phase < 30 ? phase / 30.0f : (phase < 100 ? 1.0f : (phase < 130 ? (130 - phase) / 30.0f : 0.0f));
            float hand = 40.0f * up;
            g.Counts(a.Step(hand, g.Camera(), -0.0275f, true));
            if (i > 2800) late = fmax(late, fabs(g.raw - hand));
        }
        CHECK_NEAR(a.scale, truth[t], 0.06);
        CHECK(late < 2.5);
    }
    CHECK_NEAR(DegreesPerCount(0.022f, 1.25f, false, 90.0f, 1.0f), 0.0275, 1e-6);
    CHECK_NEAR(DegreesPerCount(0.022f, 1.25f, true, 40.0f, 1.0f), 0.0275 * 40.0 / 90.0, 1e-6);

    // Pitch at its stop: counts that do nothing must not run away.
    Game p; SteadyAim c; c.wraps = false; p.gain = 0.0275f;
    for (int i = 0; i < 300; i++) {
        int n = c.Step(89.0f, p.Camera(), p.gain, true);
        CHECK(n > -7000 && n < 7000);
        p.Counts(n);
        if (p.raw > 80.0) { p.raw = 80.0; p.shown.back() = 80.0; }
    }
    for (int i = 0; i < 300; i++) p.Counts(c.Step(0.0f, p.Camera(), p.gain, true));
    CHECK_NEAR(p.raw, 0.0, 0.2);
}

static void TestHead() {
    check::Case("the head faces the middle of two canted eyes");
    float l[4], r[4], m[4];
    AfxVrMath::YawThenPitchQuat(0.6f + 0.087f, 0.2f, l[0], l[1], l[2], l[3]);
    AfxVrMath::YawThenPitchQuat(0.6f - 0.087f, 0.2f, r[0], r[1], r[2], r[3]);
    for (int flip = 0; flip < 2; flip++) {
        MiddleQuat(l, r, m);
        float p, y, roll;
        AfxVrMath::QuatToSourceAngles(m[0], m[1], m[2], m[3], p, y, roll);
        CHECK_NEAR(y, 0.6 * 180.0 / 3.14159265, 0.3);
        CHECK_NEAR(p, -0.2 * 180.0 / 3.14159265, 0.3);
        for (int i = 0; i < 4; i++) r[i] = -r[i];
    }

    LazyYaw lazy;
    lazy.Step(10.0f, 0.0125f);
    for (int i = 0; i < 100; i++) lazy.Step(40.0f, 0.0125f);
    CHECK_NEAR(lazy.yaw, 10.0, 1e-4);
    for (int i = 0; i < 300; i++) lazy.Step(-170.0f, 0.0125f);
    CHECK(fabsf(AfxVrMath::NormalizeDegrees(lazy.yaw + 170.0f)) < 3.1f);
}

static void TestGun() {
    check::Case("the gun's grip lands in the hand");
    const float hand[3] = { 14.0f, -6.0f, -9.0f };      // forward, right of the eye, below it
    const float poses[4][3] = { { 0, 0, 0 }, { 30, 0, 0 }, { -20, 75, 0 }, { 10, -100, 35 } };
    for (int i = 0; i < 4; i++) {
        float right, forward, up, f[3], r[3], u[3];
        GunOffsets(hand, poses[i], right, forward, up);
        AfxVrMath::AngleVectors(poses[i], f, r, u);
        for (int k = 0; k < 3; k++) {
            float grip = (kGripForward + forward) * f[k] + (kGripRight + right) * r[k] + (kGripUp + up) * u[k];
            CHECK_NEAR(grip, hand[k], 1e-3);
        }
    }
}

static void TestThrow() {
    check::Case("a grenade goes where the hand was swung");
    ThrowTracker t;
    float v[3];
    CHECK(!t.Velocity(v));
    for (int i = 0; i < 60; i++) {
        float p[3] = { 0.0f, 1.0f + 0.01f * (float)i, -0.03f * (float)i };
        t.Feed(p, i / 80.0);
    }
    CHECK(t.Velocity(v));
    CHECK_NEAR(v[2], -2.4, 0.02);
    CHECK_NEAR(v[1], 0.8, 0.02);
    float yaw = 0, pitch = 0;
    CHECK(SwingDirection(v, yaw, pitch));
    CHECK_NEAR(yaw, 0.0, 0.1);
    CHECK_NEAR(pitch, -18.4, 0.2);
    const float slow[3] = { 0.5f, 0.0f, -0.5f }, down[3] = { 0.0f, -4.0f, 0.1f }, left[3] = { -3.0f, 0.0f, 0.0f };
    CHECK(!SwingDirection(slow, yaw, pitch) && !SwingDirection(down, yaw, pitch));
    CHECK(SwingDirection(left, yaw, pitch));
    CHECK_NEAR(yaw, 90.0, 0.1);

    // The game's own lift, undone.
    for (float want = -85.0f; want <= 85.0f; want += 5.0f) {
        float aim = AimPitchForThrow(want);
        if (aim >= 89.0f || aim <= -89.0f) continue;
        float leaves = aim - 10.0f * (90.0f - fabsf(aim)) / 90.0f;
        CHECK_NEAR(leaves, want, 0.01);
    }
    CHECK(IsGrenade("weapon_molotov") && !IsGrenade("weapon_c4") && !IsGrenade(""));
}

static void TestButtons() {
    check::Case("the Index's controls as buttons");
    SoftButton s;
    CHECK(!s.Step(0.4f, 0.5f, 0.3f) && s.Step(0.6f, 0.5f, 0.3f) && s.Step(0.4f, 0.5f, 0.3f) && !s.Step(0.2f, 0.5f, 0.3f));
    CHECK(!s.Step(NAN, 0.5f, 0.3f));
    Flick f;
    CHECK(0 == f.Step(0.5f, 0.0f) && 1 == f.Step(0.9f, 0.1f) && 0 == f.Step(1.0f, 0.0f));
    CHECK(0 == f.Step(0.1f, 0.0f) && -1 == f.Step(-0.9f, 0.0f));
    f.Step(0.0f, 0.0f);
    CHECK(0 == f.Step(0.8f, 0.9f));               // that is a turn, not a flick
    CHECK(0 == PadZone(0.1f, 0.2f) && 1 == PadZone(0.1f, 0.9f) && 2 == PadZone(0.8f, 0.1f));
    CHECK(3 == PadZone(0.0f, -0.8f) && 4 == PadZone(-0.8f, 0.3f));
    TapOrHold h;
    CHECK(0 == h.Step(true, 1.0, 0.7) && 1 == h.Step(false, 1.2, 0.7));
    CHECK(0 == h.Step(true, 2.0, 0.7) && 2 == h.Step(true, 2.8, 0.7) && 0 == h.Step(true, 3.0, 0.7) && 0 == h.Step(false, 3.1, 0.7));
}

static void TestNoCamera() {
    check::Case("a camera read from the wrong place is refused and never waited for");
    const float bad[] = { 1e30f, -1e30f, 3e38f, 1e30f * 1e30f, -1e30f * 1e30f, sqrtf(-1.0f), 5e7f };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        SteadyAim aim;
        CHECK(0 == aim.Step(10.0f, bad[i], 0.0275f, true));
        CHECK(0 == aim.Step(bad[i], 10.0f, 0.0275f, true));
        CHECK(0.0f == AfxVrMath::NormalizeDegrees(bad[i]));
        LazyYaw hud;
        hud.Step(0.0f, 0.01f);
        CHECK(fabsf(hud.Step(bad[i], 0.01f)) < 1.0f);
    }
    // And it picks up by itself once there is one.
    SteadyAim aim;
    aim.Step(10.0f, 1e30f, 0.0275f, true);
    CHECK(0 != aim.Step(10.0f, 0.0f, 0.0275f, true));
    CHECK(-170.0f == AfxVrMath::NormalizeDegrees(190.0f) && 180.0f == AfxVrMath::NormalizeDegrees(-180.0f));
}

static void RunTests() {
    TestNoCamera();
    TestSteady(); TestSweep(); TestRecoil(); TestDrift(); TestWrongWorth();
    TestHead(); TestGun(); TestThrow(); TestButtons();
}
CHECK_MAIN()
