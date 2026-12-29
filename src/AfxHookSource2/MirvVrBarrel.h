#pragma once

// Shots that start at the end of the barrel and go where it points.
//
// CS2 fires from the player's eyes. In a headset the gun is half a yard beside them, and over a
// wall or round a corner the eyes see nothing but the wall. A private server with the VR add-on
// can start the shot at the gun instead. This is what that needs on the player's side: how the
// two agree on it, when the trigger may go, what can be seen of where the gun points, and which
// of the numbers in CS2's own call are the place and the direction.
//
// Nothing is moved until it is certain. Whatever is not clear leaves the shot at the eyes, with
// the aim as it is without all this.
//
// Free of Windows, of CS2 and of the headset, so that it can be tried without them.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace AfxVrBarrel {

// --- the server's sign ---------------------------------------------------------------------

// The add-on answers by the short tag beside the player's name. The second one, which looks the
// same on the scoreboard, says that this player's shots can start at the gun now. The third means
// that too, for a CS2 that loses the space on the way. They are in no other place than here.
enum Tag { kNoTag = 0, kVr, kVrFromTheGun };
inline Tag ReadTag(const char * tag) {
    if (!tag) return kNoTag;
    if (0 == strcmp(tag, "VR")) return kVr;
    if (0 == strcmp(tag, "VR ") || 0 == strcmp(tag, "VR+")) return kVrFromTheGun;
    return kNoTag;
}

// --- where the barrels are, for the server ---------------------------------------------------

// From the game's own eyes, along the map's axes and in its units, like the hands.
struct Barrels {
    bool there[2] = { false, false };        // left, right
    float at[2][3] = {};
    int hand = 1;                            // the next shot comes out of this one
    bool along = false;                      // and CS2's aim is parallel to that barrel right now
    // As the server is told it: 0 right, 1 left, and two more when the shot may start at the gun.
    int Number() const { return (0 == hand ? 1 : 0) + (along && there[hand] ? 2 : 0); }
};

// --- the trigger -------------------------------------------------------------------------

// The server has to know where the gun is before the shot reaches it. So a pull says so first,
// and is passed on one frame later. One that is over by then still counts.
struct Pull {
    bool was = false, waits = false, down = false;
    // Returns whether the button is down for CS2. `tell`: say where the gun is, now.
    bool Step(bool wanted, bool first, bool & tell) {
        tell = false;
        if (waits) { waits = false; down = true; was = wanted; return true; }
        if (wanted && !was && first && !down) { tell = waits = true; was = true; return false; }
        was = wanted;
        return down = wanted;
    }
    void Reset() { *this = Pull(); }
};

// --- crouching for real --------------------------------------------------------------------

// Somebody who goes down behind a wall takes only their eyes along: CS2's body stands there as
// before, with its head over the wall for everybody to see. So CS2 is told to crouch as well.
// Its own eyes then go down too, and that much is taken out again, or the floor would come up twice.
struct Crouch {
    bool on = false;
    float back = 0.0f;                       // how much to put on top, in the map's units
    // `down`: how far the head is below where it stands, in metres. `eyes`: how high CS2 has its
    // eyes over its feet, or less than 0 if that is not known.
    bool Step(bool wanted, float down, float eyes, bool button, float dt) {
        const float standing = 64.0f, most = 18.5f;
        const bool known = eyes > 30.0f && eyes < 80.0f;
        if (!wanted || !known) on = false;
        else if (!on && down > 0.36f) on = true;
        else if (on && down < 0.26f) on = false;
        const float drop = !known ? 0.0f : eyes > standing ? 0.0f : standing - eyes > most ? most : standing - eyes;
        // On the way up again as well, for as long as CS2 is not up yet. A crouch with the button
        // is the player's wish to see the world from lower down, so it is left alone.
        float want = on || (back > 0.01f && !button) ? drop : 0.0f;
        const float step = 90.0f * dt;
        // Never faster than CS2 itself goes down, except to follow it.
        if (button && fabsf(want - back) > step) want = want > back ? back + step : back - step;
        back = want;
        return on;
    }
};

