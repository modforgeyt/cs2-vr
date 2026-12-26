// Tests for MirvVrHold.h: one hand wavers, two hands are steady, and nothing helps the aim.
#include <string.h>
#include <random>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrHold.h"

using namespace AfxVrHold;

static const float kDeg = 57.29578f;
static const int kGuns[] = { 1, 3, 4, 30, 31, 32, 36, 61, 63, 64, 17, 19, 23, 24, 26, 33, 34, 25, 27, 29, 35, 7, 8, 10, 13, 16, 39, 60, 9, 11, 38, 40, 14, 28 };

struct Trial {
    Hold hold;
    Input in;
    double t = 0;
    float most = 0, far1 = 0, jump = 0;
    int events = 0;
    explicit Trial(int item, float length = 0.6f) {
        in.kind = KindOf(item); in.weapon = (unsigned)item; in.length = length; in.leftThere = true;
        Left(-0.3f, -0.2f, -0.3f);
        Eyes(-0.5f, 0.30f, 0.0f);
    }
    void Left(float ahead, float up, float right) { in.left[0] = ahead; in.left[1] = up; in.left[2] = right; }
    void Eyes(float ahead, float up, float right) { for (int e = 0; e < 2; e++) { in.eye[e][0] = ahead; in.eye[e][1] = up; in.eye[e][2] = right + (e ? 0.032f : -0.032f); } }
    void Sights() { Eyes(-0.45f, kPistol == in.kind ? 0.075f : 0.10f, 0.032f); }
    void Front() { float a, b; FrontOf(in.kind, in.length, a, b); Left(0.5f * (a + b), kPistol == in.kind ? -0.03f : kFrontUp, 0.0f); }
    void Step() {
        const float u = hold.up, r = hold.right;
        t += 0.011; in.now = t; events |= hold.Step(in); in.grab = in.shot = false;
        const float off = sqrtf(hold.up * hold.up + hold.right * hold.right) * kDeg, moved = sqrtf((hold.up - u) * (hold.up - u) + (hold.right - r) * (hold.right - r)) * kDeg;
        if (off > most) most = off;
        if (moved > jump) jump = moved;
    }
    void For(double s) { most = jump = 0; events = 0; for (double e = t + s; t < e;) Step(); }
    void Grab() { in.grab = in.squeezed = true; events = 0; Step(); }
};

static void TestOneHand() {
    check::Case("in one hand: a pistol is fine, everything else is not, and the big ones least");
    float worst[7] = {};
    for (int item : kGuns) {
        Trial g(item);
        CHECK(kNone != g.in.kind);
        g.For(1); g.For(30);
        CHECK(!g.hold.both && g.jump < 0.6f);                                            // it drifts, it does not twitch
        if (g.most > worst[g.in.kind]) worst[g.in.kind] = g.most;
    }
    printf("  one hand, degrees off at most: pistol %.2f smg %.1f shotgun %.1f rifle %.1f sniper %.1f machine gun %.1f\n", worst[1], worst[2], worst[3], worst[4], worst[5], worst[6]);
    CHECK(worst[kPistol] < 0.4f);
    for (int k = kSmg; k <= kHeavy; k++) CHECK(worst[k] > 1.3f && worst[k] < 7.0f);
    CHECK(worst[kSniper] > worst[kRifle] && worst[kRifle] > worst[kSmg]);

    check::Case("what is no gun, and the Dual Berettas, stay as they are");
    for (int item : { 0, 2, 41, 42, 43, 44, 45, 46, 47, 48, 49, 59, 500, 526 }) { Trial g(item); g.in.shot = true; g.For(3); CHECK(0.0f == g.most); g.Front(); g.Grab(); CHECK(!g.hold.both); }

    check::Case("every shot from one hand throws it off, a pistol's does not");
    for (int item : { 7, 9, 28, 4 }) {
        Trial g(item);
        g.For(2);
        float before = g.hold.up, top = 0;
        for (int i = 0; i < 10; i++) { g.in.shot = true; g.For(0.1); if ((g.hold.up - before) * kDeg > top) top = (g.hold.up - before) * kDeg; }
        if (4 == item) CHECK(top < 0.5f); else CHECK(top > 1.5f * Waver(g.in.kind) && top < 6.0f * Waver(g.in.kind));
        g.For(3); g.For(5); CHECK(g.most < 1.5f * Waver(g.in.kind) + 0.05f);                // and comes back
    }

    check::Case("the setting, and somebody without a left hand");
    { Trial g(7); g.in.strength = Strength(0); g.in.shot = true; g.For(5); CHECK(0.0f == g.most); }
    { Trial g(7); g.in.leftGone = true; g.in.leftThere = false; g.in.shot = true; g.For(5); CHECK(0.0f == g.most); }
    { Trial a(7), b(7); a.in.strength = Strength(1); b.in.strength = Strength(3); a.For(20); b.For(20); CHECK(b.most > 2.5f * a.most); }
    { Trial a(7), b(7); b.in.busy = true; a.For(20); b.For(1); b.For(20); CHECK(b.most < 0.5f * a.most); }       // a magazine still finds its way in
    CHECK(0.0f == Strength(-5) && Strength(99) == Strength(3));
}

