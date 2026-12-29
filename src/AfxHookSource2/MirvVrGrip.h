#pragma once

// How a hand closes round what it holds.
//
// Everything a hand can hold is described by a few rounded boxes, lying in the hand as they would
// in a real one, and by the way the thumb goes round it. The fingers then close joint by joint
// until each part of them touches, so that they lie on the thing whatever its size and whoever's
// hand it is: the mod's own or one read from CS2.
//
// The hold: x goes the way the thumb points, y the way the fingers point when they are straight,
// and z out of the back of the hand. Nought is the middle of a closed hand, which is where
// OpenXR's grip is. The left hand and the right one are each other's mirror image in it.
//
// Metres. No Windows and no Direct3D, so that it can be tested.

#include <math.h>
#include <stdint.h>
#include <string.h>

namespace MirvVrFigure {

struct V3 { float x, y, z; };
inline V3 Vec(float x, float y, float z) { V3 v = { x, y, z }; return v; }
inline V3 Vec(const float p[3]) { return Vec(p[0], p[1], p[2]); }
inline V3 operator+(const V3 & a, const V3 & b) { return Vec(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(const V3 & a, const V3 & b) { return Vec(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(const V3 & a, float s) { return Vec(a.x * s, a.y * s, a.z * s); }
inline float Dot(const V3 & a, const V3 & b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(const V3 & a, const V3 & b) { return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float Long(const V3 & a) { return sqrtf(Dot(a, a)); }
inline V3 Unit(const V3 & a, const V3 & otherwise) { const float n = Long(a); return n > 1e-6f ? a * (1.0f / n) : otherwise; }
inline V3 Mix(const V3 & a, const V3 & b, float t) { return a + (b - a) * t; }
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float Smooth(float v) { v = Clamp(v, 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); }
inline bool Sane(const V3 & a) { return a.x > -1e4f && a.x < 1e4f && a.y > -1e4f && a.y < 1e4f && a.z > -1e4f && a.z < 1e4f; }

// Which way something lies: three directions at right angles, each as long as one.
struct Turn3 {
    V3 x, y, z;
    V3 Do(const V3 & p) const { return x * p.x + y * p.y + z * p.z; }
    V3 Undo(const V3 & p) const { return Vec(Dot(x, p), Dot(y, p), Dot(z, p)); }
    Turn3 Do(const Turn3 & t) const { Turn3 o = { Do(t.x), Do(t.y), Do(t.z) }; return o; }
    Turn3 Undo(const Turn3 & t) const { Turn3 o = { Undo(t.x), Undo(t.y), Undo(t.z) }; return o; }
};
inline Turn3 Straight() { Turn3 t = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }; return t; }
// Along y, with z as near to `towards` as that allows.
inline Turn3 Along(const V3 & y, const V3 & towards) {
    Turn3 t;
    t.y = Unit(y, Vec(0, 1, 0));
    V3 z = towards - t.y * Dot(towards, t.y);
    if (Long(z) < 1e-4f) { const V3 other = fabsf(t.y.z) < 0.9f ? Vec(0, 0, 1) : Vec(1, 0, 0); z = other - t.y * Dot(other, t.y); }
    t.z = Unit(z, Vec(0, 0, 1));
    t.x = Cross(t.y, t.z);
    return t;
}
inline Turn3 AboutX(float a) { Turn3 t = { { 1, 0, 0 }, { 0, cosf(a), sinf(a) }, { 0, -sinf(a), cosf(a) } }; return t; }
inline Turn3 AboutY(float a) { Turn3 t = { { cosf(a), 0, -sinf(a) }, { 0, 1, 0 }, { sinf(a), 0, cosf(a) } }; return t; }
inline Turn3 AboutZ(float a) { Turn3 t = { { cosf(a), sinf(a), 0 }, { -sinf(a), cosf(a), 0 }, { 0, 0, 1 } }; return t; }
inline Turn3 FromQuat(const float q[4]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    Turn3 t = { { 1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w) },
                { 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w) },
                { 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y) } };
    return t;
}


// ---------------------------------------------------------------------------------
// What is held
// ---------------------------------------------------------------------------------

enum Held {
    kEmptyHand = 0,              // closes with the grip and the trigger
    kPointing,                   // for the bomb's keys
    kHeldRadio, kHeldMagazine, kHeldShell, kHeldLoader, kHeldLighter, kHeldRing,
    kHeldSlide,                  // the slide, the bolt or the pump of a gun, being pulled
    kHeldFront,                  // the front of a long gun, from below
    kHeldOther,                  // the other hand, which has the pistol
    kHeldRifle, kHeldPistol,     // a gun by its grip; `half` is that grip's
    kHeldKnife, kHeldGrenade, kHeldBomb,
    kHeldCount
};

// A box with round edges, in the hold. `turn` has the thing's right, up and back in it.
struct Solid { V3 at; Turn3 turn; V3 half; float round; };
inline float Outside(const Solid & o, const V3 & p) {
    const V3 q = o.turn.Undo(p - o.at);
    const float x = fabsf(q.x) - o.half.x + o.round, y = fabsf(q.y) - o.half.y + o.round, z = fabsf(q.z) - o.half.z + o.round;
    const float ox = x > 0 ? x : 0, oy = y > 0 ? y : 0, oz = z > 0 ? z : 0, in = x > y ? (x > z ? x : z) : (y > z ? y : z);
    return sqrtf(ox * ox + oy * oy + oz * oz) + (in < 0 ? in : 0) - o.round;
}

const int kSolids = 6;
struct Grip {
    int solids = 0;
    Solid solid[kSolids];
    V3 shift = { 0, 0, 0 };      // the hand moves by this, for what stays where the controller is
    float open[4][3], shut[4][3];// how far each joint of the four fingers bends, in radians
    float splay[4];              // and how far they stand apart, to the thumb's side
    bool feels[4];               // stops at what it touches
    bool pulls = false;          // the first finger is on a trigger, which is here
    V3 trigger = { 0, 0, 0 };
    V3 thumb[2][3], nail;        // the thumb's three parts, away from it and on it, and where its nail looks
    bool thumbFeels = true;

    Grip() {
        for (int f = 0; f < 4; f++) {
            open[f][0] = -0.20f; open[f][1] = 0.08f; open[f][2] = 0.04f;
            shut[f][0] = 1.45f; shut[f][1] = 1.75f; shut[f][2] = 1.05f;
            splay[f] = 0.0f;
            feels[f] = true;
        }
        Thumb(Vec(0.60f, 0.78f, -0.10f), Vec(0.45f, 0.88f, -0.10f), Vec(0.40f, 0.90f, -0.10f), Vec(0.60f, 0.78f, -0.10f), Vec(0.45f, 0.88f, -0.10f), Vec(0.40f, 0.90f, -0.10f), Vec(0.7f, 0, 0.7f));
    }
    void Thumb(const V3 & a, const V3 & b, const V3 & c, const V3 & d, const V3 & e, const V3 & g, const V3 & n) { thumb[0][0] = a; thumb[0][1] = b; thumb[0][2] = c; thumb[1][0] = d; thumb[1][1] = e; thumb[1][2] = g; nail = n; }
    void Bend(int f, float a, float b, float c) { shut[f][0] = a; shut[f][1] = b; shut[f][2] = c; }
    void Fixed(int f, float a, float b, float c) { Bend(f, a, b, c); feels[f] = false; }
    Solid & Add(const V3 & at, const Turn3 & turn, const V3 & half, float round) { Solid & o = solid[solids < kSolids ? solids++ : kSolids - 1]; o.at = at; o.turn = turn; o.half = half; o.round = round; return o; }
};

// Something the left hand holds and carries: where its middle is and which way its right, its up
// and its back go. Its up is towards the thumb, `lean` radians over towards the fingers.
struct Lying { V3 at; Turn3 turn; };
inline Turn3 Upright(float lean) { Turn3 t; t.y = Vec(cosf(lean), sinf(lean), 0); t.z = Vec(0, 0, 1); t.x = Cross(t.y, t.z); return t; }

const float kPalmAt = 0.0115f;       // the skin of the palm is this far behind the middle of the hold
const float kPalmLong = 0.0922f;     // from the wrist to the middle knuckle, of the hand all this is measured on

// Whether it is something the left hand carries, and how that lies in it. `half` is half its size
// to the right, up and back, as it is made.
inline bool LyingIn(int what, const V3 & half, Lying & out) {
    switch (what) {
    case kHeldRadio:
        // Its back in the palm, the talk button under the thumb, its foot on the little finger.
        out.turn = Upright(0.20f);
        out.at = Vec(0.020f, 0.0165f, kPalmAt - 0.0180f);
        return true;
    case kHeldMagazine: {
        // One flat side in the palm, bullets ahead, its top out over the thumb.
        const Turn3 up = Upright(-0.12f);
        out.turn.x = up.z * -1.0f; out.turn.y = up.y; out.turn.z = up.x;
        const float top = half.y > 0.075f ? 0.095f : half.y + 0.022f;
        out.at = Vec(0, 0.022f - (half.z > 0.026f ? 0.0f : 0.004f), kPalmAt - half.x) + up.y * (top - half.y);
        return true;
    }
    case kHeldLoader: case kHeldShell: {
        // Between the thumb and the side of the first finger, its front out ahead of them. A
        // loader is held by its knob.
        const bool shell = kHeldShell == what;
        out.turn = Along(Unit(Vec(-0.04f, -0.97f, 0.22f), Vec(0, -1, 0)), Vec(1, 0, 0));
        out.at = shell ? Vec(0.0495f, 0.0110f, -0.0280f) : Vec(0.0470f, 0.0080f, -0.0280f) - out.turn.y * 0.024f;
        return true;
    }
    case kHeldLighter:
        out.turn = Upright(0.10f);
        out.turn.x = Cross(out.turn.y, out.turn.z);
        out.at = Vec(0.022f, 0.016f, kPalmAt - 0.0075f);
        return true;
    case kHeldRing: {
        // Round the first finger's middle part, the pin hanging from it.
        out.turn.y = Vec(0, 0, 1); out.turn.z = Vec(0, 1, 0); out.turn.x = Cross(out.turn.y, out.turn.z);
        out.at = Vec(0.036f, 0.050f, -0.030f);
        return true;
    }
    default: return false;
    }
}

// Where the middle of a thrown thing is in the hand. A bottle is held by its lower half.
inline V3 ThrownAt(const V3 & half) { return Vec(half.y > 0.080f ? 0.045f : half.y > 0.060f ? 0.010f : 0.004f, 0.020f, kPalmAt - half.z); }
const float kKnifeLean = 0.45f;      // a knife points this far ahead of the thumb, in radians

// The left hand on a pistol: its palm on the side of the grip that the right hand leaves free, its
// fingers round the front of the right one's. From the grip, seen along the gun: right, up, back.
const float kOtherLean = 1.30f;
inline V3 OtherAt() { return Vec(-0.0215f, -0.021f, 0.008f); }
// A box that is straight on the gun, as that hand has it.
inline void AddOnGun(Grip & g, const V3 & at, const V3 & half, float round) {
    const V3 p = at - OtherAt();
    const float c = cosf(kOtherLean), s = sinf(kOtherLean);
    const V3 up = Vec(s, -c, 0), ahead = Vec(c, s, 0);
    Turn3 t;
    t.x = Vec(0, 0, -1); t.y = up; t.z = ahead * -1.0f;
    g.Add(t.Do(p), t, half, round);
}

// Where the left hand is on a gun whose grip is at `grip` and which points along `aim`'s -z: round
// the front of it, `along` ahead of the grip, or round the other hand on a pistol.
inline void LeftOnGun(bool pistol, const V3 & grip, const Turn3 & aim, float along, V3 & at, Turn3 & turn, float up = 0.050f) {
    at = grip + aim.Do(pistol ? OtherAt() : Vec(0, up, -along));
    turn = aim.Do(pistol ? AboutX(kOtherLean) : AboutZ(1.25f));
}

inline bool Known(const V3 & v) { return v.x * v.x + v.y * v.y > 1e-6f; }

// `bow` is how far a curved magazine is ahead of its middle where the hand is.
// `pull` is where a gun's trigger is from the middle of its grip, in the hold, if that is known.
// `point` is the first finger off the trigger and `thumbUp` the thumb off everything there is on a
// controller, when that feels it.
inline Grip GripOf(int what, const V3 & half, float bow, float squeeze, float trigger, const V3 & pull = Vec(0, 0, 0), bool point = false, bool thumbUp = false) {
    Grip g;
    const Turn3 plain = Straight();
    // The palm itself: nothing closes further than onto it.
    g.Add(Vec(-0.003f, -0.030f, kPalmAt + 0.013f), plain, Vec(0.040f, 0.044f, 0.013f), 0.008f);
    // The thumb over the first two fingers, as in a fist.
    const V3 a0 = Vec(0.62f, 0.72f, -0.32f), a1 = Vec(0.42f, 0.90f, -0.15f), a2 = Vec(0.34f, 0.93f, -0.12f);
    const V3 b0 = Vec(0.38f, 0.62f, -0.68f), b1 = Vec(-0.10f, 0.92f, -0.42f), b2 = Vec(-0.55f, 0.80f, -0.22f);
    g.Thumb(a0, a1, a2, b0, b1, b2, Vec(0.55f, 0.10f, -0.83f));
    Lying o;
    switch (what) {
    case kEmptyHand: case kPointing: {
        const float s = Clamp(squeeze, 0, 1), t = Clamp(trigger > s * 0.8f ? trigger : s * 0.8f, 0, 1), rest = 0.22f;
        for (int f = 0; f < 4; f++) {
            float c = f ? s : t;
            c = rest + 0.03f * (float)f + (1.0f - rest - 0.03f * (float)f) * c;
            g.Bend(f, 1.50f * c, 1.70f * c, 1.00f * c * c + 0.10f);
            g.open[f][0] = 0.0f; g.open[f][1] = 0.1f; g.open[f][2] = 0.05f;
        }
        for (int k = 0; k < 3; k++) g.thumb[1][k] = Mix(g.thumb[0][k], g.thumb[1][k], s);
        g.thumbFeels = false;
        if (point) g.Fixed(0, 0.10f, 0.14f, 0.08f);
        if (thumbUp) g.Thumb(b0, b1, b2, Vec(0.88f, 0.42f, -0.20f), Vec(0.96f, 0.27f, 0.0f), Vec(0.98f, 0.20f, 0.05f), Vec(0.30f, -0.10f, -0.95f));
        if (kPointing == what) {
            g.Fixed(0, 0.10f, 0.14f, 0.08f);
            for (int f = 1; f < 4; f++) g.Bend(f, 1.45f, 1.75f, 0.95f);
            g.Thumb(a0, a1, a2, Vec(0.30f, 0.66f, -0.69f), Vec(-0.20f, 0.88f, -0.43f), Vec(-0.62f, 0.75f, -0.20f), Vec(0.55f, 0.10f, -0.83f));
        }
        return g;
    }
    case kHeldRadio:
        LyingIn(what, half, o);
        g.Add(o.at, o.turn, Vec(0.0280f, 0.0495f, 0.0155f), 0.0055f);
        // The thumb lies along its side, on the button, and keeps off the display.
        g.Thumb(Vec(0.25f, -0.10f, -0.96f), Vec(0.96f, -0.05f, -0.10f), Vec(0.96f, 0.15f, 0.0f), Vec(0.12f, 0.46f, -0.88f), Vec(0.66f, 0.74f, 0.10f), Vec(0.55f, 0.82f, 0.12f), Vec(0.15f, -0.85f, -0.50f));
        return g;
    case kHeldMagazine:
        LyingIn(what, half, o);
        g.Add(o.at + o.turn.z * -bow, o.turn, half, half.x * 0.35f);
        g.Thumb(Vec(0.55f, -0.10f, -0.83f), Vec(0.80f, 0.40f, -0.44f), Vec(0.70f, 0.65f, -0.20f), Vec(0.42f, 0.35f, -0.84f), Vec(0.45f, 0.86f, -0.05f), Vec(0.30f, 0.92f, 0.15f), Vec(0.45f, -0.10f, -0.88f));
        return g;
    case kHeldLoader: case kHeldShell: {
        LyingIn(what, half, o);
        const bool shell = kHeldShell == what;
        if (shell) g.Add(o.at, o.turn, Vec(0.0106f, 0.032f, 0.0106f), 0.0105f);
        else { g.Add(o.at + o.turn.y * 0.022f, o.turn, Vec(0.0088f, 0.010f, 0.0088f), 0.0085f); g.Add(o.at, o.turn, Vec(0.0170f, 0.013f, 0.0170f), 0.012f); }
        g.Fixed(0, 0.80f, 1.25f, 0.55f);
        for (int f = 1; f < 4; f++) g.Bend(f, 1.00f + 0.08f * (float)f, 1.45f + 0.05f * (float)f, 0.75f);
        g.Thumb(Vec(0.95f, 0.20f, -0.24f), Vec(0.60f, 0.70f, -0.38f), Vec(0.30f, 0.86f, -0.42f), Vec(0.70f, 0.30f, -0.65f), Vec(0.08f, 0.86f, -0.50f), Vec(-0.40f, 0.82f, -0.40f), Vec(0.95f, 0.10f, -0.30f));
        return g;
    }
    case kHeldLighter:
        LyingIn(what, half, o);
        g.Add(o.at, o.turn, Vec(0.0185f, 0.0215f, 0.0065f), 0.0026f);
        g.Thumb(Vec(0.30f, 0.20f, -0.93f), Vec(0.40f, 0.80f, -0.45f), Vec(0.20f, 0.95f, -0.25f), Vec(0.15f, 0.48f, -0.86f), Vec(0.18f, 0.96f, 0.20f), Vec(-0.05f, 0.92f, 0.40f), Vec(0.35f, -0.10f, -0.93f));
        return g;
    case kHeldRing:
        // Hooked through it, the others half closed behind.
        g.Fixed(0, 0.55f, 1.35f, 0.75f);
        for (int f = 1; f < 4; f++) g.Bend(f, 0.85f + 0.14f * (float)f, 1.45f, 0.75f);
        g.Thumb(a0, a1, a2, Vec(0.50f, 0.42f, -0.76f), Vec(0.34f, 0.88f, -0.34f), Vec(0.22f, 0.96f, -0.18f), Vec(0.55f, 0.05f, -0.83f));
        g.thumbFeels = false;
        return g;
    case kHeldSlide:
        g.Add(Vec(0, 0.010f, -0.006f), plain, Vec(0.080f, 0.014f, 0.014f), 0.010f);
        g.Thumb(Vec(0.55f, -0.25f, -0.80f), Vec(0.75f, 0.10f, -0.65f), Vec(0.60f, 0.55f, -0.58f), Vec(0.42f, 0.30f, -0.86f), Vec(0.30f, 0.86f, -0.42f), Vec(-0.10f, 0.97f, -0.20f), Vec(0.55f, -0.05f, -0.83f));
        return g;
    case kHeldFront: {
        // From below: the gun lies along the palm, the thumb goes up its near side and the
        // fingers up the far one.
        const V3 h = half.x > 0 ? half : Vec(0.022f, 0.100f, 0.022f);
        g.shift = Vec(0, 0.012f, h.z - kPalmAt);
        g.Add(g.shift * -1.0f, plain, Vec(h.y, h.x, h.z), h.x * 0.55f);
        for (int f = 0; f < 4; f++) g.splay[f] = 0.05f * (1.5f - (float)f);
        g.Thumb(Vec(0.75f, -0.25f, -0.60f), Vec(0.90f, -0.20f, -0.35f), Vec(0.95f, -0.10f, -0.25f), Vec(0.52f, 0.26f, -0.81f), Vec(0.86f, 0.46f, -0.22f), Vec(0.84f, 0.54f, 0.0f), Vec(0.20f, -0.95f, -0.25f));
        return g;
    }
    case kHeldOther:
        // The other hand's fingers, which stand out less further down, the grip in them with the
        // rest of that hand, and the gun over it.
        AddOnGun(g, Vec(0.0045f, 0.0095f, -0.026f), Vec(0.0355f, 0.0095f, 0.026f), 0.0090f);
        AddOnGun(g, Vec(0.0045f, -0.0245f, -0.021f), Vec(0.0355f, 0.0245f, 0.021f), 0.0120f);
        AddOnGun(g, Vec(0.0090f, -0.010f, 0), Vec(0.0235f, 0.040f, 0.0235f), 0.010f);
        AddOnGun(g, Vec(0, 0.060f, -0.040f), Vec(0.0145f, 0.038f, 0.080f), 0.004f);
        g.Thumb(Vec(0.46f, 0.86f, 0.12f), Vec(0.38f, 0.92f, 0.06f), Vec(0.28f, 0.96f, 0.02f), Vec(0.40f, 0.88f, -0.26f), Vec(0.34f, 0.92f, -0.20f), Vec(0.25f, 0.95f, -0.18f), Vec(0.60f, -0.20f, 0.77f));
        return g;
    case kHeldRifle: case kHeldPistol: {
        const bool pistol = kHeldPistol == what;
        const V3 h = half.x > 0 ? half : pistol ? Vec(0.0145f, 0.050f, 0.0235f) : Vec(0.0145f, 0.048f, 0.0195f);
        g.shift = Vec(pistol ? 0.009f : 0.000f, -0.009f, h.x - kPalmAt);
        const V3 to = g.shift * -1.0f;
        g.Add(to - Vec(0, 0.0025f, 0), plain, Vec(h.y, h.z - 0.0025f, h.x - 0.0005f), h.x * 0.85f);
        // What is over the grip, and the guard before it.
        g.Add(to + Vec(h.y + 0.012f, 0.030f, 0), plain, Vec(0.016f, 0.075f, 0.0125f), 0.004f);
        for (int f = 1; f < 4; f++) g.splay[f] = 0.02f * (float)(2 - f);
        if (pistol) g.Bend(3, 1.45f, 1.75f, 1.50f);                              // the little one only just reaches round
        const float press = Clamp(trigger, 0, 1);
        // Off the trigger it lies straight along the side of the gun, over the guard.
        g.pulls = !point;
        if (point) { g.open[0][0] = -0.45f; g.open[0][1] = 0.10f; g.open[0][2] = 0.04f; g.Bend(0, 0.12f, 0.16f, 0.06f); g.splay[0] = 0.26f; }
        g.trigger = to + (Known(pull) ? pull : Vec(0.038f, 0.052f, 0)) + Vec(0, -0.009f * press, -0.001f);
        g.feels[0] = point;
        // The thumb over the back and ahead along the other side.
        if (pistol) g.Thumb(Vec(0.42f, 0.05f, -0.91f), Vec(0.30f, 0.55f, -0.78f), Vec(0.12f, 0.92f, -0.37f), Vec(0.36f, 0.20f, -0.91f), Vec(0.24f, 0.90f, -0.36f), Vec(0.06f, 0.99f, 0.10f), Vec(0.80f, 0.0f, -0.60f));
        // Round a rifle's grip, under what is over it.
        else g.Thumb(Vec(0.45f, 0.12f, -0.88f), Vec(0.12f, 0.55f, -0.82f), Vec(-0.10f, 0.93f, -0.35f), Vec(0.24f, 0.30f, -0.92f), Vec(-0.05f, 0.86f, -0.50f), Vec(-0.30f, 0.95f, 0.10f), Vec(0.70f, 0.0f, -0.71f));
        return g;
    }
    case kHeldKnife:
        g.Add(Vec(0, 0.008f, kPalmAt - 0.0125f), Upright(kKnifeLean), Vec(0.0145f, 0.080f, half.x > 0 ? half.x : 0.0115f), 0.009f);
        g.Thumb(Vec(0.60f, 0.30f, -0.74f), Vec(0.50f, 0.80f, -0.33f), Vec(0.30f, 0.95f, -0.05f), Vec(0.50f, 0.36f, -0.79f), Vec(0.24f, 0.88f, -0.41f), Vec(-0.10f, 0.98f, 0.12f), Vec(0.55f, 0.0f, -0.83f));
        return g;
    case kHeldGrenade: {
        const V3 h = half.x > 0 ? half : Vec(0.029f, 0.048f, 0.029f);
        g.Add(ThrownAt(h), plain, Vec(h.y, h.x, h.z), h.x * 0.85f);
        g.Thumb(Vec(0.62f, -0.12f, -0.77f), Vec(0.55f, 0.35f, -0.76f), Vec(0.45f, 0.70f, -0.55f), Vec(0.45f, 0.18f, -0.87f), Vec(0.30f, 0.78f, -0.55f), Vec(0.20f, 0.97f, -0.10f), Vec(0.40f, -0.40f, -0.82f));
        return g;
    }
    case kHeldBomb: default:
        g.Add(Vec(0, 0.045f, kPalmAt - 0.022f), plain, Vec(0.090f, 0.075f, 0.020f), 0.006f);
        g.Thumb(Vec(0.60f, -0.10f, -0.79f), Vec(0.55f, 0.50f, -0.67f), Vec(0.40f, 0.85f, -0.35f), Vec(0.45f, 0.20f, -0.87f), Vec(0.35f, 0.85f, -0.40f), Vec(0.25f, 0.96f, 0.0f), Vec(0.40f, -0.20f, -0.90f));
        return g;
    }
}

} // namespace MirvVrFigure
