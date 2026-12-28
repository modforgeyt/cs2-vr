#pragma once

// What playing needs and watching does not: aiming that is steady, a gun that sits in the
// hand, throwing, and the odd shapes of a Valve Index controller. Arithmetic only, like
// MirvVrMath.h, and tested the same way against a make-believe game.

#include "MirvVrMath.h"

namespace AfxVrPlay {

// ---------------------------------------------------------------------------------
// The head
// ---------------------------------------------------------------------------------

// The way a head faces, out of its two eyes. On a headset with canted screens, like the
// Index, each eye's own orientation is turned outwards by about five degrees and neither is
// the head's. The two are close together, so the normalised sum is their middle.
inline void MiddleQuat(const float a[4], const float b[4], float out[4]) {
    float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    float sign = dot < 0.0f ? -1.0f : 1.0f;    // q and -q are the same turn
    double length = 0.0;
    for (int i = 0; i < 4; i++) {
        out[i] = a[i] + sign * b[i];
        length += (double)out[i] * out[i];
    }
    length = sqrt(length);
    if (length < 1e-6) { for (int i = 0; i < 4; i++) out[i] = a[i]; return; }
    for (int i = 0; i < 4; i++) out[i] = (float)(out[i] / length);
}

// Which way the HUD hangs. It stays put while the head looks around, and comes along when
// the head has turned away for good; then all the way, so that it never rests at the edge.
struct LazyYaw {
    bool valid = false;
    bool following = false;
    float yaw = 0.0f;           // degrees

    float Step(float headYaw, float dt) {
        if (!valid) { valid = true; yaw = headYaw; return yaw; }
        float away = AfxVrMath::NormalizeDegrees(headYaw - yaw);
        float size = fabsf(away);
        if (size > 40.0f) following = true;
        if (size < 3.0f) following = false;
        if (following) {
            float share = dt * 5.0f;
            if (share > 1.0f) share = 1.0f;
            yaw = AfxVrMath::NormalizeDegrees(yaw + away * share);
        }
        return yaw;
    }
};

// ---------------------------------------------------------------------------------
// The hand
// ---------------------------------------------------------------------------------

// Takes the tremor out of a hand without making it late (the "one euro" filter: Casiez,
// Roussel and Vogel, 2012). The slower the hand, the harder it is smoothed.
struct HandFilter {
    bool valid = false;
    float value = 0.0f;
    float speed = 0.0f;                  // degrees a second, itself smoothed
    float stillHz = 5.0f;                // cutoff for a hand at rest
    float hzPerDegreePerSecond = 0.35f;  // and how fast it opens up
    bool wraps = true;

    static float Share(float hz, float dt) {
        float tau = 1.0f / (6.2831853f * hz);
        return dt / (dt + tau);
    }
    void Reset() { valid = false; }
    float Step(float raw, float dt) {
        if (!valid || !(dt > 0.0f)) { valid = true; value = raw; speed = 0.0f; return value; }
        float step = raw - value;
        if (wraps) step = AfxVrMath::NormalizeDegrees(step);
        speed += (step / dt - speed) * Share(4.0f, dt);
        value += step * Share(stillHz + hzPerDegreePerSecond * fabsf(speed), dt);
        if (wraps) value = AfxVrMath::NormalizeDegrees(value);
        return value;
    }
};

// Keeps the game's aim on the hand by knowing what each mouse count does, instead of by
// watching the picture and pushing against the difference.
//
// The tracker this replaces measured everything from the camera, and that was the wobble:
// the camera is a frame or three late, by an amount that changes, and it also carries the
// kick of the gun. A loop closed around that chases its own past, and it pulls against
// recoil - which is an advantage nobody else on the server has, and is not wanted here.
//
// So the aim is DEAD RECKONED. The game turns by exactly yaw-per-count times sensitivity
// for every count, so after sending n counts the aim is known without looking. The camera is
// only used to take out what slowly goes wrong with that - a dropped count, a zoom, a door
// that turned the player - and only while nothing is being fired and the hand is still.
//
// During a shot the camera and the reckoning differ by the kick. That difference is what
// the gun in the hand shows, and nothing corrects it: recoil has to be pulled down by hand,
// as on a monitor.
struct SteadyAim {
    static const int kPast = 10;

    bool wraps = true;            // yaw does, pitch does not
    bool synced = false;
    double aim = 0.0;             // where the game's aim is, once everything sent has landed
    double past[kPast] = {};      // the same, 0, 1, 2... frames ago
    double lagError[kPast - 1] = {};
    int lag = 2;                  // frames between a count and the picture showing it
    int strikes = 0;
    float kick = 0.0f;            // camera minus aim: recoil, while firing
    float scale = 1.0f;           // correction to the count's worth, if the game disagrees
    float knownGain = 0.0f;

