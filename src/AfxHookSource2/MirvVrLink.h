#pragma once

// Which way the headset comes in, and when to look for it again.
//
// A headset reaches this PC through one program: SteamVR (an Index, Steam Link), Meta's own
// (Quest Link, by cable or Air Link), Virtual Desktop's own, or another maker's. Each brings an
// OpenXR runtime, and only the one with the headset in it can show a picture. Which one that is
// can change while CS2 runs: a headset is switched on late, a cable comes out, SteamVR is closed.
// So nobody is asked. Every one that could have a headset is asked for one, in the order below,
// until one has it.
//
// No game, no headset, no OpenXR: words, numbers and seconds only. Tested in tests/test-link.cpp.

#include <string>
#include <vector>

namespace AfxVrLink {

enum Kind { kSteamVr, kMeta, kVirtualDesktop, kOther };

inline std::string Lower(const std::string & text) {
    std::string out = text;
    for (char & c : out) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return out;
}

// By the file that a runtime is known to Windows by.
inline Kind KindOf(const std::string & manifest) {
    const std::string s = Lower(manifest);
    const auto has = [&](const char * word) { return std::string::npos != s.find(word); };
    // Before the others: its file can lie in any folder.
    if (has("virtualdesktop") || has("virtual desktop")) return kVirtualDesktop;
    if (has("steamxr") || has("steamvr")) return kSteamVr;
    if (has("oculus") || has("meta horizon")) return kMeta;
    return kOther;
}

// What a runtime calls itself: "SteamVR/OpenXR", "Oculus", "VirtualDesktopXR".
inline Kind KindOfName(const std::string & name) {
    const Kind kind = KindOf(name);
    return kOther == kind && std::string::npos != Lower(name).find("meta") ? kMeta : kind;
}

// The list that cs2vr.exe hands over: files with '|' between them, which no path can hold.
inline std::vector<std::string> Split(const std::string & list) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= list.size()) {
        const size_t end = list.find('|', at);
        const std::string one = list.substr(at, std::string::npos == end ? std::string::npos : end - at);
        if (!one.empty()) out.push_back(one);
        if (std::string::npos == end) break;
        at = end + 1;
    }
    return out;
}

// What is known of the machine at one moment.
struct Pc {
    bool steamVr = false;          // SteamVR runs
    double steamVrEmpty = 0.0;     // for how many seconds it has run and had no headset
    bool steamVrClosed = false;    // it was closed while this CS2 had its picture there
    bool metaService = false;      // the program behind Quest Link; it runs whether or not one is connected
    bool baseStationHeadset = false; // an Index or a Vive is plugged in: only SteamVR can show those
};

// SteamVR takes this long to find its headset. Before that, "none" is no answer.
const double kSteamVrNeeds = 20.0;

// Which runtimes to ask, best first; numbers into `available`.
//
//  SteamVR while it runs, and nothing else. On top of Quest Link it holds the headset, and a
//  second program there makes the game stop. Only once it has been without a headset for a
//  while are the others asked as well.
//
//  While it does not run: what the player was given or has chosen in Windows, then Virtual
//  Desktop's, then Meta's. Meta's needs its service, or it can hang for minutes. SteamVR is
//  asked only where that cannot start it over a Quest that is still on its way: with an Index
//  plugged in, or on a PC without Meta's. Never when the player has just closed it.
inline std::vector<int> Order(const std::vector<std::string> & available, const std::string & given, const std::string & active, const Pc & pc) {
    std::vector<int> out;
    const auto add = [&](int i) {
        for (int had : out) if (had == i) return;
        if (kMeta == KindOf(available[i]) && !pc.metaService) return;
        if (kSteamVr != KindOf(available[i])) out.push_back(i);
    };
    const auto addFile = [&](const std::string & file) { if (!file.empty()) for (size_t i = 0; i < available.size(); i++) if (Lower(available[i]) == Lower(file)) add((int)i); };
    const auto addKind = [&](Kind kind) { for (size_t i = 0; i < available.size(); i++) if (kind == KindOf(available[i])) add((int)i); };
    int steam = -1;
    for (size_t i = 0; i < available.size() && steam < 0; i++) if (kSteamVr == KindOf(available[i])) steam = (int)i;

    if (pc.steamVr && steam >= 0) out.push_back(steam);
    if (!pc.steamVr || steam < 0 || pc.steamVrEmpty >= kSteamVrNeeds) {
        // An Index is asked for first: a Meta program that sits there without a headset only takes time.
        const bool mayStart = !pc.steamVr && steam >= 0 && !pc.steamVrClosed;
        if (mayStart && pc.baseStationHeadset) out.push_back(steam);
        addFile(given);
        addFile(active);
        addKind(kVirtualDesktop);
        addKind(kMeta);
        bool meta = false;
        for (int i : out) meta = meta || kMeta == KindOf(available[i]);
        if (mayStart && (out.empty() || (!meta && kSteamVr == KindOf(active) && steam != out[0]))) out.push_back(steam);
    }
    return out;
}

// An Index or a Vive among the names of what is plugged into USB (VID_28DE is Valve; 2300 is the
// Index and the later Vives, 2000 the first).
inline bool IsBaseStationHeadset(const std::string & usbNames) {
    const std::string s = Lower(usbNames);
    return std::string::npos != s.find("vid_28de&pid_2300") || std::string::npos != s.find("vid_28de&pid_2000");
}

