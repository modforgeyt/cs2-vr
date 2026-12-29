#pragma once

// Planting by hand: a keypad pressed with a finger, and what follows from the right code. And
// the line to a private server's add-on, which can show a player's hands to the others. No
// Windows, no engine and no headset, like MirvVrBody.h, so all of it is tested.
//
// CS2 decides what a plant is: a terrorist, in a bomb site, standing still for as long as it
// takes. Nothing here changes that. The button that plants just does not reach the game until
// the code has been typed.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include "MirvVrBarrel.h"

namespace AfxVrBomb {

// The one Counter-Strike's bomb has always had, and the one its planting animation types.
inline const char * Code() { return "7355608"; }

// ---------------------------------------------------------------------------------
// The keypad
// ---------------------------------------------------------------------------------

// Its picture in pixels, so that what is drawn and what a finger presses are one description.
const int kPadWidth = 384, kPadHeight = 576;
const int kPadTop = 150, kKeyHeight = 100, kKeyWidth = 118, kPadLeft = 15;

struct Key { char what; int x, y; };       // 'C' clears
inline Key KeyAt(int index) {
    static const char keys[] = "123456789C0";
    Key k = { keys[index], kPadLeft + (index % 3) * kKeyWidth, kPadTop + (index / 3) * kKeyHeight };
    return k;
}
const int kKeys = 11;

// Which key a point on the picture is on, 0 to 1 from the left and from the top; -1 for none.
inline int KeyUnder(float u, float v) {
    if (!(u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)) return -1;
    const float x = u * (float)kPadWidth, y = v * (float)kPadHeight;
    for (int i = 0; i < kKeys; i++) {
        const Key k = KeyAt(i);
        if (x >= k.x + 4 && x < k.x + kKeyWidth - 4 && y >= k.y + 4 && y < k.y + kKeyHeight - 4) return i;
    }
    return -1;
}

enum PadEvent { kPadNothing = 0, kPadKey, kPadWrong, kPadRight };

struct Keypad {
    std::string typed;
    bool right = false;              // the code is in
    double wrongUntil = -1.0;        // WRONG is showing
    int under = -1;                  // the key the finger is over
    int down = -1;                   // and the one it has pressed in
    bool armed = false;              // the finger has been in front of it since the last press

    void Reset() { *this = Keypad(); }

    // `u` and `v` as KeyUnder; `front` is how far the fingertip is before the pad, in metres.
    // Pressing is going through its face from the front. A finger that comes from the side or
    // from behind, or jumps, presses nothing.
    int Step(bool seen, float u, float v, float front, double now) {
        if (!seen || !(front < 0.25f) || !(front > -0.06f)) { under = down = -1; armed = false; return kPadNothing; }
        under = KeyUnder(u, v);
        if (front > 0.012f) { armed = true; down = -1; return kPadNothing; }
        if (front > 0.0f || !armed) return kPadNothing;
        armed = false;
        if (under < 0 || right) return kPadNothing;
        down = under;
        wrongUntil = -1.0;
        return Type(KeyAt(under).what, now);
    }

    // Any key but the one that clears is the right one: each press fills in the next figure of the
    // code, so that hammering the keys plants it. What is asked for is the pressing, not the
    // reading of a note with somebody shooting.
    int Type(char what, double now) {
        (void)now;
        if (right) return kPadNothing;
        if ('C' == what) { typed.clear(); return kPadKey; }
        typed += Code()[typed.size()];
        if (typed.size() < strlen(Code())) return kPadKey;
        right = true;
        return kPadRight;
    }
    bool Wrong(double now) const { return now < wrongUntil; }
};

// ---------------------------------------------------------------------------------
// From the code to the plant
// ---------------------------------------------------------------------------------

struct BombInput {
    double now = 0.0;
    bool on = false;                 // the setting, a left hand to type with, alive, a terrorist
    bool holding = false;            // the bomb is in the hand
    bool carrying = false;           // or on the belt
    bool lying = false;              // or on the ground within reach
    unsigned id = 0;                 // which bomb, held or lying
    bool inSite = false, siteKnown = false;
    int pad = kPadNothing;           // what the finger did this frame
    bool trigger = false;            // the right one
    bool grab = false;               // a trigger was pulled this frame with a hand at the lying bomb
    bool walk = false;               // the stick is pushed: no longer standing still
    bool aimed = false;              // the game's aim has reached the bomb
    bool server = false;             // the add-on is there, and in a bomb site a lying one is its business
};

enum BombAsk {
    kAskNothing = 0,
    kAskUse,                         // tap CS2's own use key: that picks up what is aimed at
    kAskTakeOut,                     // take the bomb off the belt
    kAskServerArm, kAskServerTake
};

struct BombHands {
    enum Doing { kNothing = 0, kAiming, kPicking, kDrawing, kPlanting, kServer };