    // One sweep of the hand, to check the count's worth against the camera.
    bool sweeping = false;
    double sweepAim = 0.0, sweepCamera = 0.0;
    float ratios[3] = {};
    int ratioCount = 0;

    double Difference(double a, double b) const {
        double d = a - b;
        if (wraps) {
            while (d > 180.0) d -= 360.0;
            while (d <= -180.0) d += 360.0;
        }
        return d;
    }

    void Sync(float camera) {
        synced = true;
        aim = camera;
        for (int i = 0; i < kPast; i++) past[i] = camera;
        for (int i = 0; i < kPast - 1; i++) lagError[i] = 0.0;
        strikes = 0;
        kick = 0.0f;
        sweeping = false;
    }
    void Reset() { synced = false; ratioCount = 0; scale = 1.0f; }

    // Called once a frame. `target` is where the hand points, `camera` what the game last
    // showed, `gain` the degrees one count is worth. `quiet` is false while a shot's kick
    // can still be in the picture. Returns the counts to send.
    int Step(float target, float camera, float gain, bool quiet) {
        if (!(fabsf(gain) > 1e-6f)) return 0;
        // A camera that is no camera (see NormalizeDegrees) is nothing to steer by.
        if (!(fabsf(camera) < 1000.0f) || !(fabsf(target) < 1000.0f)) { synced = false; kick = 0.0f; return 0; }
        if (fabsf(gain - knownGain) > 0.02f * fabsf(gain)) { knownGain = gain; scale = 1.0f; ratioCount = 0; sweeping = false; }
        if (!synced) Sync(camera);

        // How late the picture is: the delay at which the reckoning and the camera agree
        // best. Only a moving aim can tell delays apart.
        double moved = fabs(Difference(past[0], past[kPast - 1]));
        if (moved > 1.0) {
            int best = 0;
            for (int i = 0; i < kPast - 1; i++) {
                lagError[i] = 0.95 * lagError[i] + fabs(Difference(camera, past[i]));
                if (lagError[i] < lagError[best]) best = i;
            }
            lag = best;
        }

        double off = Difference(camera, past[lag]);
        kick = (float)off;

        // Turned by something that was not us - a spawn, a teleport, a round start. Not one
        // frame of it, which is what a hitch looks like.
        strikes = fabs(off) > 25.0 ? strikes + 1 : 0;
        if (strikes >= 10) Sync(camera);

        double recent = fabs(Difference(past[0], past[lag + 1 < kPast ? lag + 1 : kPast - 1]));
        bool still = recent < 0.25;

        // The check on the count's worth: one sweep, seen both ways.
        if (!quiet) {
            sweeping = false;
        } else if (!still && !sweeping) {
            sweeping = true;
            sweepCamera = camera;
            sweepAim = past[lag];
        } else if (still && sweeping) {
            sweeping = false;
            double mine = Difference(past[lag], sweepAim), theirs = Difference(camera, sweepCamera);
            if (fabs(mine) > 4.0 && fabs(mine) < 120.0) {
                double r = theirs / mine;
                if (r > 0.05 && r < 6.0) {
                    ratios[ratioCount % 3] = (float)r;
                    if (++ratioCount >= 3) {
                        float a = ratios[0], b = ratios[1], c = ratios[2];
                        float middle = a > b ? (b > c ? b : (a > c ? c : a)) : (a > c ? a : (b > c ? c : b));
                        if (fabsf(middle - 1.0f) > 0.05f) {
                            scale *= middle;
                            if (scale < 0.05f) scale = 0.05f;
                            if (scale > 6.0f) scale = 6.0f;
                        }
                        ratioCount = 0;
                    }
                }
            }
        }

        if (quiet && still && 0 == strikes) {
            double fix = off * 0.08;
            aim += fix;
            for (int i = 0; i < kPast; i++) past[i] += fix;
        }

        const double worth = (double)gain * (double)scale;
        double wanted = Difference(target, aim) / worth;
        if (wanted >  6000.0) wanted =  6000.0;
        if (wanted < -6000.0) wanted = -6000.0;
        int counts = (int)(wanted < 0.0 ? wanted - 0.5 : wanted + 0.5);

        for (int i = kPast - 1; i > 0; i--) past[i] = past[i - 1];
        aim += counts * worth;
        if (wraps) { while (aim > 180.0) aim -= 360.0; while (aim <= -180.0) aim += 360.0; }
        past[0] = aim;
        return counts;
    }
};

// How the game turns counts into degrees: its own two numbers, and the narrower view of a
// scope with the player's zoom setting.
inline float DegreesPerCount(float yawPerCount, float sensitivity, bool scoped, float fov, float zoomRatio) {
    float worth = yawPerCount * sensitivity;
    if (scoped && fov > 1.0f && fov < 90.0f) worth *= fov / 90.0f * zoomRatio;
    return worth;
}

// ---------------------------------------------------------------------------------
// The gun
// ---------------------------------------------------------------------------------

// Where the game holds a first-person gun, seen from the eye, when nobody moves it: the
// grip is about this far forward, right and up of the eye, in inches. An estimate, read off
// pictures; the Gun page of the VR menu is there to correct it by eye.
const float kGripForward = 12.0f;
const float kGripRight = 3.5f;
const float kGripUp = -5.0f;

// How far to move the gun from there so that its grip is in the hand. `hand` is from the
// eye to the hand in the map's directions and units, `angles` the gun's own.
inline void GunOffsets(const float hand[3], const float angles[3], float & right, float & forward, float & up) {
    float f[3], r[3], u[3];
    AfxVrMath::AngleVectors(angles, f, r, u);
    forward = hand[0] * f[0] + hand[1] * f[1] + hand[2] * f[2] - kGripForward;
    right   = hand[0] * r[0] + hand[1] * r[1] + hand[2] * r[2] - kGripRight;
    up      = hand[0] * u[0] + hand[1] * u[1] + hand[2] * u[2] - kGripUp;
}

// ---------------------------------------------------------------------------------
// Throwing
// ---------------------------------------------------------------------------------

// The hand's recent path, for the direction of a throw.
struct ThrowTracker {
    static const int kSamples = 32;
    float at[kSamples][3] = {};
    double when[kSamples] = {};
    int count = 0;

