#pragma once

// What the hands do to the gun and the belt: which weapon hangs where, what counts as
// reaching for it, and the steps of a reload done by hand. No Windows, no engine and no
// headset, like MirvVrPlay.h, so all of it is tested.
//
// CS2's server decides when a gun is loaded and how many rounds it has, and nothing here
// changes that. Taking the old magazine out asks CS2 for its ordinary reload, and the hand
// has its own steps to finish while that runs. The gun fires when BOTH are done, so a hand
// can be slower than the button and never faster.

#include <math.h>
#include <stddef.h>
#include <string.h>

namespace AfxVrBody {

// ---------------------------------------------------------------------------------
// The guns
// ---------------------------------------------------------------------------------

enum Feed {
    kFeedNone,        // knife, Zeus, grenades, the bomb
    kFeedMagazine,    // out, in, and pull something back
    kFeedShells,      // one at a time into the tube, then pump
    kFeedBelt,        // a box of belted rounds; the same steps as a magazine
    kFeedCylinder,    // the revolver: empties out, a loader in, then the hammer
};

enum Slot {
    kSlotNone = -1,
    kSlotPrimary = 0, kSlotPistol, kSlotKnife, kSlotZeus, kSlotBomb,
    kSlotHe, kSlotFlash, kSlotSmoke, kSlotDecoy, kSlotFire,
    kSlotCount
};

struct Gun {
    int index;               // CS2's item definition index
    const char * name;       // what is drawn when a hand is over it
    int slot;
    int feed;
    // Where things are on it, in metres from the middle of the grip: along the barrel, up,
    // and to the right. Rounded by eye from the real things; reaching has to be easy anyway.
    float loadForward, loadUp;
    float cockForward, cockUp, cockRight;
    bool everyShot;          // a bolt or a pump, which can be worked after each shot
    float length;            // how long to draw it on the belt
};

inline const Gun * GunByIndex(int index) {
    static const Gun guns[] = {
        {  1, "Desert Eagle",  kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.24f },
        {  2, "Dual Berettas", kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.21f },
        {  3, "Five-SeveN",    kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.20f },
        {  4, "Glock-18",      kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.19f },
        {  7, "AK-47",         kSlotPrimary, kFeedMagazine, 0.17f, -0.03f, 0.14f, 0.07f, 0.03f, false, 0.60f },
        {  8, "AUG",           kSlotPrimary, kFeedMagazine, -0.18f, -0.03f, 0.18f, 0.08f, -0.03f, false, 0.55f },
        {  9, "AWP",           kSlotPrimary, kFeedMagazine, 0.15f, -0.02f, 0.05f, 0.07f, 0.05f, true, 0.75f },
        { 10, "FAMAS",         kSlotPrimary, kFeedMagazine, -0.16f, -0.03f, 0.08f, 0.11f, 0.0f, false, 0.52f },
        { 11, "G3SG1",         kSlotPrimary, kFeedMagazine, 0.17f, -0.03f, 0.22f, 0.08f, -0.03f, false, 0.70f },
        { 13, "Galil AR",      kSlotPrimary, kFeedMagazine, 0.17f, -0.03f, 0.14f, 0.08f, 0.02f, false, 0.60f },
        { 14, "M249",          kSlotPrimary, kFeedBelt,     0.14f, -0.03f, 0.16f, 0.06f, 0.05f, false, 0.70f },
        { 16, "M4A4",          kSlotPrimary, kFeedMagazine, 0.14f, -0.03f, 0.00f, 0.09f, 0.0f, false, 0.58f },
        { 17, "MAC-10",        kSlotPrimary, kFeedMagazine, 0.00f, -0.11f, 0.04f, 0.09f, 0.0f, false, 0.30f },
        { 19, "P90",           kSlotPrimary, kFeedMagazine, -0.02f, 0.12f, 0.14f, 0.07f, -0.04f, false, 0.42f },
        { 23, "MP5-SD",        kSlotPrimary, kFeedMagazine, 0.16f, -0.03f, 0.24f, 0.08f, -0.02f, false, 0.50f },
        { 24, "UMP-45",        kSlotPrimary, kFeedMagazine, 0.15f, -0.03f, 0.22f, 0.08f, -0.02f, false, 0.50f },
        { 25, "XM1014",        kSlotPrimary, kFeedShells,   0.12f, -0.01f, 0.13f, 0.06f, 0.04f, false, 0.65f },
        { 26, "PP-Bizon",      kSlotPrimary, kFeedMagazine, 0.20f, -0.02f, 0.14f, 0.07f, 0.03f, false, 0.50f },
        { 27, "MAG-7",         kSlotPrimary, kFeedMagazine, 0.00f, -0.11f, 0.24f, 0.02f, 0.0f, true, 0.42f },
        { 28, "Negev",         kSlotPrimary, kFeedBelt,     0.14f, -0.03f, 0.16f, 0.06f, 0.05f, false, 0.70f },
        { 29, "Sawed-Off",     kSlotPrimary, kFeedShells,   0.10f, -0.01f, 0.26f, 0.02f, 0.0f, true, 0.42f },
        { 30, "Tec-9",         kSlotPistol, kFeedMagazine, 0.10f, -0.05f, 0.08f, 0.07f, -0.02f, false, 0.24f },
        { 31, "Zeus x27",      kSlotZeus, kFeedNone, 0, 0, 0, 0, 0, false, 0.16f },
        { 32, "P2000",         kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.19f },
        { 33, "MP7",           kSlotPrimary, kFeedMagazine, 0.00f, -0.11f, 0.00f, 0.09f, 0.0f, false, 0.36f },
        { 34, "MP9",           kSlotPrimary, kFeedMagazine, 0.10f, -0.05f, 0.02f, 0.08f, 0.0f, false, 0.32f },
        { 35, "Nova",          kSlotPrimary, kFeedShells,   0.12f, -0.01f, 0.34f, 0.02f, 0.0f, true, 0.68f },
        { 36, "P250",          kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.18f },
        { 38, "SCAR-20",       kSlotPrimary, kFeedMagazine, 0.15f, -0.03f, 0.16f, 0.08f, -0.03f, false, 0.70f },
        { 39, "SG 553",        kSlotPrimary, kFeedMagazine, 0.16f, -0.03f, 0.10f, 0.07f, 0.03f, false, 0.55f },
        { 40, "SSG 08",        kSlotPrimary, kFeedMagazine, 0.15f, -0.02f, 0.05f, 0.07f, 0.05f, true, 0.72f },
        { 43, "Flashbang",     kSlotFlash, kFeedNone, 0, 0, 0, 0, 0, false, 0.11f },
        { 44, "HE grenade",    kSlotHe, kFeedNone, 0, 0, 0, 0, 0, false, 0.10f },
        { 45, "Smoke",         kSlotSmoke, kFeedNone, 0, 0, 0, 0, 0, false, 0.12f },
        { 46, "Molotov",       kSlotFire, kFeedNone, 0, 0, 0, 0, 0, false, 0.14f },
        { 47, "Decoy",         kSlotDecoy, kFeedNone, 0, 0, 0, 0, 0, false, 0.11f },
        { 48, "Incendiary",    kSlotFire, kFeedNone, 0, 0, 0, 0, 0, false, 0.12f },
        { 49, "Bomb",          kSlotBomb, kFeedNone, 0, 0, 0, 0, 0, false, 0.18f },
        { 60, "M4A1-S",        kSlotPrimary, kFeedMagazine, 0.14f, -0.03f, 0.00f, 0.09f, 0.0f, false, 0.62f },
        { 61, "USP-S",         kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.22f },
        { 63, "CZ75-Auto",     kSlotPistol, kFeedMagazine, 0.00f, -0.09f, 0.02f, 0.07f, 0.0f, false, 0.20f },
        { 64, "R8 Revolver",   kSlotPistol, kFeedCylinder, 0.07f, 0.03f, -0.02f, 0.07f, 0.0f, false, 0.24f },
    };
    static const Gun knife = { 42, "Knife", kSlotKnife, kFeedNone, 0, 0, 0, 0, 0, false, 0.22f };
    for (size_t i = 0; i < sizeof(guns) / sizeof(guns[0]); i++) if (guns[i].index == index) return &guns[i];
    // The two plain knives, and every other one ever sold.
    if (41 == index || 42 == index || 59 == index || 80 == index || (index >= 500 && index < 600)) return &knife;
    return nullptr;
}

// For when the game does not say which item it is. Its class name is shared by some pairs of
// guns (both M4s are "weapon_m4a1"), which work the same way in the hands.
inline int IndexByClass(const char * name) {
    static const struct { const char * name; int index; } names[] = {
        { "weapon_deagle", 1 }, { "weapon_elite", 2 }, { "weapon_fiveseven", 3 }, { "weapon_glock", 4 },
        { "weapon_ak47", 7 }, { "weapon_aug", 8 }, { "weapon_awp", 9 }, { "weapon_famas", 10 },
        { "weapon_g3sg1", 11 }, { "weapon_galilar", 13 }, { "weapon_m249", 14 }, { "weapon_m4a1", 16 },
        { "weapon_mac10", 17 }, { "weapon_p90", 19 }, { "weapon_mp5sd", 23 }, { "weapon_ump45", 24 },
        { "weapon_xm1014", 25 }, { "weapon_bizon", 26 }, { "weapon_mag7", 27 }, { "weapon_negev", 28 },
        { "weapon_sawedoff", 29 }, { "weapon_tec9", 30 }, { "weapon_taser", 31 }, { "weapon_hkp2000", 32 },
        { "weapon_mp7", 33 }, { "weapon_mp9", 34 }, { "weapon_nova", 35 }, { "weapon_p250", 36 },
        { "weapon_scar20", 38 }, { "weapon_sg556", 39 }, { "weapon_ssg08", 40 }, { "weapon_flashbang", 43 },
        { "weapon_hegrenade", 44 }, { "weapon_smokegrenade", 45 }, { "weapon_molotov", 46 }, { "weapon_decoy", 47 },
        { "weapon_incgrenade", 48 }, { "weapon_c4", 49 }, { "weapon_m4a1_silencer", 60 },
        { "weapon_usp_silencer", 61 }, { "weapon_cz75a", 63 }, { "weapon_revolver", 64 },
    };
    if (0 == strncmp(name, "weapon_knife", 12) || 0 == strcmp(name, "weapon_bayonet")) return 42;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) if (0 == strcmp(name, names[i].name)) return names[i].index;
    return 0;
}

