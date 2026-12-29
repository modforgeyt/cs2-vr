// Tests for MirvVrPair.h, the Dual Berettas: who has how many rounds, and whose shot is next.
#include <stdlib.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrPair.h"

using namespace AfxVrPair;

// Time goes on by a frame at each look.
static double g_now = 100.0;
static void See(Rounds & r, unsigned weapon, int clip, int by, bool reloading = false) { r.See(g_now += 1 / 90.0, weapon, clip, reloading, by); }
static void Wait(Rounds & r, unsigned weapon, int clip, double s, bool reloading = false) { for (const double end = g_now + s; g_now < end; ) See(r, weapon, clip, kNeither, reloading); }
static bool Has(const Rounds & r, int left, int right) { return left == r.In(0) && right == r.In(1); }

static void TestRounds() {
    check::Case("dealt as CS2 deals them: the left one fires first, the last round is in the right one");
    Rounds r;
    const int none[2] = { 0, 0 };
    CHECK(!r.Known() && !r.Empty(0) && !r.Empty(1));
    See(r, 7, 30, kNeither);
    CHECK(r.Known() && Has(r, 15, 15) && kLeft == r.Next(none));
    for (int clip = 29; clip >= 0; clip--) {
        const int next = r.Next(none);
        See(r, 7, clip, next);
        CHECK(clip == r.In(0) + r.In(1) && r.In(1) - r.In(0) == clip % 2);
    }
    CHECK(!r.Empty(0) && !r.Empty(1) && r.BothEmpty());      // CS2's trigger, which reloads

    check::Case("one trigger emptied before the other");
    See(r, 7, 30, kNeither);
    CHECK(Has(r, 15, 15));
    for (int clip = 29; clip >= 15; clip--) See(r, 7, clip, kLeft);
    CHECK(Has(r, 0, 15) && r.Empty(0) && !r.Empty(1));
    See(r, 7, 14, kLeft);                   // whatever was said, there is only one that can have fired
    CHECK(Has(r, 0, 14) && kRight == r.Next(none));

    check::Case("put away and drawn again, and another pair picked up");
    See(r, 9, 17, kLeft);
    CHECK(Has(r, 8, 9));
    See(r, 7, 14, kNeither);
    CHECK(Has(r, 0, 14));
    See(r, 7, 30, kNeither);                // a fresh magazine in each
    CHECK(Has(r, 15, 15));
    See(r, 7, 30, kLeft);                   // endless ammo: nothing goes
    CHECK(Has(r, 15, 15));
    See(r, 7, 27, kNeither);                // three gone and nobody saw it
    CHECK(27 == r.In(0) + r.In(1) && 13 == r.In(0));
    See(r, 7, -1, kNeither);
    CHECK(!r.Known() && !r.Empty(0) && kPressReload == r.Ask(g_now, 3, true));

    check::Case("one trigger for both, with shots on their way");
    const int left1[2] = { 1, 0 };
    See(r, 3, 30, kNeither);
    CHECK(kLeft == r.Next(none) && kRight == r.Next(left1));
}

