// The player's own body: does it stay whole and stand where it should, whatever the head and the
// hands do? And do CS2's own characters, as far as one can be made up here, become one?

#include "check.h"
#include "../src/AfxHookSource2/MirvVrFigure.h"
#include "../src/AfxHookSource2/MirvVrGear.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

using namespace MirvVrFigure;

static float Any(float lo, float hi) { return lo + (hi - lo) * (float)rand() / (float)RAND_MAX; }

static Input Standing() {
    Input in;
    in.eyes[1] = 1.626f;
    in.hand[0].valid = in.hand[1].valid = true;
    in.hand[0].at[0] = -0.25f; in.hand[0].at[1] = 1.15f; in.hand[0].at[2] = -0.35f;
    in.hand[1].at[0] = 0.20f; in.hand[1].at[1] = 1.25f; in.hand[1].at[2] = -0.45f;
    in.hand[1].holds = kHeldRifle;
    return in;
}

// Everything is where a body can have it.
static bool Whole(const Build & b, const Input & in, const Pose & p, const char ** what) {
    *what = "";
    if (!p.valid) { *what = "no pose"; return false; }
    for (int i = 0; i < kBones; i++) {
        for (int k = 0; k < 12; k++) if (!(fabsf(p.bone[i][k]) < 1e4f)) { *what = "not a number"; return false; }
        const Turn3 & t = p.frame[i].turn;
        if (fabsf(Long(t.x) - 1) > 0.01f || fabsf(Long(t.y) - 1) > 0.01f || fabsf(Long(t.z) - 1) > 0.01f || fabsf(Dot(t.x, t.y)) > 0.01f || fabsf(Dot(t.y, t.z)) > 0.01f || Dot(Cross(t.x, t.y), t.z) < 0.98f) { *what = "a bone is bent out of shape"; return false; }
        // The movement takes the joint to where the frame says it is.
        const V3 & j = b.joint[i];
        const float * m = p.bone[i];
        const V3 at = Vec(m[0] * j.x + m[1] * j.y + m[2] * j.z + m[3], m[4] * j.x + m[5] * j.y + m[6] * j.z + m[7], m[8] * j.x + m[9] * j.y + m[10] * j.z + m[11]);
        if (Long(at - p.frame[i].at) > 0.002f) { *what = "a joint is not where its bone is"; return false; }
    }
    for (int s = 0; s < 2; s++) {
        const V3 hip = p.frame[Of(s, kThigh)].at, knee = p.frame[Of(s, kShin)].at, ankle = p.frame[Of(s, kFoot)].at;
        const float thigh = Long(b.joint[Of(s, kShin)] - b.joint[Of(s, kThigh)]), shin = Long(b.joint[Of(s, kFoot)] - b.joint[Of(s, kShin)]);
        if (fabsf(Long(knee - hip) - thigh) > 0.01f || fabsf(Long(ankle - knee) - shin) > 0.01f) { *what = "a leg has another length"; return false; }
        if (ankle.y < in.floor - 0.02f && in.eyes[1] - in.floor > 0.7f) { *what = "a foot is under the floor"; return false; }
        // Knees bend forwards.
        const V3 line = ankle - hip, off = (knee - hip) - line * (Dot(knee - hip, line) / (Dot(line, line) + 1e-6f));
        const float a = in.yaw * 3.14159265f / 180;
        const V3 ahead = Vec(-sinf(a), 0, -cosf(a));
        if (Long(off) > 0.06f && Dot(off, ahead) < -0.02f) { *what = "a knee bends backwards"; return false; }
    }
    return true;
}

