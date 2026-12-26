// Tests for MirvVrRadio.h: the microphone is open for a held radio and for nothing else.
#include <string.h>
#include <random>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrRadio.h"

using namespace AfxVrRadio;

struct Hand {
    Radio radio;
    Input in;
    double t = 100.0;
    int events = 0, alls = 0, teams = 0;
    double lastAll = -1.0, lastTeam = -1.0;
    Hand() { in.may = true; in.team = 3; in.life = 1; in.handValid = true; For(0.5); }
    void Step() {
        t += 0.01; in.now = t; events |= radio.Step(in); in.grab = in.button = false;
        if (radio.line) { if (0 == strcmp(radio.line, "cs2vr_voice all")) { alls++; lastAll = t; } else { CHECK(0 == strcmp(radio.line, "cs2vr_voice team")); teams++; lastTeam = t; } }
    }
    void For(double s) { events = 0; for (double e = t + s; t < e;) Step(); }
    void Take() { in.atRadio = in.grab = in.squeezed = true; events = 0; Step(); }
    void Button() { in.button = true; events = 0; Step(); }
};

static void TestHold() {
    check::Case("the microphone is open while the radio is held, and not a moment longer");
    Hand h;
    CHECK(!h.radio.mic && !h.radio.held);
    h.in.squeezed = h.in.grab = true; h.Step(); CHECK(!h.radio.held && !h.radio.mic);        // squeezed somewhere else
    h.in.atRadio = true; h.For(1); CHECK(!h.radio.held);                                    // and brought there afterwards
    h.in.squeezed = false; h.Step();
    h.Take(); CHECK(h.radio.held && (h.events & kTook)); h.For(0.1); CHECK(h.radio.mic);
    h.in.atRadio = false; h.For(5); CHECK(h.radio.mic);                                      // to the mouth with it
    h.in.squeezed = false; h.Step(); CHECK(!h.radio.mic && !h.radio.held && (h.events & kLetGo));
    for (int i = 0; i < 2; i++) {
        h.in.may = h.in.handValid = true; h.in.squeezed = false; h.For(1); h.Take(); h.For(0.1); CHECK(h.radio.mic);
        (i ? h.in.handValid : h.in.may) = false;
        h.For(i ? kLostAfter + 0.05 : 0.02); CHECK(!h.radio.mic && !h.radio.held);
        h.in.may = h.in.handValid = true; h.For(1); CHECK(!h.radio.mic && !h.radio.held);    // still squeezed: that is not taking it
    }
    h.in.squeezed = false; h.For(1); h.Take(); h.For(0.1); CHECK(h.radio.mic);
    h.in.handValid = false; h.For(0.2); h.in.handValid = true; h.For(0.2); CHECK(h.radio.mic);   // out of sight for a moment
    h.in.life = 2; h.Step(); CHECK(!h.radio.mic && !h.radio.held); h.For(2); CHECK(!h.radio.mic);
}

static void TestChannels() {
    check::Case("red: only with the add-on, and closed while it changes");
    Hand h;
    h.Take(); h.For(0.1); CHECK(kTeam == h.radio.channel);
    h.Button(); CHECK((h.events & kRefused) && kTeam == h.radio.channel && h.radio.mic && 0 == h.alls + h.teams);
    h.in.squeezed = false; h.in.addon = true; h.Step(); h.For(1); CHECK(1 == h.teams && 0 == h.alls);
    h.Take(); h.For(1); CHECK(h.radio.mic);
    h.Button(); CHECK((h.events & kSwitched) && kAll == h.radio.channel && !h.radio.mic && 1 == h.alls);
    const double changed = h.t;
    while (!h.radio.mic && h.t < changed + 3) h.Step();
    CHECK_NEAR(h.t - changed, kSettle, 0.03);
    h.alls = 0; h.For(10); CHECK(h.radio.mic && h.alls >= 9 && h.alls <= 11);
    h.in.squeezed = false; h.For(5); CHECK(!h.radio.mic && kAll == h.radio.channel);         // stays on red until the next time
    h.Take(); h.For(1); CHECK(h.radio.mic && kAll == h.radio.channel);
    h.teams = 0; h.Button(); CHECK(kTeam == h.radio.channel && !h.radio.mic && 1 == h.teams); h.alls = 0; h.For(0.4); CHECK(!h.radio.mic); h.For(0.3); CHECK(h.radio.mic && 0 == h.alls);
    h.in.squeezed = false; h.Step(); h.Button(); CHECK(kTeam == h.radio.channel);            // on the chest its button does nothing

    check::Case("another team, life or round: the team's channel again, said before red counts");
    for (int i = 0; i < 2; i++) {
        h = Hand(); h.in.addon = true; h.For(1); h.Take(); h.For(1); h.Button(); h.For(2); CHECK(h.radio.mic && kAll == h.radio.channel);
        h.teams = h.alls = 0;
        if (i) h.in.life++; else h.in.team = 2;
        h.Step(); CHECK(!h.radio.mic && !h.radio.held && kTeam == h.radio.channel && 1 == h.teams && 0 == h.alls);
        h.in.squeezed = false; h.For(1); h.Take(); h.Button(); CHECK(h.alls == 1 && h.lastAll > h.lastTeam);
    }
    check::Case("the add-on is gone: red ends at once");
    h = Hand(); h.in.addon = true; h.For(1); h.Take(); h.For(1); h.Button(); h.For(2); CHECK(h.radio.mic);
    h.in.addon = false; h.Step(); CHECK(!h.radio.mic && kTeam == h.radio.channel); h.alls = h.teams = 0; h.For(3); CHECK(0 == h.alls + h.teams && h.radio.mic);
    h.radio.Stop(); CHECK(!h.radio.mic && !h.radio.held && !h.radio.line);
}