static void TestReload() {
    check::Case("one gun at its hip: that one is full, the other keeps what it had");
    Rounds r;
    See(r, 1, 30, kNeither);
    CHECK(kFull == r.Ask(g_now, 2, true) && kFull == r.Ask(g_now, 3, true) && !r.Filling(0) && !r.Filling(1));
    for (int clip = 29; clip >= 18; clip--) See(r, 1, clip, clip >= 24 ? kLeft : kRight);
    CHECK(Has(r, 9, 9));
    CHECK(kPressReload == r.Ask(g_now, 2, true));
    See(r, 1, 18, kNeither, true);
    CHECK(r.Filling(1) && !r.Filling(0) && kUnderWay == r.Ask(g_now, 2, true));
    Wait(r, 1, 18, 3.7, true);
    See(r, 1, 30, kNeither);
    CHECK(Has(r, 9, 15) && 2 == r.Filled() && !r.Filling(1));

    check::Case("the other one right after it: out of the same magazine of CS2's, and not at once");
    CHECK(kUnderWay == r.Ask(g_now, 1, false) && r.Filling(0) && Has(r, 9, 15));
    Wait(r, 1, 30, 1.0);
    CHECK(Has(r, 9, 15));
    Wait(r, 1, 30, 1.0);
    CHECK(Has(r, 15, 15) && !r.Filling(0));

    check::Case("both on the way down, one a little later: one reload of CS2's");
    for (int clip = 29; clip >= 10; clip--) See(r, 1, clip, r.In(0) >= r.In(1) ? kLeft : kRight);
    CHECK(Has(r, 5, 5) && kPressReload == r.Ask(g_now, 2, true));
    Wait(r, 1, 10, 0.5, true);
    CHECK(kUnderWay == r.Ask(g_now, 1, true) && r.Filling(0) && r.Filling(1));
    See(r, 1, 30, kNeither);
    CHECK(Has(r, 15, 15) && 3 == r.Filled());

    check::Case("what waits does not make up for what was fired: then it takes another magazine");
    for (int clip = 29; clip >= 15; clip--) See(r, 1, clip, kRight);
    CHECK(Has(r, 15, 0) && kPressReload == r.Ask(g_now, 2, true));
    See(r, 1, 15, kNeither, true); See(r, 1, 30, kNeither);
    CHECK(Has(r, 15, 15));
    for (int clip = 29; clip >= 20; clip--) See(r, 1, clip, kLeft);
    CHECK(Has(r, 5, 15) && kPressReload == r.Ask(g_now, 2 | 1, true));
    Wait(r, 1, 20, 2.0);                    // CS2 did not do it
    CHECK(!r.Filling(0) && Has(r, 5, 15));
    CHECK(kPressReload == r.Ask(g_now, 1, true));

    check::Case("no magazine left: only what waits, and then nothing");
    Rounds l;
    See(l, 1, 30, kNeither);
    for (int clip = 29; clip >= 20; clip--) See(l, 1, clip, kLeft);
    l.Ask(g_now, 2, true);                  // the right one is full
    for (int clip = 19; clip >= 14; clip--) See(l, 1, clip, kRight);
    CHECK(Has(l, 5, 9) && kPressReload == l.Ask(g_now, 2, true));
    See(l, 1, 14, kNeither, true); See(l, 1, 30, kNeither);
    CHECK(Has(l, 5, 15));
    for (int clip = 29; clip >= 25; clip--) See(l, 1, clip, kLeft);
    CHECK(Has(l, 0, 15) && l.Empty(0) && kUnderWay == l.Ask(g_now, 1, false));
    Wait(l, 1, 25, 2.0);
    CHECK(Has(l, 10, 15) && kNoneLeft == l.Ask(g_now, 1, false));

    check::Case("both empty while CS2 still counts some: the trigger is not CS2's");
    for (int clip = 24; clip >= 0; clip--) See(l, 1, clip, l.In(1) ? kRight : kLeft);
    CHECK(l.BothEmpty() && !l.Empty(0));
    l.Ask(g_now, 2, true);
    See(l, 1, 0, kNeither, true); See(l, 1, 30, kNeither);
    CHECK(Has(l, 0, 15) && l.Empty(0));
    for (int clip = 29; clip >= 15; clip--) See(l, 1, clip, kRight);
    CHECK(Has(l, 0, 0) && l.BothEmpty() && l.Empty(0) && l.Empty(1) && kUnderWay != l.Ask(g_now, 3, true));

    check::Case("put away in the middle of it: it is not loaded");
    l.PutAway();
    See(l, 1, 15, kNeither);
    CHECK(Has(l, 0, 0) && !l.Filling(0) && !l.Filling(1));

    check::Case("CS2's own reload, by its key or by itself, is for both");
    See(l, 1, 15, kNeither, true);
    CHECK(l.Filling(0) && l.Filling(1));
    See(l, 1, 30, kNeither);
    CHECK(Has(l, 15, 15));

    check::Case("whatever happens, the guns never hold more than CS2 counts, and CS2's magazines are the only ones");
    srand(3);
    bool fits = true;
    for (int game = 0; game < 300; game++) {
        Rounds a;
        int clip = 30, reserve = 4, fired = 0;
        double until = 0.0;
        See(a, 5, clip, kNeither);
        for (int i = 0; i < 6000; i++) {
            const bool reloading = until > 0.0;
            if (reloading && g_now >= until) { until = 0.0; clip = 30; reserve--; }
            int by = kNeither;
            const int gun = rand() % 2;
            if (until <= 0.0 && 0 == rand() % 25 && !a.Filling(gun) && a.In(gun) > 0) { by = gun; clip--; fired++; }
            See(a, 5, clip, by, until > 0.0);
            if (0 == rand() % 300 && kPressReload == a.Ask(g_now, 1 + rand() % 3, reserve > 0) && until <= 0.0 && clip < 30 && reserve > 0) until = g_now + 3.7;
            fits = fits && clip >= 0 && a.In(0) >= 0 && a.In(1) >= 0 && a.In(0) <= 15 && a.In(1) <= 15 && a.In(0) + a.In(1) <= clip;
        }
        fits = fits && fired <= 30 * 5;
    }
    CHECK(fits);

    check::Case("a hand at its hip counts once, and an arm that hangs there does no more");
    Hip h;
    int times = 0;
    double now = 0.0;
    const auto at = [&](float d, double s) { for (const double end = now + s; now < end; now += 1 / 90.0) times += h.Step(now, d); };
    at(0.6f, 1.0); at(0.20f, 0.5); CHECK(0 == times);
    at(0.10f, 0.05); at(0.4f, 0.3); CHECK(0 == times);      // only past it
    at(0.10f, 5.0); CHECK(1 == times && !h.Away());
    at(0.22f, 1.0); at(0.10f, 1.0); CHECK(1 == times);      // it has not been away
    at(0.50f, 0.1); at(0.05f, 0.5); CHECK(2 == times);
    h.Reset(); at(0.05f, 1.0); CHECK(2 == times);
}