    unsigned id = 0;
    bool armed = false;              // its code has been typed
    int doing = kNothing;
    bool plant = false;              // after it has been picked up
    double since = 0.0, began = 0.0;
    int tries = 0;
    bool was = false;

    // What to do this frame.
    int ask = kAskNothing;
    bool fire = false;               // the button that plants
    bool aim = false;                // point the game's aim at the lying bomb
    const char * say = nullptr;

    void Reset() { *this = BombHands(); }
    void Go(int next, double now) { doing = next; since = now; }

    void Step(const BombInput & in) {
        ask = kAskNothing;
        fire = aim = false;
        say = nullptr;
        if (!in.on) { Reset(); return; }

        // The one that has just been picked up is still the one the code was typed on, whatever
        // the game calls it in the hand.
        const bool taking = kAiming == doing || kPicking == doing || kDrawing == doing;
        if (in.id && in.id != id) { id = in.id; if (!taking) { armed = false; Go(kNothing, in.now); } }
        if (!in.holding && !in.carrying && !in.lying && kNothing == doing) { armed = false; return; }
        const bool pulled = in.trigger && !was;
        was = in.trigger;

        if (kPadRight == in.pad) {
            if (in.holding) {
                armed = true;
                if (in.inSite || !in.siteKnown) Go(kPlanting, in.now);
                else say = "Code accepted. Go to a bomb site";
            } else if (in.lying) {
                began = in.now;
                plant = true;
                tries = 0;
                if (in.server) { ask = kAskServerArm; Go(kServer, in.now); }
                else Go(kAiming, in.now);
            }
            if (kNothing != doing) return;
        } else if (in.grab && in.lying && kNothing == doing) {
            began = in.now;
            plant = false;
            tries = 0;
            if (in.server) { ask = kAskServerTake; Go(kServer, in.now); }
            else Go(kAiming, in.now);
            return;
        }

        switch (doing) {
        case kAiming:
        case kPicking:
            // Walked over, which picks it up as well.
            if (in.holding || in.carrying) {
                if (!plant) { Go(kNothing, in.now); return; }
                armed = true;
                if (in.holding) { Go(kPlanting, in.now); return; }
                ask = kAskTakeOut;
                Go(kDrawing, in.now);
                return;
            }
            if (!in.lying || in.now - began > (plant ? 10.0 : 2.5)) { say = "The bomb is out of reach"; plant = false; Go(kNothing, in.now); return; }
            if (kAiming == doing) {
                aim = true;
                if (in.aimed || in.now - since > 0.25) { ask = kAskUse; tries++; Go(kPicking, in.now); }
            } else {
                aim = in.now - since < 0.15;
                if (in.now - since > 0.6) { if (tries > 1) say = "Step closer to the bomb"; Go(kAiming, in.now); }
            }
            return;
        case kDrawing:
            if (in.holding) { Go(kPlanting, in.now); return; }
            if (!in.carrying || in.now - since > 1.5) Go(kNothing, in.now);
            return;
        case kPlanting:
            // Until CS2 has taken it out of the hand. Walking off is letting go; so is a place
            // that is no bomb site after all.
            if (!in.holding) { armed = false; Go(kNothing, in.now); return; }
            if (in.now - since > 0.3 && in.walk) { say = "Stopped. Hold the trigger to go on"; Go(kNothing, in.now); return; }
            if ((in.siteKnown && !in.inSite) || in.now - since > 6.0) { say = "Not here. Stand still in a bomb site"; Go(kNothing, in.now); return; }
            fire = true;
            return;
        case kServer:
            if (!in.lying) { Go(kNothing, in.now); return; }
            // It says no without a word. It may only want the bomb to come to rest first, or the
            // player to have been there for as long as a plant takes: hammered in, the code is
            // sooner done than that.
            if (in.now - since > 0.7) {
                if (++tries < (plant ? 7 : 3)) { ask = plant ? kAskServerArm : kAskServerTake; since = in.now; }
                else { say = "The server did not take that"; Go(kNothing, in.now); }
            }
            return;
        default:
            break;
        }

        if (in.holding && armed) fire = in.trigger;
        else if (in.holding && pulled) say = "Hammer the keys first";
    }

