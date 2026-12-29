#pragma once

// The player's own body, worked out from where the headset and the controllers are: a torso
// that hangs from the head, arms whose elbows follow the hands, knees that give when the floor
// comes nearer, and feet that stand still until they have to take a step.
//
// It knows nothing of whose body it is. A Build says where the joints of a figure are while it
// stands with its arms out, and Solve gives one movement for each of its bones, which is what
// the graphics card needs to bend its skin. MirvVrGear makes a figure of our own and
// MirvVrModels reads CS2's.
//
// Metres, in the room: x right, y up, and somebody whose yaw is 0 looks along -z. No Windows
// and no Direct3D, so that it can be tested.

#include "MirvVrGrip.h"

namespace MirvVrFigure {

// ---------------------------------------------------------------------------------
// The bones
// ---------------------------------------------------------------------------------

enum Bone {
    kPelvis = 0, kSpineLow, kSpineHigh, kChest, kNeck, kHead,
    kSide,                       // from here 25 for the left side and 25 for the right
    kClavicle = 0, kUpperArm, kForearm, kForearmA, kForearmB, kHand,
    kFinger,                     // thumb, index, middle, ring, little: three each
    kThigh = kFinger + 15, kShin, kFoot, kToes,
    kPerSide,
    kBones = kSide + 2 * kPerSide
};
inline int Left(int bone) { return kSide + bone; }
inline int Of(int side, int bone) { return kSide + side * kPerSide + bone; }        // side: 0 left, 1 right
inline int Finger(int side, int finger, int joint) { return Of(side, kFinger + 3 * finger + joint); }

// Where the joints are while the figure stands upright, feet on the ground at y = 0, looking
// along -z. A bone's joint is where it begins.
struct Build {
    V3 joint[kBones];
    V3 tip[2][5];                // the ends of the fingers
    V3 toe[2];
    V3 eyes;
};

inline float Height(const Build & b) { return b.eyes.y; }

inline void Scale(Build & b, float s) {
    for (int i = 0; i < kBones; i++) b.joint[i] = b.joint[i] * s;
    for (int side = 0; side < 2; side++) { for (int f = 0; f < 5; f++) b.tip[side][f] = b.tip[side][f] * s; b.toe[side] = b.toe[side] * s; }
    b.eyes = b.eyes * s;
}

// The bones that move one point of the skin, and how much each does.
struct Skin { uint8_t bone[4]; float share[4]; };

// A joint and which way its bone lies.
struct Frame { V3 at; Turn3 turn; };

inline V3 PoleOf(const V3 & a, const V3 & b, const V3 & c, const V3 & otherwise) {
    const V3 line = Unit(c - a, Vec(0, -1, 0)), off = (b - a) - line * Dot(b - a, line);
    return Unit(off + otherwise * 0.004f, otherwise);
}
// The back of a hand, from the way its fingers and its thumb point.
inline V3 BackOfHand(int side, const V3 & fingers, const V3 & thumb) { const V3 n = side ? Cross(fingers, thumb) : Cross(thumb, fingers); return Unit(n, Vec(side ? 1.0f : -1.0f, 0, 0)); }

inline void Rest(const Build & b, Frame out[kBones]) {
    const Turn3 up = Straight();
    for (int i = 0; i < kBones; i++) { out[i].at = b.joint[i]; out[i].turn = up; }
    for (int s = 0; s < 2; s++) {
        const V3 shoulder = b.joint[Of(s, kUpperArm)], elbow = b.joint[Of(s, kForearm)], wrist = b.joint[Of(s, kHand)];
        const V3 pole = PoleOf(shoulder, elbow, wrist, Vec(0, 0, 1));
        out[Of(s, kUpperArm)].turn = Along(elbow - shoulder, pole);
        const Turn3 fore = Along(wrist - elbow, pole);
        for (int k = kForearm; k <= kForearmB; k++) out[Of(s, k)].turn = fore;
        const V3 fingers = b.joint[Finger(s, 2, 0)] - wrist, across = b.joint[Finger(s, 1, 0)] - b.joint[Finger(s, 4, 0)];
        const V3 back = BackOfHand(s, fingers, across);
        out[Of(s, kHand)].turn = Along(fingers, back);
        for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) {
            const V3 to = j < 2 ? b.joint[Finger(s, f, j + 1)] : b.tip[s][f];
            // A thumb bends across the palm, not into it.
            const V3 side = 0 == f ? Unit(back * 0.45f + across * (1.0f / (Long(across) + 1e-6f)) * 0.9f, back) : back;
            out[Finger(s, f, j)].turn = Along(to - b.joint[Finger(s, f, j)], side);
        }
        const V3 hip = b.joint[Of(s, kThigh)], knee = b.joint[Of(s, kShin)], ankle = b.joint[Of(s, kFoot)];
        const V3 ahead = PoleOf(hip, knee, ankle, Vec(0, 0, -1));
        out[Of(s, kThigh)].turn = Along(knee - hip, ahead);
        out[Of(s, kShin)].turn = Along(ankle - knee, ahead);
        const V3 toes = b.joint[Of(s, kToes)] - ankle;
        out[Of(s, kFoot)].turn = out[Of(s, kToes)].turn = Along(Vec(0, 1, 0), Vec(-toes.x, 0, -toes.z));
    }
}

// ---------------------------------------------------------------------------------
// Closing a hand
// ---------------------------------------------------------------------------------

inline bool HoldsGun(int what) { return kHeldRifle == what || kHeldPistol == what; }

// How thick the fingers are, at each of their three parts.
inline float Thick(int finger, int part) {
    static const float thick[5][3] = { { 0.0140f, 0.0122f, 0.0105f }, { 0.0108f, 0.0099f, 0.0085f }, { 0.0111f, 0.0102f, 0.0088f }, { 0.0106f, 0.0097f, 0.0083f }, { 0.0094f, 0.0086f, 0.0074f } };
    return thick[finger][part];
}