static void Standing_() {
    const Build b = Ordinary();
    Body body;
    Pose p;
    Input in = Standing();
    const char * what;
    for (int i = 0; i < 120; i++) body.Solve(b, in, p);
    CHECK(Whole(b, in, p, &what));
    CHECK(fabsf(p.frame[Of(0, kFoot)].at.y - b.joint[Of(0, kFoot)].y) < 0.02f);
    CHECK(fabsf(p.frame[kPelvis].at.y - b.joint[kPelvis].y) < 0.02f);
    CHECK(body.steps <= 2);                  // nobody marches on the spot
    // The hands hold what the controllers are at.
    for (int s = 0; s < 2; s++) {
        const V3 palm = p.frame[Of(s, kHand)].at;
        CHECK(Long(palm - Vec(in.hand[s].at)) < 0.12f);
        const V3 elbow = p.frame[Of(s, kForearm)].at, shoulder = p.frame[Of(s, kUpperArm)].at;
        CHECK(elbow.y < shoulder.y + 0.05f);                 // it hangs
        CHECK((s ? 1.0f : -1.0f) * (elbow.x - palm.x) > -0.20f);
    }
    // Turned to any side it is the same body.
    for (int yaw = -180; yaw <= 180; yaw += 45) {
        Body other;
        Pose q;
        Input t = in;
        const float a = (float)yaw * 3.14159265f / 180;
        t.yaw = (float)yaw;
        for (int s = 0; s < 2; s++) { const float x = in.hand[s].at[0], z = in.hand[s].at[2]; t.hand[s].at[0] = cosf(a) * x + sinf(a) * z; t.hand[s].at[2] = -sinf(a) * x + cosf(a) * z; t.hand[s].turn[1] = sinf(a / 2); t.hand[s].turn[3] = cosf(a / 2); }
        for (int i = 0; i < 120; i++) other.Solve(b, t, q);
        CHECK(Whole(b, t, q, &what));
        for (int i = 0; i < kBones; i++) CHECK(fabsf(q.frame[i].at.y - p.frame[i].at.y) < 0.02f);
    }
}

// A controller that points ahead lies in the fist with its handle leaning up, by 45 to 75 degrees.
// Then the hand goes on where the forearm ends, and from the waist to the chest the wrist is bent
// no further than a wrist is.
static void Wrists() {
    const Build b = Ordinary();
    float worst = 0;
    for (int lean = 45; lean <= 75; lean += 15) for (float up = 1.00f; up < 1.26f; up += 0.05f) for (float ahead = -0.40f; ahead > -0.62f; ahead -= 0.09f) for (float out = 0.08f; out < 0.35f; out += 0.13f) {
        Body body;
        Pose p;
        Input in = Standing();
        in.hand[1].holds = kEmptyHand;
        for (int s = 0; s < 2; s++) {
            in.hand[s].at[0] = s ? out : -out; in.hand[s].at[1] = up; in.hand[s].at[2] = ahead;
            const float a = (float)lean * 3.14159265f / 360;
            in.hand[s].turn[0] = sinf(a); in.hand[s].turn[3] = cosf(a);
        }
        for (int i = 0; i < 60; i++) body.Solve(b, in, p);
        for (int s = 0; s < 2; s++) {
            const float bent = acosf(Clamp(Dot(p.frame[Of(s, kForearm)].turn.y, p.frame[Of(s, kHand)].turn.y), -1.0f, 1.0f)) * 57.29578f;
            if (bent > worst) worst = bent;
        }
    }
    printf("  wrists bent by %.0f degrees at most\n", worst);
    CHECK(worst < 72.0f);
}

static void Low() {
    const Build b = Ordinary();
    Pose p;
    const char * what;
    float knee = 0;
    for (float eyes = 1.75f; eyes > 0.35f; eyes -= 0.05f) {
        Body body;
        Input in = Standing();
        in.eyes[1] = eyes;
        for (int s = 0; s < 2; s++) in.hand[s].at[1] += eyes - 1.626f;
        for (int i = 0; i < 60; i++) body.Solve(b, in, p);
        if (!Whole(b, in, p, &what)) { printf("eyes at %.2f: %s\n", eyes, what); CHECK(false); }
        CHECK(p.frame[kPelvis].at.y > 0.15f);
        const float now = p.frame[Of(1, kShin)].at.z;
        if (eyes < 1.45f && eyes > 1.0f) CHECK(now < knee + 0.05f);      // further forward the lower it gets
        knee = now;
    }
}

