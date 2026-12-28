#pragma once

// CS2's own scenes with characters in them, stood in. While a team is being picked CS2 puts a
// terrorist and a counter-terrorist in the map and points a camera at them; when a match begins
// and when the teams switch sides it does the same with the whole team. On a flat screen that is
// a film. In a headset a camera that moves by itself makes people sick, so here the player is
// put on one spot and stays there, with their head free: in front of the two characters while
// they pick, and at the eyes of their own character when the teams come on.
//
// Every character has a mark in the map, and CS2 writes on it whose character it is. That is
// compared with the player's own number and nothing else is done with it.
//
// No Windows and no engine here, so that it can be tried against a made-up one.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <vector>

namespace AfxVrStage {

// ---------------------------------------------------------------------------------
// What a thing in the game's list is
// ---------------------------------------------------------------------------------

enum Kind { kOther = 0, kSelectT, kSelectCt, kIntroT, kIntroCt, kCharacter, kRules };

inline Kind KindOf(const char * name) {
    if (!name) return kOther;
    if (strstr(name, "TeamSelectTerroristPosition")) return kSelectT;
    if (strstr(name, "TeamSelectCounterTerroristPosition")) return kSelectCt;
    // Five against five, two against two, and one more kind of match have marks of their own.
    if (strstr(name, "IntroTerroristPosition")) return kIntroT;
    if (strstr(name, "IntroCounterTerroristPosition")) return kIntroCt;
    if (strstr(name, "CSGO_TeamPreviewModel")) return kCharacter;
    if (strstr(name, "C_CSGameRulesProxy")) return kRules;
    return kOther;
}

// Reads memory that may not be there. False, and nothing is known.
typedef bool (*Reader)(const void * from, void * to, size_t size);

// The name Microsoft's compiler keeps beside the functions of every class, which is how a
// character that exists on the player's own computer alone can be told from others: the game's
// network has no name for it. Only read, each step of it checked.
inline bool ClassName(Reader read, const void * functions, char (&out)[96]) {
    const unsigned char * locator = nullptr;
    struct { uint32_t is, offset, constructor, type, bases, self; } l = {};
    out[0] = 0;
    if (!functions || !read((const unsigned char *)functions - sizeof(void *), &locator, sizeof(locator)) || !locator
        || !read(locator, &l, sizeof(l)) || 1 != l.is || 0 == l.type || 0 == l.self) return false;
    const unsigned char * type = locator - l.self + l.type;
    size_t n = 0;
    for (; n + 1 < sizeof(out); n++) {
        if (!read(type + 2 * sizeof(void *) + n, &out[n], 1)) { out[0] = 0; return false; }
        if (!out[n]) break;
        if ((unsigned char)out[n] < 32 || (unsigned char)out[n] > 126) { out[0] = 0; return false; }
    }
    out[n] = 0;
    return 0 == strncmp(out, ".?A", 3);
}

// ---------------------------------------------------------------------------------
// What is there
// ---------------------------------------------------------------------------------

struct Mark {
    Kind kind = kOther;
    float at[3] = {}, yaw = 0.0f;
    int ordinal = 0;
    bool mine = false;              // CS2 says that this one is the player's own
};

struct Character {
    float at[3] = {}, yaw = 0.0f;   // its feet, as far as CS2 says
    int team = 0;                   // 2 T, 3 CT, by its model; 0: that does not tell
    bool eyesKnown = false;
    float eyes[3] = {};             // where the animation has them
};

struct Camera { bool known = false; float at[3] = {}, yaw = 0.0f; };

struct Seen {
    bool rulesKnown = false;        // whether the next one means anything
    bool intro = false;             // CS2 says that the teams are coming on
    std::vector<Mark> marks;
    std::vector<Character> characters;      // in the order CS2 has them
};

const float kEyeHeight = 64.0f;     // CS2's own, standing

inline float Away(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
inline float Turned(float degrees) { while (degrees > 180.0f) degrees -= 360.0f; while (degrees < -180.0f) degrees += 360.0f; return degrees; }
inline float YawTo(const float from[3], const float to[3]) { return atan2f(to[1] - from[1], to[0] - from[0]) * 57.2957795f; }
inline bool Sane(const float p[3]) { for (int k = 0; k < 3; k++) if (!(p[k] > -32768.0f && p[k] < 32768.0f)) return false; return true; }

// Eyes that are where eyes can be, for a character standing there.
inline bool SaneEyes(const float at[3], const float eyes[3]) {
    return Sane(eyes) && Away(at, eyes) < 400.0f && eyes[2] - at[2] > 36.0f && eyes[2] - at[2] < 84.0f;
}

inline void EyesOf(const Character & c, float out[3]) {
    for (int k = 0; k < 3; k++) out[k] = c.eyesKnown ? c.eyes[k] : c.at[k];
    if (!c.eyesKnown) out[2] += kEyeHeight;
}

// Where to be, and which way "ahead" is.
struct Spot { float at[3] = {}, yaw = 0.0f; };

// ---------------------------------------------------------------------------------
// Picking a side
// ---------------------------------------------------------------------------------

struct Pair {
    float feet[2][3] = {};          // T, CT: the floor under each one's head
    bool ctOnTheLeft = false;       // as the player sees them
    Spot spot;
};

inline const Mark * MarkOf(const Seen & s, Kind kind) { for (const Mark & m : s.marks) if (kind == m.kind) return &m; return nullptr; }

// The two characters to pick from, and where to stand in front of them. False unless CS2 has
// both of them there and it is clear which is which.
inline bool FindPair(const Seen & s, const Camera & camera, Pair & out) {
    const Mark * marks[2] = { MarkOf(s, kSelectT), MarkOf(s, kSelectCt) };
    if (!marks[0] || !marks[1]) return false;
    const Character * who[2] = {};
    for (int side = 0; side < 2; side++) {
        float best = 400.0f;
        for (const Mark & m : s.marks) {
            if ((0 == side ? kSelectT : kSelectCt) != m.kind) continue;
            for (const Character & c : s.characters) {
                const bool told = 0 != c.team;
                if (told && c.team != 2 + side) continue;
                // One whose model does not tell goes by the mark it stands on, and nothing further off.
                const float away = Away(c.at, m.at);
                if (away < (told ? best : (std::min)(best, 16.0f))) { best = away; who[side] = &c; }
            }
        }
        if (!who[side]) return false;
    }
    if (who[0] == who[1]) return false;

    Pair p;
    float eyes[2][3], middle[3];
    for (int side = 0; side < 2; side++) {
        EyesOf(*who[side], eyes[side]);
        p.feet[side][0] = eyes[side][0]; p.feet[side][1] = eyes[side][1]; p.feet[side][2] = who[side]->at[2];
        if (!Sane(p.feet[side])) return false;
    }
    const float apart = Away(eyes[0], eyes[1]);
    if (!(apart > 16.0f && apart < 600.0f)) return false;
    for (int k = 0; k < 3; k++) middle[k] = 0.5f * (p.feet[0][k] + p.feet[1][k]);

    // On the side CS2's camera is on, which is the one it was all built to be seen from. Without
    // it, on the side they both look to.
    float way[2] = {}, room = 400.0f;
    const float back = camera.known ? Away(camera.at, middle) : 0.0f;
    if (camera.known && Sane(camera.at) && back > 40.0f && back < 1500.0f && fabsf(camera.at[2] - middle[2]) < 400.0f) {
        way[0] = (camera.at[0] - middle[0]) / back; way[1] = (camera.at[1] - middle[1]) / back;
        room = back;
    } else {
        for (int side = 0; side < 2; side++) { way[0] += cosf(who[side]->yaw / 57.2957795f); way[1] += sinf(who[side]->yaw / 57.2957795f); }
        const float l = sqrtf(way[0] * way[0] + way[1] * way[1]);
        if (!(l > 0.5f)) return false;
        way[0] /= l; way[1] /= l;
    }
    // Square to the two of them, so that neither is nearer, unless that camera is off to one side.
    const float square[2] = { -(eyes[1][1] - eyes[0][1]) / apart, (eyes[1][0] - eyes[0][0]) / apart }, along = square[0] * way[0] + square[1] * way[1];
    if (fabsf(along) > 0.7f) { way[0] = along > 0.0f ? square[0] : -square[0]; way[1] = along > 0.0f ? square[1] : -square[1]; }
    // Two and a half yards, and further off when they are wide apart. Never behind CS2's camera,
    // where there may be a wall.
    const float off = (std::min)((std::max)(90.0f, apart * 0.8f), (std::max)(room, 60.0f));
    p.spot.at[0] = middle[0] + way[0] * off;
    p.spot.at[1] = middle[1] + way[1] * off;
    p.spot.at[2] = middle[2] + kEyeHeight;
    p.spot.yaw = YawTo(p.spot.at, middle);
    // Left of straight ahead, seen from there.
    const float ct[2] = { p.feet[1][0] - middle[0], p.feet[1][1] - middle[1] };
    p.ctOnTheLeft = -way[0] * ct[1] + way[1] * ct[0] > 0.0f;
    if (!Sane(p.spot.at)) return false;
    out = p;
    return true;
}

// Which of the two a hand points at: 2 T, 3 CT, 0 neither. In the room, in metres, up is y. A
// person is an upright post as wide as their shoulders, which is easy to hit and hard to miss.
inline int PointedAt(const float from[3], const float way[3], const float feet[2][3], float & distance) {
    int hit = 0;
    float best = 0.55f;
    for (int side = 0; side < 2; side++) {
        const float * f = feet[side];
        // Level with the floor first: how far along the hand's line it comes nearest to the post.
        const float flat = way[0] * way[0] + way[2] * way[2];
        if (!(flat > 1e-4f)) continue;
        const float t = ((f[0] - from[0]) * way[0] + (f[2] - from[2]) * way[2]) / flat;
        if (!(t > 0.2f && t < 30.0f)) continue;
        const float x = from[0] + way[0] * t - f[0], y = from[1] + way[1] * t - f[1], z = from[2] + way[2] * t - f[2];
        const float beside = sqrtf(x * x + z * z);
        if (y < -0.35f || y > 2.25f || beside > best) continue;
        best = beside; distance = t; hit = 2 + side;
    }
    return hit;
}

// The sign in front of the player says the same in words, and has what cannot be pointed at.
const int kSignWidth = 1024, kSignHeight = 400;
enum Choice { kNone = -1, kAuto = 0, kWatch = 1, kT = 2, kCt = 3 };
struct Box { int x, y, w, h; Choice is; };

inline Box SignBox(int i, bool ctOnTheLeft) {
    static const Box boxes[4] = { { 40, 108, 462, 128, kT }, { 522, 108, 462, 128, kCt }, { 40, 256, 462, 84, kAuto }, { 522, 256, 462, 84, kWatch } };
    Box b = boxes[i & 3];
    if (ctOnTheLeft && i < 2) b.is = kT == b.is ? kCt : kT;
    return b;
}

inline Choice HitSign(float u, float v, bool ctOnTheLeft) {
    const float x = u * (float)kSignWidth, y = v * (float)kSignHeight;
    for (int i = 0; i < 4; i++) {
        const Box b = SignBox(i, ctOnTheLeft);
        if (x >= (float)b.x && x < (float)(b.x + b.w) && y >= (float)b.y && y < (float)(b.y + b.h)) return b.is;
    }
    return kNone;
}

// ---------------------------------------------------------------------------------
// The teams coming on
// ---------------------------------------------------------------------------------

// Whether that is what the characters are there for, on a game that does not say so itself.
inline bool ComingOn(const Seen & s) {
    for (const Character & c : s.characters) for (const Mark & m : s.marks)
        if ((kIntroT == m.kind || kIntroCt == m.kind) && Away(c.at, m.at) < 40.0f && fabsf(c.at[2] - m.at[2]) < 80.0f) return true;
    return false;
}

enum How { kNotFound = 0, kByMark, kByOrder };

// The player's own character, and its eyes. `team` is the player's side now, 2 or 3.
inline How FindMine(const Seen & s, const Camera & camera, int team, Spot & out) {
    const Kind kind = 2 == team ? kIntroT : kIntroCt;
    if (2 != team && 3 != team) return kNotFound;

    // A map has more than one place for this, and the same player may still be written on the
    // marks of another one: the right one has somebody standing there.
    const Character * who = nullptr;
    How how = kNotFound;
    for (const Mark & m : s.marks) {
        if (kind != m.kind || !m.mine) continue;
        // Marks on one and the same place say nothing about who is who by where they are. There
        // the characters are in the order of the marks' own numbers.
        bool shared = false;
        for (const Mark & other : s.marks) shared = shared || (&other != &m && kind == other.kind && other.ordinal != m.ordinal && Away(other.at, m.at) < 8.0f);
        if (!shared) {
            float best = 40.0f;
            for (const Character & c : s.characters) if (Away(c.at, m.at) < best) { best = Away(c.at, m.at); who = &c; how = kByMark; }
        } else {
            std::vector<int> before;
            for (const Mark & other : s.marks) if (kind == other.kind && other.ordinal < m.ordinal && Away(other.at, m.at) < 8.0f) before.push_back(other.ordinal);
            std::sort(before.begin(), before.end());
            size_t skip = (size_t)(std::unique(before.begin(), before.end()) - before.begin());
            for (const Character & c : s.characters) {
                if (Away(c.at, m.at) > 40.0f) continue;
                if (0 == skip--) { who = &c; how = kByOrder; break; }
            }
            // All of them on one spot, and nothing to tell where each one really stands.
            if (who && !who->eyesKnown) { who = nullptr; how = kNotFound; }
        }
        if (who) break;
    }
    if (!who) return kNotFound;

    Spot spot;
    EyesOf(*who, spot.at);
    // The way it stands. When that is nowhere near CS2's camera, which they all look at, the
    // number means something else and the camera is what to go by.
    spot.yaw = Turned(who->yaw);
    if (camera.known && Sane(camera.at) && Away(camera.at, spot.at) > 30.0f) {
        const float to = YawTo(spot.at, camera.at);
        if (fabsf(Turned(to - spot.yaw)) > 75.0f) spot.yaw = to;
    }
    // Just outside the face, or its inside would be all there is to see.
    const float ahead = who->eyesKnown ? 5.0f : 9.0f;
    spot.at[0] += cosf(spot.yaw / 57.2957795f) * ahead;
    spot.at[1] += sinf(spot.yaw / 57.2957795f) * ahead;
    if (!Sane(spot.at) || !(spot.yaw >= -360.0f && spot.yaw <= 360.0f)) return kNotFound;
    out = spot;
    return how;
}

// ---------------------------------------------------------------------------------
// One thing after another
// ---------------------------------------------------------------------------------

// Going from one place to another behind a short blink, which is the calm way to be moved.
struct Stage {
    enum State { kOff = 0, kPicking, kComingOn };
    enum Did { kNothing = 0, kStandThere, kLetGo };

    struct Input {
        double now = 0.0;
        bool wanted = false;        // the setting, and a match in the headset
        bool window = false;        // CS2 wants something pointed at
        bool pair = false;
        Pair two;
        bool teams = false;         // the teams are coming on, and CS2 has put them there
        How mine = kNotFound;
        Spot eyes;
        Camera camera;              // CS2's own, wherever the player stands
    };

    State state = kOff;             // what the player is in now
    Spot spot;
    Pair two;
    How mine = kNotFound;
    float dark = 0.0f;              // 0 open eyes, 1 closed
    State next = kOff;              // what they are on the way to
    double since = 0.0, last = 0.0, lastSeen = 0.0;

    bool On() const { return kOff != state; }

    Did Step(const Input & in) {
        const float dt = (float)(std::min)((std::max)(in.now - last, 0.0), 0.1);
        last = in.now;

        State want = kOff;
        if (in.wanted && in.teams && !in.window) want = kComingOn;
        else if (in.wanted && in.pair && in.window) want = kPicking;
        // Nowhere to go to: everything stays as CS2 has it.
        if (kComingOn == want && kComingOn != state && kNotFound == in.mine && !(in.camera.known && Sane(in.camera.at))) want = state;
        // What is not seen for a moment is still there: the list is read a few times a second.
        if (kOff != want) lastSeen = in.now;
        else if (in.wanted && kOff != state && in.now - lastSeen < 0.3) want = state;

        // CS2 needs a moment to put its characters into their poses, and only then are their eyes
        // where they will be.
        if (want != next) { next = want; since = in.now; }
        const bool ready = kOff == want || in.now - since >= (kPicking == want ? 0.10 : kNotFound == in.mine ? 0.80 : 0.25);
        // CS2 cut to another place: behind another blink, there too.
        bool moved = false;
        if (want == state && kPicking == state && in.pair) moved = Away(in.two.spot.at, spot.at) > 60.0f || fabsf(in.two.spot.at[2] - spot.at[2]) > 40.0f;
        if (want == state && kComingOn == state && kNotFound == mine) {
            if (kNotFound != in.mine) moved = true;
            else if (in.camera.known && Sane(in.camera.at)) moved = Away(in.camera.at, spot.at) > 250.0f;
        }

        const bool change = want != state || moved;
        dark += (change ? dt / 0.12f : -dt / 0.35f);
        dark = (std::min)((std::max)(dark, 0.0f), 1.0f);
        if (!change || dark < 1.0f || !ready) return kNothing;

        if (kOff == want) { state = kOff; mine = kNotFound; return kLetGo; }
        if (kPicking == want) {
            if (!in.pair) return kNothing;
            two = in.two;
            spot = two.spot;
        } else if (kNotFound != in.mine) {
            mine = in.mine;
            spot = in.eyes;
        } else {
            // Nobody there who is surely the player. CS2's own view then, but one that holds still.
            mine = kNotFound;
            for (int k = 0; k < 3; k++) spot.at[k] = in.camera.at[k];
            spot.yaw = in.camera.yaw;
        }
        state = want;
        return kStandThere;
    }

    // Straight out, without a blink: the map is gone, or the headset is.
    void Stop() { *this = Stage(); }
};

} // namespace AfxVrStage
