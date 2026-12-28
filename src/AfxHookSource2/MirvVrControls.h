#pragma once

// Which controllers there are, and what each one's buttons do.
//
// Everything is made for a stick, two buttons, a trigger and a grip on each hand, and for a
// trackpad on the Index. Controllers without some of these get the missing ones made out of
// what they have: see Made below. SteamVR fits controllers that are not listed to the ones
// that are.
//
// No game, no headset, no OpenXR: names and numbers only. Tested in tests/test-controls.cpp.

#include <math.h>
#include "MirvVrPlay.h"

namespace AfxVrControls {

// What the hands do, by the finger that does it. The order is that of the actions.
enum Input {
    kStick, kStickClick, kLower, kUpper,        // A and B; X and Y on the left of a Quest
    kTrigger, kSqueeze, kPad, kPadPress, kMenu,
    kInputCount
};

// One kind of controller. A path is what stands behind /user/hand/<hand>/input/, and
// nullptr is a control that it has not got.
struct Kind {
    const char * profile;        // behind /interaction_profiles/
    const char * extension;      // the runtime has to have it, or nullptr
    const char * left[kInputCount], * right[kInputCount];
};

#define AFXVR_TOUCH_LIKE(squeeze, rightMenu) \
    { "thumbstick", "thumbstick/click", "x/click", "y/click", "trigger/value", squeeze, nullptr, nullptr, "menu/click" }, \
    { "thumbstick", "thumbstick/click", "a/click", "b/click", "trigger/value", squeeze, nullptr, nullptr, rightMenu }
#define AFXVR_WINDOWS_MR \
    { "thumbstick", "thumbstick/click", nullptr, nullptr, "trigger/value", "squeeze/click", "trackpad", "trackpad/click", "menu/click" }, \
    { "thumbstick", "thumbstick/click", nullptr, nullptr, "trigger/value", "squeeze/click", "trackpad", "trackpad/click", "menu/click" }

const Kind kKinds[] = {
    // How hard an Index is squeezed and not how closed the hand is: it is held by its grip.
    { "valve/index_controller", nullptr,
        { "thumbstick", "thumbstick/click", "a/click", "b/click", "trigger/value", "squeeze/force", "trackpad", "trackpad/force", nullptr },
        { "thumbstick", "thumbstick/click", "a/click", "b/click", "trigger/value", "squeeze/force", "trackpad", "trackpad/force", nullptr } },
    // Quest 2, 3, 3S and Pro, Rift. A runtime gives the newer ones this one when it is all there is.
    { "oculus/touch_controller", nullptr, AFXVR_TOUCH_LIKE("squeeze/value", nullptr) },
    { "htc/vive_controller", nullptr,
        { nullptr, nullptr, nullptr, nullptr, "trigger/value", "squeeze/click", "trackpad", "trackpad/click", "menu/click" },
        { nullptr, nullptr, nullptr, nullptr, "trigger/value", "squeeze/click", "trackpad", "trackpad/click", "menu/click" } },
    { "microsoft/motion_controller", nullptr, AFXVR_WINDOWS_MR },
    { "samsung/odyssey_controller", "XR_EXT_samsung_odyssey_controller", AFXVR_WINDOWS_MR },
    { "hp/mixed_reality_controller", "XR_EXT_hp_mixed_reality_controller", AFXVR_TOUCH_LIKE("squeeze/value", "menu/click") },
    { "htc/vive_cosmos_controller", "XR_HTC_vive_cosmos_controller_interaction", AFXVR_TOUCH_LIKE("squeeze/click", nullptr) },
    { "htc/vive_focus3_controller", "XR_HTC_vive_focus3_controller_interaction", AFXVR_TOUCH_LIKE("squeeze/click", nullptr) },
    { "bytedance/pico_neo3_controller", "XR_BD_controller_interaction", AFXVR_TOUCH_LIKE("squeeze/value", nullptr) },
    { "bytedance/pico4_controller", "XR_BD_controller_interaction", AFXVR_TOUCH_LIKE("squeeze/value", nullptr) },
};
const int kKindCount = (int)(sizeof(kKinds) / sizeof(kKinds[0]));
#undef AFXVR_TOUCH_LIKE
#undef AFXVR_WINDOWS_MR

// ---------------------------------------------------------------------------------
// The controls a controller has not got
// ---------------------------------------------------------------------------------

// What one hand's controller says of itself. A control counts as there when the runtime
// says that something is behind it.
struct Raw {
    bool stick = false, buttons = false, pad = false;
    float padX = 0.0f, padY = 0.0f;
    bool padDown = false;                       // pressed, and not only touched
    bool menu = false;                          // the menu button of this hand
};

// And what that comes to.
//
//   Vive wands, left    thumb on the pad: walk. Pressed: middle, slow walk; left, scoreboard;
//                       right, buy menu. Menu button: VR menu
//   Vive wands, right   the pad pressed: left and right, turn; up, jump; down, the other fire;
//                       middle, magazine out. Menu button: look the weapon over
//   Windows MR, left    the pad pressed: up, scoreboard; down, buy menu
//   Windows MR, right   the pad pressed: up, jump; down, the other fire; else look it over
struct Made {
    bool hasStick = false, stickClick = false, lower = false, upper = false, look = false;
    float x = 0.0f, y = 0.0f;                   // the stick that is not there
};

class Thumb {
public:
    Made Step(int hand, const Raw & in) {
        Made out;
        if (!in.pad || !in.padDown) zone = -1;
        // Where the press began: a thumb that slides must not press two things.
        else if (zone < 0) zone = AfxVrPlay::PadZone(in.padX, in.padY);
        if (!in.pad || in.buttons) return out;   // an Index, or no pad at all: nothing is missing

        if (in.stick) {
            out.lower = 1 == zone;
            out.upper = 3 == zone;
            out.look = 1 == hand && (0 == zone || 2 == zone || 4 == zone || in.menu);
            return out;
        }
        out.hasStick = true;
        out.stickClick = 0 == zone;
        if (0 == hand) {
            out.x = in.padX; out.y = in.padY;
            out.lower = 4 == zone;
            out.upper = 2 == zone;
        } else {
            out.x = 2 == zone ? 1.0f : 4 == zone ? -1.0f : 0.0f;
            out.y = zone < 0 && fabsf(in.padY) > fabsf(in.padX) ? in.padY : 0.0f;   // for lists, and the belt that is off
            out.lower = 1 == zone;
            out.upper = 3 == zone;
            out.look = in.menu;
        }
        return out;
    }
    void Forget() { zone = -1; }
private:
    int zone = -1;
};

// An Index says how hard it is squeezed, and little means a lot. The others say how far the
// grip button is in, and a finger rests on it.
inline float SqueezePress(bool index)   { return index ? 0.35f : 0.55f; }
inline float SqueezeRelease(bool index) { return index ? 0.15f : 0.35f; }

} // namespace AfxVrControls
