// Tests for MirvVrRange.h, the practice range: what a shot hits, how plates swing, the score and
// the round against the clock.
#include "check.h"
#include "../src/AfxHookSource2/MirvVrRange.h"

using namespace AfxVrRange;

static Range r;
static Range::Sound g_heard;
static double g_now = 50.0;

// From a gun held at the eyes, at a point in the range.
static Hit ShootAt(float x, float y, float z) {
    const float from[3] = { 0.12f, 1.52f, -0.35f };
    float way[3] = { x - from[0], y - from[1], z - from[2] };
    const float n = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    for (int k = 0; k < 3; k++) way[k] /= n;
    return r.Shoot(from, way, g_now, g_heard);
}
static Hit ShootTarget(int i) { return kBoard == kTargets[i].kind ? ShootAt(kTargets[i].x, kBodyRings, DepthOf(i)) : ShootAt(kTargets[i].x, kHang - kDrop, DepthOf(i)); }
static Range::Sound Wait(double seconds) {
    Range::Sound last = Range::kSilent;
    for (const double end = g_now + seconds; g_now < end; ) { g_now += 1 / 90.0; const Range::Sound s = r.Step(1 / 90.0f, g_now); if (Range::kSilent != s) last = s; }
    return last;
}

static void TestRoom() {
    check::Case("everything stands in the room, and nothing in front of anything else");
    for (int i = 0; i < kCount; i++) {
        CHECK(fabsf(kTargets[i].x) + 0.3f < kHalfWide && DepthOf(i) < -3.0f && DepthOf(i) > -kEnd + 1.0f);
        r.Reset(1);
        const Hit h = ShootTarget(i);
        CHECK(i == h.target);
        CHECK_NEAR(h.at[2], DepthOf(i), 0.02f);
    }
    // Not from where a tall one or a kneeling one holds it either.
    for (float y = 0.9f; y < 1.9f; y += 0.1f) for (float x = -0.4f; x < 0.45f; x += 0.1f) for (int i = 0; i < kCount; i++) {
        r.Reset(1);
        const float to[3] = { kTargets[i].x, kBoard == kTargets[i].kind ? kBodyRings : kHang - kDrop, DepthOf(i) }, from[3] = { x, y, -0.4f };
        float way[3], n = 0;
        for (int k = 0; k < 3; k++) { way[k] = to[k] - from[k]; n += way[k] * way[k]; }
        for (int k = 0; k < 3; k++) way[k] /= sqrtf(n);
        CHECK(i == r.Along(from, way).target);
    }
    CHECK(kStart == kTargets[kStartPlate].kind && 1.45f == kHang);
}

