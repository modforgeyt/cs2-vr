#include "../src/AfxHookSource2/MirvVrBomb.h"
#include "../src/AfxHookSource2/MirvVrBarrel.h"
#include "check.h"

#include <string>
#include <vector>

using namespace AfxVrBarrel;

static void TestTag() {
    check::Case("the server's sign");
    CHECK(kVr == ReadTag("VR") && kVrFromTheGun == ReadTag("VR ") && kVrFromTheGun == ReadTag("VR+"));
    const char * const others[] = { "", " ", "V", "vr", "VR  ", " VR", "VR++", "VRX", "VR-" };
    for (const char * t : others) CHECK(kNoTag == ReadTag(t));
    CHECK(kNoTag == ReadTag(nullptr));
    CHECK(AfxVrBomb::IsVrTag("VR") && AfxVrBomb::IsVrTag("VR ") && AfxVrBomb::IsVrTag("VR+") && !AfxVrBomb::IsVrTag("VRX"));
}

static void TestHello() {
    using AfxVrBomb::ServerLink;
    check::Case("shots from the gun are asked for first, and older add-ons after that");
    ServerLink link;
    link.wantsBarrel = true;
    double t = 0.0;
    std::string said;
    const auto Run = [&](double s, bool tag) { for (double e = t + s; t < e; t += 0.02) if (const char * c = link.Step(t, "de_dust2", true, tag, true)) { said += c + 12; said += ' '; } };
    Run(5, false); CHECK("4 " == said); Run(1, true); CHECK(link.Live() && link.Barrel() && link.Radio() && link.Rounds());
    link.wantsBarrel = false; Run(5, false); CHECK("4 0 3 " == said);                          // switched off, and heard again from the start
    Run(1, true); CHECK(link.Live() && !link.Barrel() && link.Rounds());
    link.wantsBarrel = true; CHECK(!link.Barrel()); Run(5, false); CHECK("4 0 3 0 4 " == said);
    link = ServerLink(); link.wantsBarrel = true; said.clear(); Run(17, false); CHECK("4 3 2 1 " == said);
    link = ServerLink(); link.wantsBarrel = true; said.clear(); Run(7.5, false); CHECK("4 3 " == said); Run(30, true); CHECK(link.Live() && !link.Barrel() && link.Rounds() && "4 3 " == said);
    link = ServerLink(); link.wantsBarrel = true; link.wantsRounds = false; said.clear(); Run(14, false); CHECK("4 2 1 " == said);
    link = ServerLink(); link.wantsBarrel = true; link.wantsRounds = false; said.clear(); Run(5, false); Run(1, true); CHECK(link.Barrel() && link.Radio() && !link.Rounds());
    link = ServerLink(); link.wantsBarrel = true; link.wantsRadio = false; said.clear(); Run(12, false); CHECK("4 1 " == said);
    link = ServerLink(); link.wantsBarrel = true; link.wantsRadio = false; said.clear(); Run(5, false); Run(1, true); CHECK(link.Barrel() && !link.Radio());
}

