#pragma once

// The display round the edges of the view in a match: the map and who is still alive at the
// top, the guns and the health at the bottom, and nothing in the middle. What is on it, where it
// hangs and how it goes with the head. Drawn in MirvVrTextHud.inl.
//
// It says what CS2's own display says to anybody: its row of faces along the top shows who of
// both teams is alive, and this shows that and no more. Nothing here knows where anyone is.
//
// No game, no headset, no Windows. Tested in tests/test-hud.cpp.

#include <math.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>
#include "MirvVrBody.h"
#include "MirvVrMath.h"

namespace AfxVrHud {

struct Player {
    int team = 0;                // 2 T, 3 CT
    bool alive = false, me = false;
    char name[32] = "";
};
const int kMostPlayers = 64;

struct State {
    std::vector<Player> players;
    int health = 0, armour = 0;
    int money = -1;              // -1: not known, and not shown
    int main = 0, pistol = 0;    // CS2's item numbers, 0 for none
    int hand = 0;                // which one is held
    int rounds = -1, spare = -1; // of the one in the hand
    bool noMagazine = false;     // it is out
    std::vector<int> others;     // what else is on the belt, two flashbangs as two
    int team = 0;                // the player's own
    int colour = 0;              // the one chosen for the display in CS2's settings, 0 for the team's
    std::string icons;           // the folder of the installed game CS2's own icons are read from; empty for none
};

struct Tint { float r, g, b; };
// CS2's own colours for its display: the team's, or the one chosen in its settings.
inline Tint TeamTint(int team) { return 3 == team ? Tint{ 0.588f, 0.784f, 0.980f } : Tint{ 0.918f, 0.745f, 0.329f }; }
inline Tint TintOf(const State & s) {
    static const unsigned char chosen[][3] = {
        { 0xe8, 0xe8, 0xe8 }, { 0xff, 0xff, 0xff }, { 0x96, 0xc8, 0xff }, { 0x24, 0x78, 0xff }, { 0xc8, 0x64, 0xff }, { 0xff, 0x29, 0x24 },
        { 0xff, 0x71, 0x24 }, { 0xff, 0xf7, 0x24 }, { 0x3e, 0xff, 0x24 }, { 0x70, 0xff, 0xdb }, { 0xff, 0x9c, 0xcd },
    };
    if (s.colour < 1 || s.colour > (int)(sizeof(chosen) / sizeof(chosen[0]))) return TeamTint(s.team);
    const unsigned char * c = chosen[s.colour - 1];
    return { c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f };
}

enum Panel { kMap, kTeams, kGuns, kHealth, kPanels };

// The pictures, in pixels.
inline int PanelWidth(int p)  { return kMap == p ? 480 : kTeams == p ? 640 : kGuns == p ? 580 : 500; }
inline int PanelHeight(int p) { return kMap == p ? 560 : kTeams == p ? 560 : kGuns == p ? 354 : 214; }

// Where the middle of each hangs, in degrees from straight ahead: left and up count up. As in
// the player's own drawing, but in from the corners of what a headset shows, where its lenses
// are not sharp.
struct Place { float left, up, wide; };
inline Place PlaceOf(int panel) {
    switch (panel) {
    case kMap:    return {  25.0f,  17.0f, 14.0f };
    case kTeams:  return { -25.5f,  17.4f, 15.0f };
    case kGuns:   return {  26.2f, -19.7f, 13.65f };
    default:      return { -26.2f, -20.8f, 11.67f };
    }
}
const float kHudMetres = 1.2f;

// The ring round CS2's own map: its middle and the radius of its hole in the picture above. The
// point at the top is where the player looks.
const float kRingX = 240.0f, kRingY = 316.0f, kRingHole = 214.0f, kRingWide = 13.0f, kRingPoint = 12.0f;
// CS2's map in its window, as parts of it: square, on a window as high as 1 and `aspect` wide.
const float kMapSide = 0.238f, kMapAcross = 0.212f;

// Goes with the head, a little late and not for every twitch: a display that is nailed to the
// eyes shakes with them, and one that stays behind is not there when it is looked for.
struct Follow {
    bool valid = false;
    float yaw = 0.0f, pitch = 0.0f;
    static float Move(float away, float slack, float dt) {
        const float size = fabsf(away);
        if (!(size > slack)) return 0.0f;
        // What is over the slack is caught up with, the faster the more it is.
        float share = 1.0f - expf(-dt * (6.0f + 0.25f * (size - slack)));
        return (away > 0.0f ? 1.0f : -1.0f) * (size - slack) * share;
    }
    void Step(float headYaw, float headPitch, float dt) {
        if (headPitch > 60.0f) headPitch = 60.0f;
        if (headPitch < -60.0f) headPitch = -60.0f;
        if (!valid) { valid = true; yaw = headYaw; pitch = headPitch; return; }
        yaw = AfxVrMath::NormalizeDegrees(yaw + Move(AfxVrMath::NormalizeDegrees(headYaw - yaw), 4.0f, dt));
        pitch += Move(headPitch - pitch, 4.0f, dt);
    }
};

// Sorts what is carried into the two places for guns and the line under them.
inline void Sort(const int * carried, int count, State & s) {
    for (int i = 0; i < count; i++) {
        const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(carried[i]);
        if (!gun) continue;
        if (AfxVrBody::kSlotPrimary == gun->slot) s.main = gun->index;
        else if (AfxVrBody::kSlotPistol == gun->slot) s.pistol = gun->index;
        else if (AfxVrBody::kSlotKnife != gun->slot) s.others.push_back(gun->index);
    }
    std::sort(s.others.begin(), s.others.end());
}

inline int Alive(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team && p.alive) n++; return n; }
inline int Count(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team) n++; return n; }

// What is on one panel, in one line: it is drawn again when this changes.
inline std::string Key(const State & s, int panel) {
    std::string k;
    const auto n = [&k](int v) { k += std::to_string(v); k += ' '; };
    n(s.icons.empty() ? 0 : 1); n(s.team); n(s.colour);
    switch (panel) {
    case kTeams: for (const Player & p : s.players) { n(p.team * 4 + (p.alive ? 2 : 0) + (p.me ? 1 : 0)); k += p.name; k += '\n'; } break;
    case kGuns: n(s.main); n(s.pistol); n(s.hand); n(s.rounds); n(s.spare); n(s.noMagazine); for (int o : s.others) n(o); break;
    case kHealth: n(s.health); n(s.armour); n(s.money); break;
    default: k += "ring"; break;
    }
    return k;
}

// CS2's picture for what the rounds that are left come in: the end of its file's name.
inline const char * SpareIcon(int hand) {
    const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(hand);
    if (!gun) return "";
    switch (gun->feed) {
    case AfxVrBody::kFeedShells:   return "ammo_reserve_shotgun_shell";
    case AfxVrBody::kFeedBelt:     return "ammo_reserve_box";
    case AfxVrBody::kFeedCylinder: return "ammo_reserve_revolver_loader";
    default: return 26 == hand ? "ammo_reserve_bizon_tube" : 19 == hand ? "ammo_reserve_p90" : 7 == hand || 13 == hand ? "ammo_reserve_banana_mag" : "ammo_reserve_magazine";
    }
}

} // namespace AfxVrHud
