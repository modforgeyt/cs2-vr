#pragma once

// Body calibration: stand up straight with both arms out to the sides and pull both triggers.
// How far apart the hands are then is as good as how tall somebody is, and it does not depend on
// where the headset believes the floor to be; where that is known and agrees, it is used as well.
//
// Pure and without a headset, so that tests\test-measure.cpp can go through it.

#include <math.h>
#include <stdio.h>
#include <string>

namespace AfxVrMeasure {

// From the middle of a fist to the fingertips, both hands together, and the eyes under the top of
// the head: what people have on average.
const float kBeyondHands = 0.20f;
const float kEyesOfHeight = 0.936f;
const float kLeastSpan = 0.95f, kMostSpan = 2.05f;
const double kHoldTime = 0.7;

struct Input {
    double now = 0.0;
    bool valid = false;               // the head and both hands are seen
    float head[3] = {};
    float lookDown = 0.0f;            // degrees
    float hand[2][3] = {};            // the middle of each fist
    bool trigger[2] = {};
    bool floorKnown = false;
    float floor = 0.0f;
    bool seated = false;
};

enum Say { kHandsUnseen, kSpread, kLevel, kLook, kPull, kStill, kDone };

struct Measure {
    bool on = false;
    int say = kHandsUnseen;
    float held = 0.0f;                // 0 to 1, how much of the holding still is done
    // What came out, in centimetres.
    int eyes = 0, reach = 0;

    double since = -1.0, doneAt = 0.0;
    float from[2][3] = {};
    double sum = 0.0, high = 0.0;
    int count = 0;

    void Start() { *this = Measure(); on = true; }
    void Stop() { on = false; }

    static float Away(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }

    // What is wrong with how they stand, or kPull when nothing is.
    static int Look(const Input & in) {
        if (!in.valid) return kHandsUnseen;
        const float * l = in.hand[0], * r = in.hand[1];
        const float x = r[0] - l[0], z = r[2] - l[2], flat = sqrtf(x * x + z * z);
        if (!(flat > kLeastSpan)) return kSpread;
        // Both out to the sides: the line between them goes past the head, not far in front of it.
        const float hx = in.head[0] - l[0], hz = in.head[2] - l[2];
        const float off = fabsf(x * hz - z * hx) / flat, along = (x * hx + z * hz) / (flat * flat);
        if (off > 0.40f || along < 0.30f || along > 0.70f) return kSpread;
        for (int h = 0; h < 2; h++) { const float under = in.head[1] - in.hand[h][1]; if (under < -0.08f || under > 0.50f) return kLevel; }
        if (fabsf(l[1] - r[1]) > 0.22f) return kLevel;
        if (fabsf(in.lookDown) > 25.0f) return kLook;
        return kPull;
    }

    // True in the frame it is done.
    bool Step(const Input & in) {
        if (!on || kDone == say) return false;
        const int now = Look(in);
        if (kPull != now || !in.trigger[0] || !in.trigger[1]) { say = now; since = -1.0; held = 0.0f; return false; }
        if (since < 0.0 || Away(in.hand[0], from[0]) > 0.06f || Away(in.hand[1], from[1]) > 0.06f) {
            since = in.now;
            sum = high = 0.0;
            count = 0;
            for (int h = 0; h < 2; h++) for (int k = 0; k < 3; k++) from[h][k] = in.hand[h][k];
        }
        say = kStill;
        sum += Away(in.hand[0], in.hand[1]);
        high += in.head[1] - in.floor;
        count++;
        held = (float)((in.now - since) / kHoldTime);
        if (held < 1.0f) return false;
        held = 1.0f;
        const float span = (float)(sum / count);
        if (!(span < kMostSpan)) { say = kSpread; since = -1.0; held = 0.0f; return false; }
        float tall = kEyesOfHeight * (span + kBeyondHands);
        const float seen = (float)(high / count);
        // Only when the two agree, and never of somebody on a chair.
        if (in.floorKnown && !in.seated && fabsf(seen - tall) < 0.14f) tall = 0.5f * (tall + seen);
        eyes = (int)(tall * 100.0f + 0.5f);
        reach = (int)(span * 100.0f + 0.5f);
        say = kDone;
        doneAt = in.now;
        return true;
    }
};

// Where the belt goes, in centimetres under the eyes. In a chair it is a little higher than the
// hips, or the seat and the arms of the chair are in the way of the hands.
inline int BeltDown(int eyes, bool seated) {
    int down = (int)(62.0f * (float)eyes / 162.6f * (seated ? 0.84f : 1.0f) + 0.5f);
    return down < 40 ? 40 : down > 90 ? 90 : down;
}

inline std::string FeetAndInches(float centimetres) {
    const int inches = (int)(centimetres / 2.54f + 0.5f);
    char t[32];
    snprintf(t, sizeof(t), "%d ft %d in", inches / 12, inches % 12);
    return t;
}
inline std::string Outcome(int eyes, int reach) {
    if (!eyes || !reach) return "Not measured yet";
    return "Height " + FeetAndInches((float)eyes / kEyesOfHeight) + ", arms " + FeetAndInches((float)reach + 100.0f * kBeyondHands);
}

inline const char * Words(int say, bool seated) {
    switch (say) {
    case kHandsUnseen: return "Hold both controllers where the headset sees them";
    case kSpread:      return "Stretch both arms straight out to the sides";
    case kLevel:       return "Hold both hands as high as your shoulders";
    case kLook:        return "Look straight ahead";
    case kPull:        return "Good. Now pull both triggers";
    case kStill:       return "Hold still...";
    default:           return seated ? "Done. Sit as you like" : "Done";
    }
}

} // namespace AfxVrMeasure
