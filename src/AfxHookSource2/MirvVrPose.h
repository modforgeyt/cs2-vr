#pragma once

// How a controller lies in the hand, and with that which way a gun in that hand points.
//
// OpenXR gives two poses for a controller. The grip is the hand itself: its -z runs along the
// handle, from the little finger to the thumb. The aim is the ray that menus are pointed at
// with, and that one differs from controller to controller: a Quest's stands 45 degrees off
// the handle, others stand further off. The barrel of a gun is about 76 degrees from the
// thumb's side of its grip, whatever the hand is wrapped round. So the gun points where the
// aim does, turned down or up by what is missing from that; and what hand is drawn on it is
// the player's own again, and not one that is bent at the wrist.
//
// Metres and degrees. No Windows and no OpenXR, so that it can be tested.

#include "MirvVrGrip.h"

namespace AfxVrPose {

using MirvVrFigure::V3;
using MirvVrFigure::Turn3;
using MirvVrFigure::Vec;
using MirvVrFigure::FromQuat;

const float kDegree = 3.14159265f / 180.0f;

// Between the way the thumb points on a gun's grip and the way the gun does.
const float kGunFromHandle = 76.0f;

// How far a controller's aim is from its handle, in degrees.
inline float AimFromHandle(const float grip[4], const float aim[4]) {
    const V3 handle = FromQuat(grip).z * -1.0f, ray = FromQuat(aim).z * -1.0f;
    return acosf(MirvVrFigure::Clamp(MirvVrFigure::Dot(handle, ray), -1.0f, 1.0f)) / kDegree;
}

// A runtime that gives the aim for the grip as well: nobody holds a stick that they point with
// along itself. SteamVR once did so for the Quest's controllers.
const float kNoHandle = 18.0f;

// The hand of a Quest's controller, from its aim: for such a runtime. The numbers are Meta's own
// (its web emulator, MIT). `right` is the right hand's.
inline void HandleOfAim(bool right, const float aimAt[3], const float aim[4], float at[3], float grip[4]) {
    const float s = right ? 1.0f : -1.0f;
    const Turn3 ray = FromQuat(aim);
    const V3 p = Vec(aimAt) + ray.Do(Vec(0.0040f * s, -0.0159f, 0.0496f));
    at[0] = p.x; at[1] = p.y; at[2] = p.z;
    // Up by 45 degrees, and seven aside.
    const float a = 0.5f * 45.0f * kDegree, b = 0.5f * -7.0f * s * kDegree;
    const float up[4] = { sinf(a), 0, 0, cosf(a) }, side[4] = { 0, sinf(b), 0, cosf(b) };
    const auto by = [](const float p1[4], const float q[4], float o[4]) {
        const float x = p1[3] * q[0] + p1[0] * q[3] + p1[1] * q[2] - p1[2] * q[1], y = p1[3] * q[1] - p1[0] * q[2] + p1[1] * q[3] + p1[2] * q[0];
        const float z = p1[3] * q[2] + p1[0] * q[1] - p1[1] * q[0] + p1[2] * q[3], w = p1[3] * q[3] - p1[0] * q[0] - p1[1] * q[1] - p1[2] * q[2];
        o[0] = x; o[1] = y; o[2] = z; o[3] = w;
    };
    float t[4];
    by(aim, side, t);
    by(t, up, grip);
}

// What there is to know of one controller, once it has been seen for a moment. It does not
// change while it is used, so it is measured a few times and kept: a gun must not swim.
class Handle {
public:
    bool known = false;
    bool rebuilt = false;                // the runtime's grip is no hand's: see kNoHandle
    float apart = 0.0f;                  // the aim from the handle
    // How far the gun points below the aim, in degrees. The same from the first moment on.
    float Down() const { return known ? Below(rebuilt ? 45.0f : apart) : Below(45.0f); }

    void Forget() { *this = Handle(); }
    void See(const float grip[4], const float aim[4]) {
        if (known) return;
        const float a = AimFromHandle(grip, aim);
        if (!(a >= 0.0f && a <= 180.0f)) return;
        if (count > 0 && fabsf(a - sum / (float)count) > 3.0f) { count = 0; sum = 0.0f; }       // another one, or not steady yet
        sum += a;
        if (++count < 20) return;
        apart = sum / (float)count;
        rebuilt = apart < kNoHandle;
        known = true;
    }

    // Whatever a runtime says, a gun is never turned further than a wrist can make up for.
    static float Below(float apart) { return MirvVrFigure::Clamp(kGunFromHandle - apart, -20.0f, 50.0f); }

private:
    int count = 0;
    float sum = 0.0f;
};

} // namespace AfxVrPose
