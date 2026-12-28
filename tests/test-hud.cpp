// Tests for MirvVrHud.h: what is on the display in a match, where it hangs and how it follows.
#include <stdio.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrHud.h"

using namespace AfxVrHud;

static void TestPlaces() {
    check::Case("map top left, teams top right, guns bottom left, health bottom right, the middle free");
    const Place m = PlaceOf(kMap), t = PlaceOf(kTeams), g = PlaceOf(kGuns), h = PlaceOf(kHealth);
    CHECK(m.left > 0 && m.up > 0);
    CHECK(t.left < 0 && t.up > 0);
    CHECK(g.left > 0 && g.up < 0);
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

static void TestSort() {
    check::Case("what is carried goes to its place");
    State s;
    const int all[] = { 42, 4, 7, 43, 43, 44, 49, 9999 };
    Sort(all, 8, s);
    CHECK(7 == s.main && 4 == s.pistol);
    CHECK(std::string::npos != s.extras.find("2 Flashbangs"));
    CHECK(std::string::npos == s.extras.find("nife"));
    State none;
    Sort(nullptr, 0, none);
    CHECK(0 == none.main && 0 == none.pistol && none.extras.empty());

    check::Case("the rounds in words");
    s.hand = 7; s.rounds = 30; s.spare = 3;
    CHECK("30  |  3 mags" == AmmoText(s));
    s.spare = 1;
    CHECK("30  |  1 mag" == AmmoText(s));
    s.noMagazine = true;
    CHECK(0 == AmmoText(s).find("empty"));
    s.noMagazine = false; s.hand = 35; s.rounds = 7; s.spare = 32;       // shells are counted one by one
    CHECK("7  |  32" == AmmoText(s));
    s.hand = 42;
    CHECK(AmmoText(s).empty());

    check::Case("who is alive, and what makes a panel be drawn again");
    State p;
    for (int i = 0; i < 6; i++) { Player x; x.team = i < 2 ? 2 : 3; x.alive = 0 != i; snprintf(x.name, sizeof(x.name), "P%d", i); p.players.push_back(x); }
    CHECK(1 == Alive(p, 2) && 2 == Count(p, 2) && 4 == Alive(p, 3) && 4 == Count(p, 3));
    const std::string teams = Key(p, kTeams), health = Key(p, kHealth);
    p.players[1].alive = false;
    CHECK(teams != Key(p, kTeams) && health == Key(p, kHealth));
    p.health = 20;
    CHECK(health != Key(p, kHealth) && Key(p, kMap) == Key(s, kMap));
}

static void RunTests() { TestPlaces(); TestFollow(); TestSort(); }
CHECK_MAIN()
