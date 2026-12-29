// Tests for MirvVrControls.h: every path is one that OpenXR lists for that controller, and the
// buttons that a controller has not got come out of its trackpad.
#include <string.h>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrControls.h"

using namespace AfxVrControls;

// What each controller has, out of the OpenXR registry, xr.xml of release 1.1.63.
static const struct { const char * profile, * left, * right; } kRegistry[] = {
    { "valve/index_controller",
      " a/click aim/pose b/click grip/pose squeeze/force squeeze/value thumbstick thumbstick/click trackpad trackpad/force trigger/click trigger/value ",
      " a/click aim/pose b/click grip/pose squeeze/force squeeze/value thumbstick thumbstick/click trackpad trackpad/force trigger/click trigger/value " },
    { "oculus/touch_controller",
      " aim/pose grip/pose menu/click squeeze/value thumbstick thumbstick/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose squeeze/value thumbstick thumbstick/click trigger/value " },
    { "htc/vive_controller",
      " aim/pose grip/pose menu/click squeeze/click trackpad trackpad/click trigger/click trigger/value ",
      " aim/pose grip/pose menu/click squeeze/click trackpad trackpad/click trigger/click trigger/value " },
    { "microsoft/motion_controller",
      " aim/pose grip/pose menu/click squeeze/click thumbstick thumbstick/click trackpad trackpad/click trigger/value ",
      " aim/pose grip/pose menu/click squeeze/click thumbstick thumbstick/click trackpad trackpad/click trigger/value " },
    { "samsung/odyssey_controller",
      " aim/pose grip/pose menu/click squeeze/click thumbstick thumbstick/click trackpad trackpad/click trigger/value ",
      " aim/pose grip/pose menu/click squeeze/click thumbstick thumbstick/click trackpad trackpad/click trigger/value " },
    { "hp/mixed_reality_controller",
      " aim/pose grip/pose menu/click squeeze/value thumbstick thumbstick/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose menu/click squeeze/value thumbstick thumbstick/click trigger/value " },
    { "htc/vive_cosmos_controller",
      " aim/pose grip/pose menu/click shoulder/click squeeze/click thumbstick thumbstick/click trigger/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose shoulder/click squeeze/click thumbstick thumbstick/click trigger/click trigger/value " },
    { "htc/vive_focus3_controller",
      " aim/pose grip/pose menu/click squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value " },
    { "bytedance/pico_neo3_controller",
      " aim/pose grip/pose menu/click squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose menu/click squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value " },
    { "bytedance/pico4_controller",
      " aim/pose grip/pose menu/click squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value x/click y/click ",
      " a/click aim/pose b/click grip/pose squeeze/click squeeze/value thumbstick thumbstick/click trigger/click trigger/value " },
};

static bool Has(const char * list, const char * path) { return strstr(list, (std::string(" ") + path + " ").c_str()); }

