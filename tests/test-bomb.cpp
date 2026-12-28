// Tests for MirvVrBomb.h: the bomb's keypad, what follows from the code, and the line to a
// server's add-on.
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrBomb.h"

using namespace AfxVrBomb;

// A finger and a pad.
struct Finger {
    Keypad pad;
    double t = 1.0;
    int last = kPadNothing;
    int Move(float u, float v, float front, bool seen = true) { t += 1.0 / 90; const int e = pad.Step(seen, u, v, front, t); if (e) last = e; return e; }
    static void Middle(char what, float & u, float & v) {
        for (int i = 0; i < kKeys; i++) if (KeyAt(i).what == what) {
            u = (KeyAt(i).x + 0.5f * kKeyWidth) / kPadWidth; v = (KeyAt(i).y + 0.5f * kKeyHeight) / kPadHeight;
        }
    }
    int Press(char what, float depth = -0.01f) {
        float u = 0, v = 0; Middle(what, u, v);
        int got = 0;
        for (float f = 0.05f; f > depth; f -= 0.008f) got += 0 != Move(u, v, f);
        for (int i = 0; i < 6; i++) got += 0 != Move(u, v, depth);                 // held in
        for (float f = depth; f < 0.05f; f += 0.008f) got += 0 != Move(u, v, f);
        return got;
    }
    int Type(const char * what) { last = kPadNothing; int n = 0; for (; *what; what++) n += Press(*what); return n; }
};

static void TestKeypad() {
    check::Case("every key is where it is drawn, and is pressed once by one push");
    for (int i = 0; i < kKeys; i++) {
        const Key k = KeyAt(i);
        CHECK(k.x >= 0 && k.x + kKeyWidth <= kPadWidth && k.y >= kPadTop && k.y + kKeyHeight <= kPadHeight);
        float u, v; Finger::Middle(k.what, u, v);
        CHECK(i == KeyUnder(u, v));
        Finger f; CHECK(1 == f.Press(k.what)); CHECK('C' == k.what ? f.pad.typed.empty() : f.pad.typed == std::string(1, Code()[0]));
    }
    CHECK(-1 == KeyUnder(0.5f, 0.1f) && -1 == KeyUnder(-1.0f, 0.5f) && -1 == KeyUnder(0.5f, 1.5f) && -1 == KeyUnder(0.85f, 0.95f));

    check::Case("any seven keys, however hard they are hammered, fill the code in; C starts it again");
    { Finger f; CHECK(7 == f.Type(Code()) && kPadRight == f.last && f.pad.right); f.Type("1"); CHECK(f.pad.typed == Code()); }
    { Finger f; CHECK(7 == f.Type("1111111") && kPadRight == f.last && f.pad.right && f.pad.typed == Code()); }
    { Finger f; f.Type("999"); CHECK(!f.pad.right && 0 == std::string(Code()).compare(0, 3, f.pad.typed)); f.Type("0002"); CHECK(f.pad.right); }
    { Finger f; f.Type("73C"); CHECK(f.pad.typed.empty()); f.Type(Code()); CHECK(f.pad.right); }

    check::Case("a finger that does not come from the front presses nothing");
    float u, v; Finger::Middle('5', u, v);
    { Finger f; for (float x = -0.5f; x < 1.5f; x += 0.02f) f.Move(x, v, -0.01f); CHECK(f.pad.typed.empty()); }                 // along its face
    { Finger f; for (float d = -0.2f; d < 0.1f; d += 0.01f) f.Move(u, v, d); CHECK(f.pad.typed.empty()); }                    // out from behind
    { Finger f; f.Move(u, v, 0.05f); f.Move(u, v, 0.0f, false); f.Move(u, v, -0.01f); CHECK(f.pad.typed.empty()); }           // lost on the way
    { Finger f; f.Move(u, v, 0.1f); f.Move(u, v, -0.5f); f.Move(u, v, -0.01f); CHECK(f.pad.typed.empty()); }                  // jumped through
    { Finger f; for (int i = 0; i < 50; i++) f.Move(u, v, 0.006f + 0.005f * (i & 1)); CHECK(f.pad.typed.empty()); }           // trembling before it
    { Finger f; f.Move(u, v, 0.05f); for (int i = 0; i < 50; i++) f.Move(u, v, -0.003f + 0.006f * (i & 1)); CHECK(1 == f.pad.typed.size()); }  // and in it
    { Finger f; const float bad = sqrtf(-1.0f); f.Move(bad, bad, bad); f.Move(u, v, 0.05f); f.Move(bad, bad, -0.01f); f.Move(u, v, bad); CHECK(f.pad.typed.empty()); }
}