// Where the fifteen bones of the fingers are in the hand, from the wrist and by the hand's own
// turn. Each finger bends until it touches: a part that does stops, with all before it, and what
// is after it bends on.
inline void CloseHand(const Build & b, const Frame * rest, int s, int what, const V3 & half, float bow, float squeeze, float trigger, Frame out[15], const V3 & pull = Vec(0, 0, 0), bool point = false, bool thumbUp = false) {
    const Frame & hand = rest[Of(s, kHand)];
    const float palm = Long(b.joint[Finger(s, 2, 0)] - b.joint[Of(s, kHand)]), size = palm / kPalmLong, side = s ? -1.0f : 1.0f;
    const Grip g = GripOf(what, half, bow, squeeze, trigger, pull, point, thumbUp);
    // From the hand to the hold, which is where the grips are described.
    const auto toHold = [&](const V3 & p) { return Vec(p.x * side, p.y - 0.80f * palm, p.z + 0.30f * palm); };
    // How far a part of a finger is from what is nearest to it: less than nothing, and it is in it.
    const auto gap = [&](const V3 & from, const V3 & to, float thick) {
        float least = 1.0f;
        for (int k = 1; k <= 4; k++) {
            const V3 p = toHold(Mix(from, to, 0.25f * (float)k - (4 == k ? 0.08f : 0.0f)));
            for (int i = 0; i < g.solids; i++) { const float d = Outside(g.solid[i], p) - thick; if (d < least) least = d; }
        }
        return least;
    };
    const int steps = 30;
    for (int finger = 0; finger < 5; finger++) {
        V3 step[3];
        Turn3 next[3];
        for (int j = 0; j < 3; j++) {
            const Frame & now = rest[Finger(s, finger, j)];
            step[j] = now.turn.Undo((j < 2 ? b.joint[Finger(s, finger, j + 1)] : b.tip[s][finger]) - now.at);
            next[j] = j < 2 ? now.turn.Undo(rest[Finger(s, finger, j + 1)].turn) : Straight();
        }
        const V3 root = hand.turn.Undo(b.joint[Finger(s, finger, 0)] - hand.at);
        const Turn3 first = hand.turn.Undo(rest[Finger(s, finger, 0)].turn);
        const int four = finger - 1;
        const auto place = [&](const float bend[3], Frame q[3], V3 end[3]) {
            V3 at = root;
            Turn3 turn = first;
            if (1 == finger && g.pulls) {
                // Straight at the trigger, as seen on the back of the hand.
                const V3 way = g.trigger - toHold(root);
                const V3 flat = Unit(Vec(way.x * side, way.y > 0.02f ? way.y : 0.02f, 0), Vec(0, 1, 0));
                turn = Along(Vec(Clamp(flat.x, -0.35f, 0.50f), flat.y, 0), Vec(0, 0, 1));
            } else if (finger) turn = AboutZ((s ? 1.0f : -1.0f) * g.splay[four]).Do(turn);
            for (int j = 0; j < 3; j++) {
                if (1 == finger && g.pulls) turn = turn.Do(AboutX(-bend[j]));
                else if (finger) turn = turn.Do(AboutX(-(g.open[four][j] + (g.shut[four][j] - g.open[four][j]) * bend[j])));
                else {
                    const V3 way = Mix(g.thumb[0][j], g.thumb[1][j], bend[j]);
                    turn = Along(Vec(way.x * side, way.y, way.z), Vec(g.nail.x * side, g.nail.y, g.nail.z));
                }
                q[j].at = at;
                q[j].turn = turn;
                at = at + turn.Do(step[j]);
                end[j] = at;
                turn = turn.Do(next[j]);
            }
        };
        float bend[3] = { 1, 1, 1 };
        Frame q[3];
        V3 end[3];
        if (1 == finger && g.pulls) {
            // Bent so that its end comes to the trigger, whatever the hand.
            float best = 1e9f, found[3] = { 0.3f, 0.5f, 0.3f };
            for (int i = 0; i <= 14; i++) for (int k = 0; k <= 16; k++) {
                bend[0] = 0.08f * (float)i - 0.10f; bend[1] = 0.10f + 0.08f * (float)k; bend[2] = 0.55f * bend[1];
                place(bend, q, end);
                // A little rather a finger that is bent in the middle than one bent at its root.
                const float miss = Long(toHold(end[2]) - g.trigger) + 0.002f * fabsf(bend[0]);
                if (miss < best) { best = miss; found[0] = bend[0]; found[1] = bend[1]; found[2] = bend[2]; }
            }
            for (int j = 0; j < 3; j++) bend[j] = found[j];
        } else if (finger ? g.feels[four] : g.thumbFeels) {
            bend[0] = bend[1] = bend[2] = 0;
            bool still[3] = { false, false, false };
            // What already touches with the hand open may stay as deep, but goes hardly deeper: only
            // the part next to the hand, which is soft, gives a little.
            const float give = finger ? 0.0045f : 0.0030f;
            float most[3];
            place(bend, q, end);
            for (int j = 0; j < 3; j++) { const float d = gap(q[j].at, end[j], Thick(finger, j) * size) - (j ? 0.0004f : give); most[j] = d < -0.0008f ? d : -0.0008f; }
            for (int n = 1; n <= steps && !(still[0] && still[1] && still[2]); n++) {
                for (int j = 0; j < 3; j++) {
                    if (still[j]) continue;
                    const float was = bend[j];
                    bend[j] += 1.0f / (float)steps;
                    place(bend, q, end);
                    for (int k = j; k < 3; k++) {
                        const float d = gap(q[k].at, end[k], Thick(finger, k) * size);
                        if (d >= most[k]) { const float now = d - (k ? 0.0004f : give); if (now > most[k]) most[k] = now < -0.0008f ? now : -0.0008f; continue; }
                        // This far and no further, and what is nearer to the hand stays too.
                        bend[j] = was;
                        for (int i = 0; i <= j; i++) still[i] = true;
                        break;
                    }
                }
            }
        }
        place(bend, q, end);
        for (int j = 0; j < 3; j++) out[3 * finger + j] = q[j];
    }
}