static void TestPaths() {
    check::Case("every path is in the registry");
    CHECK(sizeof(kRegistry) / sizeof(kRegistry[0]) == (size_t)kKindCount);
    for (int k = 0; k < kKindCount; k++) {
        CHECK_STR(kKinds[k].profile, kRegistry[k].profile);
        for (int i = 0; i < kInputCount; i++) {
            const char * l = kKinds[k].left[i], * r = kKinds[k].right[i];
            if (l && !Has(kRegistry[k].left, l)) { check::Fail(__FILE__, __LINE__, (std::string(kKinds[k].profile) + " left " + l).c_str()); }
            if (r && !Has(kRegistry[k].right, r)) { check::Fail(__FILE__, __LINE__, (std::string(kKinds[k].profile) + " right " + r).c_str()); }
            check::Checks() += 2;
        }
        CHECK(Has(kRegistry[k].left, "aim/pose") && Has(kRegistry[k].right, "grip/pose"));
    }

    check::Case("what is felt of the fingers is on that controller, and the buttons are the ones that are pressed");
    for (const Feel & f : kFeels) {
        int which = -1;
        for (int k = 0; k < kKindCount; k++) if (0 == strcmp(kKinds[k].profile, f.profile)) which = k;
        CHECK(which >= 0 && FeelOf(f.profile) == &f);
        CHECK_STR("trigger/touch", f.trigger);
        if (f.grasp) CHECK(Has(kRegistry[which].left, f.grasp) && Has(kRegistry[which].right, f.grasp));
        for (int hand = 0; hand < 2; hand++) for (const char * t : f.thumb[hand]) {
            if (!t) continue;
            const std::string path = t, control = path.substr(0, path.find('/'));
            CHECK(path == control + "/touch");
            // A thumbrest is felt and does nothing else.
            const char * list = hand ? kRegistry[which].right : kRegistry[which].left;
            CHECK("thumbrest" == control || Has(list, control.c_str()) || Has(list, (control + "/click").c_str()));
        }
    }
    CHECK(!FeelOf("htc/vive_controller"));

    check::Case("every controller can walk, turn, shoot, grip, press every button and open the menu");
    for (int k = 0; k < kKindCount; k++) for (int hand = 0; hand < 2; hand++) {
        const char * const * c = hand ? kKinds[k].right : kKinds[k].left;
        CHECK(c[kTrigger] && c[kSqueeze]);
        CHECK(c[kStick] || c[kPad]);
        CHECK(c[kStickClick] || c[kPadPress]);
        CHECK((c[kLower] && c[kUpper]) || (c[kPad] && c[kPadPress]));
        CHECK(!c[kPad] == !c[kPadPress]);
        // The menu: a button, the pad of an Index, or the left stick held where there is no pad.
        if (!hand) CHECK(c[kMenu] || c[kPad] || c[kStickClick]);
        // A pad that stands in for buttons is no menu button.
        if (!hand && c[kPad] && !c[kLower]) CHECK(c[kMenu]);
    }
}

static Raw Pad(float x, float y, bool down, bool stick, bool buttons) {
    Raw r; r.pad = true; r.padX = x; r.padY = y; r.padDown = down; r.stick = stick; r.buttons = buttons;
    return r;
}
static bool Nothing(const Made & m) { return !m.hasStick && !m.stickClick && !m.lower && !m.upper && !m.look && 0 == m.x && 0 == m.y; }
static Made Press(int hand, float x, float y, bool stick) { Thumb t; return t.Step(hand, Pad(x, y, true, stick, false)); }