// The game's half: who has the bomb, where, and how long a plant takes.
struct Game {
    BombHands hands;
    BombInput in;
    double held = 0.0;
    int uses = 0, draws = 0, arms = 0, takes = 0;
    bool planted = false, answers = true;    // the add-on plants
    std::string said;
    Game() { in.on = true; in.id = 5; in.siteKnown = in.inSite = true; in.now = 10.0; }
    void Frame() {
        in.now += 1.0 / 90;
        hands.Step(in);
        in.pad = kPadNothing; in.grab = false;
        if (hands.say) said = hands.say;
        in.aimed = hands.aim;
        if (hands.fire && in.holding && in.inSite) { held += 1.0 / 90; if (held > 3.2) { planted = true; in.holding = false; in.id = 0; } } else held = 0.0;
        if (kAskUse == hands.ask) { uses++; if (in.lying && reach) { in.lying = false; in.carrying = true; in.id = 0; } }
        if (kAskTakeOut == hands.ask) { draws++; in.carrying = false; in.holding = true; in.id = 5; }
        if (kAskServerArm == hands.ask) { arms++; if (answers) { planted = true; in.lying = false; in.id = 0; } }
        if (kAskServerTake == hands.ask) { takes++; if (answers) { in.lying = false; in.carrying = true; in.id = 0; } }
    }
    bool reach = true;
    void Run(double s) { for (int i = 0; i < (int)(s * 90); i++) Frame(); }
};

static void TestPlant() {
    check::Case("held: nothing before the code, a plant after it");
    { Game g; g.in.holding = true; g.in.trigger = true; g.Run(5); CHECK(!g.planted && g.said == "Hammer the keys first" && g.hands.HoldsBackUse(g.in)); g.in.trigger = false;
      g.in.pad = kPadWrong; g.Run(5); CHECK(!g.planted); g.in.pad = kPadRight; g.Run(5); CHECK(g.planted && !g.hands.HoldsBackUse(g.in)); }

    check::Case("walking off stops it, and the trigger goes on without the code again");
    { Game g; g.in.holding = true; g.in.pad = kPadRight; g.Run(1); g.in.walk = true; g.Run(1); CHECK(!g.hands.fire && !g.planted); g.in.walk = false; g.Run(5); CHECK(!g.planted);
      g.in.trigger = true; g.Run(5); CHECK(g.planted); }

    check::Case("away from a site it waits, and another bomb needs its own code");
    { Game g; g.in.holding = true; g.in.inSite = false; g.in.pad = kPadRight; g.Run(1); CHECK(!g.hands.fire && g.hands.armed && !g.hands.HoldsBackUse(g.in)); g.in.inSite = true; g.in.trigger = true; g.Run(1); CHECK(g.hands.fire);
      g.in.id = 6; g.Run(1); CHECK(!g.hands.fire && !g.hands.armed); }
    { Game g; g.in.holding = true; g.in.pad = kPadRight; g.Run(1); g.in.holding = false; g.in.id = 0; g.Run(1); CHECK(!g.hands.fire); g.in.holding = true; g.in.id = 5; g.Run(5); CHECK(!g.planted); }

    check::Case("lying, without the add-on: picked up, taken out and planted");
    { Game g; g.in.lying = true; g.in.id = 9; g.in.pad = kPadRight; g.Run(5); CHECK(g.planted && 1 == g.uses && 1 == g.draws && 0 == g.arms); }
    { Game g; g.in.lying = true; g.reach = false; g.in.pad = kPadRight; g.Run(3); CHECK(!g.planted && g.uses > 1 && g.said == "Step closer to the bomb"); g.reach = true; g.Run(5); CHECK(g.planted); }
    { Game g; g.in.lying = true; g.reach = false; g.in.pad = kPadRight; g.Run(12); const int n = g.uses; g.Run(5); CHECK(!g.planted && n == g.uses && n < 20 && BombHands::kNothing == g.hands.doing); }
    { Game g; g.in.lying = true; g.in.grab = true; g.Run(6); CHECK(!g.planted && g.in.carrying && 1 == g.uses && 0 == g.draws); }

    check::Case("lying, with the add-on: the server is asked once");
    { Game g; g.in.lying = g.in.server = true; g.in.pad = kPadRight; g.Run(5); CHECK(g.planted && 1 == g.arms && 0 == g.uses); }
    { Game g; g.in.lying = g.in.server = true; g.in.grab = true; g.Run(5); CHECK(1 == g.takes && g.in.carrying && 0 == g.uses); }
    { Game g; g.in.lying = g.in.server = true; g.answers = false; g.in.pad = kPadRight; g.Run(0.5); g.answers = true; g.Run(1); CHECK(g.planted && 2 == g.arms); }   // still rolling
    { Game g; g.in.lying = g.in.server = true; g.answers = false; g.in.pad = kPadRight; g.Run(9); CHECK(7 == g.arms && g.said == "The server did not take that" && BombHands::kNothing == g.hands.doing); }

    check::Case("switched off, dead, or no hand to type with: it keeps out of the way");
    { Game g; g.in.holding = true; g.in.pad = kPadRight; g.Run(1); g.in.on = false; g.Run(1); CHECK(!g.hands.fire && !g.hands.armed && !g.hands.HoldsBackUse(g.in)); }
}

