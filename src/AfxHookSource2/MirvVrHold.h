#pragma once

// One hand on the gun or two.
//
// In one hand anything but a pistol wavers, and is thrown off its line by every shot. The left
// hand on the front of it steadies it, and then the gun lies along the line between the two
// hands. It is steadiest with the eye behind the sights.
//
// All of it turns the gun itself, before anything else asks where the gun points. So what is
// seen in the hand is where the shot goes, also where CS2's own random spread is off. Nothing
// here ever helps the aim: two hands on the sights are the hands and nothing else, and every
// other hold is worse than that.
//
// No Windows, no OpenXR and no HLAE in here, so that tests/ can compile it.

#include <math.h>

namespace AfxVrHold {

enum Kind { kNone = 0, kPistol, kSmg, kShotgun, kRifle, kSniper, kHeavy };

// By CS2's item numbers. The two pistols of the Dual Berettas have a hand each and stay as they
// are, and so does what is no gun.
inline Kind KindOf(int item) {
    switch (item) {
    case 1: case 3: case 4: case 30: case 31: case 32: case 36: case 61: case 63: case 64: return kPistol;
    case 17: case 19: case 23: case 24: case 26: case 33: case 34: return kSmg;
    case 25: case 27: case 29: case 35: return kShotgun;
    case 7: case 8: case 10: case 13: case 16: case 39: case 60: return kRifle;
    case 9: case 11: case 38: case 40: return kSniper;
    case 14: case 28: return kHeavy;
    default: return kNone;
    }
}

// How far it wavers in one hand, in degrees to each side.
inline float Waver(Kind kind) {
    static const float degrees[] = { 0.0f, 0.22f, 1.7f, 2.3f, 2.6f, 4.0f, 4.6f };
    return degrees[kind];
}

// The setting: how strong that is.
inline float Strength(int setting) {
    static const float much[] = { 0.0f, 0.5f, 1.0f, 1.6f };
    return much[setting < 0 ? 0 : setting > 3 ? 3 : setting];
}

const float kFrontReach = 0.12f;             // from the front of the gun to the palm
const float kFrontUp = 0.03f;                // the front of a gun is this far over its grip
const float kLetsGo = 0.28f;                 // a hand this far from it is not holding it
const float kMostTurn = 0.90f;               // radians between the wrist and the line of the hands

// The part of the gun the left hand can hold, along the barrel from the grip. A pistol is held
// round the grip.
inline void FrontOf(Kind kind, float length, float & from, float & to) {
    if (kPistol == kind) { from = -0.02f; to = 0.05f; return; }
    from = 0.25f * length;
    if (from < 0.10f) from = 0.10f;
    to = 0.62f * length;
    if (to < from + 0.05f) to = from + 0.05f;
}

// How far a hand is from there. `at` is in the gun: ahead, up, to the right.
inline float FromFront(Kind kind, float length, const float at[3]) {
    float from, to;
    FrontOf(kind, length, from, to);
    const float ahead = at[0] < from ? from - at[0] : at[0] > to ? at[0] - to : 0.0f;
    const float up = at[1] - (kPistol == kind ? -0.03f : kFrontUp);
    return sqrtf(ahead * ahead + up * up + at[2] * at[2]);
}

// Whether an eye looks along the sights: 1 right behind them, 0 a hand's width off. The eye is
// in the gun, as above.
// `sights` is how high their line is over the hand; 0 where that is not known.
inline float AtSights(Kind kind, const float eye[3], float sights = 0.0f) {
    const float up = eye[1] - (sights > 0.0f ? sights : kPistol == kind ? 0.075f : 0.100f);
    const float off = sqrtf(up * up + eye[2] * eye[2]);
    if (!(off < 0.110f) || eye[0] > -0.03f || eye[0] < -1.1f) return 0.0f;
    float t = (0.110f - off) / 0.055f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

struct Input {
    double now = 0.0;
    float dt = 0.011f;
    Kind kind = kNone;
    unsigned weapon = 0;                 // another number for another gun
    float length = 0.6f;
    bool leftThere = false;              // the left controller is seen
    bool leftGone = false;               // and has not been for so long that there is none
    bool grab = false;                   // squeezed just now, and for nothing else
    bool squeezed = false;
    float left[3] = {};                  // the left hand in the gun as the wrist alone holds it: ahead, up, right
    float eye[2][3] = {};                // the eyes, the same
    bool scoped = false;
    bool busy = false;                   // the left hand is at the magazine or the slide
    bool shot = false;                   // fired just now
    float sights = 0.0f;                 // how high the line of the sights is over the hand
    float strength = 1.0f;
};

enum Event { kTook = 1, kLetGo = 2 };

class Hold {
public:
    bool both = false;                   // two hands on it
    float along = 0.0f;                  // where the left one is, from the grip
    float sights = 0.0f;
    // How the gun is turned from where the wrist alone would have it: up and to the right, in
    // radians.
    float up = 0.0f, right = 0.0f;
    float waver = 0.0f;                  // how far it goes to each side now, in degrees

    void Stop() { *this = Hold(); }

    int Step(const Input & in) {
        int events = 0;
        const float dt = in.dt > 0.0f && in.dt < 0.1f ? in.dt : 0.011f;
        if (in.weapon != weapon || in.kind != kind) {
            weapon = in.weapon;
            kind = in.kind;
            if (both) events |= kLetGo;
            both = false;
            line[0] = line[1] = 0.0f;
            thrown[0] = thrown[1] = 0.0f;
        }
        if (kNone == kind) { both = false; up = right = waver = 0.0f; amount = 0.0f; return events; }

        const float away = FromFront(kind, in.length, in.left);
        const bool sane = away < 100.0f;
        float now[2] = { 0.0f, 0.0f };
        if (sane && in.left[0] > 0.02f) { now[0] = atan2f(in.left[1], in.left[0]); now[1] = atan2f(in.left[2], in.left[0]); }

        if (both && (!in.squeezed || !in.leftThere || !sane)) { both = false; events |= kLetGo; }
        if (!both && in.grab && in.squeezed && in.leftThere && sane && away < kFrontReach + 0.03f) {
            both = true;
            events |= kTook;
            float from, to;
            FrontOf(kind, in.length, from, to);
            along = in.left[0] < from ? from : in.left[0] > to ? to : in.left[0];
            // Two hands round the grip of a pistol are one hand as far as the line goes.
            counts = kPistol == kind ? 0.0f : Between((along - 0.06f) / 0.10f, 0.0f, 1.0f);
            // As it lies now is how it is held: taking hold of it does not move it.
            for (int k = 0; k < 2; k++) start[k] = now[k] - (counts > 0.01f ? line[k] / counts : 0.0f);
        }
        if (both) {
            float turn[2] = { now[0] - start[0], now[1] - start[1] };
            const float gone = sqrtf(turn[0] * turn[0] + turn[1] * turn[1]);
            // The hand has left it: further off than the turn of the gun explains.
            const float reach = sqrtf(in.left[0] * in.left[0] + in.left[1] * in.left[1] + in.left[2] * in.left[2]);
            if ((kPistol != kind && (gone > kMostTurn || in.left[0] <= 0.02f)) || fabsf(reach - along) > kLetsGo) {
                both = false;
                events |= kLetGo;
            } else {
                for (int k = 0; k < 2; k++) line[k] = turn[k] * counts;
            }
        }
        if (!both) {
            // Back to where the wrist has it, not in one jump.
            const float keep = expf(-dt * 14.0f);
            for (int k = 0; k < 2; k++) line[k] *= keep;
        }

        const float a = AtSights(kind, in.eye[0], in.sights), b = AtSights(kind, in.eye[1], in.sights);
        sights = in.scoped ? 1.0f : a > b ? a : b;

        // How unsteady: all of it in one hand, a trace in two, and nothing at the sights.
        float want = Waver(kind) * Between(in.strength, 0.0f, 3.0f);
        if (in.leftGone) want = 0.0f;                    // nobody can use a hand that is not there
        else if (both) want *= (kPistol == kind ? 0.6f : 0.14f) * (1.0f - sights);
        else {
            if (in.busy) want *= 0.35f;
            if (in.scoped) want *= 0.5f;
        }
        amount += (want - amount) * (1.0f - expf(-dt * 9.0f));
        if (amount < 1e-4f && want <= 0.0f) amount = 0.0f;

        // Every shot from one hand throws it off, up more than aside.
        if (in.shot && !both && kPistol != kind && !in.leftGone) {
            const float hit = Waver(kind) * Between(in.strength, 0.0f, 3.0f);
            thrown[0] += hit * (0.75f + 0.45f * Chance());
            thrown[1] += hit * (1.8f * Chance() - 0.9f);
            for (int k = 0; k < 2; k++) thrown[k] = Between(thrown[k], -3.5f * hit, 3.5f * hit);
        }
        const float keep = expf(-dt * (both ? 9.0f : 3.2f));
        for (int k = 0; k < 2; k++) { thrown[k] *= keep; if (fabsf(thrown[k]) < 1e-3f) thrown[k] = 0.0f; }

        // Slow waves that do not repeat, the biggest first; together never more than 1.
        clock += dt;
        if (clock > 10000.0) clock = 0.0;
        const auto wave = [&](double slow, double middle, double quick, double at) {
            const double turn = 6.283185307;
            return (float)(0.58 * sin(turn * (clock * slow + at)) + 0.29 * sin(turn * (clock * middle + 0.37 + at)) + 0.13 * sin(turn * (clock * quick + 0.71 - at)));
        };
        const float rad = 3.14159265f / 180.0f;
        waver = amount;
        up = line[0] + (amount * wave(0.37, 0.83, 1.93, 0.0) + thrown[0]) * rad;
        right = line[1] + (amount * wave(0.29, 0.97, 1.61, 0.25) + thrown[1]) * rad;
        return events;
    }

private:
    static float Between(float v, float low, float high) { return v < low ? low : v > high ? high : v == v ? v : low; }
    float Chance() { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; }

    Kind kind = kNone;
    unsigned weapon = 0, seed = 12345u;
    float start[2] = {}, line[2] = {}, thrown[2] = {}, amount = 0.0f, counts = 0.0f;
    double clock = 0.0;
};

} // namespace AfxVrHold