// ---------------------------------------------------------------------------------
// What is known of the player
// ---------------------------------------------------------------------------------

struct Hand {
    bool valid = false;
    float at[3] = {};            // the middle of the closed hand, as OpenXR's grip has it
    float turn[4] = { 0, 0, 0, 1 };
    int holds = kEmptyHand;      // what is in it: see MirvVrGrip.h
    V3 half = { 0, 0, 0 };       // half the size of that, where it differs
    float bow = 0.0f;
    V3 pull = { 0, 0, 0 };       // of a gun: where its trigger is from its grip, in the hold
    float squeeze = 0.0f;        // 0 to 1, how far the three lower fingers are closed
    float trigger = 0.0f;        // and the first one
    bool point = false;          // the first finger is off the trigger
    bool thumbUp = false;        // and the thumb off everything
};

struct Input {
    float eyes[3] = {};          // as they would be with the head held up: AfxVrBody::BodyEyes
    float yaw = 0.0f;            // of the body, in degrees
    float look = 0.0f;           // how far down the head looks, in degrees
    float down = 0.62f;          // how far below the eyes the belt is worn
    float floor = 0.0f;          // how high the game's floor is in the room
    float span = 0.0f;           // from one fist to the other with both arms out; 0: not measured
    bool onGround = true;
    Hand hand[2];                // left, right
    // From the room to the map, level: turned by `mapTurn` radians about y and then moved. The
    // feet stand in the map while the room is carried through it.
    float mapTurn = 0.0f, mapAt[2] = {};
    float dt = 0.011f;
};

// One movement for each bone, as three rows of four: from where its skin is at rest to where
// it is now.
struct Pose {
    float bone[kBones][12];
    Frame frame[kBones];         // the same as joints, for whoever wants to hang something on them
    bool valid = false;
};

// ---------------------------------------------------------------------------------
// The body
// ---------------------------------------------------------------------------------

struct Foot {
    bool step = false;
    float at[2] = {}, yaw = 0;           // in the map: where it stands, or stood before this step
    float to[2] = {}, toYaw = 0;
    float time = 0, whole = 0.3f;        // of the step
    float lift = 0;                      // how high it is now
};

class Body {
public:
    bool started = false;
    Foot foot[2];
    float speed[2] = {};                 // of the body through the map, metres a second
    float twist = 0;                     // of the chest over the hips, radians
    float crouch = 0;                    // 0 upright to 1
    float air = 0;                       // 0 on the ground to 1
    float handHere[2] = {};              // how much each arm follows its controller
    V3 handWas[2] = {};
    Turn3 shape[2][15];                  // how the fingers are bent, in the hand
    bool shaped[2] = {};
    Frame closed[2][15];                 // how they would be if nothing had to move
    float closedFor[2][12] = {};
    unsigned steps = 0;                  // taken so far, for the tests

    void Stop() { *this = Body(); }