static void Walking() {
    const Build b = Ordinary();
    const char * what;
    for (int way = 0; way < 4; way++) for (float speed = 0.5f; speed < 6.5f; speed += 1.5f) {
        Body body;
        Pose p;
        Input in = Standing();
        const float a = (float)way * 1.5707963f;
        float slid = 0, longest = 0, both = 0;
        V3 was[2] = {};
        bool stood[2] = {};
        const int frames = 700;
        for (int i = 0; i < frames; i++) {
            // As in the game: the room stays and the map goes by.
            in.mapAt[0] += sinf(a) * speed * in.dt; in.mapAt[1] -= cosf(a) * speed * in.dt;
            body.Solve(b, in, p);
            if (!Whole(b, in, p, &what)) { printf("walking %d at %.1f: %s\n", way, speed, what); CHECK(false); return; }
            for (int s = 0; s < 2; s++) {
                const V3 toe = p.frame[Of(s, kToes)].at, map = Vec(toe.x + in.mapAt[0], toe.y, toe.z + in.mapAt[1]);
                const bool stands = !body.foot[s].step;
                if (stands && stood[s] && i > 60) slid += Long(Vec(map.x - was[s].x, 0, map.z - was[s].z));
                was[s] = map; stood[s] = stands;
                const V3 off = p.frame[Of(s, kFoot)].at - p.frame[kPelvis].at;
                longest = fmaxf(longest, sqrtf(off.x * off.x + off.z * off.z));
            }
            if (body.foot[0].step && body.foot[1].step) both += 1;
        }
        const float gone = speed * in.dt * (float)frames;
        if (slid > 0.05f * gone || longest > 0.95f) printf("way %d at %.1f: slid %.2f of %.1f m, furthest %.2f, %u steps, %.0f%% in the air\n", way, speed, slid, gone, longest, body.steps, 100 * both / frames);
        CHECK(slid <= 0.05f * gone);         // a foot that stands, stands
        CHECK(longest <= 0.95f);
        CHECK((float)body.steps > gone / 1.6f && (float)body.steps < gone / 0.18f + 8);
        // And stops when the walking does.
        const unsigned then = body.steps;
        for (int i = 0; i < 200; i++) body.Solve(b, in, p);
        CHECK(body.steps - then <= 4);
    }
}

static void TurningOnTheSpot() {
    const Build b = Ordinary();
    const char * what;
    Body body;
    Pose p;
    Input in = Standing();
    for (int i = 0; i < 1080; i++) {
        in.yaw += 1.0f;
        body.Solve(b, in, p);
        if (!Whole(b, in, p, &what)) { printf("turning: %s\n", what); CHECK(false); return; }
    }
    CHECK(body.steps >= 12 && body.steps < 120);
    // Turned with the stick, thirty degrees at once: the map turns and the room does not.
    const unsigned then = body.steps;
    in.mapTurn += 0.5236f;
    for (int i = 0; i < 90; i++) { body.Solve(b, in, p); CHECK(Whole(b, in, p, &what)); }
    CHECK(body.steps > then && body.steps <= then + 4);
}

static void Lost() {
    const Build b = Ordinary();
    const char * what;
    Body body;
    Pose p, q;
    Input in = Standing();
    for (int i = 0; i < 60; i++) body.Solve(b, in, p);
    in.hand[0].valid = false;
    float most = 0;
    for (int i = 0; i < 120; i++) {
        q = p;
        body.Solve(b, in, p);
        CHECK(Whole(b, in, p, &what));
        most = fmaxf(most, Long(p.frame[Of(0, kHand)].at - q.frame[Of(0, kHand)].at));
    }
    CHECK(most < 0.10f);                     // it sinks and does not jump
    CHECK(p.frame[Of(0, kHand)].at.y < 1.10f);
    in.hand[0].valid = true;
    for (int i = 0; i < 60; i++) { q = p; body.Solve(b, in, p); most = fmaxf(most, Long(p.frame[Of(0, kHand)].at - q.frame[Of(0, kHand)].at)); }
    CHECK(most < 0.10f);
    CHECK(Long(p.frame[Of(0, kHand)].at - Vec(in.hand[0].at)) < 0.12f);
    // Off the ground and on it again.
    in.onGround = false;
    for (int i = 0; i < 60; i++) { in.floor -= 0.01f; body.Solve(b, in, p); CHECK(Whole(b, in, p, &what)); }
    in.onGround = true; in.floor = 0;
    for (int i = 0; i < 60; i++) { body.Solve(b, in, p); CHECK(Whole(b, in, p, &what)); }
}

