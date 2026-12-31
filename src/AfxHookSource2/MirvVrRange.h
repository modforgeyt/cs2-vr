#pragma once

// The practice range: a room of our own with steel plates that swing and boards with rings on
// them. Where everything stands, what a shot hits, how a plate swings, the holes, the score and
// the round against the clock.
//
// It only ever stands in the player's own offline match, round the player: nothing in it is the
// game's, nobody else sees it, and it knows nothing about anyone.
//
// Metres, with nought on the floor where the player stands: x right, y up, and the lanes along
// -z. No Windows and no game in here. Tested in tests/test-range.cpp.

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <string>

namespace AfxVrRange {

const float kHalfWide = 4.5f, kBackWall = 2.6f, kEnd = 25.6f, kHigh = 3.4f;     // the room: to each side, back, ahead and up
const float kYard = 0.9144f;

enum Kind { kPlate, kBoard, kStart };
struct Target { Kind kind; float x, yards; };
// The blue plate that starts a round is the last one.
const Target kTargets[] = {
    { kPlate, -1.55f, 7.0f }, { kPlate, 0.95f, 9.0f }, { kPlate, -0.60f, 14.0f }, { kPlate, 2.75f, 13.0f },
    { kBoard, 2.55f, 7.5f }, { kBoard, -2.55f, 17.0f }, { kBoard, 1.05f, 23.0f },
    { kStart, -3.05f, 5.0f },
};
const int kCount = (int)(sizeof(kTargets) / sizeof(kTargets[0])), kStartPlate = kCount - 1;
inline float DepthOf(int target) { return -kTargets[target].yards * kYard; }

// Of a plate: how high it hangs, and its middle under that. Of a board: where its rings are. The
// models in MirvVrGear are made to these.
const float kHang = 1.45f, kDrop = 0.17f, kPlateRadius = 0.15f, kPlateHalf = 0.006f;
const float kBodyRings = 1.18f, kHeadRings = 1.615f, kBoardHalf = 0.005f;

// The score, hung over the lanes and leaning to the player.
const float kScoreWide = 3.2f, kScoreHigh = 0.80f, kScoreUp = 2.72f, kScoreAway = 6.2f, kScoreLean = 8.0f;
const int kScorePixelsWide = 1536, kScorePixelsHigh = 384;

// The door behind the player.
const float kDoorHinge = -2.7f, kDoorWide = 1.0f, kDoorHigh = 2.1f;

// Where the room stands in the player's own: a point on the floor and the way the lanes run.
struct Place {
    float at[3] = {};
    float yaw = 0;                       // radians, 0 along -z and more to the left
    void Out(const float in[3], float out[3]) const {
        const float c = cosf(yaw), s = sinf(yaw);
        out[0] = at[0] + c * in[0] + s * in[2]; out[1] = at[1] + in[1]; out[2] = at[2] - s * in[0] + c * in[2];
    }
    void In(const float room[3], float out[3]) const {
        const float d[3] = { room[0] - at[0], room[1] - at[1], room[2] - at[2] };
        Way(d, out);
    }
    void Way(const float room[3], float out[3]) const {
        const float c = cosf(yaw), s = sinf(yaw), x = room[0], z = room[2];
        out[0] = c * x - s * z; out[1] = room[1]; out[2] = s * x + c * z;
    }
    // The player turned round by the stick: the room goes round them.
    void Turn(float radians, const float about[3]) {
        const float c = cosf(radians), s = sinf(radians), x = at[0] - about[0], z = at[2] - about[2];
        at[0] = about[0] + c * x + s * z;
        at[2] = about[2] - s * x + c * z;
        yaw += radians;
    }
};

// What rings count, on a board: `u` right and `v` up from its foot.
inline int PointsAt(float u, float v) {
    const float body = sqrtf(u * u + (v - kBodyRings) * (v - kBodyRings)), head = sqrtf(u * u + (v - kHeadRings) * (v - kHeadRings));
    const bool onBody = fabsf(u) <= 0.225f && v >= 0.74f && v <= 1.46f;
    const bool onNeck = fabsf(u) <= 0.150f && v >= 1.445f && v <= 1.505f;
    const bool onHead = fabsf(u) <= 0.085f && v >= 1.485f && v <= 1.715f;
    if (!onBody && !onNeck && !onHead) return 0;
    if (head <= 0.060f) return 10;
    if (onHead) return 8;
    return body <= 0.020f ? 10 : body <= 0.055f ? 9 : body <= 0.110f ? 8 : body <= 0.165f ? 7 : 5;
}

struct Hit {
    int target = -1;                     // or the room itself
    int points = 0;                      // of a board
    float along = 0;                     // how far from the gun
    float at[3] = {};                    // in the range
    float u = 0, v = 0;                  // on the target: of a plate from its middle, of a board from its foot
    int wall = 0;                        // of the room: 1 a side, 2 floor or ceiling, 3 the end
};

// A plate on its hooks: a pendulum that loses its swing.
struct Swing {
    float angle = 0, speed = 0;          // radians, the bottom away from the player
    void Push(float how) { speed += how; if (speed > 9.0f) speed = 9.0f; }
    void Step(float dt) {
        if (!(dt > 0.0f)) return;
        if (dt > 0.25f) dt = 0.25f;
        for (int n = (int)(dt / 0.004f) + 1, i = 0; i < n; i++) {
            const float t = dt / (float)n;
            speed += (-46.0f * sinf(angle) - 1.15f * speed) * t;
            angle += speed * t;
        }
        if (angle > 1.35f) { angle = 1.35f; if (speed > 0) speed *= -0.3f; }
        if (angle < -1.35f) { angle = -1.35f; if (speed < 0) speed *= -0.3f; }
        if (fabsf(angle) < 0.002f && fabsf(speed) < 0.01f) angle = speed = 0;
    }
};

// Where a shot left something to see.
struct Mark { int target = -2; float at[3] = {}, u = 0, v = 0; int wall = 0; };
const int kMostMarks = 64;

// Three shots at the door are a knock, and somebody comes to look: once round the player, far enough
// from them, with a stop in front, and home again. It does nobody harm, and shots do it none. It is in
// nobody's way either: for the targets, what is shot goes on behind it.
struct Bird {
    bool out = false;
    int knocks = 0;
    float x = 0, z = 0, yaw = 0;         // yaw as in Place: 0 looks along the lanes, more is to the left
    float walked = 0, fan = 0, door = 0, up = 0;     // metres; 0 to 1; 0 to 1; metres over the floor
    bool Knock(double now) {
        if (out) return false;
        if (now - knockedAt > 6.0) knocks = 0;
        knockedAt = now;
        if (++knocks < 3) return false;
        knocks = 0;
        out = true;
        leg = 1; at = 0; stood = 0; walked = 0; fan = 0; up = rise = 0;
        x = Way(0)[0]; z = Way(0)[1];
        yaw = Towards(1);
        return true;
    }
    void Hop() { if (up <= 0.0f) rise = 2.3f; }
    void Step(float dt) {
        if (!(dt > 0.0f)) return;
        if (dt > 0.1f) dt = 0.1f;
        const bool byTheDoor = out && (leg <= 2 || leg >= kWay - 1);
        door += ((byTheDoor ? 1.0f : 0.0f) - door) * (1.0f - expf(-dt * 5.0f));
        if (!byTheDoor && door < 0.002f) door = 0.0f;
        if (!out) return;
        rise -= 9.8f * dt;
        up += rise * dt;
        if (up <= 0.0f) { up = 0.0f; rise = 0.0f; }
        // It shows its tail while it stands before the player.
        const bool shows = kStop == leg && at >= Length(leg) && stood < 5.0f;
        fan += ((shows ? 1.0f : 0.0f) - fan) * (1.0f - expf(-dt * 4.0f));
        float to = Towards(leg);
        if (shows) { stood += dt; to = atan2f(x, z); }           // at them
        else if (door > 0.6f || !byTheDoor) {
            const float by = 0.75f * dt;
            at += by; walked += by;
            const float all = Length(leg), t = at < all ? at / all : 1.0f;
            x = Way(leg - 1)[0] + (Way(leg)[0] - Way(leg - 1)[0]) * t;
            z = Way(leg - 1)[1] + (Way(leg)[1] - Way(leg - 1)[1]) * t;
            if (at >= all && (kStop != leg || stood >= 5.0f)) { at = 0; if (++leg == kWay) { out = false; fan = 0; return; } to = Towards(leg); }
        }
        float turn = to - yaw;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        yaw += turn * (1.0f - expf(-dt * 6.0f));
    }
    // Whether a line comes to it before that far.
    bool Struck(const float from[3], const float way[3], float before) const {
        if (!out) return false;
        const float balls[2][3] = { { 0.44f, 0.0f, 0.22f }, { 0.78f, -0.20f, 0.09f } };      // how high, how far back, how big
        for (const auto & b : balls) {
            const float o[3] = { x + sinf(yaw) * b[1] - from[0], up + b[0] - from[1], z + cosf(yaw) * b[1] - from[2] };
            const float along = o[0] * way[0] + o[1] * way[1] + o[2] * way[2];
            if (along > 0.0f && along < before && o[0] * o[0] + o[1] * o[1] + o[2] * o[2] - along * along < b[2] * b[2]) return true;
        }
        return false;
    }
    static const int kWay = 11, kStop = 4;
    static const float * Way(int i) {
        static const float way[kWay][2] = { { -2.2f, 2.95f }, { -2.2f, 1.7f }, { -2.35f, 0.2f }, { -2.0f, -2.2f }, { -0.55f, -3.4f },
            { 1.7f, -3.2f }, { 2.7f, -1.4f }, { 2.6f, 0.8f }, { 0.9f, 1.95f }, { -2.1f, 1.6f }, { -2.2f, 2.95f } };
        return way[i];
    }
private:
    static float Length(int leg) { const float a = Way(leg)[0] - Way(leg - 1)[0], b = Way(leg)[1] - Way(leg - 1)[1]; return sqrtf(a * a + b * b); }
    static float Towards(int leg) { return atan2f(-(Way(leg)[0] - Way(leg - 1)[0]), -(Way(leg)[1] - Way(leg - 1)[1])); }
    int leg = 1;
    float at = 0, stood = 0, rise = 0;
    double knockedAt = -100.0;
};

const int kRoundTargets = 10;
enum State { kFree, kCounting, kRunning, kDone };

struct Score {
    int hits = 0, misses = 0, points = 0;
    State state = kFree;
    int count = 0;                       // 3, 2, 1 before a round
    int left = 0;                        // targets still to hit in it
    int wrong = 0;                       // shots in it that did not hit the lit one
    float time = 0, best = 0;            // seconds; 0 is none yet
    bool newBest = false;
    int lastTarget = -2, lastPoints = 0;         // -2 is nothing shot at yet, -1 a miss, -3 the bird, -4 the door with the knocks as points
    float lastYards = 0;
    bool operator==(const Score & o) const {
        return hits == o.hits && misses == o.misses && points == o.points && state == o.state && count == o.count && left == o.left && wrong == o.wrong
            && time == o.time && best == o.best && newBest == o.newBest && lastTarget == o.lastTarget && lastPoints == o.lastPoints && lastYards == o.lastYards;
    }
};

inline std::string Clock(float seconds) {
    char text[32];
    const int tenths = (int)(seconds * 10.0f + 0.5f);
    if (tenths >= 600) snprintf(text, sizeof(text), "%d:%02d.%d", tenths / 600, tenths / 10 % 60, tenths % 10);
    else snprintf(text, sizeof(text), "%d.%d", tenths / 10, tenths % 10);
    return text;
}
// What the last shot did, in words.
inline std::string LastInWords(const Score & s) {
    char text[80];
    if (-2 == s.lastTarget) return "Shoot when you are ready";
    if (-1 == s.lastTarget) return "Missed";
    if (-3 == s.lastTarget) return "Gobble gobble";
    if (-4 == s.lastTarget) return 1 == s.lastPoints ? "Knock" : 2 == s.lastPoints ? "Knock knock" : "Who's there?";
    const int yards = (int)(s.lastYards + 0.5f);
    if (kStartPlate == s.lastTarget) return "Get ready";
    if (kPlate == kTargets[s.lastTarget].kind) snprintf(text, sizeof(text), "Steel plate, %d yards", yards);
    else snprintf(text, sizeof(text), "%s, %d %s, %d yards", 10 == s.lastPoints ? "Bullseye" : "Board", s.lastPoints, 1 == s.lastPoints ? "point" : "points", yards);
    return text;
}
// And what there is to do.
inline std::string NextInWords(const Score & s) {
    char text[80];
    switch (s.state) {
    case kCounting: snprintf(text, sizeof(text), "Starts in %d", s.count); return text;
    case kRunning: snprintf(text, sizeof(text), "Shoot the lit one, %d left", s.left); return text;
    case kDone: return s.newBest ? "Best time yet! Blue plate: again" : "Done. Blue plate: again";
    default: snprintf(text, sizeof(text), "Shoot the blue plate for %d targets on time", kRoundTargets); return text;
    }
}

struct Range {
    Swing swing[kCount];
    Mark marks[kMostMarks];
    int nextMark = 0;
    Score score;
    int lit = -1;                        // the one to shoot now
    unsigned dice = 0x2545f491u;
    double startsAt = 0, began = 0, shotAt = 0;
    Bird bird;
    enum Sound { kSilent, kDing, kTick, kGo, kEnd_, kGobble };