// Anything at all, for a long time: what must never be, never is.
static void TestAnything() {
    check::Case("whatever happens, never open without a hand on it, and no flood of lines");
    std::mt19937 g(7);
    Hand h;
    double lastAll = -1e9, closedSince = 0, lineAt[12] = {};
    int lines = 0, was = h.radio.channel, wasTeam = 0;
    bool told = true, opened = false;
    for (int i = 0; i < 400000; i++) {
        const auto odds = [&](int n) { return 0 == g() % (unsigned)n; };
        if (odds(80)) h.in.squeezed = !h.in.squeezed, h.in.grab = h.in.squeezed;
        if (odds(60)) h.in.atRadio = !h.in.atRadio;
        if (odds(120)) h.in.button = true;
        if (odds(700)) h.in.handValid = !h.in.handValid;
        if (odds(900)) h.in.may = !h.in.may;
        if (odds(1500)) h.in.team = 2 + (int)(g() % 2);
        if (odds(1500)) h.in.life++;
        if (odds(2000)) h.in.addon = !h.in.addon;
        if (!h.in.may && odds(40)) h.in.may = true;
        if (!h.in.handValid && odds(40)) h.in.handValid = true;
        const int team = h.in.team;
        h.Step();
        const Radio & r = h.radio;
        if (team != wasTeam) { told = false; wasTeam = team; }
        if (r.line) {
            const bool all = 0 == strcmp(r.line, "cs2vr_voice all");
            CHECK(h.in.addon && h.in.may);
            if (!all) told = true; else { CHECK(told); lastAll = h.t; }
            if (lines >= 12) CHECK(h.t - lineAt[lines % 12] > 0.05);
            lineAt[lines++ % 12] = h.t;
        }
        if (r.channel != was) { was = r.channel; closedSince = h.t; }
        if (r.mic) {
            opened = true;
            CHECK(r.held && h.in.squeezed && h.in.may && h.t - closedSince >= kSettle - 0.011);
            if (kAll == r.channel) CHECK(h.in.addon && h.t - lastAll < 1.1);
        }
    }
    CHECK(opened && lines > 100);
}

static void TestMicrophone() {
    check::Case("the microphone's own two commands");
    Microphone m;
    int opens = 0, closes = 0;
    const auto run = [&](bool want, double from, double to) { for (double t = from; t < to; t += 0.01) if (const char * c = m.Step(want, t)) (0 == strcmp(c, "+voicerecord") ? opens : closes)++; };
    run(false, 0, 5); CHECK(0 == opens && 0 == closes);
    run(true, 5, 10); CHECK(1 == opens && 0 == closes && m.open);
    run(false, 10, 20); CHECK(1 == opens && 3 == closes && !m.open);                         // said again, in case
    run(true, 20, 20.1); run(false, 20.1, 20.2); run(true, 20.2, 25); CHECK(3 == opens && 4 == closes && m.open);   // none of it closes one that is open again
}

static void RunTests() {
    TestHold();
    TestChannels();
    TestAnything();
    TestMicrophone();
}
CHECK_MAIN()