    void Reset() { count = 0; }
    void Feed(const float position[3], double seconds) {
        int i = count % kSamples;
        for (int k = 0; k < 3; k++) at[i][k] = position[k];
        when[i] = seconds;
        count++;
    }

    // Metres a second over the last tenth of a second or so. False with too little to go on.
    bool Velocity(float out[3]) const {
        int have = count < kSamples ? count : kSamples;
        if (have < 3) return false;
        int newest = (count - 1) % kSamples;
        int oldest = newest;
        for (int back = 1; back < have; back++) {
            int i = (count - 1 - back) % kSamples;
            if (when[newest] - when[i] > 0.09) break;
            oldest = i;
        }
        double span = when[newest] - when[oldest];
        if (span < 0.02) return false;
        for (int k = 0; k < 3; k++) out[k] = (float)((at[newest][k] - at[oldest][k]) / span);
        return true;
    }
};

// Slower than this and a throw goes where the hand points, like a push with a button.
const float kThrowSpeed = 1.5f;

// The direction of a swung throw as yaw and pitch in the room's Source-style directions
// (forward -z), or false if the hand was not really swinging.
inline bool SwingDirection(const float velocity[3], float & yawDegrees, float & pitchDegrees) {
    double speed = sqrt((double)velocity[0] * velocity[0] + (double)velocity[1] * velocity[1] + (double)velocity[2] * velocity[2]);
    if (!(speed >= kThrowSpeed)) return false;
    double flat = sqrt((double)velocity[0] * velocity[0] + (double)velocity[2] * velocity[2]);
    if (flat < 0.2 * speed) return false;           // straight up or down is not a throw
    const double r2d = 180.0 / 3.14159265358979323846;
    yawDegrees = (float)(atan2(-(double)velocity[0], -(double)velocity[2]) * r2d);
    pitchDegrees = (float)(-atan2((double)velocity[1], flat) * r2d);
    return true;
}

// The game lifts every throw: ten degrees at the horizon, nothing straight up or down. This
// is the aim that makes the grenade LEAVE at `pitch`, so a swing goes where it was swung.
inline float AimPitchForThrow(float pitch) {
    float aim = pitch >= -10.0f ? (pitch + 10.0f) * 0.9f : (pitch + 10.0f) * 1.125f;
    if (aim >  89.0f) aim =  89.0f;
    if (aim < -89.0f) aim = -89.0f;
    return aim;
}

// ---------------------------------------------------------------------------------
// The knife
// ---------------------------------------------------------------------------------

// Metres a second the blade has to do, for the setting's 1 to 3.
inline float SwingSpeed(int setting) { return setting <= 1 ? 3.8f : (2 == setting ? 2.8f : 2.0f); }

// A knife swung or thrust, without a button. One swing is one attack: the hand has to slow
// down before the next one counts. When, how hard and how far a knife hits stays CS2's.
//
// What is watched is the blade and not the palm, because half of a slash is in the wrist. Its
// speed counts only if it is there both in the room and as seen from the body: walking and
// leaning carry the hand along, turning round swings it in the room, and shaking the head
// swings it past the eyes, and none of those is an attack.
struct KnifeSwing {
    enum Kind { kNothing = 0, kSlash, kStab };