static void TestPose() {
    using namespace AfxVrBomb;
    check::Case("the pose with the barrels in it");
    SentHand hands[2];
    hands[0].shown = hands[1].shown = true;
    hands[1].at[0] = 10; hands[0].at[1] = 5;
    Barrels b;
    b.there[1] = b.along = true;
    b.at[1][0] = 24.36f; b.at[1][1] = -7.0f; b.at[1][2] = -3.04f;
    const std::string all = HandsTeller::Numbers(hands, 0, 0, &b);
    int spaces = 0;
    for (char c : all) spaces += ' ' == c;
    CHECK(21 == spaces);                                                                   // and the number of the line before them
    CHECK(std::string::npos != all.find(" 0 0 244 -70 -30 0 0 0 2"));
    CHECK(all.substr(0, HandsTeller::Numbers(hands, 0, 0).size()) == HandsTeller::Numbers(hands, 0, 0));
    b.hand = 0; CHECK(1 == b.Number());                                                    // no gun there, so nothing is promised of it
    b.there[0] = true; CHECK(3 == b.Number()); b.along = false; CHECK(1 == b.Number()); b.hand = 1; CHECK(0 == b.Number());
    b.at[1][0] = 200; CHECK(std::string::npos != HandsTeller::Numbers(hands, 0, 0, &b).find(" 0 0 0 0 0 0 0 0 0"));
    b.at[1][0] = NAN; CHECK(std::string::npos == HandsTeller::Numbers(hands, 0, 0, &b).find("nan"));

    check::Case("a shot goes out at once, and never more than thirty lines a second");
    HandsTeller teller;
    b = Barrels(); b.there[1] = true; b.at[1][0] = 20;
    CHECK(!teller.Step(1.000, hands, 0, 0, &b).empty());
    CHECK(teller.Step(1.040, hands, 0, 0, &b).empty() && !teller.Step(1.040, hands, 0, 0, &b, true).empty());      // the same again, for the shot
    CHECK(teller.Step(1.060, hands, 0, 0, &b, true).empty());
    int lines = 0;
    for (int i = 0; i < 1000; i++) { b.at[1][0] = 20 + 0.01f * (float)i; lines += !teller.Step(2.0 + 0.001 * i, hands, 0, 0, &b, true).empty(); }
    CHECK(lines <= 30 && lines >= 25);
}

static void TestPull() {
    check::Case("the server hears of the gun before CS2 hears of the trigger");
    const auto Run = [](const char * pulled, bool first) {
        Pull p; std::string out;
        for (; *pulled; pulled++) { bool tell; const bool down = p.Step('#' == *pulled, first, tell); out += tell ? 't' : down ? '#' : '.'; CHECK(!(tell && down)); }
        return out;
    };
    CHECK(".t####.." == Run(".#####..", true));
    CHECK(".t#..t#." == Run(".#...#..", true));                                            // too short to be seen again, and fired all the same
    CHECK("t#t#t#.." == Run("#.#.#...", true) || "t##.t##." == Run("#.#.#...", true) || 3 == [&] { int n = 0; const std::string s = Run("#..#..#..", true); for (size_t i = 0; i < s.size(); i++) n += '#' == s[i] && (0 == i || '#' != s[i - 1]); return n; }());
    CHECK(".#####.." == Run(".#####..", false));
}

static void TestCrouch() {
    check::Case("going down for real, on CS2's own way down and up");
    Crouch c;
    const float dt = 1 / 90.0f;
    for (int i = 0; i < 50; i++) CHECK(!c.Step(true, 0.30f, 64, false, dt) && 0 == c.back);
    CHECK(c.Step(true, 0.40f, 64, false, dt) && 0 == c.back);
    // CS2's eyes go down in a fifth of a second, and what is added follows them at every step.
    for (float eyes = 64; eyes >= 46; eyes -= 1) { CHECK(c.Step(true, 0.55f, eyes, false, dt)); CHECK(fabsf(eyes + c.back - 64) < 0.01f); }
    for (int i = 0; i < 200; i++) CHECK(c.Step(true, 0.30f, 46, false, dt) && fabsf(c.back - 18) < 0.01f);      // no flicker at the edge
    CHECK(!c.Step(true, 0.20f, 46, false, dt) && fabsf(c.back - 18) < 0.01f);
    for (float eyes = 46; eyes <= 64; eyes += 1) { c.Step(true, 0.0f, eyes, false, dt); CHECK(fabsf(eyes + c.back - 64) < 0.01f); }
    CHECK(0 == c.back);
    // With the button CS2's crouch is seen as it is.
    for (float eyes = 64; eyes >= 46; eyes -= 1) { CHECK(!c.Step(true, 0.0f, eyes, true, dt)); CHECK(0 == c.back); }
    // Both, and then the button alone: no jump.
    for (int i = 0; i < 60; i++) { const float was = c.back; c.Step(true, 0.5f, 46, true, dt); CHECK(fabsf(c.back - was) < 1.2f); }
    CHECK(c.on && fabsf(c.back - 18) < 0.01f);
    for (int i = 0; i < 60; i++) { const float was = c.back; c.Step(true, 0.0f, 46, true, dt); CHECK(fabsf(c.back - was) < 1.2f); }
    CHECK(!c.on && c.back < 0.01f);
    // Nothing is known of where the feet are, or it is switched off.
    c.Step(true, 0.5f, 46, false, dt); CHECK(c.on); c.Step(true, 0.5f, -1, false, dt); CHECK(!c.on && 0 == c.back);
    CHECK(!c.Step(true, 0.5f, NAN, false, dt) && 0 == c.back); CHECK(!c.Step(false, 0.5f, 64, false, dt));
}

