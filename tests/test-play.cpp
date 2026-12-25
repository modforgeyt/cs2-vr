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

// A right hand, a head and a knife, moved by hand.
struct Fencer {
    KnifeSwing knife;
    double t = 5.0, rate = 120.0;
    float hand[3] = { 0.2f, 1.3f, -0.35f }, head[3] = { 0.0f, 1.65f, 0.0f };
    float handYaw = 0.0f, handPitch = 0.0f, headYaw = 0.0f, speed = SwingSpeed(2);
    float shake = 0.0f, shakeHz = 9.0f, noise = 0.0f;
    bool seen = true;
    int slashes = 0, stabs = 0;
    unsigned seed = 7;
    float Noise() { seed = seed * 1103515245u + 12345u; return noise * ((float)((seed >> 16) & 0x7fff) / 16383.5f - 1.0f); }
    void Frame() {
        t += 1.0 / rate;
        KnifeSwing::Input in;
        in.valid = seen; in.when = t; in.headYaw = headYaw; in.speed = speed;
        const float d = 3.14159265f / 180.0f, y = handYaw * d, p = handPitch * d;
        in.points[0] = -sinf(y) * cosf(p); in.points[1] = sinf(p); in.points[2] = -cosf(y) * cosf(p);
        const float s = shake * sinf(6.2831853f * shakeHz * (float)t);
        for (int k = 0; k < 3; k++) { in.blade[k] = hand[k] + 0.18f * in.points[k] + Noise(); in.head[k] = head[k]; }
        in.blade[0] += s; in.blade[1] += 0.5f * s;
        const int kind = knife.Step(in);
        if (KnifeSwing::kSlash == kind) slashes++;
        if (KnifeSwing::kStab == kind) stabs++;
    }
    void Rest(double seconds) { for (double e = t + seconds; t < e; ) Frame(); }
    // From here to there the way an arm does it: slow, fast in the middle, slow.
    void Move(float x, float y, float z, float yaw, float pitch, double seconds) {
        const float h[3] = { hand[0], hand[1], hand[2] }, to[3] = { x, y, z }, y0 = handYaw, p0 = handPitch;
        for (double b = t; t < b + seconds; ) {
            float s = (float)((t + 1.0 / rate - b) / seconds); if (s > 1.0f) s = 1.0f;
            s = s * s * s * (10.0f + s * (-15.0f + 6.0f * s));
            for (int k = 0; k < 3; k++) hand[k] = h[k] + (to[k] - h[k]) * s;
            handYaw = y0 + (yaw - y0) * s; handPitch = p0 + (pitch - p0) * s;
            Frame();
        }
    }
    bool Got(int a, int b) { const bool ok = a == slashes && b == stabs; if (!ok) printf("    %i slashes, %i stabs\n", slashes, stabs); slashes = stabs = 0; return ok; }
};