static void TestHits() {
    check::Case("the rings of a board");
    CHECK(10 == PointsAt(0, kBodyRings) && 9 == PointsAt(0.04f, kBodyRings) && 8 == PointsAt(0, kBodyRings + 0.09f) && 7 == PointsAt(-0.15f, kBodyRings));
    CHECK(5 == PointsAt(0.21f, 0.80f) && 10 == PointsAt(0.02f, kHeadRings) && 8 == PointsAt(0.08f, 1.70f));
    CHECK(0 == PointsAt(0.24f, 1.0f) && 0 == PointsAt(0.12f, 1.62f) && 0 == PointsAt(0, 1.73f) && 0 == PointsAt(0.15f, 0.40f));

    check::Case("a shot past everything is on the wall, and says which");
    r.Reset(1);
    Hit h = ShootAt(0.1f, 2.3f, -kEnd);
    CHECK(-1 == h.target && 3 == h.wall && 0 == h.points && Range::kSilent == g_heard);
    CHECK_NEAR(h.at[2], -kEnd, 0.001f);
    h = ShootAt(kHalfWide, 1.0f, -6.0f);
    CHECK(1 == h.wall);
    CHECK_NEAR(h.at[0], kHalfWide, 0.001f);
    CHECK(2 == ShootAt(0, 0, -4.0f).wall && 2 == ShootAt(0, kHigh, -4.0f).wall && 3 == ShootAt(0, 1.5f, kBackWall).wall);
    CHECK(5 == r.score.misses && 0 == r.score.hits);
    // Straight up, and a gun that is through the wall.
    const float up[3] = { 0, 1, 0 }, out[3] = { 5.0f, 1.5f, 0 }, aside[3] = { 1, 0, 0 };
    float from[3] = { 0, 1, 0 };
    CHECK_NEAR(r.Along(from, up).along, kHigh - 1.0f, 0.001f);
    CHECK(0.0f == r.Along(out, aside).along);

    check::Case("a plate rings and swings, and comes to rest");
    r.Reset(1);
    h = ShootTarget(0);
    CHECK(0 == h.target && Range::kDing == g_heard && 1 == r.score.hits && 0 == r.score.points);
    float most = 0, crossings = 0, was = 0;
    for (int i = 0; i < 90; i++) { Wait(0.01); most = fmaxf(most, r.swing[0].angle); if (was * r.swing[0].angle < 0) crossings++; was = r.swing[0].angle; }
    CHECK(most > 0.5f && most < 1.3f && crossings >= 1);
    CHECK(0.0f == r.swing[1].angle);
    Wait(14.0);
    CHECK(0.0f == r.swing[0].angle && 0.0f == r.swing[0].speed);
    // Many at once never throw it over its bar.
    for (int i = 0; i < 30; i++) { r.swing[0].Push(6.5f); Wait(0.05); CHECK(fabsf(r.swing[0].angle) <= 1.35f); }
    Swing s; s.Push(6.5f); s.Step(5.0f); CHECK(s.angle == s.angle && fabsf(s.angle) <= 1.35f);

    check::Case("a plate that hangs aside is hit where it is, not where it was");
    r.Reset(1);
    r.swing[0].angle = 0.8f;
    CHECK(0 != ShootAt(kTargets[0].x, kHang - kDrop - 0.10f, DepthOf(0)).target);
    CHECK(0 == ShootAt(kTargets[0].x, kHang - kDrop * cosf(0.8f), DepthOf(0) - kDrop * sinf(0.8f)).target);

    check::Case("a board counts its points, and holes stay on it");
    r.Reset(1);
    h = ShootTarget(5);
    CHECK(5 == h.target && 10 == h.points && 10 == r.score.points && Range::kSilent == g_heard);
    CHECK(5 == r.marks[0].target);
    CHECK_NEAR(r.marks[0].v, kBodyRings, 0.01f);
    CHECK_NEAR(r.score.lastYards, 17.0f, 0.6f);
    for (int i = 0; i < 3 * kMostMarks; i++) ShootTarget(5);
    CHECK(r.nextMark == 3 * kMostMarks + 1);
}

static void TestRound() {
    check::Case("a round: three, two, one, then each that is lit");
    r.Reset(7);
    ShootTarget(4);
    ShootTarget(kStartPlate);
    CHECK(kCounting == r.score.state && Range::kDing == g_heard && 0 == r.score.hits && 0 == r.score.points && 0 == r.score.misses);
    CHECK(3 == r.score.count && std::string("Starts in 3") == NextInWords(r.score) && std::string("Get ready") == LastInWords(r.score));
    CHECK(Range::kTick == Wait(1.1) && 2 == r.score.count);
    CHECK(Range::kTick == Wait(1.0) && 1 == r.score.count && -1 == r.lit);
    CHECK(Range::kGo == Wait(1.0) && kRunning == r.score.state && r.lit >= 0);
    int was = -1, seen = 0;
    for (int i = 0; i < kRoundTargets; i++) {
        CHECK(r.lit >= 0 && r.lit < kStartPlate && r.lit != was);
        CHECK(kRoundTargets - i == r.score.left);
        was = r.lit;
        seen |= 1 << was;
        Wait(0.5);
        if (3 == i) { ShootTarget(0 == was ? 1 : 0); CHECK(was == r.lit && 1 == r.score.wrong); ShootAt(0, 2.5f, -kEnd); CHECK(2 == r.score.wrong); }
        ShootTarget(was);
    }
    CHECK(kDone == r.score.state && Range::kEnd_ == g_heard && 0 == r.score.left && -1 == r.lit);
    CHECK(seen & (seen - 1));
    CHECK(r.score.time > 4.9f && r.score.time < 5.3f && r.score.best == r.score.time && r.score.newBest);
    CHECK(kRoundTargets + 1 == r.score.hits && 1 == r.score.misses);

    check::Case("the best time stays, and shooting on changes neither");
    const float best = r.score.best;
    ShootTarget(2);
    CHECK(kDone == r.score.state && best == r.score.time);
    ShootTarget(kStartPlate);
    Wait(3.2);
    for (int i = 0; i < kRoundTargets; i++) { Wait(1.0); ShootTarget(r.lit); }
    CHECK(kDone == r.score.state && r.score.time > best && r.score.best == best && !r.score.newBest);

    check::Case("the blue plate starts over at any time, and a round nobody plays ends");
    ShootTarget(kStartPlate);
    Wait(3.5);
    ShootTarget(kStartPlate);
    CHECK(kCounting == r.score.state && -1 == r.lit && kRoundTargets == r.score.left);
    Wait(3.5);
    CHECK(kRunning == r.score.state);
    Wait(61.0);
    CHECK(kFree == r.score.state && -1 == r.lit && r.score.best == best);
    // Every start of the dice is a round.
    for (unsigned seed = 0; seed < 200; seed++) {
        r.Reset(seed);
        ShootTarget(kStartPlate);
        Wait(3.1);
        for (int i = 0; i < kRoundTargets; i++) { const int lit = r.lit; CHECK(lit >= 0 && lit < kStartPlate); ShootTarget(lit); CHECK(lit != r.lit); }
        CHECK(kDone == r.score.state);
    }
}

