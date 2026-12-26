#pragma once

// CS2's main menu, stood in. The room behind CS2's menu is a small map of its own in the
// player's install, de_dust2_vanity and its like, which CS2 draws flat as a part of its menu.
// Loaded as an ordinary map it can be drawn for both eyes, with the player where the
// character stands and CS2's own menu in front of them. Nobody has seen this work yet: when
// any step of it does not come about in time, it is given up and CS2's menu stays on its
// screen. No Windows and no engine here, so the steps are tested.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace AfxVrScene {

// The map behind the menu, by the name in CS2's own setting. It becomes a console command, so
// only what a map name is made of. CS2 itself takes Dust II when nothing is set.
inline std::string MapFor(const std::string & chosen) {
    std::string name = chosen;
    if (name.empty() || name.size() > 48) name = "de_dust2";
    for (size_t i = 0; i < name.size(); i++) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || '_' == c)) { name = "de_dust2"; break; }
    }
    return name + "_vanity";
}

inline bool IsSceneMap(const char * level) {
    const char * ending = "_vanity";
    const size_t n = level ? strlen(level) : 0, e = strlen(ending);
    return n > e && 0 == strcmp(level + n - e, ending);
}

// Where the player stands: the eyes, and which way "ahead" is.
struct Spot {
    float at[3] = { 0.0f, 0.0f, 0.0f };
    float yaw = 0.0f;
};

const float kEyeHeight = 64.0f;                 // CS2's own, standing

inline bool SaneSpot(const Spot & s) {
    for (int i = 0; i < 3; i++) if (!(s.at[i] > -16384.0f && s.at[i] < 16384.0f)) return false;
    return s.yaw >= -360.0f && s.yaw <= 360.0f;
}

// What the map has in it: the mark the character is put on, and the camera that looks at it.
struct Marks {
    bool character = false, camera = false;
    float characterAt[3] = {}, characterYaw = 0.0f;
    float cameraAt[3] = {}, cameraYaw = 0.0f, cameraPitch = 0.0f;
};

// In the character's place, looking the way the camera looks: that is the side of the room
// that was built to be seen. With the camera alone, a few steps in front of it, where the
// character is in the picture.
inline bool SpotFrom(const Marks & m, Spot & out) {
    Spot s;
    if (m.character) {
        for (int i = 0; i < 3; i++) s.at[i] = m.characterAt[i];
        s.at[2] += kEyeHeight;
        s.yaw = m.camera ? m.cameraYaw : m.characterYaw + 180.0f;
    } else if (m.camera) {
        const float a = m.cameraYaw * 3.14159265f / 180.0f;
        s.at[0] = m.cameraAt[0] + cosf(a) * 100.0f;
        s.at[1] = m.cameraAt[1] + sinf(a) * 100.0f;
        s.at[2] = m.cameraAt[2];
        s.yaw = m.cameraYaw;
    } else {
        return false;
    }
    while (s.yaw > 180.0f) s.yaw -= 360.0f;
    while (s.yaw < -180.0f) s.yaw += 360.0f;
    if (!SaneSpot(s)) return false;
    out = s;
    return true;
}

// The place the player moved to, kept with their settings: the map's name and four numbers.
inline std::string SpotText(const std::string & map, const Spot & s) {
    char t[160];
    snprintf(t, sizeof(t), "%s %.1f %.1f %.1f %.1f", map.c_str(), (double)s.at[0], (double)s.at[1], (double)s.at[2], (double)s.yaw);
    return t;
}

inline bool SpotFromText(const std::string & text, const std::string & map, Spot & out) {
    if (0 != text.compare(0, map.size() + 1, map + " ")) return false;
    Spot s;
    if (4 != sscanf(text.c_str() + map.size() + 1, "%f %f %f %f", &s.at[0], &s.at[1], &s.at[2], &s.yaw)) return false;
    if (!SaneSpot(s)) return false;
    out = s;
    return true;
}

enum Ask {
    kAskNothing = 0,
    kAskLoad,                       // load the map
    kAskDress,                      // it is there: CS2's menu up, with what belongs on it
    kAskMenuUp,                     // the menu was put away; there is nothing else to do here
    kAskUndress,                    // another map, or none: put CS2's menu back as it was
    kAskGiveUp                      // it did not come about: back to the menu on its screen
};

struct Input {
    double now = 0.0;
    bool wanted = false;            // asked for: at the start, or on leaving a match
    bool atMenu = false;            // CS2's menu is there, with the headset on and a pointer showing
    const char * level = "";        // the map's name, empty for none
    bool views = false;             // the world is being drawn, from somewhere that makes sense
    bool spot = false;              // it is known where to stand
    bool menuUp = false;            // CS2's menu is showing
    bool used = false;              // something was just pressed that may be loading a map
};

struct Scene {
    enum State { kOff = 0, kWaiting, kLoading, kPlacing, kStanding };
    State state = kOff;
    bool failed = false;            // once in a run of the game is enough
    double since = 0.0, viewsSince = 0.0, viewsLast = 0.0, menuAt = 0.0, quietUntil = 0.0;
    bool spot = false;              // as it was when standing began

    // Whether the world is what the eyes get. Until then the menu's screen stays.
    bool Ready() const { return kStanding == state; }
    bool Busy() const { return kLoading == state || kPlacing == state; }

    void Go(State next, double now) { state = next; since = now; }

    int Step(const Input & in) {
        const bool scene = IsSceneMap(in.level), other = in.level[0] && !scene;
        // A map or a server on its way has no name yet, and looks like CS2's menu. So the
        // room keeps out of the way for as long as one of those takes.
        if (in.used) quietUntil = in.now + 45.0;
        switch (state) {
        case kOff:
            if (in.wanted && !failed && !in.level[0]) Go(kWaiting, in.now);
            return kAskNothing;
        case kWaiting:
            if (!in.wanted || in.level[0]) { Go(kOff, in.now); return kAskNothing; }
            // CS2 is still putting its menu together for a while after it can be seen.
            if (!in.atMenu) { since = in.now; return kAskNothing; }
            if (in.now - since < 5.0 || in.now < quietUntil) return kAskNothing;
            Go(kLoading, in.now);
            return kAskLoad;
        case kLoading:
            if (other) { Go(kOff, in.now); return kAskNothing; }
            if (scene) { Go(kPlacing, in.now); viewsSince = 0.0; return kAskNothing; }
            if (in.now - since > 45.0) return GiveUp(in.now);
            return kAskNothing;
        case kPlacing:
            if (!scene) { if (other) { Go(kOff, in.now); return kAskNothing; } return GiveUp(in.now); }
            if (in.views) {
                viewsLast = in.now;
                if (viewsSince <= 0.0) viewsSince = in.now;
            } else if (in.now - viewsLast > 0.5) {
                viewsSince = 0.0;
            }
            // The map's name is there before the map is, and its things come after it.
            if (viewsSince > 0.0 && in.now - viewsSince > 2.0 && (in.spot || in.now - viewsSince > 8.0)) {
                spot = in.spot;
                Go(kStanding, in.now);
                menuAt = in.now;
                return kAskDress;
            }
            if (in.now - since > 60.0) return GiveUp(in.now);
            return kAskNothing;
        case kStanding:
            if (!scene) { Go(kOff, in.now); return kAskUndress; }
            if (in.menuUp) menuAt = in.now;
            else if (in.now - menuAt > 2.0) { menuAt = in.now; return kAskMenuUp; }
            return kAskNothing;
        }
        return kAskNothing;
    }

    int GiveUp(double now) { failed = true; Go(kOff, now); return kAskGiveUp; }
};

} // namespace AfxVrScene