// What a weapon is, from the number and the class name the game gives. The number is the
// better of the two. One that is not in the list above, such as a knife added by a later
// update, goes by its class, so that it still hangs on the belt. Skins, StatTrak, stickers and
// name tags change neither.
inline int Identify(int index, const char * className) {
    if (GunByIndex(index)) return index;
    const int byClass = className ? IndexByClass(className) : 0;
    return byClass ? byClass : index;
}

// ---------------------------------------------------------------------------------
// The belt
// ---------------------------------------------------------------------------------

// Places on the body, from a point between the eyes and with the body's own forward. The
// belt is a ring at `beltDown` below the eyes; the grenades hang in a row on the chest.
struct Place { float right, up, forward; };

inline Place OnBelt(float degreesToTheRight, float radius, float beltDown, float up) {
    const float a = degreesToTheRight * 3.14159265f / 180.0f;
    Place p = { sinf(a) * radius, -beltDown + up, cosf(a) * radius - 0.06f };
    return p;
}

inline Place SlotPlace(int slot, float beltDown) {
    switch (slot) {
    case kSlotPrimary: return OnBelt(42.0f, 0.25f, beltDown, 0.02f);
    case kSlotPistol:  return OnBelt(88.0f, 0.23f, beltDown, -0.04f);
    case kSlotZeus:    return OnBelt(130.0f, 0.23f, beltDown, -0.02f);
    case kSlotKnife:   return OnBelt(-45.0f, 0.24f, beltDown, 0.0f);
    case kSlotBomb:    return OnBelt(-2.0f, 0.24f, beltDown, -0.02f);
    default: break;
    }
    const float chest = -0.55f * beltDown;
    static const float across[] = { -0.11f, 0.0f, 0.11f, -0.22f, 0.22f };    // HE, flash, smoke, decoy, fire
    Place p = { 0.0f, chest, 0.17f };
    if (slot >= kSlotHe && slot <= kSlotFire) p.right = across[slot - kSlotHe];
    return p;
}