    void Reset(unsigned seed) {
        for (Swing & s : swing) s = Swing();
        for (Mark & m : marks) m = Mark();
        nextMark = 0;
        score = Score();
        lit = -1;
        bird = Bird();
        dice = seed ? seed : 0x2545f491u;
    }

    // What a line from there comes to first. The way is as long as one.
    Hit Along(const float from[3], const float way[3]) const {
        Hit best;
        best.along = 1e9f;
        // The room, from the inside.
        const float low[3] = { -kHalfWide, 0.0f, -kEnd }, high[3] = { kHalfWide, kHigh, kBackWall };
        for (int k = 0; k < 3; k++) {
            if (fabsf(way[k]) < 1e-6f) continue;
            const float t = ((way[k] > 0 ? high[k] : low[k]) - from[k]) / way[k];
            if (t < best.along) { best.along = t; best.wall = 0 == k ? 1 : 1 == k ? 2 : 3; }
        }
        if (best.along < 0.0f) best.along = 0.0f;                // a gun held through the wall
        for (int i = 0; i < kCount; i++) {
            const Target & t = kTargets[i];
            float o[3] = { from[0] - t.x, from[1], from[2] - DepthOf(i) }, d[3] = { way[0], way[1], way[2] };
            const bool board = kBoard == t.kind;
            if (!board) {
                // Into the plate, which is turned round its hooks.
                const float c = cosf(swing[i].angle), s = sinf(swing[i].angle), y = o[1] - kHang, z = o[2];
                o[1] = c * y + s * z; o[2] = c * z - s * y;
                const float dy = d[1], dz = d[2];
                d[1] = c * dy + s * dz; d[2] = c * dz - s * dy;
            }
            if (fabsf(d[2]) < 1e-6f) continue;
            const float along = ((o[2] > 0 ? 1.0f : -1.0f) * (board ? kBoardHalf : kPlateHalf) - o[2]) / d[2];
            if (along <= 0.0f || along >= best.along) continue;
            const float u = o[0] + along * d[0], v = o[1] + along * d[1] + (board ? 0.0f : kDrop);
            const int points = board ? PointsAt(u, v) : 0;
            if (board ? 0 == points : u * u + v * v > kPlateRadius * kPlateRadius) continue;
            best.along = along;
            best.target = i;
            best.points = points;
            best.u = u; best.v = v;
            best.wall = 0;
        }
        for (int k = 0; k < 3; k++) best.at[k] = from[k] + best.along * way[k];
        return best;
    }

