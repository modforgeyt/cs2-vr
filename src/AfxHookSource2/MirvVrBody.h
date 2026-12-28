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

// What fits in a gun, and how many whole magazines CS2 lets a player carry for it; shells for
// the ones loaded shell by shell. As in CS2's own weapon list, build 2000955. Since March 2026
// its reserve counts magazines and not rounds, and what is left in one that comes out is lost.
struct Ammo { int index, rounds, spare; };

inline Ammo AmmoFor(const Gun * gun) {
    static const Ammo all[] = {
        {  1,   7,  3 }, {  2,  30,  2 }, {  3,  20,  2 }, {  4,  20,  3 }, {  7,  30,  3 }, {  8,  30,  3 },
        {  9,   5,  2 }, { 10,  25,  4 }, { 11,  20,  2 }, { 13,  35,  4 }, { 14, 100,  2 }, { 16,  30,  4 },
        { 17,  30,  3 }, { 19,  50,  2 }, { 23,  30,  3 }, { 24,  25,  3 }, { 25,   7, 32 }, { 26,  64,  2 },
        { 27,   5,  3 }, { 28, 150,  2 }, { 29,   7, 32 }, { 30,  18,  3 }, { 32,  13,  4 }, { 33,  30,  3 },
        { 34,  30,  2 }, { 35,   8, 32 }, { 36,  13,  3 }, { 38,  20,  2 }, { 39,  30,  3 }, { 40,  10,  2 },
        { 60,  20,  3 }, { 61,  12,  2 }, { 63,  12,  2 }, { 64,   8,  2 },
    };
    for (size_t i = 0; gun && i < sizeof(all) / sizeof(all[0]); i++) if (all[i].index == gun->index) return all[i];
    const Ammo none = { 0, 0, 0 };
    return none;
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

// On a body that is seen the grenades lie against its chest: `body`.
inline Place SlotPlace(int slot, float beltDown, bool body = false) {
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
    static const float closer[] = { -0.090f, 0.0f, 0.090f, -0.175f, 0.175f }, ahead[] = { 0.112f, 0.120f, 0.112f, 0.062f, 0.062f };
    Place p = { 0.0f, chest, 0.17f };
    if (slot < kSlotHe || slot > kSlotFire) return p;
    p.right = (body ? closer : across)[slot - kSlotHe];
    if (body) p.forward = ahead[slot - kSlotHe];
    return p;
}

// Magazines, on the left hip, for the left hand.
inline Place PouchPlace(float beltDown) { return OnBelt(-88.0f, 0.23f, beltDown, -0.03f); }

// The walkie-talkie, on the strap over the left shoulder, for the left hand as well.
inline Place RadioPlace(float beltDown, bool body = false) {
    Place p = { body ? -0.082f : -0.097f, (body ? -0.372f : -0.384f) * beltDown, body ? 0.076f : 0.120f };
    return p;
}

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

// Where everything on the belt is in the room.
struct Spots { float slot[kSlotCount][3]; float pouch[3]; float radio[3]; };
inline void SpotsOf(const float eyes[3], float yaw, float beltDown, Spots & out) {
    for (int i = 0; i < kSlotCount; i++) ToRoom(SlotPlace(i, beltDown), eyes, yaw, out.slot[i]);
    ToRoom(PouchPlace(beltDown), eyes, yaw, out.pouch);
    ToRoom(RadioPlace(beltDown), eyes, yaw, out.radio);
}

// The slot a hand is reaching for: the nearest one that has something in it, if near enough.
// `now` is the one it was at: a hand half way between two stays with that, and does not flutter.
// With the radio on the chest, a hand that is nearer to that takes no grenade.
inline int SlotAt(const float hand[3], const Spots & spots, unsigned filled, int now = kSlotNone, bool radio = false) {
    int best = kSlotNone;
    float bestAway = 0.15f;
    for (int i = 0; i < kSlotCount; i++) {
        if (0 == (filled & (1u << i))) continue;
        float away = Distance(hand, spots.slot[i]);
        if (i >= kSlotHe) away *= 1.3f;       // the chest row is tight and near a raised gun
        if (i == now) away -= 0.025f;
        if (away < bestAway) { bestAway = away; best = i; }
    }
    if (radio && best >= kSlotHe && best <= kSlotFire && Distance(hand, spots.radio) < Distance(hand, spots.slot[best])) return kSlotNone;
    return best;
}
// And the left hand is at the radio only where it is not nearer to a grenade. That one is for the
// right hand, and reaching for it must not open the microphone.
inline bool AtRadio(const float hand[3], const Spots & spots, unsigned filled, float reach) {
    const float away = Distance(hand, spots.radio);
    if (!(away < reach)) return false;
    for (int i = kSlotHe; i <= kSlotFire; i++) if ((filled & (1u << i)) && Distance(hand, spots.slot[i]) < away) return false;
    return true;
}
inline int SlotAt(const float hand[3], const float eyes[3], float yaw, float beltDown, unsigned filled, int now = kSlotNone) {
    Spots spots;
    SpotsOf(eyes, yaw, beltDown, spots);
    return SlotAt(hand, spots, filled, now);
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

// Putting back what is in the hand: the slot it came from, reached with the muzzle down. CS2
// wants something in the hand all the same. After a gun that is the knife, and after anything
// else a gun. kSlotNone when there is nothing to change to.
const float kPutBackReach = 0.13f;

inline bool PutsBack(int held, const float hand[3], const Spots & spots, float muzzleDownDegrees) {
    return held >= 0 && held < kSlotCount && muzzleDownDegrees > 40.0f && Distance(hand, spots.slot[held]) < kPutBackReach;
}
inline bool PutsBack(int held, const float hand[3], const float eyes[3], float yaw, float beltDown, float muzzleDownDegrees) {
    Spots spots;
    SpotsOf(eyes, yaw, beltDown, spots);
    return PutsBack(held, hand, spots, muzzleDownDegrees);
}

inline int AfterPutBack(int held, unsigned filled) {
    const int gun[] = { kSlotKnife, kSlotPistol, kSlotPrimary }, other[] = { kSlotPrimary, kSlotPistol, kSlotKnife };
    const int * order = kSlotPrimary == held || kSlotPistol == held || kSlotZeus == held ? gun : other;
    for (int i = 0; i < 3; i++) if (order[i] != held && 0 != (filled & (1u << order[i]))) return order[i];
    return kSlotNone;
}

// Where the belt is measured from: the eyes, as they would be with the head held up and turned
// the way the body is. Eyes sit in front of the neck, so looking down at a belt that hung from
// the eyes themselves would push it down and away.
inline void BodyEyes(const float eyes[3], const float head[4], float bodyYaw, float out[3]) {
    const float up = 0.09f, ahead = 0.09f;             // from the neck to the eyes, in metres
    const float x = head[0], y = head[1], z = head[2], w = head[3];
    // The head's own up and back, turned with it.
    const float u[3] = { 2.0f * (x * y - w * z), 1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x) };
    const float b[3] = { 2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y) };
    const float a = bodyYaw * 3.14159265f / 180.0f;
    out[0] = eyes[0] - (u[0] * up - b[0] * ahead) - sinf(a) * ahead;
    out[1] = eyes[1] - (u[1] * up - b[1] * ahead) + up;
    out[2] = eyes[2] - (u[2] * up - b[2] * ahead) - cosf(a) * ahead;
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
        } else if (!down && size > 12.0f) {
            // Turned by less than that and staying there: that is the body too, by and by.
            yaw = Wrap(yaw + away * (dt * 0.3f > 1.0f ? 1.0f : dt * 0.3f));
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

const float kPouchReach = 0.22f;    // how near a hand has to be to the magazines on the belt
const float kLoadReach = 0.15f;     // how near the magazine has to come
const float kCockReach = 0.17f;     // and a hand to the slide
const float kCockPull = 0.045f;     // how far back it goes
const float kPullOut = 0.10f;       // and how far a magazine is pulled to come out
// The slide of a gun that needs nothing: the hand has to be right at it, and nearer to it by this
// much than to where it holds the gun up.
const float kSlideReach = 0.10f, kPistolSlideReach = 0.08f, kSlideNearer = 0.015f;
const float kRackBack = 0.035f;     // and how far forward again before it can be pulled once more
// A pump that is held all the time: a short stroke back and forward again, in this time at most.
const float kPumpPull = 0.060f;
const float kPumpBack = 0.040f;
const double kPumpTime = 1.2;

// A pump is worked by the hand that holds the gun up.
inline bool IsPump(const Gun * gun) { return gun && gun->everyShot && 0.0f == gun->cockRight; }
// Pulling the slide of a loaded gun again throws the round in it away. A revolver has no slide.
inline bool ThrowsRounds(const Gun * gun) { return gun && kFeedNone != gun->feed && kFeedCylinder != gun->feed; }

// ---------------------------------------------------------------------------------
// The grenade
// ---------------------------------------------------------------------------------

// Its pin, or the molotov's rag, on the thing held in the right hand.
inline bool IsMolotov(const Gun * gun) { return gun && 46 == gun->index; }
inline bool IsThrown(const Gun * gun) { return gun && gun->slot >= kSlotHe && gun->slot <= kSlotFire; }
inline float FuseUp(const Gun * gun) { return IsMolotov(gun) ? 0.150f : gun && 44 == gun->index ? 0.058f : 0.082f; }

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
    kEventDrop = 64,        // the left hand let go of what it had, and that is back on the belt
    kEventAskReload = 128,  // tell CS2 to reload
    kEventThrown = 256,     // that pull threw a round away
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
    bool atFront = false;           // nearer to where it steadies the gun than to the magazine
    float toFront = 9.0f;           // how far it is from there
    bool twoHands = false;          // it is holding the gun up
    bool waste = true;              // the slide of a loaded gun can be pulled again
    bool endless = false;           // CS2 gives ammo without end in this mode
    float forward = 0.0f, up = 0.0f, right = 0.0f;     // where it is on the gun
    bool ammoKnown = false;         // and where the middle of what it carries is
    float ammo[3] = {};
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
        // For counting. CS2 takes a magazine off its reserve when its own reload ends, which is
        // not when the hand takes one off the belt.
        bool loaded = false;        // the hand has put one in that CS2 has not
        bool spent = false;         // CS2 has taken this reload's off its reserve
        int reserveAt = -1;         // its reserve when this reload began
        int reserveSeen = -1;
        int tries = 0;              // to get CS2 to finish what the hand has done
        double nextAsk = 0.0;
        int most = 0;               // the most rounds ever seen in it
        double used = 0.0;
        // The rounds that pulling the slide again has thrown away. CS2's own number is lowered
        // where that can be done; what it still counts too many of is `held`, and the trigger
        // stops that many before CS2's magazine is empty.
        bool fresh = true;          // the first pull is for nothing: it loads the gun
        int held = 0;
        int after = 0;              // thrown out of a magazine that CS2 has yet to put in
        bool local = false;         // CS2 thinks the old one is full, so it is not asked for another
        int owed = 0;               // put in by hand then, and still on CS2's reserve
        int clipSeen = -1;
        double emptySince = -1.0;
        double endedAt = -1.0;      // CS2 stopped reloading, with no more rounds in it so far
    };
    static const int kGuns = 8;
    State states[kGuns];
    unsigned current = 0;

    bool inHand = false;            // the left hand has a magazine or a shell
    bool gripping = false;          // or the slide
    float gripFrom = 0.0f, gripBack = 0.0f;
    bool spent = false;             // this pull has done its work; it has to go forward again first
    float gripEnd = 0.0f;           // the furthest back since then, or the furthest forward before
    bool riding = false;            // the hand that holds the gun up is on its pump
    float rideFrom = 0.0f, rideLow = 0.0f, rideUp = 0.0f, rideRight = 0.0f;
    double rideAt = 0.0, rideBackAt = -1.0;
    float rideBack = 0.0f;          // and how far back the pump is
    int rounds = -1;                // what is really left in the gun in the hand; -1: not known
    bool pulling = false;           // a squeeze that began at the magazine still in the gun
    bool wasReloading = false;
    bool full = false;              // the last refusal was for a gun that is full
    bool toldFull = false;

    // How many are on the belt for the gun in hand: what CS2 says, less what the hand has taken
    // and CS2 has not counted yet, and with what CS2 has counted and the hand has yet to take.
    // -1 when CS2 does not say.
    int Left(int reserve, const Gun * gun) const {
        if (reserve < 0 || !gun) return -1;
        const State * s = nullptr;
        for (int i = 0; i < kGuns; i++) if (0 != current && states[i].weapon == current) s = &states[i];
        int n = reserve - (inHand ? 1 : 0);
        if (s && kEmpty == s->step && s->spent) n++;
        if (s && s->loaded && !s->spent) n--;
        if (s) n -= s->owed;
        const int most = AmmoFor(gun).spare;
        if (most > 0 && n > most && reserve <= most) n = most;
        return n < 0 ? 0 : n;
    }

    // As CS2 sees it, and as it is.
    static bool Cs2Full(const State & s, const ReloadInput & in) {
        const int rounds = AmmoFor(in.gun).rounds;
        return rounds > 0 && in.clip >= rounds && in.clip >= s.most;
    }
    static bool IsFull(const State & s, const ReloadInput & in) { return 0 == s.held && Cs2Full(s, in); }

    static void Ask(State & s, const ReloadInput & in) {
        s.asked = true;
        s.saw = in.reloading;
        s.gameDone = s.spent = false;
        s.clipBefore = in.clip;
        s.reserveAt = in.reserve;
        s.askedAt = in.now;
    }

    // Both the hand and CS2 are done with it.
    static void Finish(State & s) { s.endedAt = -1.0; s.asked = s.saw = s.gameDone = s.loaded = s.spent = false; s.tries = 0; s.reserveAt = -1; }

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
        inHand = pulling = false;
        StopPull();
        return had;
    }

    void StopPull() { gripping = riding = spent = false; gripBack = rideBack = 0.0f; rideBackAt = -1.0; }

    // How many rounds CS2 counts too many of in the gun in the hand, and that it has let go of
    // `n` of them.
    int Held() const {
        for (int i = 0; i < kGuns; i++) if (0 != current && states[i].weapon == current) return states[i].held;
        return 0;
    }
    int Owed() const {
        for (int i = 0; i < kGuns; i++) if (0 != current && states[i].weapon == current) return states[i].owed;
        return 0;
    }
    void Booked(int n) {
        for (int i = 0; i < kGuns; i++) if (0 != current && states[i].weapon == current) states[i].held = states[i].held > n ? states[i].held - n : 0;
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
    bool CanFire() const { return kReady == StepNow() && !Emptied(); }
    // Every round in it was thrown away, though CS2 still counts some.
    bool Emptied() const { return 0 == rounds && Held() > 0; }

    static float Away(const ReloadInput & in, float forward, float up, float right) {
        float f = in.forward - forward, u = in.up - up, r = in.right - right;
        return sqrtf(f * f + u * u + r * r);
    }

    // The slide has come all the way back.
    int Pulled(State & s, const ReloadInput & in) {
        if (kUncocked == s.step) {
            s.step = kReady;
            s.fresh = false;
            if (!s.loaded) Finish(s);
            return kEventCock;
        }
        if (s.fresh) { s.fresh = false; return kEventCock; }
        if (kFeedShells != in.gun->feed && ((s.asked && !s.gameDone) || s.loaded || in.reloading)) {
            // CS2 is still putting the magazine in that the hand has put in already.
            const int most = AmmoFor(in.gun).rounds;
            if (0 == most || s.after >= most) return kEventCock;
            s.after++;
            return kEventCock | kEventThrown;
        }
        if (in.clip < 0 || in.clip - s.held <= 0) return kEventCock;
        s.held++;
        return kEventCock | kEventThrown;
    }

    // True if the left hand's squeeze was for the gun, so that it is not also a crouch.
    bool consumed = false;

    int Step(const ReloadInput & in) {
        int events = kEventNone;
        consumed = false;
        if (!in.gun || kFeedNone == in.gun->feed || 0 == in.weapon) {
            if (inHand) { inHand = false; events |= kEventDrop; }
            current = 0;
            rounds = -1;
            pulling = false;
            StopPull();
            wasReloading = in.reloading;
            return events;
        }
        if (in.weapon != current) {
            // What the left hand holds belongs to the gun before.
            if (inHand) { inHand = false; events |= kEventDrop; }
            current = in.weapon;
            pulling = toldFull = false;
            StopPull();
            wasReloading = in.reloading;
            State & back = Of(in.weapon, in.now);
            back.tries = 0;
            back.nextAsk = in.now + 0.6;         // CS2 is still drawing it
        }
        State & s = Of(in.weapon, in.now);
        const bool shells = kFeedShells == in.gun->feed;
        if (in.clip > s.most) s.most = in.clip;

        // A new round, or bought: CS2 has filled everything up, and nothing is half done.
        if (in.reserve >= 0 && s.reserveSeen >= 0 && in.reserve > s.reserveSeen) {
            if (inHand) { inHand = false; events |= kEventDrop; }
            Finish(s);
            s.step = kReady;
            s.fresh = true;
            s.held = s.after = s.owed = 0;
            s.local = false;
            pulling = false;
            StopPull();
        }
        s.reserveSeen = in.reserve;
        if (in.endless) s.owed = 0;

        // More in it than before: a whole new magazine, and what was thrown away is not from that
        // one. A tube gets one more shell, and what was thrown out of it stays out.
        // One more after a shot that CS2 took back is neither.
        if (!shells && s.clipSeen >= 0 && in.clip > s.clipSeen && (in.clip > s.clipSeen + 1 || s.asked || s.loaded || in.reloading || wasReloading)) { s.held = s.after; s.after = 0; }
        s.clipSeen = in.clip;
        if (s.held > in.clip) s.held = in.clip > 0 ? in.clip : 0;
        // A shot loads the next round. Behind a bolt or a pump it is the hand that does, if it likes.
        if (in.shot) s.fresh = in.gun->everyShot;

        // --- what CS2 is doing ---
        const bool began = in.reloading && !wasReloading;
        const bool ended = !in.reloading && wasReloading;
        wasReloading = in.reloading;
        if (began) s.saw = true;
        // It reloads an empty gun by itself. Then the magazine is out all the same.
        // A tube is loaded shell by shell and may say so each time, so only an empty one counts.
        if (began && !s.asked && kReady == s.step && (!shells || 0 == in.clip)) {
            s.step = shells ? kUncocked : kEmpty;
            s.local = false;
            s.after = 0;
            Ask(s, in);
            s.loaded = false;
            events |= kEventEject;
        }
        if ((s.asked || s.loaded) && in.reserve >= 0 && in.reserve < s.reserveAt) s.spent = true;
        if (s.asked && !s.gameDone) {
            if (began || in.reloading) s.endedAt = -1.0;
            else if (ended) s.endedAt = in.now;
            if (in.clip > s.clipBefore) { s.gameDone = true; s.loaded = false; s.endedAt = -1.0; }
            // Broken off: a weapon change, say. Not at once, since the rounds may be a moment behind.
            else if (s.endedAt >= 0.0) { if (in.now - s.endedAt > 0.2) { s.asked = false; s.endedAt = -1.0; } }
            else if (kEmpty == s.step && !s.saw && in.now - s.askedAt > (in.reloadingKnown ? 0.7 : 4.0)) {
                // It never started. The gun is as it was.
                Finish(s);
                s.step = kReady;
                full = true;
                if (inHand) { inHand = false; events |= kEventDrop; }
                events |= kEventRefused;
            }
        }
        // The hand has put one in and CS2 broke its own reload off, for a weapon change, say. It
        // is asked again, so that what was put in is what is in there; and after a few times in
        // vain the magazine counts as never having left the belt.
        if (s.loaded && !in.reloading && s.endedAt < 0.0 && in.now >= s.nextAsk) {
            if (shells) {
                // CS2 stops by itself when the tube is full.
                s.loaded = false;
            } else if (0 != in.reserve && s.tries < 4) {
                s.tries++;
                s.nextAsk = in.now + (in.reloadingKnown ? 1.0 : 4.0);
                Ask(s, in);
                events |= kEventAskReload;
            } else {
                Finish(s);
                s.after = 0;
            }
        }
        if (kReady == s.step && s.gameDone) Finish(s);

        // --- the old magazine ---
        bool eject = in.ejectButton;
        // Reaching for a fresh magazine lets the one in the gun fall out: nobody has a hand left
        // to press a button with then. Not out of a gun that is full, and not without another.
        if (in.handValid && in.grab && in.atPouch && !inHand && !shells && kReady == s.step && !IsFull(s, in) && Left(in.reserve, in.gun) > 0 && !in.reloading) eject = true;
        // Whether the hand is at the slide of a gun that could be fired.
        const float toSlide = Away(in, in.gun->cockForward, in.gun->cockUp, in.gun->cockRight);
        const bool atSlide = in.handValid && in.waste && kReady == s.step && !inHand && !in.atPouch && !IsPump(in.gun) && ThrowsRounds(in.gun)
            && toSlide < (in.gun->length < 0.30f ? kPistolSlideReach : kSlideReach) && toSlide + kSlideNearer < in.toFront
            && toSlide < Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f);
        // CS2 reloads an empty gun by itself. One that only the hand has emptied is no different.
        if (!shells && kReady == s.step && s.held > 0 && in.clip > 0 && in.clip <= s.held && !in.reloading && !gripping && 0 != Left(in.reserve, in.gun)) {
            if (s.emptySince < 0.0) s.emptySince = in.now;
            if (in.now - s.emptySince > 0.4) eject = true;
        } else {
            s.emptySince = -1.0;
        }
        if (in.handValid && in.grab && !in.atFront && !atSlide && !inHand && kReady == s.step && !shells
            && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) < 0.10f) {
            pulling = true;
            // On a pistol this is where the other hand holds on, and a squeeze there is
            // still a crouch.
            if (in.gun->length >= 0.30f) consumed = true;
        }
        if (pulling && (!in.holding || !in.handValid)) pulling = false;
        if (pulling && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) > 0.10f + kPullOut) { pulling = false; eject = true; }
        if (eject && !shells && kReady == s.step) {
            // CS2 would say no to both, and throwing a magazine away for nothing would be a lie.
            full = IsFull(s, in);
            if (full || 0 == Left(in.reserve, in.gun) + (inHand ? 1 : 0)) {
                events |= kEventRefused;
            } else if (Cs2Full(s, in)) {
                // CS2 knows of nothing that was thrown away and would refuse.
                s.step = kEmpty;
                s.local = true;
                events |= kEventEject;
            } else {
                s.step = kEmpty;
                s.local = false;
                s.after = 0;
                Ask(s, in);
                s.loaded = false;
                s.tries = 0;
                events |= kEventEject | kEventAskReload;
            }
        }

        // --- a fresh one ---
        if (in.handValid && in.grab) {
            if (in.atPouch) {
                consumed = true;
                toldFull = false;
                if (inHand) { inHand = false; events |= kEventDrop; }                 // put back
                else if (0 != Left(in.reserve, in.gun)) { inHand = true; events |= kEventTake; }
                else { full = false; events |= kEventRefused; }
            } else if (inHand && Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f) > 0.30f) {
                // A second squeeze lets it go.
                consumed = true;
                inHand = false;
                events |= kEventDrop;
            }
        }
        float toWell = Away(in, in.gun->loadForward, in.gun->loadUp, 0.0f);
        if (in.ammoKnown) {
            // The magazine itself, which stands out of the hand, may be there sooner.
            const float f = in.ammo[0] - in.gun->loadForward, u = in.ammo[1] - in.gun->loadUp, r = in.ammo[2];
            const float it = sqrtf(f * f + u * u + r * r);
            if (it < toWell) toWell = it;
        }
        const bool atWell = inHand && in.handValid && !in.atPouch && toWell < kLoadReach;
        if (atWell && shells && IsFull(s, in)) {
            // No room in the tube. It stays in the hand.
            if (!toldFull) { toldFull = full = true; events |= kEventRefused; }
        } else if (atWell && (shells ? Cs2Full(s, in) : kEmpty == s.step && s.local)) {
            // For CS2 there is nothing to do: it still has what was thrown away.
            inHand = false;
            events |= kEventLoad;
            s.held = shells ? s.held - 1 : 0;
            if (!in.endless) s.owed++;
            s.after = 0;
            s.local = false;
            s.step = kUncocked;
            Finish(s);
            consumed = true;
        } else if (atWell && (shells || kEmpty == s.step)) {
            inHand = false;
            events |= kEventLoad;
            if (shells) {
                // CS2 goes on feeding shells by itself until the tube is full or it is
                // stopped by a shot; the hand starts it and the pump ends it.
                if (!in.reloading) events |= kEventAskReload;
                Ask(s, in);
                s.loaded = true;
                s.nextAsk = in.now + 0.8;
            } else if (!s.gameDone) {
                s.loaded = true;
                s.nextAsk = in.now + (in.reloadingKnown ? 1.0 : 4.0);
                s.tries = 0;
                if (!in.reloading) { events |= kEventAskReload; Ask(s, in); }
            } else {
                Finish(s);
            }
            s.step = kUncocked;
            consumed = true;
        }

        // --- the slide, the bolt, the pump ---
        if (in.shot && in.boltEveryShot && in.gun->everyShot && kReady == s.step) s.step = kUncocked;
        if (in.handValid && in.grab && !gripping && !inHand
            && (atSlide || (kUncocked == s.step && toSlide < kCockReach))) {
            StopPull();
            gripping = true;
            gripFrom = gripEnd = in.forward;
            consumed = true;
            events |= kEventGrip;
        }
        if (gripping) {
            gripBack = gripFrom - in.forward;
            const float aside = Away(in, in.forward, in.gun->cockUp, in.gun->cockRight);
            if (!in.holding || !in.handValid || aside > 0.32f || kEmpty == s.step) {
                StopPull();
            } else if (spent) {
                // Forward again, and it can be pulled once more.
                if (in.forward < gripEnd) gripEnd = in.forward;
                if (in.forward - gripEnd >= kRackBack) { spent = false; gripEnd = in.forward; }
            } else if (gripBack >= kCockPull && gripEnd - in.forward >= kRackBack && (kUncocked == s.step || (aside < 0.10f && aside < 1.5f * gripBack))) {
                events |= Pulled(s, in);
                spent = true;
                gripEnd = in.forward;
                // From here on the hand holds a pump up again, or has nothing more to do.
                if (!in.waste || IsPump(in.gun) || !ThrowsRounds(in.gun)) StopPull();
            } else if (in.forward > gripEnd) {
                gripEnd = in.forward;
            }
        }

        // A pump goes back and forward again under the hand that holds the gun up. Only a quick
        // stroke along the barrel is one: hands drift, and one that lets go leaves to the side.
        if (!in.twoHands || !in.handValid || !in.holding || gripping || inHand || kEmpty == s.step || !IsPump(in.gun)) {
            riding = false;
            rideBack = 0.0f;
        } else {
            const float dt = (float)(in.now - rideAt);
            if (!riding || dt > 0.25f) { riding = true; spent = false; rideFrom = rideLow = in.forward; rideUp = in.up; rideRight = in.right; rideBackAt = -1.0; }
            else rideFrom -= 0.05f * dt;
            if (in.forward > rideFrom) rideFrom = in.forward;
            const float up = in.up - rideUp, right = in.right - rideRight, back = rideFrom - in.forward;
            const bool straight = up * up + right * right < 0.10f * 0.10f;
            rideBack = back > 0.0f && straight ? back : 0.0f;
            if (in.forward < rideLow) rideLow = in.forward;
            if (spent) {
                if (in.forward - rideLow >= kPumpBack) { spent = false; rideFrom = in.forward; }
            } else if (kUncocked == s.step) {
                if (straight && back >= kCockPull) { events |= Pulled(s, in); spent = true; rideLow = in.forward; }
            } else if (in.waste) {
                if (rideBackAt < 0.0) {
                    if (back >= kPumpPull) { rideBackAt = in.now; rideLow = in.forward; }
                } else if (!straight || in.now - rideBackAt > kPumpTime) {
                    // The hand has found another place on it.
                    rideBackAt = -1.0; rideFrom = in.forward; rideUp = in.up; rideRight = in.right;
                } else if (in.forward - rideLow >= kPumpBack) {
                    events |= Pulled(s, in);
                    rideBackAt = -1.0; rideFrom = in.forward;
                }
            }
        }
        rideAt = in.now;
        // While CS2 is still putting the hand's magazine in, what its number says is about the old one.
        rounds = in.clip < 0 || (!shells && kEmpty != s.step && (s.asked || s.loaded)) ? -1 : in.clip > s.held ? in.clip - s.held : 0;
        return events;
    }

    // What to do next, for the line over the gun. Null when there is nothing.
    const char * Advice(const Gun * gun) const {
        if (!gun || kFeedNone == gun->feed) return nullptr;
        const int step = StepNow();
        const bool shells = kFeedShells == gun->feed;
        if (kReady == step && Emptied()) return shells ? "Empty. Put a shell in" : "Empty";
        if (kEmpty == step) {
            if (inHand) return kFeedCylinder == gun->feed ? "Put the loader in" : (kFeedBelt == gun->feed ? "Put the box on" : "Put the magazine in");
            return "Left grip at your left hip: take ammo";
        }
        if (kUncocked == step) return gun->everyShot || shells ? (9 == gun->index || 40 == gun->index ? "Pull the bolt" : "Pump it") : "Pull it back";
        return nullptr;
    }
};