// Magazines, on the left hip, for the left hand.
inline Place PouchPlace(float beltDown) { return OnBelt(-88.0f, 0.23f, beltDown, -0.03f); }

// From the body to the room and back. `yaw` is the body's, in degrees, OpenXR's way round:
// 0 looks along -z and turning left is positive.
inline void ToRoom(const Place & p, const float eyes[3], float yaw, float out[3]) {
    const float a = yaw * 3.14159265f / 180.0f, c = cosf(a), s = sinf(a);
    out[0] = eyes[0] + p.right * c - p.forward * s;
    out[1] = eyes[1] + p.up;
    out[2] = eyes[2] - p.right * s - p.forward * c;
}

inline float Distance(const float a[3], const float b[3]) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

// The slot a hand is reaching for: the nearest one that has something in it, if near enough.
inline int SlotAt(const float hand[3], const float eyes[3], float yaw, float beltDown, unsigned filled) {
    int best = kSlotNone;
    float bestAway = 0.15f;
    for (int i = 0; i < kSlotCount; i++) {
        if (0 == (filled & (1u << i))) continue;
        float at[3];
        ToRoom(SlotPlace(i, beltDown), eyes, yaw, at);
        float away = Distance(hand, at);
        if (i >= kSlotHe) away *= 1.3f;       // the chest row is tight and near a raised gun
        if (away < bestAway) { bestAway = away; best = i; }
    }
    return best;
}