static void TestTwoHands() {
    check::Case("in two hands it is steady, and at the sights it is the hands and nothing else");
    for (int item : kGuns) {
        Trial g(item);
        g.For(1);
        g.Front(); g.Grab();
        CHECK(g.hold.both && (g.events & kTook));
        g.For(1); g.For(20);
        const float hip = g.most;
        CHECK(hip < (kPistol == g.in.kind ? 0.25f : 0.9f));
        g.Sights(); g.For(2); g.For(20);
        CHECK(g.hold.sights > 0.99f && g.most < 0.001f);
        g.in.shot = true; g.For(1); CHECK(g.most < 0.001f);
        g.in.squeezed = false; g.For(1); CHECK(!g.hold.both); g.For(20);
        CHECK(g.most > 3.0f * hip || kPistol == g.in.kind);                               // one hand again, sights or no sights
    }

    check::Case("the gun lies along the line of the hands");
    {
        Trial g(7);
        g.Sights(); g.Front(); g.For(1); g.Grab(); g.For(1);
        CHECK(g.jump < 0.6f); g.For(1); CHECK(g.most < 0.01f);                                            // taking hold does not move it
        const float ahead = g.in.left[0], up = g.in.left[1];
        for (int i = 0; i < 100; i++) { const float a = 0.10f * (float)(i + 1) / 100, b = atan2f(up, ahead) + a, l = sqrtf(ahead * ahead + up * up); g.Left(l * cosf(b), l * sinf(b), 0); g.Step(); }
        CHECK_NEAR(g.hold.up, 0.10f, 0.002f); CHECK_NEAR(g.hold.right, 0.0f, 0.002f);
        g.Left(ahead, up, 0.05f); g.Step(); CHECK_NEAR(g.hold.right, atan2f(0.05f, ahead), 0.002f); CHECK_NEAR(g.hold.up, 0.0f, 0.002f);
        g.in.strength = 0; g.in.squeezed = false; g.For(1.0); CHECK(g.most * 1.0f > 1.0f && fabsf(g.hold.right) < 0.001f && g.jump < 2.0f);   // let go of: back to the wrist, not in one jump
    }
    { Trial g(4); g.Sights(); g.Front(); g.Grab(); g.For(1); g.Left(0.05f, 0.03f, 0.04f); g.For(1); CHECK(g.hold.both && g.most < 0.01f); }      // a pistol goes by the right hand

    check::Case("what takes the left hand off it");
    for (int why = 0; why < 5; why++) {
        Trial g(7);
        g.Front(); g.Grab(); g.For(1); CHECK(g.hold.both);
        if (0 == why) g.in.squeezed = false;
        if (1 == why) g.in.leftThere = false;
        if (2 == why) g.in.weapon = 99;
        if (3 == why) g.Left(0.9f, 0.0f, 0.0f);
        if (4 == why) g.Left(0.0f, -0.3f, 0.0f);
        g.For(0.1); CHECK(!g.hold.both && (g.events & kLetGo));
        g.in.leftThere = true; g.Front(); g.For(1); CHECK(!g.hold.both);                     // and it takes a new squeeze
    }
    { Trial g(7); g.Left(0.25f, 0.20f, 0.0f); g.Grab(); CHECK(!g.hold.both); g.Front(); g.For(1); CHECK(!g.hold.both); }
}

static void TestAnything() {
    check::Case("whatever comes in, the gun stays in the hand");
    std::mt19937 rng(3);
    const float bad[] = { sqrtf(-1.0f), 1e30f, -1e30f, 0.0f, -0.0f };
    Trial g(7);
    for (int i = 0; i < 200000; i++) {
        const auto odds = [&](int n) { return 0 == rng() % (unsigned)n; };
        const auto some = [&](float most) { return odds(40) ? bad[rng() % 5] : most * ((float)(rng() % 2001) / 1000.0f - 1.0f); };
        if (odds(200)) { g.in.kind = (Kind)(rng() % 7); g.in.weapon = rng() % 5; }
        if (odds(30)) g.Left(some(0.6f), some(0.3f), some(0.3f));
        if (odds(30)) g.Eyes(some(1.0f), some(0.3f), some(0.3f));
        if (odds(20)) { g.in.squeezed = !g.in.squeezed; g.in.grab = g.in.squeezed; }
        if (odds(50)) g.in.leftThere = !g.in.leftThere;
        if (odds(90)) g.in.leftGone = !g.in.leftGone;
        if (odds(20)) g.in.shot = true;
        if (odds(60)) { g.in.walk = some(1.0f); g.in.strength = Strength((int)(rng() % 4)); g.in.dt = odds(5) ? some(1.0f) : 0.011f; g.in.length = 0.15f + 0.6f * (float)(rng() % 100) / 100; }
        g.Step();
        const float limit = 1.5f;
        CHECK(fabsf(g.hold.up) < limit && fabsf(g.hold.right) < limit && g.hold.waver >= 0 && g.hold.waver < 12.0f && g.hold.sights >= 0 && g.hold.sights <= 1);
        if (kNone == g.in.kind) CHECK(!g.hold.both && 0.0f == g.hold.up);
    }
}

static void RunTests() {
    TestOneHand();
    TestTwoHands();
    TestAnything();
}
CHECK_MAIN()