// Asking a server's add-on to count the thrown rounds too: cs2vr_clip ITEM CLIP says how many
// are really in the gun that is out. The server only ever lowers its number to that, so a line
// that comes twice does no harm. Until CS2's number is seen to follow, the hand's own holds.
struct ClipCall {
    unsigned weapon = 0;
    int target = -1;                 // what the server was last told
    int last = -1, lastHeld = 0;     // CS2's number and the hand's, the frame before
    int shots = 0;                   // fired, and not yet seen in CS2's number
    int tries = 0;
    double pulled = -10.0, told = -10.0, shotAt = -10.0, quiet = -10.0;

    // The trigger waits a moment, so that a shot and the server's answer are not mixed up.
    bool Waits(double now) const { return lastHeld > 0 && now >= quiet && now - pulled < 0.5; }

    // Returns what to tell the server, or -1. `booked` is how many it has counted since.
    int Step(double now, bool there, unsigned gun, int clip, int held, bool reloading, bool shot, int & booked) {
        booked = 0;
        if (gun != weapon) { *this = ClipCall(); weapon = gun; lastHeld = held; }
        if (shot) { shots++; shotAt = now; }
        else if (now - shotAt > 0.3) shots = 0;
        if (last >= 0 && clip >= 0 && clip < last) {
            int fell = last - clip;
            const int fired = shots < fell ? shots : fell;
            shots -= fired;
            fell -= fired;
            if (now - told < 2.0) booked = fell < held ? fell : held;
            if (booked > 0) tries = 0;
        }
        last = clip;
        held -= booked;
        if (held > lastHeld) { pulled = now; tries = 0; }
        lastHeld = there ? held : 0;
        if (!there || held <= 0 || clip <= 0 || reloading) { target = -1; tries = 0; return -1; }
        if (now < quiet || now - shotAt < 0.25) return -1;
        const int want = clip > held ? clip - held : 0;
        if (want == target && now - told < 0.4) return -1;
        if (++tries > 6) { quiet = now + 15.0; tries = 0; target = -1; return -1; }      // it does not listen
        target = want;
        told = now;
        return want;
    }
};

} // namespace AfxVrBody