// CS2's own command for it. Its slot3 takes the knife first and slot11 is the Zeus.
inline const char * SlotCommand(int slot) {
    switch (slot) {
    case kSlotPrimary: return "slot1";
    case kSlotPistol:  return "slot2";
    case kSlotKnife:   return "slot3";
    case kSlotBomb:    return "slot5";
    case kSlotHe:      return "slot6";
    case kSlotFlash:   return "slot7";
    case kSlotSmoke:   return "slot8";
    case kSlotDecoy:   return "slot9";
    case kSlotFire:    return "slot10";
    case kSlotZeus:    return "slot11";
    default:           return nullptr;
    }
}

// Which way the body faces. A head turns without it and a gaze down at the belt says little
// about it, so it follows late, and hardly at all while looking down.
struct BodyYaw {
    bool valid = false, following = false;
    float yaw = 0.0f;
    static float Wrap(float d) { if (!(d > -1e6f && d < 1e6f)) return 0.0f; while (d > 180.0f) d -= 360.0f; while (d <= -180.0f) d += 360.0f; return d; }
    // `pitch` is positive looking up.
    float Step(float headYaw, float pitch, float dt) {
        if (!valid) { valid = true; yaw = headYaw; return yaw; }
        const float away = Wrap(headYaw - yaw), size = fabsf(away);
        const bool down = pitch < -35.0f;
        if (size > (down ? 80.0f : 45.0f)) following = true;
        if (size < 10.0f) following = false;
        if (following) {
            float share = dt * 6.0f;
            yaw = Wrap(yaw + away * (share > 1.0f ? 1.0f : share));
        }
        return yaw;
    }
};

// ---------------------------------------------------------------------------------
// The hand on the gun
// ---------------------------------------------------------------------------------

// A point in the gun's own directions: along the barrel, up, right. `aim` is the hand's
// pointing rotation as x, y, z, w.
inline void InGun(const float point[3], const float grip[3], const float aim[4], float & forward, float & up, float & right) {
    float d[3] = { point[0] - grip[0], point[1] - grip[1], point[2] - grip[2] };
    // By the inverse rotation.
    const float x = -aim[0], y = -aim[1], z = -aim[2], w = aim[3];
    const float tx = 2.0f * (y * d[2] - z * d[1]), ty = 2.0f * (z * d[0] - x * d[2]), tz = 2.0f * (x * d[1] - y * d[0]);
    right   = d[0] + w * tx + (y * tz - z * ty);
    up      = d[1] + w * ty + (z * tx - x * tz);
    forward = -(d[2] + w * tz + (x * ty - y * tx));
}

const float kLoadReach = 0.13f;     // how near the magazine has to come
const float kCockReach = 0.14f;     // and a hand to the slide
const float kCockPull = 0.06f;      // how far back it goes
const float kPullOut = 0.10f;       // and how far a magazine is pulled to come out

// ---------------------------------------------------------------------------------
// The grenade
// ---------------------------------------------------------------------------------

// Its pin, or the molotov's rag, on the thing held in the right hand.
inline bool IsMolotov(const Gun * gun) { return gun && 46 == gun->index; }
inline bool IsThrown(const Gun * gun) { return gun && gun->slot >= kSlotHe && gun->slot <= kSlotFire; }
inline float FuseUp(const Gun * gun) { return IsMolotov(gun) ? 0.15f : 0.075f; }