static void Anything() {
    const Build b = Ordinary();
    const char * what;
    srand(7);
    for (int round = 0; round < 60; round++) {
        Body body;
        Pose p;
        Input in = Standing();
        for (int i = 0; i < 200; i++) {
            in.eyes[0] += Any(-0.03f, 0.03f); in.eyes[1] = Clamp(in.eyes[1] + Any(-0.03f, 0.03f), 0.75f, 2.0f); in.eyes[2] += Any(-0.03f, 0.03f);
            in.yaw += Any(-9, 9);
            in.mapTurn += Any(-0.05f, 0.05f);
            in.dt = Any(0.004f, 0.05f);
            in.down = Any(0.40f, 0.90f);
            in.onGround = rand() % 9 != 0;
            for (int s = 0; s < 2; s++) {
                Hand & h = in.hand[s];
                h.valid = rand() % 12 != 0;
                for (int k = 0; k < 3; k++) h.at[k] = in.eyes[k] + Any(-0.9f, 0.9f);
                float n = 0;
                for (int k = 0; k < 4; k++) { h.turn[k] = Any(-1, 1); n += h.turn[k] * h.turn[k]; }
                n = sqrtf(n) + 1e-6f;
                for (int k = 0; k < 4; k++) h.turn[k] /= n;
                h.holds = rand() % kHeldCount; h.squeeze = Any(0, 1); h.trigger = Any(0, 1);
            }
            body.Solve(b, in, p);
            if (!Whole(b, in, p, &what)) { printf("round %d, %d: %s\n", round, i, what); CHECK(false); return; }
        }
        // Rubbish in, nothing out, and no harm done after it.
        Input bad = in;
        bad.eyes[1] = NAN;
        body.Solve(b, bad, p);
        CHECK(!p.valid);
        bad = in;
        bad.hand[0].valid = true; bad.hand[0].at[0] = INFINITY;
        body.Solve(b, bad, p);
        CHECK(Whole(b, bad, p, &what));
        body.Solve(b, in, p);
        CHECK(Whole(b, in, p, &what));
    }
}

static void OurOwn() {
    using namespace MirvVrGear;
    for (int thing = kFigureT; thing <= kFigureCt; thing++) {
        Mesh m;
        std::vector<MirvVrGear::Skin> skin;
        MirvVrFigure::Build b;
        CHECK(BuildFigure(thing, m, skin, b));
        CHECK(m.vertices.size() == skin.size() && m.indices.size() > 60000 && m.indices.size() < 600000);
        size_t bad = 0, high = 0;
        for (size_t i = 0; i < skin.size(); i++) {
            float sum = 0;
            for (int k = 0; k < 4; k++) { sum += skin[i].share[k]; if (skin[i].bone[k] >= kBones || !(skin[i].share[k] >= 0)) bad++; }
            if (fabsf(sum - 1) > 0.001f) bad++;
            if (m.vertices[i].at[1] > 1.52f || m.vertices[i].at[1] < -0.002f) high++;
        }
        CHECK(0 == bad);
        CHECK(0 == high);                    // nothing round the eyes, nothing under the floor
        for (size_t i = 0; i < m.indices.size(); i++) if (m.indices[i] >= m.vertices.size()) bad++;
        CHECK(0 == bad);
        const Girth g = GirthOf(m, skin, b);
        CHECK(g.half > 0.15f && g.half < 0.20f && g.ahead > 0.11f && g.ahead < 0.17f && g.behind > 0.11f && g.behind < 0.17f && g.chest > 0.10f && g.chest < 0.18f);
        // What is stretched when it moves stays in one piece: no side of a triangle grows long.
        Body body;
        Pose p;
        Input in = Standing();
        in.eyes[1] = 1.15f; in.hand[0].at[1] = 0.8f; in.hand[1].at[1] = 1.3f;
        for (int i = 0; i < 90; i++) body.Solve(b, in, p);
        const auto moved = [&](uint32_t v) { V3 o = Vec(0, 0, 0); const float * at = m.vertices[v].at; for (int k = 0; k < 4; k++) { const float * r = p.bone[skin[v].bone[k]]; o = o + Vec(r[0] * at[0] + r[1] * at[1] + r[2] * at[2] + r[3], r[4] * at[0] + r[5] * at[1] + r[6] * at[2] + r[7], r[8] * at[0] + r[9] * at[1] + r[10] * at[2] + r[11]) * skin[v].share[k]; } return o; };
        float worst = 0;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) for (int k = 0; k < 3; k++) {
            const uint32_t x = m.indices[i + (size_t)k], y = m.indices[i + (size_t)(k + 1) % 3];
            const float before = Long(Vec(m.vertices[x].at) - Vec(m.vertices[y].at)), after = Long(moved(x) - moved(y));
            worst = fmaxf(worst, after - before);
        }
        if (worst > 0.05f) printf("thing %d is torn: %.3f\n", thing, worst);
        CHECK(worst < 0.05f);
    }
}

