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
    std::string extras;          // what else is on the belt, in words
};

enum Panel { kMap, kTeams, kGuns, kHealth, kPanels };

// The pictures, in pixels.
inline int PanelWidth(int p)  { return kMap == p ? 480 : kTeams == p ? 640 : kGuns == p ? 680 : 600; }
inline int PanelHeight(int p) { return kMap == p ? 560 : kTeams == p ? 680 : kGuns == p ? 500 : 280; }

// Where the middle of each hangs, in degrees from straight ahead: left and up count up. As in
// the player's own drawing, but in from the corners of what a headset shows, where its lenses
// are not sharp.
struct Place { float left, up, wide; };
inline Place PlaceOf(int panel) {
    switch (panel) {
    case kMap:    return {  25.0f,  17.0f, 14.0f };
    case kTeams:  return { -25.5f,  16.0f, 15.0f };
    case kGuns:   return {  25.0f, -18.0f, 16.0f };
    default:      return { -25.0f, -20.0f, 14.0f };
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

// Counts what is carried into the two places for guns and the line under them.
inline void Sort(const int * carried, int count, State & s) {
    int flashes = 0;
    std::string rest;
    const auto add = [&rest](const char * what) { if (!rest.empty()) rest += ", "; rest += what; };
    for (int i = 0; i < count; i++) {
        const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(carried[i]);
        if (!gun) continue;
        if (AfxVrBody::kSlotPrimary == gun->slot) s.main = gun->index;
        else if (AfxVrBody::kSlotPistol == gun->slot) s.pistol = gun->index;
        else if (AfxVrBody::kSlotFlash == gun->slot) flashes++;
        else if (AfxVrBody::kSlotKnife == gun->slot) continue;
        else add(gun->name);
    }
    if (flashes) add(flashes > 1 ? "2 Flashbangs" : "Flashbang");
    s.extras = rest;
}

inline int Alive(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team && p.alive) n++; return n; }
inline int Count(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team) n++; return n; }

// What is on one panel, in one line: it is drawn again when this changes.
inline std::string Key(const State & s, int panel) {
    std::string k;
    const auto n = [&k](int v) { k += std::to_string(v); k += ' '; };
    switch (panel) {
    case kTeams: for (const Player & p : s.players) { n(p.team * 4 + (p.alive ? 2 : 0) + (p.me ? 1 : 0)); k += p.name; k += '\n'; } break;
    case kGuns: n(s.main); n(s.pistol); n(s.hand); n(s.rounds); n(s.spare); n(s.noMagazine); k += s.extras; break;
    case kHealth: n(s.health); n(s.armour); n(s.money); break;
    default: k = "ring"; break;
    }
    return k;
}

// "30 | 3 mags", "7 | 32": CS2 counts magazines for most guns, and rounds for those that take
// shells one by one.
inline std::string AmmoText(const State & s) {
    const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(s.hand);
    if (!gun || AfxVrBody::kFeedNone == gun->feed || s.rounds < 0) return std::string();
    std::string t = s.noMagazine ? std::string("empty") : std::to_string(s.rounds);
    if (s.spare < 0) return t;
    t += "  |  " + std::to_string(s.spare);
    if (AfxVrBody::kFeedShells != gun->feed) t += 1 == s.spare ? " mag" : " mags";
    return t;
}

} // namespace AfxVrHud