    struct Input {
        bool valid = false;           // the hand is seen, and a swing may be a swing now
        double when = 0.0;            // the moment the poses are for, in seconds
        float blade[3] = {};          // the middle of the blade, in the room
        float points[3] = {};         // which way the blade points
        float head[3] = {};
        float headYaw = 0.0f;         // degrees, turning left is positive, 0 looks along -z
        float speed = 2.8f;           // from SwingSpeed
    };

    // What came of it: the attack, and the direction from the eyes it goes in.
    float yaw = 0.0f, pitch = 0.0f;   // as SwingDirection gives them
    float velocity[3] = {};           // of the blade, when it was fastest

    static const int kKept = 8;
    struct Sample { double when; float room[3], body[3]; };
    Sample kept[kKept];
    int count = 0;
    bool armed = false, swinging = false, ignored = false;
    double slowSince = -1.0, began = 0.0;
    int steady = 0;                   // frames in a row that were fast by themselves
    float slowAt[3] = {};             // where it last was slow
    float peak = 0.0f, peakAt[3] = {}, peakPoints[3] = {}, peakVelocity[3] = {};

    void Reset() { count = 0; armed = swinging = ignored = false; slowSince = -1.0; steady = 0; peak = 0.0f; }

    static float Length(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
    static float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

    int Step(const Input & in) {
        if (!in.valid) { Reset(); return kNothing; }
        if (count > 0) {
            const double gap = in.when - kept[(count - 1) % kKept].when;
            if (gap == 0.0) return kNothing;
            if (gap < 0.0 || gap > 0.1) Reset();
        }

        Sample now;
        now.when = in.when;
        float from[3];
        for (int k = 0; k < 3; k++) { now.room[k] = in.blade[k]; from[k] = in.blade[k] - in.head[k]; }
        const float a = in.headYaw * 3.14159265f / 180.0f, c = cosf(a), s = sinf(a);
        now.body[0] = from[0] * c - from[2] * s;
        now.body[1] = from[1];
        now.body[2] = from[0] * s + from[2] * c;
        kept[count % kKept] = now;
        count++;
        if (count < 3) return kNothing;

        // Over a fortieth of a second or so, and over this frame alone.
        const int have = count < kKept ? count : kKept;
        int back = 1;
        while (back + 1 < have && now.when - kept[(count - 1 - back) % kKept].when < 0.024) back++;
        const Sample & old = kept[(count - 1 - back) % kKept];
        const Sample & last = kept[(count - 2) % kKept];
        float room[3], body[3], roomStep[3];
        const float span = (float)(now.when - old.when), one = (float)(now.when - last.when);
        for (int k = 0; k < 3; k++) {
            // The body's own movement is taken off the room's.
            room[k] = (now.room[k] - old.room[k]) / span;
            body[k] = (now.body[k] - old.body[k]) / span;
            roomStep[k] = (now.room[k] - last.room[k]) / one;
        }
        const float inRoom = Length(room), onBody = Length(body);
        const float speed = inRoom < onBody ? inRoom : onBody;
        if (!(speed < 15.0f) || !(Length(roomStep) < 25.0f)) { Reset(); return kNothing; }     // no arm does that: the tracking jumped
        steady = Length(roomStep) > 0.5f * in.speed ? steady + 1 : 0;

        if (speed < 0.45f * in.speed) {
            if (slowSince < 0.0) slowSince = in.when;
            if (in.when - slowSince >= 0.02) { armed = true; ignored = false; }
            for (int k = 0; k < 3; k++) slowAt[k] = in.blade[k];
        } else {
            slowSince = -1.0;
        }

        if (!swinging) {
            if (!armed || speed < in.speed || steady < 3) return kNothing;
            swinging = true;
            began = in.when;
            peak = 0.0f;
        }
        if (speed > peak) {
            peak = speed;
            for (int k = 0; k < 3; k++) { peakAt[k] = in.blade[k]; peakPoints[k] = in.points[k]; peakVelocity[k] = room[k]; }
        }
        // The middle of a swing is where it is fastest, and that is where it hits.
        if (speed > 0.92f * peak && in.when - began < 0.12) return kNothing;
        swinging = false;
        armed = false;

        float path[3], out[3];
        for (int k = 0; k < 3; k++) { path[k] = in.blade[k] - slowAt[k]; velocity[k] = peakVelocity[k]; out[k] = peakAt[k] - in.head[k]; }
        if (Length(path) < 0.15f) return kNothing;             // a twitch
        const float fast = Length(peakVelocity), flat = sqrtf(out[0] * out[0] + out[2] * out[2]);
        if (!(fast > 0.0f)) return kNothing;
        const float along = Dot(peakVelocity, peakPoints) / fast;
        const float away = flat > 0.05f ? (peakVelocity[0] * out[0] + peakVelocity[2] * out[2]) / (flat * fast) : 0.0f;
        const int kind = along > 0.75f && away > 0.0f ? kStab : kSlash;
        if (kSlash == kind && (away < -0.6f || along < -0.75f)) return kNothing;   // drawing back for the next one

        // A slash hits what the blade passes in front of, a thrust what it is heading for.
        if (kStab == kind) for (int k = 0; k < 3; k++) out[k] += peakVelocity[k] / fast * 0.6f;
        const float level = sqrtf(out[0] * out[0] + out[2] * out[2]);
        const float r2d = 57.2957795f;
        yaw = atan2f(-out[0], -out[2]) * r2d;
        pitch = -atan2f(out[1], level) * r2d;
        // Down at the belt or behind the back is not at anybody.
        if (pitch > 65.0f || fabsf(AfxVrMath::NormalizeDegrees(yaw - in.headYaw)) > 100.0f) return kNothing;
        return kind;
    }
};

// When a knife can attack again. CS2 decides, and a press that comes too early is lost, so a
// swing that is early by a little waits for it. The times are Counter-Strike's own as far as
// is known, a little on the long side.
struct KnifePace {
    double readyAt = 0.0;
    double Wait(double now) const { return readyAt > now ? readyAt - now : 0.0; }
    void Attacked(double now, bool stab) { readyAt = now + (stab ? 1.1 : 0.5); }
};

// ---------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------

// An analogue control as a button that does not chatter: down past one line, up below a
// lower one.
struct SoftButton {
    bool down = false;
    bool Step(float value, float press, float release) {
        if (!(value == value)) value = 0.0f;
        down = down ? value > release : value > press;
        return down;
    }
};

// A thumbstick pushed to one side as a single press, armed again near the middle.
struct Flick {
    bool armed = true;
    int Step(float along, float across) {
        if (fabsf(along) < 0.35f) armed = true;
        if (!armed || fabsf(along) < 0.75f || fabsf(across) > fabsf(along)) return 0;
        armed = false;
        return along > 0.0f ? 1 : -1;
    }
};

// Where on a trackpad a thumb presses: 0 middle, 1 up, 2 right, 3 down, 4 left.
inline int PadZone(float x, float y) {
    if (x * x + y * y < 0.2f) return 0;
    if (fabsf(y) >= fabsf(x)) return y > 0.0f ? 1 : 3;
    return x > 0.0f ? 2 : 4;
}

// A button with two meanings: let go quickly, or held.
// A stick pushed down, and not to a side; it has to come well back before it is up again.
inline bool StickDown(float x, float y, bool was) {
    if (!(y < (was ? -0.40f : -0.70f))) return false;
    return was || -y > 1.2f * fabsf(x);
}

struct TapOrHold {
    bool down = false, fired = false;
    double since = 0.0;
    // 0 nothing, 1 a tap (on release), 2 a hold (the moment it has lasted).
    int Step(bool pressed, double now, double holdSeconds) {
        int result = 0;
        if (pressed && !down) { since = now; fired = false; }
        if (pressed && !fired && now - since >= holdSeconds) { fired = true; result = 2; }
        if (!pressed && down && !fired) result = 1;
        down = pressed;
        return result;
    }
};

inline bool IsGrenade(const char * weapon) {
    static const char * const names[] = {
        "weapon_hegrenade", "weapon_flashbang", "weapon_smokegrenade",
        "weapon_molotov", "weapon_incgrenade", "weapon_decoy",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) if (0 == strcmp(weapon, names[i])) return true;
    return false;
}

} // namespace AfxVrPlay