static void TestMade() {
    check::Case("an Index and a Quest get nothing made");
    for (int hand = 0; hand < 2; hand++) for (int i = 0; i < 9; i++) {
        Thumb t;
        CHECK(Nothing(t.Step(hand, Pad((float)(i % 3 - 1), (float)(i / 3 - 1), true, true, true))));
        Raw touch; touch.stick = touch.buttons = touch.menu = true;
        CHECK(Nothing(t.Step(hand, touch)));
        CHECK(Nothing(t.Step(hand, Raw())));
    }

    check::Case("Vive wands, left");
    {
        Thumb t;
        Made m = t.Step(0, Pad(0.3f, 0.9f, false, false, false));
        CHECK(m.hasStick && m.x == 0.3f && m.y == 0.9f && !m.lower && !m.upper && !m.stickClick);
        m = Press(0, 0.1f, 0.1f, false);  CHECK(m.stickClick && !m.lower && !m.upper);
        m = Press(0, -0.9f, 0.1f, false); CHECK(m.lower && !m.upper && !m.stickClick);
        m = Press(0, 0.9f, 0.1f, false);  CHECK(m.upper && !m.lower);
        m = Press(0, 0.1f, 0.9f, false);  CHECK(!m.lower && !m.upper && !m.stickClick);
        // It walks on while a button is pressed, and the button stays the one it began as.
        t.Forget();
        t.Step(0, Pad(-0.9f, 0.0f, true, false, false));
        m = t.Step(0, Pad(0.0f, 0.9f, true, false, false));
        CHECK(m.lower && m.y == 0.9f);
        m = t.Step(0, Pad(0.0f, 0.9f, false, false, false));
        CHECK(!m.lower);
    }

    check::Case("Vive wands, right");
    {
        Made m = Press(1, 0.9f, 0.0f, false);  CHECK(m.hasStick && 1.0f == m.x && !m.lower && !m.upper);
        m = Press(1, -0.9f, 0.0f, false); CHECK(-1.0f == m.x);
        m = Press(1, 0.0f, 0.9f, false);  CHECK(m.lower && 0.0f == m.x && 0.0f == m.y);
        m = Press(1, 0.0f, -0.9f, false); CHECK(m.upper && 0.0f == m.y);
        m = Press(1, 0.0f, 0.0f, false);  CHECK(m.stickClick);
        Thumb t;
        m = t.Step(1, Pad(0.9f, 0.1f, false, false, false)); CHECK(0.0f == m.x);     // a thumb that rests does not turn
        m = t.Step(1, Pad(0.1f, 0.8f, false, false, false)); CHECK(0.8f == m.y);     // but it scrolls
        Raw menu = Pad(0, 0, false, false, false); menu.menu = true;
        CHECK(t.Step(1, menu).look && !t.Step(0, menu).look);
    }

    check::Case("Windows MR has its sticks, and buttons on the pads");
    {
        for (int hand = 0; hand < 2; hand++) {
            Made m = Press(hand, 0.0f, 0.9f, true);  CHECK(m.lower && !m.upper && !m.hasStick && !m.look && !m.stickClick);
            m = Press(hand, 0.0f, -0.9f, true); CHECK(m.upper && !m.lower && !m.look);
            m = Press(hand, 0.0f, 0.0f, true);  CHECK(!m.upper && !m.lower && !m.stickClick && m.look == (1 == hand));
            m = Press(hand, 0.9f, 0.0f, true);  CHECK(m.look == (1 == hand));
            Thumb t;
            m = t.Step(hand, Pad(0.0f, 0.9f, false, true, false)); CHECK(Nothing(m));
        }
    }

    check::Case("numbers that are none press nothing for good");
    {
        Thumb t;
        const float nan = NAN;
        t.Step(0, Pad(nan, nan, true, false, false));
        CHECK(!t.Step(0, Pad(0, 0, false, false, false)).lower);
    }

    check::Case("a grip is let go before it is taken again");
    for (int i = 0; i < 2; i++) CHECK(SqueezeRelease(0 != i) < SqueezePress(0 != i) && SqueezePress(0 != i) < 1.0f);
}

static void TestBindings() {
    check::Case("no button does two things at once");
    int n = 0;
    const Binding * all = Bindings(n);
    for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++)
        if (Clash(all[i], all[k])) check::Fail(__FILE__, __LINE__, (std::string(all[i].does) + " and " + all[k].does).c_str());
    // And the test itself would see one.
    const Binding crouch = { 0, kSqueeze, kPress, kPlaying, "Crouch" }, menu = { 0, kStickClick, kHold, kPlaying, "VR menu" };
    bool seen[2] = { false, false };
    for (int i = 0; i < n; i++) { seen[0] = seen[0] || Clash(crouch, all[i]); seen[1] = seen[1] || Clash(menu, all[i]); }
    CHECK(seen[0] && seen[1]);

    check::Case("a Quest can do all of it, and each has a name");
    for (int i = 0; i < n; i++) {
        const Kind & touch = kKinds[1];
        CHECK((all[i].hand ? touch.right : touch.left)[all[i].input] != nullptr);
        CHECK(all[i].does[0] && strlen(all[i].does) < 40);
        CHECK(0 != InputName(all[i].hand, all[i].input, false)[0]);
    }
}

static void RunTests() { TestPaths(); TestMade(); TestBindings(); }
CHECK_MAIN()