    void Solve(const Build & b, const Input & in, Pose & out) {
        const float pi = 3.14159265f;
        const float dt = Clamp(in.dt, 0.0005f, 0.1f), yaw = in.yaw * pi / 180.0f;
        out.valid = false;
        const V3 eyes = Vec(in.eyes);
        if (!Sane(eyes) || !(fabsf(in.yaw) < 1e5f) || !(fabsf(in.floor) < 1e4f)) return;
        const Turn3 facing = AboutY(yaw);
        Frame rest[kBones];
        Rest(b, rest);
        Frame * f = out.frame;
        const auto put = [&](int bone, const V3 & at, const Turn3 & turn) { f[bone].at = at; f[bone].turn = turn; };

        // --- the torso ---
        // The neck keeps its place under the eyes, and the hips theirs under the neck.
        // Whoever looks down at themselves pulls their chest in; without that it would be right
        // before their eyes, and the legs would never be seen. The feet stay where they are.
        const float tuck = Smooth(Clamp((in.look - 10.0f) / 50.0f, 0.0f, 1.0f));
        const V3 neck = eyes - facing.Do(b.eyes - b.joint[kNeck]) + facing.Do(Vec(0, -0.040f * tuck, 0.250f * tuck));
        const float floor = in.floor;
        V3 hips = neck - facing.Do(b.joint[kNeck] - b.joint[kPelvis]) - facing.Do(Vec(0, -0.040f * tuck, 0.110f * tuck));
        hips.y -= Clamp(in.down - 0.62f, -0.12f, 0.12f) * 0.8f;
        const float legs = Long(b.joint[Left(kShin)] - b.joint[Left(kThigh)]) + Long(b.joint[Left(kFoot)] - b.joint[Left(kShin)]);
        const float hipDrop = b.joint[kPelvis].y - b.joint[Left(kThigh)].y, ankle = b.joint[Left(kFoot)].y;
        // How far down on its legs it is, and with that how much it leans and sits back.
        const float lowest = 0.32f * legs, height = hips.y - hipDrop - floor - ankle;
        const float wants = Clamp(1.0f - (height - 0.45f * legs) / (0.42f * legs), 0.0f, 1.0f);
        crouch = started ? crouch + (wants - crouch) * Clamp(dt * 14.0f, 0.0f, 1.0f) : wants;
        // Long steps take the hips down a little.
        hips.y -= 0.065f * Smooth(sqrtf(speed[0] * speed[0] + speed[1] * speed[1]) / 5.0f) * (1.0f - Smooth(crouch));
        air = Clamp((started ? air : 0.0f) + (in.onGround ? -dt * 9.0f : dt * 7.0f), 0.0f, 1.0f);
        hips = hips + facing.Do(Vec(0, 0, 0.11f * Smooth(crouch)));
        // Nobody sits through the floor: the back bends instead.
        const float above = floor + ankle + lowest + hipDrop;
        if (hips.y < above) { const float sunk = above - hips.y; hips.y = above; hips = hips + facing.Do(Vec(0, 0, Clamp(sunk * 0.8f, 0.0f, 0.25f))); }

        // The chest turns some of the way to where the hands are.
        float want = 0;
        {
            V3 reach = Vec(0, 0, 0);
            for (int s = 0; s < 2; s++) if (in.hand[s].valid) reach = reach + facing.Undo(Vec(in.hand[s].at) - neck);
            const float ahead = -reach.z + 0.25f;
            if (ahead > 0.05f) want = Clamp(-atan2f(reach.x, ahead) * 0.38f, -0.42f, 0.42f);
        }
        twist += (want - twist) * Clamp(dt * 8.0f, 0.0f, 1.0f);
        const V3 spine = Unit(neck - hips, Vec(0, 1, 0)), rests = facing.Do(Unit(b.joint[kNeck] - b.joint[kPelvis], Vec(0, 1, 0)));
        // Leaning is the turn that takes the back it has at rest to the one it needs.
        const auto lean = [&](float share, float turned) {
            const V3 to = Unit(Mix(rests, spine, share), Vec(0, 1, 0)), axis = Cross(rests, to);
            const float s = Long(axis), c = Dot(rests, to);
            Turn3 t = facing.Do(AboutY(turned));
            if (s < 1e-5f) return t;
            const V3 a = axis * (1.0f / s);
            const auto turn = [&](const V3 & v) { return v * c + Cross(a, v) * s + a * (Dot(a, v) * (1.0f - c)); };
            t.x = turn(t.x); t.y = turn(t.y); t.z = turn(t.z);
            return t;
        };
        const float bend = Smooth(crouch);
        put(kPelvis, hips, lean(0.55f + 0.3f * bend, 0.0f));
        const int back[3] = { kSpineLow, kSpineHigh, kChest };
        const float whole = b.joint[kNeck].y - b.joint[kPelvis].y;
        const Turn3 atRest = facing;
        for (int i = 0; i < 3; i++) {
            const float t = whole > 0.05f ? Clamp((b.joint[back[i]].y - b.joint[kPelvis].y) / whole, 0.0f, 1.0f) : 0.3f * (float)(i + 1);
            const V3 off = atRest.Do((b.joint[back[i]] - b.joint[kPelvis]) - (b.joint[kNeck] - b.joint[kPelvis]) * t);
            // A round back, not a stick, when it is bent.
            const V3 round = facing.Do(Vec(0, 0, 0.05f * bend * 4.0f * t * (1.0f - t)));
            put(back[i], Mix(hips, neck, t) + off + round, lean(1.0f + 0.12f * bend * (t - 0.5f), twist * (0.25f + 0.75f * t)));
        }
        put(kNeck, neck, lean(1.0f, twist));
        const V3 headOff = b.joint[kHead] - b.joint[kNeck];
        put(kHead, neck + facing.Do(headOff), facing);

        // --- the arms ---
        const Turn3 chest = f[kChest].turn;
        for (int s = 0; s < 2; s++) {
            const float out1 = s ? 1.0f : -1.0f;
            const Hand & h = in.hand[s];
            const V3 at = Vec(h.at);
            const bool here = h.valid && Sane(at);
            handHere[s] = Clamp((started ? handHere[s] : here ? 1.0f : 0.0f) + (here ? dt : -dt) * 4.0f, 0.0f, 1.0f);

            const Frame & restHand = rest[Of(s, kHand)];
            const V3 knuckle = b.joint[Finger(s, 2, 0)] - b.joint[Of(s, kHand)];
            const float palm = Long(knuckle);
            // A closed hand round what it holds: the fingers' tube runs up, and the hand behind it.
            Turn3 hand;
            V3 wrist;
            const V3 hang = f[kChest].at + chest.Do(b.joint[Of(s, kUpperArm)] - b.joint[kChest]) + facing.Do(Vec(out1 * 0.10f, -0.50f * b.eyes.y / 1.626f, -0.10f));
            const Turn3 hangs = Along(facing.Do(Vec(0, -1.0f, -0.25f)), facing.Do(Vec(out1, 0, 0.2f)));
            if (here) {
                const Turn3 g = FromQuat(h.turn);
                V3 fingers, thumb;
                if (HoldsGun(h.holds)) { thumb = Unit(g.y * 0.97f + g.z * -0.24f, g.y); fingers = Unit(g.z * -0.97f + g.y * -0.24f, g.z * -1.0f); }
                else { fingers = g.y * -1.0f; thumb = g.z * -1.0f; }
                const V3 outside = BackOfHand(s, fingers, thumb);
                hand = Along(fingers, outside);
                wrist = at - fingers * (palm * 0.80f) + outside * (palm * 0.30f);
                const V3 shift = GripOf(h.holds, h.half, h.bow, h.squeeze, h.trigger).shift;
                wrist = wrist + thumb * shift.x + fingers * shift.y + outside * shift.z;
                handWas[s] = facing.Undo(wrist - neck);
            } else {
                hand = hangs;
                wrist = neck + facing.Do(handWas[s]);
            }
            if (handHere[s] < 1.0f) {
                const float k = Smooth(handHere[s]);
                if (0.0f == handHere[s] || !started) wrist = here ? wrist : hang; else wrist = Mix(hang, wrist, k);
                hand = Along(Mix(hangs.y, hand.y, k), Mix(hangs.z, hand.z, k));
            }

            // The shoulder goes along with the hand a little.
            const V3 collar = b.joint[Of(s, kClavicle)], socket = b.joint[Of(s, kUpperArm)];
            const V3 collarAt = f[kChest].at + chest.Do(collar - b.joint[kChest]);
            V3 shoulder = f[kChest].at + chest.Do(socket - b.joint[kChest]);
            const float upper = Long(b.joint[Of(s, kForearm)] - socket), fore = Long(b.joint[Of(s, kHand)] - b.joint[Of(s, kForearm)]);
            const V3 way = wrist - shoulder;
            // As long as the player's own, if those have been measured.
            const float own = in.span > 0.0f ? Clamp((0.5f * in.span - fabsf(socket.x) - palm * 0.80f) / (upper + fore), 0.85f, 1.25f) : 1.0f;
            const float stretched = Long(way), whole2 = (upper + fore) * own;
            const V3 local = chest.Undo(way);
            float give = Smooth((stretched - 0.80f * whole2) / (0.30f * whole2)) * 0.07f;
            shoulder = shoulder + Unit(way, Vec(0, -1, 0)) * give + chest.Do(Vec(0, Clamp(local.y / whole2, 0.0f, 1.0f) * 0.045f, 0));
            const V3 wasBone = chest.Do(socket - collar), isBone = shoulder - collarAt;
            put(Of(s, kClavicle), collarAt, TurnBy(wasBone, isBone, chest));

            // The elbow hangs down and out, and goes with the little finger's side of the hand.
            const float high = Clamp(local.y / whole2, -1.0f, 1.0f), across = Clamp(-out1 * local.x / whole2, 0.0f, 1.0f);
            V3 pole = chest.Do(Vec(out1 * (0.42f + 0.45f * Clamp(high, 0.0f, 1.0f) + 0.30f * across), -0.85f, 0.38f - 0.30f * Clamp(high, 0.0f, 1.0f)));
            const V3 little = s ? Cross(hand.y, hand.z) : Cross(hand.z, hand.y);       // where the little finger is
            pole = Unit(pole, Vec(0, -1, 0)) + little * (0.45f * handHere[s]);
            const V3 to = wrist - shoulder;
            const float reach = Long(to);
            // And it goes to where the wrist is bent less: nobody holds a hand up with it cocked
            // as far as it goes, they lift the elbow.
            {
                const V3 way1 = Unit(to, chest.Do(Vec(0, -1, 0))), behind = to - hand.y * fore;
                pole = pole + (behind - way1 * Dot(behind, way1)) * (1.1f / fore * handHere[s]);
            }
            // Longer arms than the figure's stretch it, for the hand has to be where it is.
            const float stretch = Clamp(reach / (0.985f * whole2), 1.0f, 1.6f);
            const float la = upper * own * stretch, lb = fore * own * stretch;
            const V3 dir = Unit(to, chest.Do(Vec(0, -1, 0)));
            const float d = Clamp(reach, fabsf(la - lb) + 0.02f, la + lb);
            const float along = (la * la - lb * lb + d * d) / (2.0f * d), off = sqrtf(la * la > along * along ? la * la - along * along : 0.0f);
            const V3 side = Along(dir, pole).z;
            const V3 elbow = shoulder + dir * along + side * off;
            put(Of(s, kUpperArm), shoulder, Along(elbow - shoulder, side));
            const Turn3 low = Along(wrist - elbow, side);
            put(Of(s, kForearm), elbow, low);
            put(Of(s, kHand), wrist, hand);
            // The forearm turns with the hand, more so towards it.
            {
                const V3 restBack = rest[Of(s, kForearm)].turn.Undo(restHand.turn.z);     // where the hand's back is when the arm is not wrung
                const V3 plain = low.Do(restBack);
                const V3 a = plain - low.y * Dot(plain, low.y), c = hand.z - low.y * Dot(hand.z, low.y);
                float wrung = 0;
                if (Long(a) > 0.05f && Long(c) > 0.05f) wrung = atan2f(Dot(Cross(a, c), low.y), Dot(a, c));
                // Past what an arm can do it has gone the other way round. Keep to the one it was at.
                const float usual = s ? 0.35f : -0.35f;
                if (wrung - usual > pi) wrung -= 2.0f * pi; else if (wrung - usual < -pi) wrung += 2.0f * pi;
                for (int k = 0; k < 2; k++) {
                    const float share = k ? 0.85f : 0.42f;
                    put(Of(s, k ? kForearmB : kForearmA), elbow, low.Do(AboutY(wrung * share)));
                }
            }
            Fingers(b, rest, s, h, here, dt, f);
        }

        // --- the legs ---
        Legs(b, in, rest, facing, hips, hips - facing.Do(Vec(0, 0, 0.140f * tuck)), floor, dt, f);

        // --- what the skin needs ---
        for (int i = 0; i < kBones; i++) {
            const float s = Stretch(b, f, i);
            Turn3 r = f[i].turn;
            const Turn3 & q = rest[i].turn;
            r.y = r.y * s;
            // r * transpose(q), and the shift that puts the joint where it belongs.
            const V3 col[3] = { r.x * q.x.x + r.y * q.y.x + r.z * q.z.x, r.x * q.x.y + r.y * q.y.y + r.z * q.z.y, r.x * q.x.z + r.y * q.y.z + r.z * q.z.z };
            const V3 & p = rest[i].at;
            const V3 shift = f[i].at - (col[0] * p.x + col[1] * p.y + col[2] * p.z);
            float * m = out.bone[i];
            m[0] = col[0].x; m[1] = col[1].x; m[2] = col[2].x; m[3] = shift.x;
            m[4] = col[0].y; m[5] = col[1].y; m[6] = col[2].y; m[7] = shift.y;
            m[8] = col[0].z; m[9] = col[1].z; m[10] = col[2].z; m[11] = shift.z;
        }
        started = true;
        out.valid = true;
    }

private:
    // `turn` and the shortest further turn that takes `from` to `to`.
    static Turn3 TurnBy(const V3 & from, const V3 & to, const Turn3 & turn) {
        const V3 a = Unit(from, Vec(1, 0, 0)), b = Unit(to, a), axis = Cross(a, b);
        const float s = Long(axis), c = Dot(a, b);
        if (s < 1e-5f) return turn;
        const V3 n = axis * (1.0f / s);
        const auto r = [&](const V3 & v) { return v * c + Cross(n, v) * s + n * (Dot(n, v) * (1.0f - c)); };
        Turn3 o = { r(turn.x), r(turn.y), r(turn.z) };
        return o;
    }