static void TestLink() {
    check::Case("a server without the add-on hears three hellos on a map, and nothing else");
    ServerLink link;
    int hellos = 0, others = 0, olds = 0, oldest = 0;            // olds: for an add-on from before the count of rounds; oldest: from before the radio
    double t = 0.0;
    auto Run = [&](double s, const char * map, bool want, bool tag, bool team) { for (double e = t + s; t < e; t += 0.02) if (const char * c = link.Step(t, map, want, tag, team)) (0 == strcmp(c, "cs2vr_hello 3") ? hellos : 0 == strcmp(c, "cs2vr_hello 2") ? olds : 0 == strcmp(c, "cs2vr_hello 1") ? oldest : others)++; };
    Run(20, "de_dust2", true, false, false); CHECK(0 == hellos + others);                  // still choosing a team
    Run(9, "de_dust2", true, false, true); CHECK(1 == hellos && !link.NoAnswer(t));
    Run(300, "de_dust2", true, false, true); CHECK(3 == hellos && 0 == others && link.NoAnswer(t) && !link.Live());
    for (int i = 0; i < 20; i++) { Run(3, "de_dust2", false, false, true); Run(3, "de_dust2", true, false, true); }
    CHECK(3 == hellos && 0 == others);
    Run(300, "de_nuke", true, false, true); CHECK(6 == hellos && 0 == others);
    Run(20, "", true, false, false); CHECK(6 == hellos && 0 == others);
    link = ServerLink(); hellos = others = 0;                                               // the headset on and off all the time
    for (int i = 0; i < 200; i++) { Run(2, "de_dust2", true, false, true); Run(1, "de_dust2", false, false, true); }
    CHECK(3 == hellos && others <= 3);

    check::Case("a tag that changes is an answer, one that was there all along is not");
    link = ServerLink(); hellos = others = 0;
    Run(5, "de_dust2", true, false, true); CHECK(1 == hellos); Run(1, "de_dust2", true, true, true); CHECK(link.Live());
    Run(60, "de_dust2", true, true, true); CHECK(1 == hellos && 0 == others);
    Run(1, "de_dust2", false, true, true); CHECK(1 == others && !link.Live());              // the headset is off
    Run(3, "de_dust2", true, false, true); CHECK(2 == hellos); Run(1, "de_dust2", true, true, true); CHECK(link.Live());
    Run(1, "de_dust2", true, false, true); CHECK(link.Live()); Run(5, "de_dust2", true, false, true); CHECK(!link.Live());
    link = ServerLink(); hellos = others = 0;                                               // left from the last map
    Run(4.1, "de_nuke", true, true, true); CHECK(1 == others && 0 == hellos); Run(2, "de_nuke", true, false, true); CHECK(1 == hellos); Run(1, "de_nuke", true, true, true); CHECK(link.Live());
    link = ServerLink(); hellos = others = 0;                                               // a Steam group called VR
    Run(300, "de_dust2", true, true, true); CHECK(0 == hellos && 1 == others && !link.Live() && link.NoAnswer(t));
    check::Case("which add-on it is: with a radio, or from before it");
    link = ServerLink(); hellos = others = olds = oldest = 0;
    Run(6, "de_dust2", true, false, true); CHECK(1 == hellos && 0 == olds && !link.Radio());
    Run(0.5, "de_dust2", true, true, true); CHECK(link.Live() && link.Radio() && link.Rounds() && 0 == olds);
    Run(4, "de_dust2", true, false, true); CHECK(!link.Radio());
    link = ServerLink(); hellos = others = olds = oldest = 0;
    Run(7.1, "de_dust2", true, false, true); CHECK(1 == hellos && 1 == olds && 0 == oldest);
    Run(1, "de_dust2", true, true, true); CHECK(link.Live() && link.Radio() && !link.Rounds());
    link = ServerLink(); hellos = others = olds = oldest = 0;
    Run(10.2, "de_dust2", true, false, true); CHECK(1 == hellos && 1 == olds && 1 == oldest);
    Run(1, "de_dust2", true, true, true); CHECK(link.Live() && !link.Radio() && !link.Rounds());
    Run(0.1, "de_nuke", true, true, true); CHECK(!link.Live() && !link.Radio());
    link = ServerLink(); hellos = others = olds = oldest = 0;
    Run(300, "de_dust2", true, false, true); CHECK(3 == hellos && 3 == olds && 3 == oldest && 0 == others && link.NoAnswer(t));
    link = ServerLink(); link.wantsRadio = false; hellos = others = olds = oldest = 0;
    Run(300, "de_dust2", true, false, true); CHECK(0 == hellos && 0 == olds && 3 == oldest && 0 == others);
    link = ServerLink(); link.wantsRounds = false; hellos = others = olds = oldest = 0;
    Run(300, "de_dust2", true, false, true); CHECK(0 == hellos && 3 == olds && 3 == oldest && 0 == others);
    CHECK(IsVrTag("VR") && !IsVrTag("[VR]") && !IsVrTag("VRX") && !IsVrTag("") && !IsVrTag(nullptr));
}