    // One shot. `sound` is what is to be heard of it.
    Hit Shoot(const float from[3], const float way[3], double now, Sound & sound) {
        const Hit h = Along(from, way);
        sound = kSilent;
        shotAt = now;
        if (kFree == score.state || kDone == score.state) {
            // Neither counts, and neither leaves a hole.
            if (bird.Struck(from, way, h.along)) { bird.Hop(); score.lastTarget = -3; sound = kGobble; return h; }
            if (3 == h.wall && h.at[2] > 0.0f && h.at[1] < kDoorHigh && h.at[0] > kDoorHinge && h.at[0] < kDoorHinge + kDoorWide && !bird.out) {
                score.lastTarget = -4;
                score.lastPoints = bird.Knock(now) ? 3 : bird.knocks;
                if (bird.out) sound = kGobble;
                return h;
            }
        }
        Mark & m = marks[nextMark++ % kMostMarks];
        m.target = h.target; m.wall = h.wall; m.u = h.u; m.v = h.v;
        for (int k = 0; k < 3; k++) m.at[k] = h.at[k];
        const bool plate = h.target >= 0 && kBoard != kTargets[h.target].kind;
        if (plate) { swing[h.target].Push(way[2] < 0 ? 6.5f : -6.5f); sound = kDing; }
        score.lastTarget = h.target;
        score.lastPoints = h.points;
        score.lastYards = h.along / kYard;
        if (kStartPlate == h.target) {
            // Neither a hit nor a miss: a switch.
            score.state = kCounting;
            score.count = 3;
            score.hits = score.misses = score.points = score.wrong = 0;
            score.time = 0;
            score.left = kRoundTargets;
            score.newBest = false;
            startsAt = now + 3.0;
            lit = -1;
            return h;
        }
        if (h.target >= 0) { score.hits++; score.points += h.points; } else score.misses++;
        if (kRunning == score.state) {
            if (h.target >= 0 && h.target == lit) {
                if (0 == --score.left) {
                    score.time = Tenths((float)(now - began));
                    score.newBest = 0.0f == score.best || score.time < score.best;
                    if (score.newBest) score.best = score.time;
                    score.state = kDone;
                    lit = -1;
                    sound = kEnd_;
                } else Light();
            } else score.wrong++;
        }
        return h;
    }