const float kPinReach = 0.12f;      // how near the left hand has to be to the ring
const float kPinPull = 0.06f;       // how far it comes out
const float kFlameReach = 0.12f;    // how near the lighter has to come to the rag
const double kFlameTime = 0.35;     // and for how long

enum GrenadeEvent {
    kNadeNothing = 0,
    kNadeGrip = 1,          // the hand has the ring
    kNadePulled = 2,        // and has pulled the pin
    kNadeLighter = 4,       // the lighter is in the hand
    kNadeLit = 8,           // and the rag burns
};

struct GrenadeInput {
    double now = 0.0;
    const Gun * gun = nullptr;      // null: no grenade in the hand
    unsigned weapon = 0;
    bool handValid = false;         // the left hand, and the right one it reaches for
    bool grab = false, holding = false, atPouch = false;
    float forward = 0.0f, up = 0.0f, right = 0.0f;     // where it is on the grenade
};

// What has to be done to a grenade before it can be thrown. CS2 pulls its own pin when the
// trigger goes down and throws when it comes up; nothing of that is changed. The trigger just
// does not reach the game until the hand has done its part, so a grenade put away with the pin
// out is as harmless as it always was, and its pin is back in when it is taken out again.
struct GrenadeHands {
    unsigned weapon = 0;
    bool armed = false;             // the pin is out, or the rag burns
    bool gripping = false;          // the ring is in the fingers
    bool ring = false;              // and still is, with the pin on it
    bool lighter = false;
    bool consumed = false;          // the last squeeze was for this
    float gripAt[3] = {};
    float pulled = 0.0f;
    double flameSince = -1.0;

    void Reset() { *this = GrenadeHands(); }
    void LetGo() { gripping = ring = lighter = false; pulled = 0.0f; flameSince = -1.0; }
    void Thrown() { armed = false; }

    int Step(const GrenadeInput & in) {
        if (in.grab) consumed = false;
        if (!in.gun || !in.weapon) { Reset(); return kNadeNothing; }
        if (weapon != in.weapon) { const bool c = consumed; Reset(); consumed = c; weapon = in.weapon; }
        if (!in.handValid || !in.holding) { LetGo(); return kNadeNothing; }

        const float up = in.up - FuseUp(in.gun);
        const float away = sqrtf(in.forward * in.forward + up * up + in.right * in.right);
        if (IsMolotov(in.gun)) {
            if (in.grab && in.atPouch) { consumed = lighter = true; return kNadeLighter; }
            if (!lighter || armed) return kNadeNothing;
            if (away > kFlameReach) { flameSince = -1.0; return kNadeNothing; }
            if (flameSince < 0.0) flameSince = in.now;
            if (in.now - flameSince < kFlameTime) return kNadeNothing;
            armed = true;
            return kNadeLit;
        }
        if (in.grab && !armed && away <= kPinReach) {
            consumed = gripping = true;
            gripAt[0] = in.forward; gripAt[1] = in.up; gripAt[2] = in.right;
            return kNadeGrip;
        }
        if (!gripping) return kNadeNothing;
        const float x = in.forward - gripAt[0], y = in.up - gripAt[1], z = in.right - gripAt[2];
        pulled = sqrtf(x * x + y * y + z * z);
        if (!(pulled >= kPinPull)) return kNadeNothing;
        gripping = false;
        ring = armed = true;
        return kNadePulled;
    }

    const char * Advice(const Gun * gun) const {
        if (!gun || armed) return nullptr;
        if (IsMolotov(gun)) return lighter ? "Hold the flame to the rag" : "Take the lighter from your left hip";
        return gripping ? "Pull it out" : "Pull the pin with your left hand";
    }
};

// ---------------------------------------------------------------------------------
// The reload
// ---------------------------------------------------------------------------------

enum Step { kReady, kEmpty /* no magazine in it */, kUncocked };

enum Event {
    kEventNone = 0,
    kEventEject = 1,        // the old magazine comes out
    kEventTake = 2,         // a fresh one, or a shell, in the left hand
    kEventLoad = 4,         // it went in
    kEventGrip = 8,         // the hand has the slide
    kEventCock = 16,        // and has pulled it
    kEventRefused = 32,     // CS2 would not reload: full, or nothing left
    kEventDrop = 64,        // the left hand let go of what it had
    kEventAskReload = 128,  // tell CS2 to reload
};