// A room to look into: a wall five metres ahead, and maybe one a foot before the eyes from `corner`
// to the right, or a pillar at `pillar`, a foot wide and two metres away.
struct Room { float corner = 99, pillar = 99; };
static float Depth(const Room & r, float eye, float tx, float) {
    float z = 5.0f;
    if (fabsf(eye + tx * 2.0f - r.pillar) < 0.15f) z = 2.0f;
    if (eye + tx * 0.3f > r.corner) z = 0.3f;
    return z;
}
static Found LookAt(const Room & r, float eye, const float from[3], const float way[3]) {
    Seen s[kPoints];
    for (int i = 0; i < kPoints; i++) {
        const float a = PointAt(i), x = from[0] + way[0] * a - eye, y = from[1] + way[1] * a, z = from[2] + way[2] * a;      // z is ahead
        if (z < 0.02f) continue;
        const float tx = x / z, ty = y / z;
        if (fabsf(tx) > 1.2f || fabsf(ty) > 1.2f) continue;
        s[i].inView = true; s[i].line = z; s[i].scene = Depth(r, eye, tx, ty);
    }
    return Follow(s, kPoints);
}
static void TestLine() {
    check::Case("where the barrel's line ends, and when nothing is told of it");
    CHECK(0 == PointAt(0) && fabsf(PointAt(1) - 0.3f) < 1e-5f && fabsf(PointAt(kPoints - 1) - kFurthest) < 0.01f);
    for (int i = 1; i < kPoints; i++) CHECK(PointAt(i) > PointAt(i - 1));
    const float ahead[3] = { 0, 0, 1 };
    Room open, corner, pillar;
    corner.corner = 0.03f;
    pillar.pillar = 0.6f;
    for (int e = 0; e < 2; e++) {
        const float eye = e ? 0.032f : -0.032f;
        const float right[3] = { 0.3f, -0.15f, 1.1f }, beside[3] = { -0.15f, -0.15f, 1.1f }, wide[3] = { 0.25f, -0.2f, 1.0f }, across[3] = { -0.57f, 0, 0.82f };
        Found f = LookAt(open, eye, right, ahead); CHECK(kSpot == f.sight && fabsf(f.along - 3.9f) < 0.12f);
        f = LookAt(corner, eye, right, ahead); CHECK(kBlind == f.sight);
        f = LookAt(corner, eye, beside, ahead); CHECK(kSpot == f.sight && fabsf(f.along - 3.9f) < 0.12f);
        f = LookAt(corner, eye, wide, across); CHECK(kBlind == f.sight);                    // it comes out into the open again, and that is not told either
        // seen, and its line goes behind the corner
        Room far1; far1.corner = 0.25f;
        const float left[3] = { 0.375f, -0.2f, 0.6f }, turned[3] = { 0.766f, 0, 0.643f };
        f = LookAt(far1, eye, left, turned); CHECK(kLost == f.sight);
        // past a pillar: the wall behind it is what is hit, and it is seen where the line comes out
        const float under[3] = { 0.0f, -0.2f, 0.5f }, past[3] = { 0.28f, 0, 0.96f };
        f = LookAt(pillar, eye, under, past); CHECK(kSpot == f.sight || kLost == f.sight);
    }
    // At a wall that is right before the barrel, at one far away, and into the sky.
    for (float wall : { 0.7f, 1.3f, 2.0f, 4.0f, 9.0f, 25.0f, 70.0f }) {
        Seen s[kPoints];
        for (int i = 0; i < kPoints; i++) { s[i].inView = true; s[i].line = 0.5f + PointAt(i); s[i].scene = wall; }
        const Found f = Follow(s, kPoints);
        CHECK(kSpot == f.sight && fabsf(f.along - (wall - 0.5f)) < 0.02f + 0.05f * wall);
    }
    Seen s[kPoints];
    for (int i = 0; i < kPoints; i++) { s[i].inView = true; s[i].line = 0.5f + PointAt(i); s[i].scene = 200; }
    CHECK(kFar == Follow(s, kPoints).sight);
    for (int i = 0; i < kPoints; i++) s[i].inView = false;
    CHECK(kUnknown == Follow(s, kPoints).sight && kUnknown == Follow(s, 0).sight);
    for (int i = 0; i < kPoints; i++) { s[i].inView = true; s[i].scene = NAN; }
    CHECK(kUnknown == Follow(s, kPoints).sight);

    check::Case("both eyes, and no flicker");
    Watch w;
    Found none, blind, spot; blind.sight = kBlind; spot.sight = kSpot; spot.along = 3;
    CHECK(!w.Known(0));
    w.Tell(1, spot, spot); CHECK(w.Known(1.1) && !w.Blind(1.1) && 3 == w.now.along);
    w.Tell(2, blind, spot); CHECK(!w.Blind(2) && kSpot == w.now.sight);                     // one eye sees it
    w.Tell(3, blind, blind); CHECK(w.Blind(3)); w.Tell(3.02, spot, spot); CHECK(w.Blind(3.02)); w.Tell(3.2, spot, spot); CHECK(!w.Blind(3.2));
    w.Tell(4, blind, none); CHECK(w.Blind(4)); CHECK(!w.Known(5));
    w.Tell(6, none, none); CHECK(!w.Known(6));

    check::Case("without the game's depth, by the arm alone");
    const float over[3] = { 20, 0, 6 }, side[3] = { 15, 22, -6 }, plain[3] = { 28, -8, -8 };
    CHECK(Reaches(over, 0) && Reaches(side, 0) && !Reaches(plain, 0));
    for (int d = 0; d < 360; d += 15) {                                                     // whichever way one looks
        const float a = (float)d * 0.0174532925f, c = cosf(a), n = sinf(a);
        const float p[3] = { plain[0] * c - plain[1] * n, plain[0] * n + plain[1] * c, plain[2] }, q[3] = { side[0] * c - side[1] * n, side[0] * n + side[1] * c, side[2] };
        CHECK(!Reaches(p, a) && Reaches(q, a));
    }
}