    static float Stretch(const Build & b, const Frame * f, int i) {
        if (i < kSide) return 1.0f;
        const int s = (i - kSide) / kPerSide, k = (i - kSide) % kPerSide;
        const auto by = [&](int from, int to) {
            const float was = Long(b.joint[Of(s, to)] - b.joint[Of(s, from)]);
            return was > 0.01f ? Clamp(Long(f[Of(s, to)].at - f[Of(s, from)].at) / was, 0.5f, 2.0f) : 1.0f;
        };
        if (kUpperArm == k) return by(kUpperArm, kForearm);
        if (k >= kForearm && k <= kForearmB) return by(kForearm, kHand);
        if (kThigh == k) return by(kThigh, kShin);
        if (kShin == k) return by(kShin, kFoot);
        return 1.0f;
    }

    // The fingers close round what is held, and go from one hold to the next without a jump.
    void Fingers(const Build & b, const Frame * rest, int s, const Hand & h, bool here, float dt, Frame * f) {
        // Worked out only when something about it is new.
        const float key[12] = { (float)(here ? h.holds : (int)kEmptyHand), h.half.x, h.half.y, h.half.z, h.bow, here ? floorf(Clamp(h.squeeze == h.squeeze ? h.squeeze : 0.0f, 0, 1) * 50.0f + 0.5f) / 50.0f : 0.0f,
            here ? floorf(Clamp(h.trigger == h.trigger ? h.trigger : 0.0f, 0, 1) * 50.0f + 0.5f) / 50.0f : 0.0f, Long(b.tip[s][2] - b.joint[Of(s, kHand)]), h.pull.x, h.pull.y, here && h.point ? 1.0f : 0.0f, here && h.thumbUp ? 1.0f : 0.0f };
        Frame * now = closed[s];
        if (!shaped[s] || 0 != memcmp(key, closedFor[s], sizeof(key))) {
            memcpy(closedFor[s], key, sizeof(key));
            CloseHand(b, rest, s, (int)key[0], h.half, h.bow, key[5], key[6], now, h.pull, key[10] > 0, key[11] > 0);
        }
        const float go = started && shaped[s] ? 1.0f - expf(-dt * 22.0f) : 1.0f;
        shaped[s] = true;
        const Frame & hand = f[Of(s, kHand)];
        for (int finger = 0; finger < 5; finger++) {
            V3 at = now[3 * finger].at;
            for (int j = 0; j < 3; j++) {
                const int k = 3 * finger + j, i = Finger(s, finger, j);
                Turn3 & t = shape[s][k];
                t = go >= 1.0f ? now[k].turn : Along(Mix(t.y, now[k].turn.y, go), Mix(t.z, now[k].turn.z, go));
                f[i].at = hand.at + hand.turn.Do(at);
                f[i].turn = hand.turn.Do(t);
                if (j < 2) at = at + t.Do(rest[i].turn.Undo(rest[Finger(s, finger, j + 1)].at - rest[i].at));
            }
        }
    }