struct ReloadInput {
    double now = 0.0;
    const Gun * gun = nullptr;
    unsigned weapon = 0;            // which one it is, so each gun keeps its own state
    int clip = -1;
    int reserve = -1;               // -1: not known
    bool reloading = false;         // CS2 says so
    bool reloadingKnown = false;
    bool ejectButton = false;       // pressed this frame
    bool shot = false;              // it fired this frame
    bool boltEveryShot = false;

    bool handValid = false;         // the left hand
    bool grab = false;              // squeezed this frame
    bool holding = false;           // and still squeezed
    bool atPouch = false;
    float forward = 0.0f, up = 0.0f, right = 0.0f;     // where it is on the gun
};

struct HandReload {
    struct State {
        unsigned weapon = 0;
        int step = kReady;
        bool gameDone = false;      // CS2 has put the rounds in
        bool asked = false;         // it was told to reload
        bool saw = false;           // and was seen doing it
        int clipBefore = 0;
        double askedAt = 0.0;
        double used = 0.0;
    };
    static const int kGuns = 8;
    State states[kGuns];
    unsigned current = 0;

    bool inHand = false;            // the left hand has a magazine or a shell
    bool gripping = false;          // or the slide
    float gripFrom = 0.0f, gripBack = 0.0f;
    bool pulling = false;           // a squeeze that began at the magazine still in the gun
    bool wasReloading = false;

    void Reset() { *this = HandReload(); }

    // The game's own button has taken over: the left hand is gone, or this was turned off.
    // Nothing half done may be left to hold the trigger back afterwards. True if the hand
    // was carrying something.
    bool GiveUp() {
        const bool had = inHand;
        Reset();
        return had;
    }

    // Another thing is in the right hand, and it is no gun: the magazine does not fit it.
    bool LetGo() {
        const bool had = inHand;
        inHand = gripping = pulling = false;
        gripBack = 0.0f;
        return had;
    }

    State & Of(unsigned weapon, double now) {
        int oldest = 0;
        for (int i = 0; i < kGuns; i++) {
            if (states[i].weapon == weapon) { states[i].used = now; return states[i]; }
            if (states[i].used < states[oldest].used) oldest = i;
        }
        states[oldest] = State();
        states[oldest].weapon = weapon;
        states[oldest].used = now;
        return states[oldest];
    }

    int StepNow() const {
        for (int i = 0; i < kGuns; i++) if (states[i].weapon == current && 0 != current) return states[i].step;
        return kReady;
    }
    // May the trigger reach the game? CS2 has its own say on top of this.
    bool CanFire() const { return kReady == StepNow(); }

    static float Away(const ReloadInput & in, float forward, float up, float right) {
        float f = in.forward - forward, u = in.up - up, r = in.right - right;
        return sqrtf(f * f + u * u + r * r);
    }

    // True if the left hand's squeeze was for the gun, so that it is not also a crouch.
    bool consumed = false;