static void Put(unsigned char * at, float x, float y, float z) { const float v[3] = { x, y, z }; memcpy(at, v, sizeof(v)); }
static void TestLearner() {
    check::Case("which of CS2's values is the place, and which the direction");
    static unsigned char blocks[kSlots][kBlock];
    int have[kSlots] = { 0, kBlock, kBlock, 0, 0, kBlock };
    const auto Shot = [&](Learner & l, int i, bool twice, bool other) {
        memset(blocks, 0, sizeof(blocks));
        Place3 eyes; eyes.x = 100.0f + 37.0f * (float)i; eyes.y = 20.0f * (float)i; eyes.z = 64;
        const float pitch = (float)(i % 4), yaw = Turn(30.0f + 50.0f * (float)i);
        Put(blocks[1], other ? 5.0f : eyes.x, eyes.y, eyes.z);
        Put(blocks[2] + 8, pitch, yaw, 0);
        if (twice) Put(blocks[2] + 64, eyes.x, eyes.y, eyes.z);
        Put(blocks[5], eyes.x + 9, eyes.y, eyes.z);                                          // near, and not it
        return l.Add(blocks, have, eyes, pitch, yaw);
    };
    Learner l; Slot place, way;
    for (int i = 0; i < 3; i++) { CHECK(Shot(l, i, false, false)); CHECK(!l.Clear(place, way)); }
    CHECK(!Shot(l, 3, false, true));                                                         // somebody else's
    CHECK(Shot(l, 4, false, false) && l.Clear(place, way) && 1 == place.index && 0 == place.offset && 2 == way.index && 8 == way.offset);
    Learner same;                                                                            // never moved, never turned: nothing is certain
    for (int i = 0; i < 30; i++) Shot(same, 0, false, false);
    CHECK(!same.Clear(place, way));
    Learner two;                                                                             // the same place once more, but deep in a block: the first is the plain one
    for (int i = 0; i < 6; i++) Shot(two, i, true, false);
    CHECK(two.Clear(place, way) && 1 == place.index);
    Learner north;
    memset(blocks, 0, sizeof(blocks));
    CHECK(!north.Add(blocks, have, Place3(), 1, 2) && 0 == north.shots);
    // The first shot was the wrong one.
    Learner late;
    memset(blocks, 0, sizeof(blocks)); Place3 e; e.x = 900; Put(blocks[5] + 20, 900, 0, 0); Put(blocks[1] + 40, 3, 77, 0); CHECK(late.Add(blocks, have, e, 3, 77));
    for (int i = 0; i < 9; i++) Shot(late, i, false, false);
    CHECK(late.afresh > 0 && late.Clear(place, way) && 1 == place.index);
    CHECK(Learner::IsWay({ 0.0f, 1.0f, 0.0f }, 0, 90) && Learner::IsWay({ 5, -170, 0 }, 5, 190) && !Learner::IsWay({ 5, -160, 0 }, 5, 190) && !Learner::IsWay({ NAN, 1, 0 }, 0, 90));

    check::Case("no further than an arm");
    Place3 from, to; from.x = 5;
    const float near1[3] = { 30, -20, 4 }, far1[3] = { 90, 30, 0 }, bad[3] = { NAN, 0, 0 };
    CHECK(AtTheBarrel(from, near1, to) && 35 == to.x && -20 == to.y && 4 == to.z);
    CHECK(!AtTheBarrel(from, far1, to) && !AtTheBarrel(from, bad, to));
}

static void TestWords() {
    check::Case("what is said of it, short enough for one line of the menu");
    std::vector<std::string> all;
    for (int bits = 0; bits < 256; bits++) for (int p = -1; p <= 1; p++) {
        Standing s;
        s.on = 0 != (bits & 1); s.crashed = 0 != (bits & 2); s.hands = 0 != (bits & 4); s.playing = 0 != (bits & 8);
        s.asking = 0 != (bits & 16); s.addon = 0 != (bits & 32); s.knows = 0 != (bits & 64); s.moves = 0 != (bits & 128); s.picture = p;
        const std::string w = InWords(s);
        CHECK(w.size() > 20 && w.size() < 82);
        // It never claims more than is true.
        const bool moved = s.on && s.hands && s.playing && s.addon && s.knows && s.moves;
        CHECK(moved == (0 == w.find("Shots start at the barrel")));
        bool has = false; for (const std::string & o : all) has = has || o == w; if (!has) all.push_back(w);
    }
    CHECK(11 == all.size());
}

static void RunTests() { TestTag(); TestHello(); TestPose(); TestPull(); TestCrouch(); TestLine(); TestLearner(); TestWords(); }
CHECK_MAIN()