    // Once a frame. Says what is to be heard.
    Sound Step(float dt, double now) {
        for (Swing & s : swing) s.Step(dt);
        bird.Step(dt);
        if (kCounting == score.state) {
            const double wait = startsAt - now;
            if (wait <= 0.0) {
                score.state = kRunning;
                score.count = 0;
                began = shotAt = now;
                lit = -1;
                Light();
                return kGo;
            }
            const int count = (int)wait + 1 > 3 ? 3 : (int)wait + 1;
            if (count != score.count) { score.count = count; return kTick; }
        } else if (kRunning == score.state) {
            score.time = Tenths((float)(now - began));
            // Somebody who went away.
            if (now - shotAt > 60.0) { score.state = kFree; score.time = 0; score.left = 0; lit = -1; }
        }
        return kSilent;
    }

    static float Tenths(float seconds) { return floorf(seconds * 10.0f + 0.5f) / 10.0f; }

private:
    // The next one: any but the same again.
    void Light() {
        dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5;
        const int pick = (int)(dice % (unsigned)(kStartPlate - (lit >= 0 ? 1 : 0)));
        lit = lit >= 0 && pick >= lit ? pick + 1 : pick;
    }
};

// Where the gun was a moment ago. The game says that a shot was fired a few frames after it was,
// and by then the hand has jumped with it.
struct Aims {
    struct One { double at = -1.0; float from[3] = {}, way[3] = {}; };
    static const int kMany = 32;
    One all[kMany];
    int next = 0;
    void Add(double now, const float from[3], const float way[3]) {
        One & o = all[next++ % kMany];
        o.at = now;
        for (int k = 0; k < 3; k++) { o.from[k] = from[k]; o.way[k] = way[k]; }
    }
    // The newest that is at least that old, or else the oldest there is.
    bool Before(double when, One & out) const {
        const One * best = nullptr, * oldest = nullptr;
        for (const One & o : all) {
            if (o.at < 0.0) continue;
            if (!oldest || o.at < oldest->at) oldest = &o;
            if (o.at <= when && (!best || o.at > best->at)) best = &o;
        }
        if (!best) best = oldest;
        if (!best) return false;
        out = *best;
        return true;
    }
    void Clear() { for (One & o : all) o = One(); next = 0; }
};

// Whether the range is what the player is standing in: only in the match that it was started for.
// Another map, a server or CS2's own menu ends it for good.
struct When {
    bool wanted = false;                 // the starter was asked for it
    std::string level;
    bool Step(bool playing, const std::string & now) {
        if (!wanted) return false;
        if (level.empty()) { if (!playing || now.empty()) return false; level = now; }
        else if (!now.empty() && now != level) wanted = false;
        return wanted && playing;
    }
};

} // namespace AfxVrRange