    int Step(const ReloadInput & in) {
        int events = kEventNone;
        consumed = false;
        if (!in.gun || kFeedNone == in.gun->feed || 0 == in.weapon) {
            if (inHand) { inHand = false; events |= kEventDrop; }
            current = 0;
            gripping = pulling = false;
            wasReloading = in.reloading;
            return events;
        }
        if (in.weapon != current) {
            // What the left hand holds belongs to the gun before.
            if (inHand) { inHand = false; events |= kEventDrop; }
            current = in.weapon;
            gripping = pulling = false;
            wasReloading = in.reloading;
        }
        State & s = Of(in.weapon, in.now);
        const bool shells = kFeedShells == in.gun->feed;

        // --- what CS2 is doing ---
        const bool began = in.reloading && !wasReloading;
        const bool ended = !in.reloading && wasReloading;
        wasReloading = in.reloading;
        if (began) s.saw = true;
        // It reloads an empty gun by itself. Then the magazine is out all the same.
        // A tube is loaded shell by shell and may say so each time, so only an empty one counts.
        if (began && !s.asked && kReady == s.step && (!shells || 0 == in.clip)) {
            s.step = shells ? kUncocked : kEmpty;
            s.asked = true; s.gameDone = false; s.clipBefore = in.clip; s.askedAt = in.now;
            events |= kEventEject;
        }
        if (s.asked && !s.gameDone) {
            if (in.clip > s.clipBefore) s.gameDone = true;
            else if (ended) { s.asked = false; }              // broken off: a weapon change, say
            else if (kEmpty == s.step && !s.saw && in.now - s.askedAt > (in.reloadingKnown ? 0.7 : 4.0)) {
                // It never started. The gun is as it was.
                s.asked = false;
                s.step = kReady;
                if (inHand) { inHand = false; events |= kEventDrop; }
                events |= kEventRefused;
            }
        }

        // --- the old magazine ---
        bool eject = in.ejectButton;
        if (in.handValid && in.grab && !inHand && kReady == s.step && !shells
            && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) < 0.10f) {
            pulling = true;
            // On a pistol this is where the other hand holds on, and a squeeze there is
            // still a crouch.
            if (in.gun->length >= 0.30f) consumed = true;
        }
        if (pulling && (!in.holding || !in.handValid)) pulling = false;
        if (pulling && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) > 0.10f + kPullOut) { pulling = false; eject = true; }
        if (eject && !shells && kReady == s.step) {
            if (0 == in.reserve) {
                events |= kEventRefused;
            } else {
                s.step = kEmpty;
                s.asked = true; s.saw = in.reloading; s.gameDone = false;
                s.clipBefore = in.clip; s.askedAt = in.now;
                events |= kEventEject | kEventAskReload;
            }
        }

        // --- a fresh one ---
        if (in.handValid && in.grab) {
            if (in.atPouch) {
                consumed = true;
                if (!inHand && 0 != in.reserve) { inHand = true; events |= kEventTake; }
                else if (!inHand && kEmpty == s.step) { inHand = true; events |= kEventTake; }   // CS2 has just used up the last of it
                else if (!inHand) events |= kEventRefused;
            } else if (inHand && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) > 0.30f) {
                // A second squeeze lets it go.
                consumed = true;
                inHand = false;
                events |= kEventDrop;
            }
        }
        if (inHand && in.handValid && !in.atPouch
            && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) < kLoadReach && (shells || kEmpty == s.step)) {
            inHand = false;
            events |= kEventLoad;
            if (shells) {
                // CS2 goes on feeding shells by itself until the tube is full or it is
                // stopped by a shot; the hand starts it and the pump ends it.
                if (!in.reloading) { events |= kEventAskReload; s.asked = true; s.saw = false; s.gameDone = false; s.clipBefore = in.clip; s.askedAt = in.now; }
            } else if (!s.gameDone && !in.reloading) {
                events |= kEventAskReload;
                s.asked = true; s.saw = false; s.clipBefore = in.clip; s.askedAt = in.now;
            }
            s.step = kUncocked;
            consumed = true;
        }

        // --- the slide, the bolt, the pump ---
        if (in.shot && in.boltEveryShot && in.gun->everyShot && kReady == s.step) { s.step = kUncocked; s.asked = false; }
        if (in.handValid && in.grab && kUncocked == s.step && !inHand
            && Away(in, in.gun->cockForward, in.gun->cockUp, in.gun->cockRight) < kCockReach) {
            gripping = true;
            gripFrom = in.forward;
            gripBack = 0.0f;
            consumed = true;
            events |= kEventGrip;
        }
        if (gripping) {
            gripBack = gripFrom - in.forward;
            const float aside = Away(in, in.forward, in.gun->cockUp, in.gun->cockRight);
            if (!in.holding || !in.handValid || aside > 0.30f || kUncocked != s.step) {
                gripping = false;
                gripBack = 0.0f;
            } else if (gripBack >= kCockPull) {
                gripping = false;
                s.step = kReady;
                s.asked = false;
                events |= kEventCock;
            }
        }
        return events;
    }

    // What to do next, for the line over the gun. Null when there is nothing.
    const char * Advice(const Gun * gun) const {
        if (!gun || kFeedNone == gun->feed) return nullptr;
        const int step = StepNow();
        const bool shells = kFeedShells == gun->feed;
        if (kEmpty == step) {
            if (inHand) return kFeedCylinder == gun->feed ? "Put the loader in" : (kFeedBelt == gun->feed ? "Put the box on" : "Put the magazine in");
            return "Grab ammo at your left hip";
        }
        if (kUncocked == step) return gun->everyShot || shells ? (9 == gun->index || 40 == gun->index ? "Pull the bolt" : "Pump it") : "Pull it back";
        return nullptr;
    }
};

} // namespace AfxVrBody