    // CS2 also plants with its use key while the bomb is carried in a site.
    bool HoldsBackUse(const BombInput & in) const {
        return in.on && (in.holding || in.carrying) && in.siteKnown && in.inSite && !armed;
    }
};

// ---------------------------------------------------------------------------------
// The server's add-on
// ---------------------------------------------------------------------------------

// The format is the add-on's: addon-protocol.md, version 1. A line is a console command, which
// CS2 passes on to the server.

// The add-on sets the tag to exactly this. The brackets are the game's.
inline bool IsVrTag(const char * tag) { return AfxVrBarrel::kNoTag != AfxVrBarrel::ReadTag(tag); }

// Whether there is anybody at the other end. CS2 throws out players who send too many commands
// a server does not know, so nothing is streamed until the add-on has answered a hello by
// turning the player's tag into VR. Without an answer the hello is said three times on a map,
// ten seconds apart, and no more.
struct ServerLink {
    enum State { kOff = 0, kClearing, kAsked, kLive };
    State state = kOff;
    int hellos = 0;
    double at = 0.0, next = 0.0, tagSeen = 0.0;
    bool joined = false;             // a team has been picked on this map
    bool wantsRadio = true;          // a mod that can do without one says so
    bool wantsRounds = true;         // and one that throws no rounds away
    bool wantsBarrel = false;        // and one whose shots may stay at the eyes
    bool saidBarrel = false;
    // What the add-on can do, by the hello it answered to: 1 the hands and the bomb, 2 the radio
    // as well, 3 the rounds as well, 4 shots from the gun as well.
    int can = 0;
    int trying = 0;                  // the hello that is out
    std::string map;

    bool Live() const { return kLive == state; }
    bool Radio() const { return kLive == state && wantsRadio && can >= 2; }
    bool Rounds() const { return kLive == state && wantsRounds && can >= 3; }
    bool Barrel() const { return kLive == state && wantsBarrel && can >= 4; }        // it knows of shots from the gun
    // It was asked and has had its time: there is no add-on here.
    bool NoAnswer(double now) const { return kOff == state && hellos >= 3 && now >= next; }