static void TestPlace() {
    check::Case("where the room stands: out and in again, and turned by the stick");
    Place p;
    p.at[0] = 1.0f; p.at[1] = -1.6f; p.at[2] = 2.0f; p.yaw = 0.7f;
    const float some[3] = { 0.8f, 1.2f, -5.0f };
    float room[3], back[3];
    p.Out(some, room);
    p.In(room, back);
    for (int k = 0; k < 3; k++) CHECK_NEAR(back[k], some[k], 1e-4f);
    // Ahead is the way somebody looks who is turned to the left by that much.
    const float ahead[3] = { 0, 0, -1 };
    float a[3];
    p.Out(ahead, a);
    CHECK_NEAR(a[0] - p.at[0], -sinf(0.7f), 1e-5f);
    CHECK_NEAR(a[2] - p.at[2], -cosf(0.7f), 1e-5f);
    float way[3];
    const float w[3] = { a[0] - p.at[0], 0, a[2] - p.at[2] };
    p.Way(w, way);
    CHECK_NEAR(way[2], -1.0f, 1e-5f);
    // Whoever turns round keeps standing where they stood.
    const float head[3] = { 0.4f, 0.1f, 1.5f };
    float in[3], after[3];
    p.In(head, in);
    p.Turn(0.5f, head);
    p.In(head, after);
    CHECK_NEAR(in[0], after[0], 1e-4f);
    CHECK_NEAR(in[2], after[2], 1e-4f);
    CHECK_NEAR(p.yaw, 1.2f, 1e-6f);
}

static void TestWhen() {
    check::Case("only in the match it was started for");
    When w;
    CHECK(!w.Step(true, "de_dust2"));
    w.wanted = true;
    CHECK(!w.Step(false, "") && !w.Step(true, "") && !w.Step(false, "de_dust2") && w.Step(true, "de_dust2") && !w.Step(false, "de_dust2") && w.Step(true, "de_dust2"));
    CHECK(!w.Step(false, "") && w.Step(true, "de_dust2"));
    CHECK(!w.Step(true, "de_nuke") && !w.wanted && !w.Step(true, "de_dust2"));

    check::Case("where the gun was before its shot was heard of");
    Aims aims;
    Aims::One o;
    CHECK(!aims.Before(1.0, o));
    const float way[3] = { 0, 0, -1 };
    for (int i = 0; i < 100; i++) { const float at[3] = { (float)i, 0, 0 }; aims.Add(10.0 + i * 0.011, at, way); }
    CHECK(aims.Before(10.0 + 97.5 * 0.011, o) && 97.0f == o.from[0]);
    CHECK(aims.Before(0.0, o) && 68.0f == o.from[0]);
    aims.Clear();
    CHECK(!aims.Before(20.0, o));
}

static void TestWords() {
    check::Case("the words on the wall");
    Score s;
    CHECK("0.0" == Clock(0) && "9.4" == Clock(9.4f) && "59.9" == Clock(59.9f) && "1:00.0" == Clock(59.96f) && "2:05.3" == Clock(125.3f));
    CHECK("Shoot when you are ready" == LastInWords(s) && "Shoot the blue plate for 10 targets on time" == NextInWords(s));
    s.lastTarget = -1; CHECK("Missed" == LastInWords(s));
    s.lastTarget = 0; s.lastYards = 6.8f; CHECK("Steel plate, 7 yards" == LastInWords(s));
    s.lastTarget = 4; s.lastPoints = 10; CHECK("Bullseye, 10 points, 7 yards" == LastInWords(s));
    s.lastPoints = 8; CHECK("Board, 8 points, 7 yards" == LastInWords(s));
    s.state = kRunning; s.left = 4; CHECK("Shoot the lit one, 4 left" == NextInWords(s));
}

