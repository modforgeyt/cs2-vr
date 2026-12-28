// Tests for MirvVrHud.h: what is on the display in a match, where it hangs and how it follows.
#include <stdio.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrHud.h"

using namespace AfxVrHud;

static void TestPlaces() {
    check::Case("map top left without an arm for it, teams top right, health bottom right, the middle free");
    const Place m = PlaceOf(kMap), t = PlaceOf(kTeams), h = PlaceOf(kHealth);
    CHECK(m.left > 0 && m.up > 0);
    CHECK(t.left < 0 && t.up > 0);
    CHECK(h.left < 0 && h.up < 0);
    for (int p = 0; p < kPanels; p++) {
        const Place a = PlaceOf(p);
        const float tall = a.wide * (float)PanelHeight(p) / (float)PanelWidth(p);
        CHECK(fabsf(a.left) - a.wide / 2 > 12.0f);                       // nothing where one aims
        CHECK(fabsf(a.left) + a.wide / 2 < 38.0f && fabsf(a.up) + tall / 2 < 32.0f);       // and nothing outside a Quest's lenses
        for (int q = 0; q < p; q++) {
            const Place b = PlaceOf(q);
            const float other = b.wide * (float)PanelHeight(q) / (float)PanelWidth(q);
            CHECK(fabsf(a.left - b.left) > (a.wide + b.wide) / 2 || fabsf(a.up - b.up) > (tall + other) / 2);
        }
    }
    CHECK(kRingX - kRingHole - kRingWide >= 0 && kRingY - kRingPoint > 0 && kRingY + kRingHole + kRingWide <= (float)PanelHeight(kMap));
}

static void TestFollow() {
    check::Case("it stays for a glance, comes along with a turn, and goes the short way round");
    Follow f;
    f.Step(170.0f, 0.0f, 0.011f);
    CHECK(f.valid && 170.0f == f.yaw);
    for (int i = 0; i < 90; i++) f.Step(173.0f, 2.0f, 0.011f);
    CHECK(170.0f == f.yaw && 0.0f == f.pitch);
    for (int i = 0; i < 200; i++) { const float was = f.yaw; f.Step(-150.0f, 0.0f, 0.011f); CHECK(fabsf(AfxVrMath::NormalizeDegrees(f.yaw - was)) < 6.0f); }
    CHECK(fabsf(AfxVrMath::NormalizeDegrees(-150.0f - f.yaw)) < 4.3f);
    for (int i = 0; i < 400; i++) f.Step(-150.0f, 89.0f, 0.011f);
    CHECK(f.pitch < 61.0f && f.pitch > 50.0f);
    f.Step(-150.0f, 0.0f, 0.0f);
    CHECK(f.pitch > 50.0f);                                              // no time, no move
}

static void TestWatch() {
    check::Case("the map on the arm comes on when it is looked at, and only then");
    const float eyes[3] = { 0, 1.6f, 0 }, down[3] = { 0, -0.6f, -0.8f }, ahead[3] = { 0, 0, -1 };
    const float face[3] = { -0.05f, 1.36f, -0.32f };
    float to[3], away = 0;                                              // from the face to the eyes
    for (int k = 0; k < 3; k++) { to[k] = eyes[k] - face[k]; away += to[k] * to[k]; }
    for (int k = 0; k < 3; k++) to[k] /= sqrtf(away);
    const float back[3] = { -to[0], -to[1], -to[2] };
    Watch w;
    CHECK(w.Step(eyes, down, face, to));
    CHECK(!w.Step(eyes, down, face, back));                              // the palm is up
    CHECK(w.Step(eyes, ahead, face, to));                                // at the edge of the view, and still seen
    const float up[3] = { 0, 0.5f, -0.866f };
    CHECK(!w.Step(eyes, up, face, to));
    const float far1[3] = { -0.1f, 0.9f, -1.0f };
    CHECK(!w.Step(eyes, down, far1, to));
    CHECK(!w.Step(eyes, down, eyes, to));

    check::Case("it does not flicker at the edge");
    const float side[3] = { 0.857f, 0, 0.515f };                         // 59 degrees off for somebody straight ahead
    const float near1[3] = { 0, 1.6f, -0.4f };
    Watch a, b;
    b.on = true;
    CHECK(!a.Step(eyes, ahead, near1, side) && b.Step(eyes, ahead, near1, side));

    check::Case("a gun held in front of it puts it out, one beside it does not");
    const float from[3] = { 0.10f, 1.42f, -0.15f }, over[3] = { -0.20f, 1.55f, -0.18f }, beside[3] = { 0.10f, 1.42f, -0.90f };
    Watch g;
    CHECK(!g.Step(eyes, down, face, to, from, over));
    CHECK(g.Step(eyes, down, face, to, from, beside));
    const float behind0[3] = { -0.3f, 1.2f, -0.5f }, behind1[3] = { 0.3f, 1.2f, -0.5f };
    CHECK(g.Step(eyes, down, face, to, behind0, behind1));

    check::Case("how near two lines come");
    const float p[3] = { 0, 0, 0 }, q[3] = { 1, 0, 0 }, m[3] = { 0.5f, 1, 0 }, n[3] = { 0.5f, 0.25f, 0 }, o[3] = { 3, 0, 0 };
    CHECK(fabsf(Between(p, q, m, n) - 0.25f) < 1e-5f && fabsf(Between(p, q, o, o) - 2.0f) < 1e-5f && fabsf(Between(p, q, p, q)) < 1e-5f && fabsf(Between(p, p, q, q) - 1.0f) < 1e-5f);

    check::Case("as large as a watch for a soldier, and its ring on the case");
    CHECK(WatchWide() > 0.085f && WatchWide() < 0.095f);
}

static void TestState() {
    State s;
    check::Case("the colour of CS2's display: the team's, or the one that was chosen");
    s.team = 3;
    const Tint blue = TintOf(s);
    s.team = 2;
    CHECK(blue.b > blue.r && TintOf(s).r > TintOf(s).b);
    s.colour = 9;
    CHECK(TintOf(s).g > 0.99f && TintOf(s).r < 0.3f);
    s.colour = 99;
    CHECK(TintOf(s).r == TeamTint(2).r);
    s.colour = 0;

    check::Case("who is alive, and what makes a panel be drawn again");
    State p;
    for (int i = 0; i < 6; i++) { Player x; x.team = i < 2 ? 2 : 3; x.alive = 0 != i; snprintf(x.name, sizeof(x.name), "P%d", i); p.players.push_back(x); }
    CHECK(1 == Alive(p, 2) && 2 == Count(p, 2) && 4 == Alive(p, 3) && 4 == Count(p, 3));
    const std::string teams = Key(p, kTeams), health = Key(p, kHealth);
    p.players[1].alive = false;
    CHECK(teams != Key(p, kTeams) && health == Key(p, kHealth));
    p.health = 20;
    const std::string ring = Key(p, kMap);
    p.icons = "x";
    CHECK(ring != Key(p, kMap));
    CHECK(health != Key(p, kHealth) && Key(p, kMap) != Key(s, kMap));
    const std::string bare = Key(p, kMap);
    p.worn = true;
    CHECK(bare != Key(p, kMap));
}

static void RunTests() { TestPlaces(); TestFollow(); TestWatch(); TestState(); }
CHECK_MAIN()