// A game that fires a while after the button is down, once for each time it goes down, and not
// again within `cycle`; its aim follows in `lag` frames.
struct Game {
    Turns t;
    double now = 1.0, ready = 0.0, downAt = -1.0, delay = 0.03, cycle = 0.12;
    bool was = false, fired = true, shot = false;
    int aim = 1, lag = 3, away = 0, by[2] = { 0, 0 }, wrong = 0, total = 0;
    void Frame(double dt) {
        now += dt;
        t.Begin(now);
        const int want = t.AimsLeft() ? 0 : 1;
        if (want != aim) { if (++away >= lag) { aim = want; away = 0; } } else away = 0;
        const bool there = want == aim;
        const bool down = t.Step(now, there && 0 == want, there && 1 == want, lag + 6, shot);
        shot = false;
        if (down && !was) { downAt = now; fired = false; }
        was = down;
        if (down && !fired && now - downAt >= delay && now >= ready) { fired = shot = true; ready = now + cycle; total++; by[t.Gun()]++; if (t.Gun() != aim) wrong++; }
    }
    void For(double s, double dt = 1.0 / 90.0) { for (const double end = now + s; now < end; ) Frame(dt); }
};

static void TestTurns() {
    check::Case("the right gun fires at once, for its aim is there");
    { Turns t; t.Want(kRight, false); CHECK(t.Step(1.0, false, false, 9, false) && !t.AimsLeft() && kRight == t.Gun()); }

    check::Case("each at any speed of the headset, and both at once");
    const double rates[] = { 1 / 45.0, 1 / 72.0, 1 / 90.0, 1 / 144.0 };
    for (const double dt : rates) {
        Game g;
        g.For(0.5, dt);
        g.t.Want(kLeft, true);
        g.For(0.6, dt);
        CHECK(1 == g.total && 1 == g.by[0] && 0 == g.wrong && !g.t.AimsLeft() && !g.t.Busy());
        g.t.Want(kRight, false); g.t.Want(kLeft, true);
        g.For(1.0, dt);
        CHECK(3 == g.total && 2 == g.by[0] && 1 == g.by[1] && 0 == g.wrong);
        // The left and right after another, fast: the aim is back before the right one fires.
        for (int i = 0; i < 10; i++) { g.t.Want(kLeft, true); g.t.Want(kRight, false); g.For(0.8, dt); }
        CHECK(23 == g.total && 12 == g.by[0] && 11 == g.by[1] && 0 == g.wrong);
    }

    check::Case("one hand fires as fast as before: ten pulls in two seconds are ten shots");
    { Game g; for (int i = 0; i < 10; i++) { g.t.Want(kRight, false); g.For(0.2); } CHECK(10 == g.total && 0 == g.wrong); }

    check::Case("without a left hand its rounds go where the right one points");
    { Game g; g.t.Want(kLeft, false); g.For(0.4); CHECK(1 == g.total && 1 == g.by[0] && 1 == g.aim); }

    check::Case("a game that does not fire is not waited for, and a pause forgets what was pulled");
    { Game g; g.ready = 1e9; g.t.Want(kLeft, true); g.For(1.0); CHECK(0 == g.total && !g.t.Busy() && !g.was); }
    { Turns t; t.Want(kLeft, true); t.Step(1.0, false, false, 9, false); int w[2]; t.OnTheirWay(w); CHECK(1 == w[0] && t.AimsLeft()); t.Begin(1.0); t.Begin(2.0); CHECK(!t.Step(2.0, true, true, 9, false) && !t.Busy()); }
    { Turns t; t.Begin(1.0); t.Begin(5.0); t.Want(kRight, false); CHECK(t.Step(5.0, false, true, 9, false)); }
    { Turns t; for (int i = 0; i < 9; i++) t.Want(kLeft, true); int w[2]; t.OnTheirWay(w); CHECK(2 == w[0]); }
}

static void RunTests() { TestRounds(); TestReload(); TestTurns(); }
CHECK_MAIN()