static void TestBird() {
    check::Case("knock, knock, knock");
    Range r;
    r.Reset(5);
    const float gun[3] = { 0.2f, 1.3f, 0.0f };
    const auto at = [&](float x, float y, float z, double now) {
        float way[3] = { x - gun[0], y - gun[1], z - gun[2] };
        const float l = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        for (float & w : way) w /= l;
        Range::Sound sound;
        r.Shoot(gun, way, now, sound);
        return sound;
    };
    at(-2.2f, 1.2f, kBackWall, 1); CHECK("Knock" == LastInWords(r.score));
    at(-2.2f, 1.2f, kBackWall, 9); CHECK("Knock" == LastInWords(r.score));               // the first is long ago
    at(-2.0f, 1.0f, kBackWall, 10); CHECK("Knock knock" == LastInWords(r.score) && !r.bird.out);
    CHECK(Range::kGobble == at(-2.4f, 0.5f, kBackWall, 11)); CHECK("Who's there?" == LastInWords(r.score) && r.bird.out);
    CHECK(0 == r.score.hits && 0 == r.score.misses && 0 == r.nextMark);
    // The wall beside the door is a wall.
    at(1.5f, 1.2f, kBackWall, 12); CHECK(1 == r.score.misses && 1 == r.nextMark);

    check::Case("and round it goes");
    bool stood = false, passed = false;
    float nearest = 9, seconds = 0;
    const float dt = 1.0f / 90.0f;
    float bx = r.bird.x, bz = r.bird.z;
    for (; r.bird.out && seconds < 90; seconds += dt) {
        r.Step(dt, 12 + seconds);
        const Bird & b = r.bird;
        if (!b.out) break;
        // Never closer to the player than arm's length and a step, through the wall only by its door, never a leap.
        if (b.z < kBackWall) nearest = std::min(nearest, sqrtf(b.x * b.x + b.z * b.z));
        CHECK(fabsf(b.x) < kHalfWide - 0.4f);
        CHECK(b.z < kBackWall - 0.3f || (b.x > kDoorHinge + 0.3f && b.x < kDoorHinge + kDoorWide - 0.3f && (b.door > 0.55f || b.z > kBackWall)));
        CHECK(sqrtf((b.x - bx) * (b.x - bx) + (b.z - bz) * (b.z - bz)) < 0.02f);
        bx = b.x; bz = b.z;
        if (b.fan > 0.95f) { stood = true; CHECK(fabsf(sinf(b.yaw - atan2f(b.x, b.z))) < 0.2f && cosf(b.yaw - atan2f(b.x, b.z)) > 0); }
        if (b.z < 0 && !passed) {
            // Shot at, it hops and nothing else happens.
            passed = true;
            const int hits = r.score.hits, misses = r.score.misses, marks = r.nextMark;
            CHECK(Range::kGobble == at(b.x, 0.44f, b.z, 12 + seconds)); CHECK("Gobble gobble" == LastInWords(r.score));
            CHECK(hits == r.score.hits && misses == r.score.misses && marks == r.nextMark);
            r.Step(dt, 12 + seconds); CHECK(r.bird.up > 0.0f && r.bird.out);
        }
    }
    CHECK(stood && passed && nearest > 1.5f && seconds > 20 && seconds < 60 && 0.0f == r.bird.up);
    for (int i = 0; i < 900; i++) r.Step(dt, 100 + i * dt);
    CHECK(0.0f == r.bird.door);

    check::Case("not while the clock runs");
    r.Reset(5);
    at(kTargets[kStartPlate].x, kHang - kDrop, DepthOf(kStartPlate), 200);
    CHECK(kCounting == r.score.state);
    for (int i = 0; i < 4; i++) at(-2.2f, 1.2f, kBackWall, 201 + i * 0.1);
    CHECK(!r.bird.out && 4 == r.score.misses);
}

static void RunTests() { TestRoom(); TestHits(); TestRound(); TestPlace(); TestWhen(); TestWords(); TestBird(); }
CHECK_MAIN()