// The rules the add-on reads a line by: fifteen whole numbers, each in its bounds.
static bool AddOnTakes(const std::string & line) {
    if (line.compare(0, 11, "cs2vr_pose ") || std::string::npos != line.find("  ")) return false;
    std::vector<int> n;
    for (size_t p = 11; p < line.size();) {
        size_t e = line.find(' ', p); if (std::string::npos == e) e = line.size();
        const std::string word = line.substr(p, e - p);
        if (word.empty() || word.size() > 6 || std::string::npos != word.find_first_not_of("0123456789-")) return false;
        n.push_back(atoi(word.c_str()));
        p = e + 1;
    }
    if (15 != n.size()) return false;
    for (int i = 0; i < 15; i++) {
        const int low = 0 == i || i >= 13 ? 0 : ((i - 1) % 6 < 3 ? -1000 : -180), high = 0 == i ? 65535 : (i >= 13 ? 99 : ((i - 1) % 6 < 3 ? 1000 : 180));
        if (n[i] < low || n[i] > high) return false;
    }
    return true;
}

static void TestTeller() {
    check::Case("the hands as numbers: fifteen of them, always, and no more than twenty lines a second");
    HandsTeller teller;
    SentHand hands[2];
    hands[0].shown = hands[1].shown = true;
    hands[0].at[0] = 12.34f; hands[0].at[1] = -5.0f; hands[0].at[2] = -18.0f; hands[0].angles[1] = 270.0f;
    CHECK(teller.Step(1.0, hands, kSentShell, 2) == "cs2vr_pose 1 123 -50 -180 0 -90 0 0 0 0 0 0 0 3 2");
    int lines = 0;
    for (double t = 1.01; t < 3.01; t += 1.0 / 144) { hands[1].at[0] = (float)t * 3.0f; const std::string l = teller.Step(t, hands, 0, 0); if (!l.empty()) { lines++; CHECK(AddOnTakes(l)); } }
    CHECK(lines >= 34 && lines <= 40);
    lines = 0; for (double t = 3.1; t < 13.1; t += 1.0 / 144) if (!teller.Step(t, hands, 0, 0).empty()) lines++;
    CHECK(lines >= 9 && lines <= 11);                                                       // still, but not given up for gone
    const float bad[] = { sqrtf(-1.0f), 1e30f, -1e30f, 1e30f * 1e30f, 200.0f, 60.5f };
    for (float b : bad) {
        HandsTeller t2; SentHand s[2]; s[0].shown = s[1].shown = true;
        s[0].at[1] = b; s[1].angles[2] = b; s[1].at[2] = 30.0f;
        const std::string line = t2.Step(1.0, s, kSentRifleMagazine, 1);
        CHECK(AddOnTakes(line) && 0 == line.compare(0, 28, "cs2vr_pose 1 0 0 0 0 0 0 0 0"));
        CHECK(0 == line.compare(line.size() - 4, 4, " 0 1"));                               // no hand, nothing in it
    }
    HandsTeller t3; CHECK(t3.Stop(1.0).empty()); t3.Step(1.0, hands, 0, 0); CHECK(t3.Stop(1.1) == "cs2vr_pose 2 0 0 0 0 0 0 0 0 0 0 0 0 0 0"); CHECK(t3.Stop(1.2).empty());
    t3.sequence = 65535; CHECK(0 == t3.Step(2.0, hands, 0, 0).compare(0, 13, "cs2vr_pose 0 "));
}

static void RunTests() {
    TestKeypad();
    TestPlant();
    TestLink();
    TestTeller();
}
CHECK_MAIN()