// --- what can be seen of where the gun points ----------------------------------------------------

// Points along the barrel's line are held against what the game drew at the same place in the
// picture. From that comes where the line ends, and whether the gun is behind something.
const int kPoints = 40;
const float kFurthest = 80.0f;               // metres

// How far along the line each point is: close together near the gun.
inline float PointAt(int i) {
    if (i <= 0) return 0.0f;
    const float first = 0.30f;
    return first * powf(kFurthest / first, (float)(i - 1) / (float)(kPoints - 2));
}

struct Seen { bool inView = false; float scene = 0.0f, line = 0.0f; };       // both as depths, in metres

enum Sight {
    kUnknown = 0,        // nothing is known of it
    kBlind,              // the gun is behind something: the player is not to be told anything
    kLost,               // the gun is seen, and its line goes behind something
    kFar,                // the line meets nothing within reach
    kSpot,               // it ends at `along`
};
struct Found { Sight sight = kUnknown; float along = 0.0f; };

inline Found Follow(const Seen * points, int count) {
    Found out;
    const auto slack = [](float depth) { return 0.05f + 0.02f * depth; };
    int last = -1;
    bool behind = false;
    for (int i = 0; i < count; i++) {
        const Seen & p = points[i];
        if (!p.inView || !(p.scene > 0.0f) || !(p.line > 0.02f)) continue;
        const float room = p.scene - p.line;
        if (last < 0) {
            // The first of them that is seen at all: the gun itself, or where its line comes into view.
            if (room < -slack(p.line)) { out.sight = kBlind; return out; }
            last = i;
            continue;
        }
        if (behind) {
            if (room >= 0.0f) behind = false;           // out again on the other side
            last = i;
            continue;
        }
        if (room < 0.0f) {
            const Seen & q = points[last];
            // A line that ends at a wall has that wall there. One that goes behind a pillar has
            // the pillar well in front of it.
            const float nearest = q.line < p.line ? q.line : p.line;
            if (p.scene > 0.80f * nearest - 0.15f) {
                const float before = q.scene - q.line > 0.0f ? q.scene - q.line : 0.0f;
                // Not on past the wall when the point before it looked at something far behind.
                const float share = before / (before - room);
                const float a = PointAt(last), b = PointAt(i);
                float along = a + (b - a) * share;
                if (before > 4.0f * -room + 0.5f) along = b + (b - a) * room / (p.line - q.line > 0.01f ? p.line - q.line : 0.01f);
                out.sight = kSpot;
                out.along = along < a ? a : along > b ? b : along;
                return out;
            }
            behind = true;
        }
        last = i;
    }
    if (last < 0) return out;
    out.sight = behind ? kLost : kFar;
    out.along = kFurthest;
    return out;
}

// What the two eyes make of it, and not at every flicker of a wire or a leaf something else.
// Hiding it is quick, and it is back a moment after the gun is.
struct Watch {
    Found now;
    double blindUntil = -1.0, at = -100.0;
    void Tell(double time, const Found & left, const Found & right) {
        // One eye that sees the gun is enough to see it.
        const bool blind = (kBlind == left.sight && kBlind == right.sight) || (kBlind == left.sight && kUnknown == right.sight) || (kUnknown == left.sight && kBlind == right.sight);
        Found best = left.sight >= right.sight ? left : right;
        if (kSpot == left.sight && kSpot == right.sight) best.along = 0.5f * (left.along + right.along);
        if (blind) { now = Found(); now.sight = kBlind; blindUntil = time + 0.12; }
        else if (kUnknown != best.sight) now = best;
        if (kUnknown != left.sight || kUnknown != right.sight) at = time;
    }
    bool Known(double time) const { return time - at < 0.35 && time >= at - 0.1; }
    bool Blind(double time) const { return kBlind == now.sight || time < blindUntil; }
    void Reset() { *this = Watch(); }
};