static void TestGrips() {
    check::Case("the fingers close on what is held, whatever the size of the hand");
    float worst = 0, loose = 0;
    for (int size = 0; size < 4; size++) for (int s = 0; s < 2; s++) for (int what = 0; what < kHeldCount; what++) for (int n = 0; n < 3; n++) {
        Build b = Ordinary();
        Scale(b, 0.88f + 0.11f * (float)size);
        Frame rest[kBones], now[15];
        Rest(b, rest);
        const V3 halves[3] = { Vec(0, 0, 0), Vec(0.013f, 0.110f, 0.031f), Vec(0.011f, 0.058f, 0.0165f) };
        if (kHeldMagazine == what && 0 == n) continue;
        if (kHeldMagazine != what && n && what != kEmptyHand && !HoldsGun(what)) continue;
        const V3 half = kHeldMagazine == what ? halves[n] : halves[0];
        const float squeeze = 0.5f * (float)n;
        CloseHand(b, rest, s, what, half, 0, squeeze, squeeze, now);
        const Grip g = GripOf(what, half, 0, squeeze, squeeze);
        const float palm = Long(b.joint[Finger(s, 2, 0)] - b.joint[Of(s, kHand)]), k0 = palm / kPalmLong;
        for (int f = 0; f < 5; f++) {
            float nearest = 1;
            int part = 0;
            V3 end = Vec(0, 0, 0);
            for (int j = 0; j < 3; j++) {
                const Frame & q = now[3 * f + j];
                CHECK(Sane(q.at) && fabsf(Long(q.turn.y) - 1) < 1e-3f && fabsf(Dot(q.turn.y, q.turn.z)) < 1e-3f);
                const V3 to = j < 2 ? b.joint[Finger(s, f, j + 1)] : b.tip[s][f];
                end = q.at + q.turn.Do(rest[Finger(s, f, j)].turn.Undo(to - rest[Finger(s, f, j)].at));
                if (j < 2) CHECK(Long(end - now[3 * f + j + 1].at) < 1e-4f);                     // no joint comes apart
                for (int i = 1; i <= 4; i++) {
                    const V3 p = Mix(q.at, end, 0.24f * (float)i), h = Vec(s ? -p.x : p.x, p.y - 0.80f * palm, p.z + 0.30f * palm);
                    // What is held, not the palm; the first part of a finger starts inside the hand.
                    for (int o = 1; o < g.solids; o++) { const float gap = Outside(g.solid[o], h) - Thick(f, j) * k0; if (gap < nearest) { nearest = gap; part = j * 10 + i; } }
                }
            }
            if (g.solids < 2 || (HoldsGun(what) && 1 == f)) continue;
            const bool feels = f ? g.feels[f - 1] : g.thumbFeels;
            if (!feels) continue;
            if (-nearest > worst) worst = -nearest;
            // The part next to the hand is soft and starts in it.
            const float in = part < 10 ? -0.0082f : -0.0064f;
            if (!(nearest > in)) printf("  hold %d, size %d, hand %d, finger %d, part %d: %.1f mm in\n", what, size, s, f, part, (double)nearest * -1000);
            CHECK(nearest > in);
            if ((kHeldRadio == what || kHeldMagazine == what || kHeldFront == what) && f < 4) { if (nearest > loose) loose = nearest; if (nearest > 0.006f) printf("  hold %d, size %d, hand %d, finger %d: %.1f mm off\n", what, size, s, f, (double)nearest * 1000); CHECK(nearest < 0.006f); }
        }
        if (HoldsGun(what)) {
            // The first finger is on the trigger and goes back with it.
            const Frame & q = now[5];
            const V3 p = q.at + q.turn.Do(rest[Finger(s, 1, 2)].turn.Undo(b.tip[s][1] - rest[Finger(s, 1, 2)].at));
            const V3 h = Vec(s ? -p.x : p.x, p.y - 0.80f * palm, p.z + 0.30f * palm);
            if (!(Long(h - g.trigger) < 0.022f)) printf("  hold %d, size %d: the finger is %.1f mm off the trigger\n", what, size, (double)Long(h - g.trigger) * 1000);
            CHECK(Long(h - g.trigger) < 0.022f);
        }
        if (kHeldRadio == what) {
            // Nothing lies over the display.
            Lying o;
            LyingIn(what, half, o);
            for (int f = 0; f < 5; f++) {
                const Frame & q = now[3 * f + 2];
                const V3 p = q.at + q.turn.Do(rest[Finger(s, f, 2)].turn.Undo(b.tip[s][f] - rest[Finger(s, f, 2)].at));
                const V3 d = o.turn.Undo(Vec(s ? -p.x : p.x, p.y - 0.80f * palm, p.z + 0.30f * palm) - o.at);
                CHECK(!(fabsf(d.x) < 0.018f && d.y > 0.015f && d.y < 0.033f && d.z < 0));
            }
        }
    }
    printf("  at most %.1f mm into what is held, and %.1f mm off it\n", (double)worst * 1000, (double)loose * 1000);

    check::Case("a finger off the trigger lies along the gun, and a thumb off everything stands up");
    for (int size = 0; size < 4; size++) for (int s = 0; s < 2; s++) for (int what : { (int)kEmptyHand, (int)kHeldRifle, (int)kHeldPistol }) for (int up = 0; up < 2; up++) {
        Build b = Ordinary();
        Scale(b, 0.88f + 0.11f * (float)size);
        Frame rest[kBones], now[15], held[15];
        Rest(b, rest);
        const V3 none = Vec(0, 0, 0);
        CloseHand(b, rest, s, what, none, 0, 1, 0, now, none, true, 0 != up);
        CloseHand(b, rest, s, what, none, 0, 1, 0, held);
        const Grip g = GripOf(what, none, 0, 1, 0, none, true, 0 != up);
        const float palm = Long(b.joint[Finger(s, 2, 0)] - b.joint[Of(s, kHand)]), k0 = palm / kPalmLong;
        const auto hold = [&](const V3 & p) { return Vec(s ? -p.x : p.x, p.y - 0.80f * palm, p.z + 0.30f * palm); };
        const auto tip = [&](const Frame * f, int finger) { const Frame & q = f[3 * finger + 2]; return hold(q.at + q.turn.Do(rest[Finger(s, finger, 2)].turn.Undo(b.tip[s][finger] - rest[Finger(s, finger, 2)].at))); };
        CHECK(tip(now, 1).y > tip(held, 1).y + 0.010f);                      // further ahead than on the trigger
        if (!(now[5].turn.y.y > 0.80f)) printf("  hold %d, size %d, hand %d: its end looks %.2f ahead\n", what, size, s, (double)now[5].turn.y.y);
        CHECK(now[5].turn.y.y > 0.80f);                                      // and straight
        if (HoldsGun(what)) {
            CHECK(!g.pulls);
            float in = 1;
            for (int j = 0; j < 3; j++) for (int i = 1; i <= 4; i++) {
                const Frame & q = now[3 + j];
                const V3 end = j < 2 ? now[4 + j].at : q.at + q.turn.Do(rest[Finger(s, 1, 2)].turn.Undo(b.tip[s][1] - rest[Finger(s, 1, 2)].at)), p = hold(Mix(q.at, end, 0.24f * (float)i));
                for (int o = 1; o < g.solids; o++) { const float gap = Outside(g.solid[o], p) - Thick(1, j) * k0; if (gap < in) in = gap; }
            }
            if (!(in > -0.006f && in < 0.012f)) printf("  hold %d, size %d, hand %d: the straight finger is %.1f mm from the gun\n", what, size, s, (double)in * 1000);
            CHECK(in > -0.006f && in < 0.012f);
        }
        if (kEmptyHand == what && up) CHECK(tip(now, 0).x > tip(held, 0).x + 0.03f);
        // The other three do as before.
        for (int k = 6; k < 15; k++) CHECK(Long(now[k].at - held[k].at) < 1e-5f);
    }

    check::Case("from one hold to the next without a jump");
    {
        const Build b = Ordinary();
        Body body;
        Pose pose;
        Input in = Standing();
        for (int i = 0; i < 60; i++) body.Solve(b, in, pose);
        float most = 0;
        for (int n = 0; n < 60 * kHeldCount; n++) {
            in.hand[0].holds = (n / 60) % kHeldRifle;
            const Pose was = pose;
            body.Solve(b, in, pose);
            for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) { const float moved = Long(pose.frame[Finger(0, f, j)].turn.y - was.frame[Finger(0, f, j)].turn.y); if (moved > most) most = moved; }
        }
        printf("  a finger turns by %.0f degrees a frame at most\n", (double)most * 57.3);
        CHECK(most < 0.80f);
    }
}

static void RunTests() {
    Standing_();
    Wrists();
    TestGrips();
    Low();
    Walking();
    TurningOnTheSpot();
    Lost();
    Anything();
    OurOwn();
}
CHECK_MAIN()