    static float Wrap(float a) { const float pi = 3.14159265f; if (!(a > -1e4f && a < 1e4f)) return 0; while (a > pi) a -= 2 * pi; while (a <= -pi) a += 2 * pi; return a; }

    void Legs(const Build & b, const Input & in, const Frame * rest, const Turn3 & facing, const V3 & hips, const V3 & over, float floor, float dt, Frame * f) {
        const float pi = 3.14159265f, yaw = in.yaw * pi / 180.0f;
        const float ct = cosf(in.mapTurn), st = sinf(in.mapTurn);
        const auto toMap = [&](const V3 & p, float o[2]) { o[0] = in.mapAt[0] + ct * p.x + st * p.z; o[1] = in.mapAt[1] - st * p.x + ct * p.z; };
        const auto toRoom = [&](const float m[2], float y) { const float x = m[0] - in.mapAt[0], z = m[1] - in.mapAt[1]; return Vec(ct * x - st * z, y, st * x + ct * z); };
        const float mapYaw = yaw + in.mapTurn;

        // How fast it goes through the map.
        float middle[2];
        toMap(over, middle);
        if (!started || !hadMiddle) { was[0] = middle[0]; was[1] = middle[1]; hadMiddle = true; }
        const float moved[2] = { middle[0] - was[0], middle[1] - was[1] };
        was[0] = middle[0]; was[1] = middle[1];
        const bool jumped = moved[0] * moved[0] + moved[1] * moved[1] > 1.0f;
        for (int k = 0; k < 2; k++) speed[k] = jumped ? 0.0f : speed[k] + (moved[k] / dt - speed[k]) * Clamp(dt * 12.0f, 0.0f, 1.0f);
        const float fast = sqrtf(speed[0] * speed[0] + speed[1] * speed[1]);

        const float bend = Smooth(crouch), size = b.eyes.y / 1.626f;
        // How long both steps of a walk take together, and how much of that a foot is down.
        const float stride = (0.95f + 0.30f * fast) * size * (1.0f - 0.35f * bend), cycle = Clamp(stride / (fast > 0.3f ? fast : 0.3f), 0.42f, 1.3f);
        const float down = Clamp(0.66f - 0.074f * fast, 0.29f, 0.66f), swing = (1.0f - down) * cycle;

        // It lands less far ahead than it is left behind, the more so the faster.
        const float before = Clamp(0.5f - 0.032f * fast, 0.34f, 0.5f);
        float home[2][2], turned[2];
        for (int s = 0; s < 2; s++) {
            const float out1 = s ? 1.0f : -1.0f;
            const float hipOut = fabsf(b.joint[Of(s, kThigh)].x);
            const float wide = hipOut * 1.12f + 0.055f * bend, ahead = (s ? 0.05f : -0.06f) * (1.0f - Clamp(fast, 0.0f, 1.0f)) - 0.05f * bend;
            const V3 p = over + facing.Do(Vec(out1 * wide, 0, ahead + 0.02f));
            toMap(p, home[s]);
            turned[s] = mapYaw - out1 * (0.16f + 0.18f * bend) * (1.0f - 0.7f * Clamp(fast * 0.5f, 0.0f, 1.0f));
        }

        if (fast > 0.35f) {
            // Whichever foot is further behind goes first.
            if (!walking) {
                float behind[2];
                for (int s = 0; s < 2; s++) behind[s] = -(foot[s].at[0] - home[s][0]) * speed[0] - (foot[s].at[1] - home[s][1]) * speed[1];
                phase = down - 0.001f + (behind[1] > behind[0] ? 0.5f : 0.0f);
            }
            phase += dt / cycle;
            phase -= floorf(phase);
        }
        walking = fast > 0.35f;
        for (int s = 0; s < 2; s++) {
            Foot & o = foot[s], & other = foot[1 - s];
            const float dx = o.at[0] - home[s][0], dz = o.at[1] - home[s][1], away = sqrtf(dx * dx + dz * dz);
            if (!started || jumped || !(away < 1.6f)) { o = Foot(); o.at[0] = o.to[0] = home[s][0]; o.at[1] = o.to[1] = home[s][1]; o.yaw = o.toYaw = turned[s]; continue; }
            if (air > 0.0f && !in.onGround) {
                // Off the ground the feet go along with the body.
                const float k = Clamp(dt * 10.0f, 0.0f, 1.0f);
                o.at[0] += (home[s][0] - o.at[0]) * k + moved[0] * (1 - k); o.at[1] += (home[s][1] - o.at[1]) * k + moved[1] * (1 - k);
                o.yaw += Wrap(turned[s] - o.yaw) * k;
                o.step = false; o.lift *= 1 - k;
                continue;
            }
            const bool walks = fast > 0.35f;
            if (walks) {
                // Turn about, each half a round after the other: down for its share of the round
                // and through the air for the rest.
                const float at = phase + 0.5f * (float)s, round = at - floorf(at);
                const bool lifts = round >= down;
                if (lifts && !o.step) { o.step = true; steps++; }
                else if (!lifts && o.step) { o.step = false; o.at[0] = o.to[0]; o.at[1] = o.to[1]; o.yaw = o.toYaw; o.lift = 0; }
                if (o.step) { o.whole = swing; o.time = (round - down) * cycle; }
            } else if (!o.step) {
                // Standing, a foot moves when it is too far from where it belongs or points too
                // far away. One at a time, the one that is further from its place first.
                const float ox = other.at[0] - home[1 - s][0], oz = other.at[1] - home[1 - s][1];
                const bool due = away > 0.13f * size || fabsf(Wrap(turned[s] - o.yaw)) > 0.55f;
                if (due && !other.step && away >= sqrtf(ox * ox + oz * oz) - 1e-4f) {
                    o.step = true;
                    o.time = 0;
                    o.whole = 0.26f;
                    steps++;
                }
            } else o.time += dt;
            if (o.step) {
                const float t = Clamp(o.time / o.whole, 0.0f, 1.0f), left = o.whole - o.time > 0 ? o.whole - o.time : 0.0f;
                // It lands as far ahead as it will be left behind.
                const float lead = left + (fast > 0.35f ? before * down * cycle : 0.10f);
                for (int k = 0; k < 2; k++) o.to[k] = home[s][k] + speed[k] * lead;
                o.toYaw = turned[s];
                o.lift = sinf(pi * powf(t, 0.85f)) * (0.055f + 0.030f * Clamp(fast, 0.0f, 5.0f)) * size;
                if (t >= 1.0f && !walks) { o.step = false; o.at[0] = o.to[0]; o.at[1] = o.to[1]; o.yaw = o.toYaw; o.lift = 0; }
            }
        }

        const float legRest = b.joint[Left(kFoot)].y;
        for (int s = 0; s < 2; s++) {
            const float out1 = s ? 1.0f : -1.0f;
            const Foot & o = foot[s];
            const float t = o.step ? Smooth(o.time / o.whole) : 0.0f;
            const float map[2] = { o.at[0] + (o.to[0] - o.at[0]) * t, o.at[1] + (o.to[1] - o.at[1]) * t };
            const float footYaw = o.yaw + Wrap(o.toYaw - o.yaw) * t - in.mapTurn;
            const V3 hip = hips + f[kPelvis].turn.Do(b.joint[Of(s, kThigh)] - b.joint[kPelvis]);
            const float thigh = Long(b.joint[Of(s, kShin)] - b.joint[Of(s, kThigh)]), shin = Long(b.joint[Of(s, kFoot)] - b.joint[Of(s, kShin)]), whole = thigh + shin;
            V3 at = toRoom(map, floor + legRest + o.lift);
            // In the air the legs hang, a little drawn up.
            if (air > 0.0f) {
                const V3 hang = hip + facing.Do(Vec(out1 * 0.02f, -0.86f * whole, s ? 0.10f : -0.06f));
                at = Mix(at, Vec(hang.x, hang.y > floor + legRest ? hang.y : floor + legRest, hang.z), Smooth(air));
            }
            // The heel comes off the ground when the leg would not reach, when it is about to
            // leave the ground, and in a crouch.
            float heel = 0.10f * bend + (o.step ? 0.65f * sinf(pi * Clamp(o.time / o.whole, 0.0f, 1.0f)) * Clamp(0.25f + fast * 0.35f, 0.0f, 1.0f) : 0.0f) + 0.35f * air;
            const V3 ball = b.joint[Of(s, kToes)] - b.joint[Of(s, kFoot)];
            const float ballLong = sqrtf(ball.x * ball.x + ball.z * ball.z), most = 0.995f * whole;
            const Turn3 flat = AboutY(footYaw);
            for (int i = 0; i < 16 && heel < 1.05f; i++) {
                const V3 there = at + flat.Do(Vec(0, ball.y, -ballLong)) - flat.Do(AboutX(-heel)).Do(Vec(0, ball.y, -ballLong));
                if (Long(there - hip) <= most) break;
                heel += 0.06f;
            }
            // About the ball of the foot, which stays where it is.
            const V3 toes = at + flat.Do(Vec(0, ball.y, -ballLong));
            const Turn3 foot3 = flat.Do(AboutX(-heel));
            at = toes - foot3.Do(Vec(0, ball.y, -ballLong));
            V3 to = at - hip;
            float d = Long(to);
            if (d > most) { at = hip + to * (most / d); to = at - hip; d = most; }
            const float least = fabsf(thigh - shin) + 0.05f;
            if (d < least) { at = hip + Unit(to, Vec(0, -1, 0)) * least; to = at - hip; d = least; }
            const V3 dir = Unit(to, Vec(0, -1, 0));
            const float along = (thigh * thigh - shin * shin + d * d) / (2.0f * d), off = sqrtf(thigh * thigh > along * along ? thigh * thigh - along * along : 0.0f);
            // The knee points where the foot and the body between them do, and out in a crouch.
            const V3 ahead = Unit(flat.z * -0.6f + facing.z * -0.5f + facing.x * (out1 * (0.05f + 0.32f * bend)), facing.z * -1.0f);
            const V3 side = Along(dir, ahead).z, knee = hip + dir * along + side * off;
            f[Of(s, kThigh)].at = hip; f[Of(s, kThigh)].turn = Along(knee - hip, side);
            f[Of(s, kShin)].at = knee; f[Of(s, kShin)].turn = Along(at - knee, side);
            // The foot of the build points out a little; its frame has that already.
            f[Of(s, kFoot)].at = at; f[Of(s, kFoot)].turn = foot3;
            f[Of(s, kToes)].at = at + foot3.Do(Vec(0, ball.y, -ballLong));
            f[Of(s, kToes)].turn = flat.Do(AboutX(-heel * 0.25f));
        }
        (void)rest;
    }