// Without the game's depth there is only the arm to go by: one that is up over the head or far out
// may well be round something.
inline bool Reaches(const float fromEyes[3], float yawOfHead) {
    const float side = -sinf(yawOfHead) * fromEyes[0] + cosf(yawOfHead) * fromEyes[1];
    return fromEyes[2] > 1.0f || fabsf(side) > 17.0f;
}

// --- which of the numbers in CS2's call are which -------------------------------------------------

// CS2's own function for a shot gets the place and the direction somewhere among its values, and
// which they are is found out from real shots: the place has to be the player's eyes and the
// direction where they aim, at every shot, from different spots and to different sides. Only if
// exactly one of each is left is anything ever changed.
struct Place3 {
    float x, y, z;
    Place3(float ax = 0, float ay = 0, float az = 0) : x(ax), y(ay), z(az) {}
};
inline float Apart(const Place3 & a, const Place3 & b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
inline float Turn(float a) { if (!(a > -1e6f && a < 1e6f)) return 999.0f; return a - 360.0f * floorf(a / 360.0f + 0.5f); }

const int kSlots = 14;                       // four in registers and ten on the stack
const int kBlock = 128;                      // how far behind a pointer is looked, in bytes
const int kSteps = kBlock / 4;

// One value of the call: which, and how far behind it. Straight behind a register is best.
struct Slot { int index = -1, offset = 0; bool Is(const Slot & o) const { return index == o.index && offset == o.offset; } };

struct Learner {
    static const int kNeeded = 4, kGiveUp = 40;
    uint32_t start[kSlots] = {}, way[kSlots] = {};       // a bit for each four bytes behind it
    int shots = 0, misfits = 0, afresh = 0;
    float farthest = 0.0f, widest = 0.0f;
    Place3 firstEyes;
    float firstYaw = 0.0f;

    static bool IsPlace(const Place3 & v, const Place3 & eyes) { return Apart(v, eyes) < 2.0f; }
    // As angles or as a direction of length one.
    static bool IsWay(const Place3 & v, float pitch, float yaw) {
        if (fabsf(v.x) <= 91.0f && fabsf(v.y) <= 361.0f && fabsf(v.z) < 5.0f && fabsf(v.x - pitch) < 2.5f && fabsf(Turn(v.y - yaw)) < 2.5f) return true;
        const float p = pitch * 0.0174532925f, y = yaw * 0.0174532925f;
        const Place3 ahead = { cosf(p) * cosf(y), cosf(p) * sinf(y), -sinf(p) };
        return Apart(v, ahead) < 0.045f;
    }

    // `have`: how many bytes could be read behind each value. False if this shot tells nothing.
    bool Add(const unsigned char blocks[kSlots][kBlock], const int have[kSlots], const Place3 & eyes, float pitch, float yaw) {
        // Straight north is all noughts, and those are everywhere.
        if (fabsf(Turn(yaw)) < 6.0f && fabsf(pitch) < 6.0f) return false;
        uint32_t s[kSlots] = {}, w[kSlots] = {};
        bool any = false;
        for (int i = 0; i < kSlots; i++) for (int k = 0; 4 * k + 12 <= have[i]; k++) {
            Place3 v;
            memcpy(&v, blocks[i] + 4 * k, sizeof(v));
            if (!(fabsf(v.x) < 1e6f && fabsf(v.y) < 1e6f && fabsf(v.z) < 1e6f)) continue;
            if (IsPlace(v, eyes)) { s[i] |= 1u << k; any = true; }
            if (IsWay(v, pitch, yaw)) w[i] |= 1u << k;
        }
        if (!any) return false;              // somebody else's shot
        // One where nothing is left of what fitted before was somebody else's as well, with the
        // player's eyes in it by chance, or not as calm as it looked. Three of those in a row, and
        // it was the first one that was wrong.
        uint32_t starts = 0, ways = 0;
        for (int i = 0; i < kSlots; i++) { starts |= s[i] & (shots ? start[i] : ~0u); ways |= w[i] & (shots ? way[i] : ~0u); }
        if (!starts || !ways) {
            if (shots && ++misfits >= 3) { const int n = afresh + 1; *this = Learner(); afresh = n; }
            return false;
        }
        misfits = 0;
        if (!shots) { firstEyes = eyes; firstYaw = yaw; memcpy(start, s, sizeof(s)); memcpy(way, w, sizeof(w)); }
        else for (int i = 0; i < kSlots; i++) { start[i] &= s[i]; way[i] &= w[i]; }
        shots++;
        if (Apart(eyes, firstEyes) > farthest) farthest = Apart(eyes, firstEyes);
        if (fabsf(Turn(yaw - firstYaw)) > widest) widest = fabsf(Turn(yaw - firstYaw));
        return true;
    }

    // The one that is meant. Two of the best kind are none.
    static bool Only(const uint32_t bits[kSlots], Slot & out) {
        int best = 99, many = 0;
        for (int i = 0; i < kSlots; i++) for (int k = 0; k < kSteps; k++) {
            if (!(bits[i] & (1u << k))) continue;
            const int rank = (k ? 2 : 0) + (i < 4 ? 0 : 1);
            if (rank < best) { best = rank; many = 0; }
            if (rank == best && 1 == ++many) { out.index = i; out.offset = 4 * k; }
        }
        return 1 == many;
    }
    bool Enough() const { return shots >= kNeeded && farthest > 40.0f && widest > 20.0f; }
    bool Clear(Slot & place, Slot & direction) const {
        return Enough() && Only(start, place) && Only(way, direction)
            // A block that describes the whole shot is CS2's own to change, so that is left alone.
            && place.index != direction.index && 0 == place.offset;
    }
};

// Where the shot starts instead: the same step from where CS2 had it as the barrel is from the
// eyes. False if that is further than an arm and a gun reach.
inline bool AtTheBarrel(const Place3 & from, const float barrel[3], Place3 & to) {
    const float away = sqrtf(barrel[0] * barrel[0] + barrel[1] * barrel[1] + barrel[2] * barrel[2]);
    if (!(away < 48.0f + 44.0f)) return false;
    to = from;
    to.x += barrel[0]; to.y += barrel[1]; to.z += barrel[2];
    return true;
}

// --- in words ---------------------------------------------------------------------------------------

struct Standing {
    bool on = true, crashed = false;         // the setting, and whether a crash has switched it off
    bool hands = true;                       // the two settings it goes by way of
    bool playing = false, asking = false, addon = false, knows = false, moves = false;      // the server: there, new enough, and doing it
    int picture = 0;                         // the player's own CS2: 1 draws it from the barrel, -1 cannot
};
inline const char * InWords(const Standing & s) {
    if (!s.on) return s.crashed ? "CS2 crashed with this on, so it is off now. Press an arrow to try it again." : "Shots start at your eyes, as in normal CS2.";
    if (!s.hands) return "Shots from the barrel need Show my hands to others, under Play.";
    if (!s.playing) return "New, not tried in real CS2 yet. It needs your server with its VR add-on.";
    if (s.asking && !s.addon) return "Asking the server whether shots can start at the barrel.";
    if (!s.addon) return "This match has no VR add-on, so shots start at your eyes.";
    if (!s.knows) return "This server's VR add-on is too old, so shots start at your eyes.";
    if (!s.moves) return "The server is not sure yet, so shots start at your eyes until it is.";
    if (s.picture > 0) return "Shots start at the barrel.";
    if (s.picture < 0) return "Shots start at the barrel, but tracers still start at your eyes.";
    return "Shots start at the barrel. Tracers follow after a few calm shots.";
}

} // namespace AfxVrBarrel