static void TestKnife() {
    for (double rate : { 60.0, 80.0, 90.0, 120.0, 144.0 }) {
        check::Case("a swing is one slash and a thrust is one stab, at every rate");
        Fencer f; f.rate = rate; f.noise = 0.0008f;
        f.Rest(0.5); CHECK(f.Got(0, 0));
        f.Move(0.35f, 1.35f, -0.30f, -50, 0, 0.8); f.Rest(0.2); CHECK(f.Got(0, 0));                 // drawn back, calmly
        f.Move(-0.25f, 1.25f, -0.45f, 60, -10, 0.28); f.Rest(0.3); CHECK(f.Got(1, 0));             // right to left
        CHECK(fabsf(f.knife.yaw) < 35.0f && f.knife.pitch > 0.0f && f.knife.pitch < 55.0f);        // in front, below the eyes
        f.Move(0.35f, 1.30f, -0.35f, -50, 0, 0.28); f.Rest(0.3); CHECK(f.Got(1, 0));               // and back
        f.Move(0.15f, 1.75f, -0.25f, 0, 60, 0.7); f.Rest(0.2); CHECK(f.Got(0, 0));
        f.Move(0.10f, 1.10f, -0.50f, 0, -50, 0.28); f.Rest(0.3); CHECK(f.Got(1, 0));               // from above
        f.Move(0.20f, 1.35f, -0.20f, 0, 0, 0.8); f.Rest(0.2); CHECK(f.Got(0, 0));
        f.Move(0.12f, 1.42f, -0.72f, 0, 5, 0.26); CHECK(f.Got(0, 1));                              // a thrust
        CHECK(fabsf(f.knife.yaw) < 12.0f && fabsf(f.knife.pitch) < 20.0f);
        f.Move(0.20f, 1.35f, -0.20f, 0, 0, 0.26); f.Rest(0.3); CHECK(f.Got(0, 0));                 // pulled out again
        // To and fro without a pause: one for each way.
        f.Move(0.35f, 1.35f, -0.35f, -50, 0, 0.8); f.Rest(0.2); f.Got(0, 0);
        for (int i = 0; i < 3; i++) { f.Move(-0.25f, 1.25f, -0.45f, 60, 0, 0.3); f.Move(0.35f, 1.35f, -0.35f, -50, 0, 0.3); }
        f.Rest(0.3); CHECK(f.Got(6, 0));
    }

    check::Case("everything that is not a swing is not an attack");
    {
        Fencer f; f.noise = 0.001f; f.Rest(0.5);
        f.Move(-0.25f, 1.25f, -0.45f, 60, 0, 1.0); f.Move(0.35f, 1.35f, -0.35f, -50, 0, 1.0); CHECK(f.Got(0, 0));   // slowly
        f.shake = 0.03f; f.Rest(3.0); CHECK(f.Got(0, 0));                                          // shaking
        f.shake = 0.0f; f.Rest(0.3); f.Got(0, 0);
        // Walking about the room, bobbing, at a run.
        for (int i = 0; i < 400; i++) { const float dx = 2.5f / 120.0f, dy = 0.01f * sinf(0.2f * i); f.head[2] -= dx; f.hand[2] -= dx; f.head[1] += dy; f.hand[1] += dy; f.Frame(); }
        CHECK(f.Got(0, 0));
        // Only the head turns, hard; then all of the body does, with the hand out in front.
        for (int i = 0; i < 240; i++) { f.headYaw = 80.0f * sinf(0.08f * i); f.Frame(); }
        f.headYaw = 0.0f; f.Rest(0.3); CHECK(f.Got(0, 0));
        f.head[0] = f.head[2] = 0.0f; f.Rest(0.3); f.hand[0] = 0.0f; f.hand[2] = -0.5f; f.handYaw = 0.0f; f.Rest(0.5); f.Got(0, 0);
        for (int i = 0; i < 90; i++) { const float a = i * 4.0f, r = a * 3.14159265f / 180.0f; f.headYaw = f.handYaw = a; f.hand[0] = -0.5f * sinf(r); f.hand[2] = -0.5f * cosf(r); f.Frame(); }
        CHECK(f.Got(0, 0));                                                                        // 480 degrees a second
    }
    {
        // Down to the hip for another weapon. A faster grab is told apart by what hangs there,
        // which the stand-in's run tries.
        Fencer f; f.Rest(0.5);
        f.Move(0.25f, 1.0f, -0.05f, 0, -80, 0.5); f.Rest(0.3); CHECK(f.Got(0, 0));
    }

    check::Case("lost tracking swings nothing");
    {
        Fencer f; f.Rest(0.5);
        for (int i = 0; i < 20; i++) {                    // it jumps somewhere else and stays, or comes back
            const float x = f.hand[0]; f.hand[0] += 0.05f + 0.06f * (float)i; f.Frame(); f.Rest(0.2); f.hand[0] = x; f.Frame(); f.Rest(0.2);
        }
        CHECK(f.Got(0, 0));
        f.seen = false; f.Rest(0.5); f.hand[0] -= 0.6f; f.seen = true; f.Rest(0.3); CHECK(f.Got(0, 0));
        // Half of a swing unseen: the rest of it is no new one.
        f.Move(0.35f, 1.35f, -0.30f, -50, 0, 0.8); f.Rest(0.2); f.Got(0, 0);
        f.seen = false; f.Move(0.05f, 1.3f, -0.4f, 0, 0, 0.12); f.seen = true;
        f.hand[0] = 0.0f; for (int i = 0; i < 8; i++) { f.hand[0] -= 0.03f; f.Frame(); }
        f.Rest(0.3); CHECK(f.Got(0, 0));
        f.Move(0.35f, 1.35f, -0.30f, -50, 0, 0.8); f.Rest(0.2); f.Move(-0.25f, 1.25f, -0.45f, 60, 0, 0.28); f.Rest(0.2); CHECK(f.Got(1, 0));   // and it works again
        // Numbers that are none.
        f.hand[1] = sqrtf(-1.0f); f.Rest(0.1); f.hand[1] = 1e30f; f.Rest(0.1); f.hand[1] = 1.3f; f.Rest(0.3); CHECK(f.Got(0, 0));
    }

    check::Case("the setting: hard swings only, or light ones too");
    {
        const double seconds[] = { 0.30, 0.50, 0.60 };    // a hard swing, an ordinary one, a light one
        for (int setting = 1; setting <= 3; setting++) {
            int counted = 0;
            for (double s : seconds) {
                Fencer f; f.speed = SwingSpeed(setting); f.hand[0] = 0.35f; f.handYaw = -40; f.Rest(0.5);
                f.Move(-0.25f, 1.25f, -0.45f, 50, 0, s); f.Rest(0.3); counted += f.slashes; CHECK(f.slashes <= 1 && 0 == f.stabs);
            }
            CHECK(setting == counted);
        }
    }

    check::Case("a swing that comes a little early waits for the knife");
    KnifePace pace;
    CHECK(0.0 == pace.Wait(3.0)); pace.Attacked(3.0, false); CHECK(pace.Wait(3.3) > 0.0 && 0.0 == pace.Wait(3.6));
    pace.Attacked(4.0, true); CHECK(pace.Wait(4.9) > 0.0 && 0.0 == pace.Wait(5.2));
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
    TestKnife();
    TestNoCamera();
    TestSteady(); TestSweep(); TestRecoil(); TestDrift(); TestWrongWorth();
    TestHead(); TestGun(); TestThrow(); TestButtons();
}
CHECK_MAIN()