// A Quest on its cable. Whether Meta's program has a link to it is another matter.
inline bool IsQuest(const std::string & usbNames) { return std::string::npos != Lower(usbNames).find("vid_2833&"); }

// For the player. `system` is what the runtime calls the headset.
inline const char * Words(Kind kind, const std::string & system) {
    switch (kind) {
    case kMeta:           return "over Quest Link";
    case kVirtualDesktop: return "over Virtual Desktop";
    case kSteamVr:        return std::string::npos != Lower(system).find("vrlink") ? "over Steam Link" : "through SteamVR";
    default:              return "through this PC's VR program";
    }
}

// How long until the headset is asked for again. Quick at first; then slower, for as long as CS2
// runs, and slower still where asking takes long, because the game stands still for that.
const int kQuickTries = 15;
inline double NextIn(int tries, double tookSeconds) {
    if (tries < kQuickTries) return 2.0;
    const double calm = tookSeconds * 25.0;
    return calm < 5.0 ? 5.0 : calm > 20.0 ? 20.0 : calm;
}

// --- after the picture has gone ---------------------------------------------------------

// Why it went.
enum Why {
    kLost,       // the headset or the program behind it is not there any more
    kToldToGo,   // the runtime asked this game to end: its program closes, or the player picked "quit"
};

// Decides whether and when the picture is asked for again.
//
// Lost: at once, until it is back. Told to go: somebody who quit CS2 in the headset's own menu
// means it, and still has the headset connected. So then it only comes back after the headset, or
// SteamVR, really was away in between.
class Back {
public:
    void Gone(Why why, Kind kind, unsigned long steamVrId, double now) {
        on = true;
        steam = kSteamVr == kind;
        was = steamVrId;
        lost = kLost == why;
        away = kLost == why && !steam;
        since = now;
        gone = 0.0;
    }
    void Stop() { on = false; }
    bool Waiting() const { return on; }
    // Told to go, and nothing has changed since.
    bool Meant() const { return on && !lost && !away; }
    // Whether somebody has to be asked if there is a headset. Only for what is not SteamVR.
    bool WantsToKnow() const { return on && !steam && !away; }

    // steamVrId: the number of SteamVR's program now, or 0. headset: the answer to WantsToKnow,
    // 1 there is one, 0 there is none, -1 not asked. True once: ask for the picture again.
    bool Step(unsigned long steamVrId, int headset, double now) {
        if (!on) return false;
        if (steam) {
            // The same SteamVR as before: it is on its way out, or only CS2 was closed in it.
            if (steamVrId && steamVrId == was) {
                gone = 0.0;
                if (!lost || now - since < 10.0) return false;     // lost, but SteamVR goes on: only a part of it fell over
                on = false;
                return true;
            }
            // Another one, or none for a while. Either needs a moment.
            if (0.0 == gone || seen != steamVrId) { gone = now; seen = steamVrId; return false; }
            if (now - gone < 6.0) return false;
        } else {
            if (0 == headset) away = true;
            if (!away || now - since < 2.0) return false;
        }
        on = false;
        return true;
    }
private:
    bool on = false, steam = false, away = false, lost = false;
    unsigned long was = 0, seen = 0;
    double since = 0.0, gone = 0.0;
};

// Whether the picture is with the wrong program: SteamVR has come up, and this game's session is
// with another and has not been in front for a while. On a Quest that comes in over Steam Link, or
// where SteamVR took the headset, that is what it looks like. Waiting on brings nothing.
class Wrong {
public:
    bool Step(bool steamVrRuns, bool session, Kind kind, bool inFront, double now) {
        if (!steamVrRuns || !session || kSteamVr == kind || inFront) { since = -1.0; return false; }
        if (since < 0.0) since = now;
        if (now - since < 8.0) return false;
        since = -1.0;
        return true;
    }
private:
    double since = -1.0;
};

// Whether the player should hear that it is Meta's own link that does not get through: the Quest shows
// Meta's logo for minutes then, and nothing in here can end that. `quest`: it is on its cable, or
// Meta's program gave this game a session; and still there is no picture in front of anybody.
class LogoOnly {
public:
    bool Step(bool quest, bool picture, double now) {
        if (!quest || picture) { since = -1.0; return false; }
        if (since < 0.0) since = now;
        return now - since >= 45.0;
    }
private:
    double since = -1.0;
};

// Whether the headset shows this game, and the game runs, but not one picture has arrived for a while.
// A Quest shows Meta's logo for as long as that lasts. A new connection is the way out of it; one that
// does not help is not made again and again. A game that stands still, as in a long loading, does
// not count: it is asked once a frame.
class NoPicture {
public:
    bool Step(bool inFront, bool arrived, double now) {
        if (arrived) patience = 10.0;
        if (!inFront || arrived) { since = -1.0; frames = 0; return false; }
        if (since < 0.0) since = now;
        if (++frames < 300 || now - since < patience) return false;
        since = -1.0;
        frames = 0;
        patience = patience >= 80.0 ? 80.0 : 2.0 * patience;
        return true;
    }
private:
    double since = -1.0, patience = 10.0;
    int frames = 0;
};

} // namespace AfxVrLink
