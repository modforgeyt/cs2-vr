#pragma once

// The display in a match: CS2's map on a wristband on the left arm, the health at the bottom, who
// is still alive when a button is tapped, and nothing in the middle. What is on it, where it hangs
// and how it goes with the head. Drawn in MirvVrTextHud.inl.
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
    int team = 0;                // the player's own
    bool worn = false;           // the map is on the arm, where its case goes round the ring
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

enum Panel { kMap, kTeams, kHealth, kPanels };

// The pictures, in pixels.
inline int PanelWidth(int p)  { return kMap == p ? 480 : kTeams == p ? 640 : 500; }
inline int PanelHeight(int p) { return kMap == p ? 560 : kTeams == p ? 560 : 214; }

// Where the middle of each hangs, in degrees from straight ahead: left and up count up. In from
// the corners of what a headset shows, where its lenses are not sharp. The map is there only while
// there is no arm to wear it on.
struct Place { float left, up, wide; };
inline Place PlaceOf(int panel) {
    switch (panel) {
    case kMap:    return {  25.0f,  17.0f, 14.0f };
    case kTeams:  return { -25.5f,  17.4f, 15.0f };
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

// ---------------------------------------------------------------------------------
// The map on the left arm, worn like a watch
// ---------------------------------------------------------------------------------

const float kWatchRing = 0.0425f;      // half as wide as the ring round the map, in metres
// How wide the ring's whole picture is with that.
inline float WatchWide() { return kWatchRing * (float)PanelWidth(kMap) / (kRingHole + kRingWide); }

// How near two straight lines come to each other, each from its first point to its second.
inline float Between(const float a[3], const float b[3], const float c[3], const float d[3]) {
    float u[3], v[3], w[3];
    for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; v[k] = d[k] - c[k]; w[k] = a[k] - c[k]; }
    const auto dot = [](const float * p, const float * q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
    const auto held = [](float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; };
    const float uu = dot(u, u), uv = dot(u, v), vv = dot(v, v), uw = dot(u, w), vw = dot(v, w), flat = uu * vv - uv * uv;
    float s = flat > 1e-9f ? held((uv * vw - vv * uw) / flat) : 0.0f;
    const float t = vv > 1e-9f ? held((uv * s + vw) / vv) : 0.0f;
    s = uu > 1e-9f ? held((uv * t - uw) / uu) : 0.0f;
    float sum = 0.0f;
    for (int k = 0; k < 3; k++) { const float away = w[k] + u[k] * s - v[k] * t; sum += away * away; }
    return sqrtf(sum);
}

// Whether it is being looked at. The map comes on then and is dark otherwise, for it is laid over
// the finished picture: whatever is in front of it would be behind it.
struct Watch {
    bool on = false;
    // Where the eyes are and which way they look, where the face is and which way that looks, and
    // from where to where the gun in the other hand goes, if there is one.
    bool Step(const float eyes[3], const float look[3], const float face[3], const float out[3], const float * gunFrom = nullptr, const float * gunTo = nullptr) {
        float to[3], far2 = 0.0f, straight = 0.0f, ahead = 0.0f;
        for (int k = 0; k < 3; k++) { to[k] = face[k] - eyes[k]; far2 += to[k] * to[k]; }
        const float away = sqrtf(far2);
        if (!(away > 0.10f && away < (on ? 0.95f : 0.85f))) return on = false;
        for (int k = 0; k < 3; k++) { straight -= out[k] * to[k] / away; ahead += look[k] * to[k] / away; }
        // 55 degrees from straight on and 38 from the middle of the view; a little more to stay.
        on = straight > (on ? 0.45f : 0.57f) && ahead > (on ? 0.68f : 0.79f);
        if (on && gunFrom && gunTo) {
            float before[3];
            for (int k = 0; k < 3; k++) before[k] = eyes[k] + to[k] * 0.94f;
            if (Between(eyes, before, gunFrom, gunTo) < 0.050f) on = false;
        }
        return on;
    }
};

inline int Alive(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team && p.alive) n++; return n; }
inline int Count(const State & s, int team) { int n = 0; for (const Player & p : s.players) if (p.team == team) n++; return n; }

// What is on one panel, in one line: it is drawn again when this changes.
inline std::string Key(const State & s, int panel) {
    std::string k;
    const auto n = [&k](int v) { k += std::to_string(v); k += ' '; };
    n(s.icons.empty() ? 0 : 1); n(s.team); n(s.colour);
    switch (panel) {
    case kTeams: for (const Player & p : s.players) { n(p.team * 4 + (p.alive ? 2 : 0) + (p.me ? 1 : 0)); k += p.name; k += '\n'; } break;
    case kHealth: n(s.health); n(s.armour); n(s.money); break;
    default: n(s.worn); k += "ring"; break;
    }
    return k;
}

} // namespace AfxVrHud