    float was[2] = {};
    float phase = 0;                     // of a round of two steps, while it walks
    bool hadMiddle = false, walking = false;
};

// ---------------------------------------------------------------------------------
// An ordinary body, for a figure of our own
// ---------------------------------------------------------------------------------

inline Build Ordinary() {
    Build b;
    memset(&b, 0, sizeof(b));
    b.joint[kPelvis] = Vec(0, 0.985f, 0.055f);
    b.joint[kSpineLow] = Vec(0, 1.075f, 0.050f);
    b.joint[kSpineHigh] = Vec(0, 1.190f, 0.055f);
    b.joint[kChest] = Vec(0, 1.310f, 0.070f);
    b.joint[kNeck] = Vec(0, 1.478f, 0.080f);
    b.joint[kHead] = Vec(0, 1.560f, 0.060f);
    b.eyes = Vec(0, 1.626f, 0.0f);
    for (int s = 0; s < 2; s++) {
        const float x = s ? 1.0f : -1.0f;
        b.joint[Of(s, kClavicle)] = Vec(x * 0.030f, 1.420f, 0.040f);
        const V3 shoulder = Vec(x * 0.180f, 1.415f, 0.065f), elbow = Vec(x * 0.375f, 1.215f, 0.085f), wrist = Vec(x * 0.548f, 1.030f, 0.055f);
        b.joint[Of(s, kUpperArm)] = shoulder;
        for (int k = kForearm; k <= kForearmB; k++) b.joint[Of(s, k)] = elbow;
        b.joint[Of(s, kHand)] = wrist;
        // The hand goes on along the forearm, its back outwards and up, its thumb to the front.
        const V3 y = Unit(wrist - elbow, Vec(0, -1, 0)), t = Unit(Vec(0, 0, -1) - y * Dot(Vec(0, 0, -1), y), Vec(0, 0, -1));
        const V3 n = BackOfHand(s, y, t);
        const auto hand = [&](float along, float thumb, float back) { return wrist + y * along + t * thumb + n * back; };
        const float knuckle[4][3] = { { 0.088f, 0.028f, 0.004f }, { 0.092f, 0.006f, 0.006f }, { 0.087f, -0.015f, 0.004f }, { 0.078f, -0.034f, 0.000f } };
        const float part[4][3] = { { 0.042f, 0.026f, 0.022f }, { 0.046f, 0.029f, 0.023f }, { 0.043f, 0.027f, 0.023f }, { 0.033f, 0.020f, 0.020f } };
        for (int f = 0; f < 4; f++) {
            float a = knuckle[f][0];
            const float fan = knuckle[f][1] * 0.10f;
            for (int j = 0; j < 3; j++) { b.joint[Finger(s, f + 1, j)] = hand(a, knuckle[f][1] + fan * (float)j, knuckle[f][2] - 0.0025f * (float)j); a += part[f][j]; }
            b.tip[s][f + 1] = hand(a, knuckle[f][1] + fan * 3.0f, knuckle[f][2] - 0.008f);
        }
        b.joint[Finger(s, 0, 0)] = hand(0.022f, 0.026f, -0.010f);
        b.joint[Finger(s, 0, 1)] = hand(0.056f, 0.050f, -0.018f);
        b.joint[Finger(s, 0, 2)] = hand(0.083f, 0.064f, -0.022f);
        b.tip[s][0] = hand(0.108f, 0.075f, -0.025f);
        b.joint[Of(s, kThigh)] = Vec(x * 0.092f, 0.925f, 0.050f);
        b.joint[Of(s, kShin)] = Vec(x * 0.100f, 0.505f, 0.040f);
        b.joint[Of(s, kFoot)] = Vec(x * 0.105f, 0.092f, 0.070f);
        b.joint[Of(s, kToes)] = Vec(x * 0.118f, 0.030f, -0.065f);
        b.toe[s] = Vec(x * 0.122f, 0.022f, -0.150f);
    }
    return b;
}

} // namespace MirvVrFigure
