// Tests for MirvVrPair.h, the Dual Berettas: who has how many rounds, and whose shot is next.
#include <stdlib.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrPair.h"

using namespace AfxVrPair;

static void TestRounds() {
    check::Case("dealt as CS2 deals them: the left one fires first, the last round is in the right one");
    Rounds r;
    const int none[2] = { 0, 0 };
    CHECK(!r.Known() && !r.Empty(0) && !r.Empty(1));
    r.See(7, 30, kNeither);
    CHECK(r.Known() && 15 == r.In(0) && 15 == r.In(1) && kLeft == r.Next(none));
    for (int clip = 29; clip >= 0; clip--) {
        const int next = r.Next(none);
        r.See(7, clip, next);
        CHECK(clip == r.In(0) + r.In(1) && r.In(1) - r.In(0) == clip % 2);
    }
    CHECK(!r.Empty(0) && !r.Empty(1));      // both: CS2's trigger, which reloads

    check::Case("one trigger emptied before the other");
    r.See(7, 30, kNeither);
    CHECK(15 == r.In(0) && 15 == r.In(1));
    for (int clip = 29; clip >= 15; clip--) r.See(7, clip, kLeft);
    CHECK(0 == r.In(0) && 15 == r.In(1) && r.Empty(0) && !r.Empty(1));
    r.See(7, 14, kLeft);                    // whatever was said, there is only one that can have fired
    CHECK(0 == r.In(0) && 14 == r.In(1));
    CHECK(kRight == r.Next(none));

    check::Case("put away and drawn again, and another pair picked up");
    r.See(9, 17, kLeft);
    CHECK(8 == r.In(0) && 9 == r.In(1));
    r.See(7, 14, kNeither);
    CHECK(0 == r.In(0) && 14 == r.In(1));
    r.See(7, 30, kNeither);                 // a fresh magazine in each
    CHECK(15 == r.In(0) && 15 == r.In(1));
    r.See(7, 30, kLeft);                    // endless ammo: nothing goes
    CHECK(15 == r.In(0));
    r.See(7, 27, kNeither);                 // three gone and nobody saw it
    CHECK(27 == r.In(0) + r.In(1) && 13 == r.In(0));
    r.See(7, -1, kNeither);
    CHECK(!r.Known() && !r.Empty(0));

    check::Case("one trigger for both, with shots on their way");
    const int left1[2] = { 1, 0 };
    r.See(3, 30, kNeither);
    CHECK(kLeft == r.Next(none) && kRight == r.Next(left1));

    check::Case("whatever happens, the two come to CS2's count");
    srand(3);
    bool fits = true;
    for (int i = 0; i < 200000; i++) {
        const int clip = rand() % 32;
        r.See((unsigned)(rand() % 11), clip, rand() % 4 - 1);
        fits = fits && r.In(0) >= 0 && r.In(1) >= 0 && clip == r.In(0) + r.In(1) && !(r.Empty(0) && r.Empty(1));
    }
    CHECK(fits);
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

static void RunTests() { TestRounds(); TestTurns(); }
CHECK_MAIN()