    // What to send now, or null.
    const char * Step(double now, const char * level, bool want, bool tag, bool hasTeam) {
        if (map != level) { map = level; state = kOff; hellos = 0; joined = false; next = now + 4.0; }
        if (map.empty()) return nullptr;
        if (hasTeam) joined = true;
        if (!want) {
            const bool told = kOff != state;
            state = kOff;
            if (!told) return nullptr;
            next = now + 1.5;
            return "cs2vr_hello 0";
        }
        // Switched on or off in the menu: said again from the start.
        if (kLive == state && wantsBarrel != saidBarrel) { state = kOff; hellos = 0; next = now + 3.0; return "cs2vr_hello 0"; }
        switch (state) {
        case kOff:
            if (!joined || now < next || hellos >= 3) return nullptr;
            hellos++;
            next = now + 10.0;
            at = now;
            // A tag that is there already is left from the last map, or a Steam group's. The
            // add-on takes its own away when told to. Only a change is an answer.
            if (tag) { state = kClearing; return "cs2vr_hello 0"; }
            return Hello(now);
        case kClearing:
            if (!tag && now - at >= 1.0) return Hello(now);
            if (now - at > 5.0) { state = kOff; hellos = 3; }
            return nullptr;
        case kAsked:
            if (tag) { state = kLive; can = trying; tagSeen = now; hellos = 0; }
            else if (trying > 1 && now - at > 3.0) { trying = Below(); at = now; return Line(); }      // an older add-on
            else if (now - at > 5.0) state = kOff;
            return nullptr;
        case kLive:
            if (tag) tagSeen = now;
            else if (now - tagSeen > 3.0) { state = kOff; next = now + 10.0; }
            return nullptr;
        }
        return nullptr;
    }

private:
    const char * Hello(double now) {
        state = kAsked;
        at = now;
        // Three has a radio in it: a player without one is not told about rounds either. Four has
        // both, and is worth it: without a radio nothing more is ever said about that.
        saidBarrel = wantsBarrel;
        trying = wantsBarrel ? 4 : !wantsRadio ? 1 : wantsRounds ? 3 : 2;
        return Line();
    }
    int Below() const { return !wantsRadio ? 1 : 4 == trying && wantsRounds ? 3 : 2 < trying ? 2 : 1; }
    const char * Line() const { return 4 == trying ? "cs2vr_hello 4" : 3 == trying ? "cs2vr_hello 3" : 2 == trying ? "cs2vr_hello 2" : "cs2vr_hello 1"; }
};

// A hand as it is told to the server: from the player's eyes, along the map's own axes and in
// its units, and which way it is turned.
struct SentHand {
    bool shown = false;
    float at[3] = {}, angles[3] = {};
};

// What the left hand holds, by the add-on's numbers.
enum SentItem {
    kSentNothing = 0, kSentRifleMagazine, kSentPistolMagazine, kSentShell, kSentBox, kSentLoader,
    kSentPin, kSentLighter, kSentNote           // the note is not taken in the hand any more: never sent
};

inline int Whole(float v) { return (int)floorf(v + 0.5f); }

inline float HalfTurn(float d) {
    if (!(d > -1e5f && d < 1e5f)) return 0.0f;
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

// cs2vr_pose: digits, spaces and minus signs, and nothing that came from anywhere but the hands.
struct HandsTeller {
    unsigned sequence = 0;
    double sentAt = -10.0;
    std::string last;                // empty: nothing of ours is showing

    // `barrels`: for an add-on that starts shots at the gun, seven numbers more.
    static std::string Numbers(const SentHand hands[2], int item, int gun, const AfxVrBarrel::Barrels * barrels = nullptr) {
        std::string out;
        for (int i = 0; i < 2; i++) {
            const SentHand & s = hands[i];
            float away = 0.0f;
            for (int k = 0; k < 3; k++) away += s.at[k] * s.at[k];
            // Further from the eyes than any arm is a mistake, and so is a number that is none.
            if (!s.shown || !(away < 60.0f * 60.0f)) { out += " 0 0 0 0 0 0"; if (0 == i) item = kSentNothing; continue; }
            char text[96];
            snprintf(text, sizeof(text), " %d %d %d %d %d %d",
                Whole(s.at[0] * 10.0f), Whole(s.at[1] * 10.0f), Whole(s.at[2] * 10.0f),
                Whole(HalfTurn(s.angles[0])), Whole(HalfTurn(s.angles[1])), Whole(HalfTurn(s.angles[2])));
            out += text;
        }
        char tail[32];
        snprintf(tail, sizeof(tail), " %d %d", item, gun);
        out += tail;
        if (!barrels) return out;
        for (int h = 1; h >= 0; h--) {                   // the right one first
            const float * at = barrels->at[h];
            const float away = at[0] * at[0] + at[1] * at[1] + at[2] * at[2];
            char text[64];
            if (!barrels->there[h] || !hands[h].shown || !(away < 95.0f * 95.0f)) { out += " 0 0 0"; continue; }
            snprintf(text, sizeof(text), " %d %d %d", Whole(at[0] * 10.0f), Whole(at[1] * 10.0f), Whole(at[2] * 10.0f));
            out += text;
        }
        return out + " " + std::to_string(barrels->Number());
    }

    std::string Line(double now, const std::string & numbers) {
        sentAt = now;
        sequence = (sequence + 1) % 65536u;
        char head[32];
        snprintf(head, sizeof(head), "cs2vr_pose %u", sequence);
        return head + numbers;
    }

    // Left hand, right hand, what the left one holds, and how far the gun is: 0 ready, 1 its
    // magazine is out, 2 not cocked. Twenty times a second while something moves, once a second
    // otherwise. Empty: nothing to say now.
    // `shot`: one is about to be fired, so that it is said at once; never more than thirty a second.
    std::string Step(double now, const SentHand hands[2], int item, int gun, const AfxVrBarrel::Barrels * barrels = nullptr, bool shot = false) {
        if (now - sentAt < (shot ? 0.034 : 0.05)) return std::string();
        const std::string numbers = Numbers(hands, item, gun, barrels);
        if (numbers == last && !shot && now - sentAt < 1.0) return std::string();
        last = numbers;
        return Line(now, numbers);
    }
    // Gone, said once.
    std::string Stop(double now) {
        if (last.empty()) return std::string();
        last.clear();
        const SentHand none[2];
        return Line(now, Numbers(none, 0, 0));
    }
};

} // namespace AfxVrBomb
