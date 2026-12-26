#pragma once

// The walkie-talkie on the chest: when the microphone is open, and who is meant to hear it.
//
// The rules, without a headset or the game, so that tests/ can compile them. The one that
// matters most: the microphone is open only while the radio is held, and everything that is
// not plainly "held, by a living player, on a known channel" closes it.
//
// Who hears whom is the server's to decide. CS2 sends a voice to the team alone unless the
// server says otherwise; a private server with the VR add-on can be asked to let everybody
// hear, by the lines in addon-protocol.md, section 4.

#include <string.h>

namespace AfxVrRadio {

// Under this many metres the hand is at it.
const float kReach = 0.13f;
// CS2 asks a few times a second who may hear whom. Until it has, the old channel can last.
const double kSettle = 0.5;
const double kAgain = 1.0;               // red ends by itself unless it is asked for again
const double kLostAfter = 0.35;          // a controller nobody sees for this long has let go

enum Channel { kTeam = 0, kAll = 1 };

struct Input {
    double now = 0.0;
    bool may = false;                    // playing, alive, in a team, with no menu open and the headset on
    int team = 0;                        // 2 T, 3 CT
    unsigned life = 0;                   // another one for each life, round and map
    bool handValid = false;              // the left controller is seen
    bool atRadio = false;                // and within reach of where the radio hangs
    bool grab = false;                   // squeezed just now
    bool squeezed = false;
    bool button = false;                 // the radio's own, pressed just now
    bool addon = false;                  // the server has the add-on, and that one has the radio
};

enum Event {
    kTook = 1, kLetGo = 2, kSwitched = 4,
    kRefused = 8                         // red, on a server that cannot do it
};

class Radio {
public:
    int channel = kTeam;
    bool held = false;
    bool mic = false;                    // what the microphone should be

    // What to say to the server's add-on this time, or nothing.
    const char * line = nullptr;

    int Step(const Input & in) {
        int events = 0;
        line = nullptr;
        if (in.handValid) seen = in.now;
        const bool fresh = !known || in.team != team || in.life != life;
        const bool sides = !known || in.team != team;
        known = true;
        team = in.team;
        life = in.life;

        // A new life, round, side or map: it hangs on the chest again, on the team's channel. The
        // add-on wants to hear of the team first before it believes in red once more.
        if (fresh) {
            if (held) events |= kLetGo;
            held = false;
            if (kTeam != channel || sides) { channel = kTeam; tell = true; Wait(in.now); }
        }
        if (!in.addon && kAll == channel) { channel = kTeam; Wait(in.now); }
        if (in.addon != addon) { addon = in.addon; if (addon) tell = true; Wait(in.now); }

        const bool gone = in.now - seen > kLostAfter || in.now < seen;
        if (held && (!in.may || !in.squeezed || gone)) { held = false; events |= kLetGo; }
        if (!held && in.may && in.grab && in.squeezed && in.handValid && in.atRadio) { held = true; events |= kTook; }

        if (held && in.button) {
            if (kTeam == channel && !in.addon) events |= kRefused;
            else {
                channel = kTeam == channel ? kAll : kTeam;
                events |= kSwitched;
                tell = true;
                Wait(in.now);
            }
        }

        // The channel is said once when it changes, and red once a second for as long as it is on.
        if (in.addon && in.may) {
            if (tell || (kAll == channel && in.now - said >= kAgain)) {
                line = kAll == channel ? "cs2vr_voice all" : "cs2vr_voice team";
                tell = false;
                said = in.now;
            }
        }
        mic = held && in.may && !gone && in.now >= from && (kTeam == channel || (in.addon && !tell));
        return events;
    }

    // Everything closed and forgotten: the headset is off, or the map is gone.
    void Stop() { *this = Radio(); }

private:
    void Wait(double now) { if (from < now + kSettle) from = now + kSettle; }

    bool known = false, addon = false, tell = false;
    int team = 0;
    unsigned life = 0;
    double seen = -1e9, said = -1e9, from = -1e9;
};

// The microphone itself. CS2 opens it with one command and closes it with another, and keeps
// what it was told last, so the closing one is said again for a while in case it was lost, and
// an open one is never left without somebody who holds it.
class Microphone {
public:
    bool open = false;
    // The command for this time, or nothing.
    const char * Step(bool want, double now) {
        if (want != open) {
            open = want;
            closed = now;
            again = want ? 0 : 2;
            return open ? "+voicerecord" : "-voicerecord";
        }
        if (!open && again > 0 && now - closed >= 0.25) { again--; closed = now; return "-voicerecord"; }
        return nullptr;
    }
private:
    double closed = -1e9;
    int again = 0;
};

} // namespace AfxVrRadio
