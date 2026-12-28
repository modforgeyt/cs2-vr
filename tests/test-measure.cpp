// Tests for MirvVrMeasure.h: the body calibration.
#include <stdlib.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrMeasure.h"

using namespace AfxVrMeasure;

// Somebody `height` metres tall with both arms out, turned by `yaw`.
static Input Stand(float height, float yaw = 0.0f, float forward = 0.0f, float under = 0.24f) {
    Input in;
    const float eyes = kEyesOfHeight * height, half = 0.5f * (height - kBeyondHands), c = cosf(yaw), s = sinf(yaw);
    in.valid = in.floorKnown = true;
    in.head[0] = 0.3f; in.head[1] = eyes; in.head[2] = -0.7f;
    for (int h = 0; h < 2; h++) {
        const float x = h ? half : -half, z = -forward;
        in.hand[h][0] = in.head[0] + c * x + s * z; in.hand[h][1] = eyes - under * height / 1.75f; in.hand[h][2] = in.head[2] - s * x + c * z;
    }
    return in;
}
static bool Hold(Measure & m, Input in, double & t, double seconds, bool pull = true) {
    in.trigger[0] = in.trigger[1] = pull;
    bool done = false;
    for (const double end = t + seconds; t < end; t += 1.0 / 90) { in.now = t; for (int h = 0; h < 2; h++) for (int k = 0; k < 3; k++) in.hand[h][k] += 0.003f * (float)(rand() % 100 - 50) / 50.0f; done |= m.Step(in); }
    return done;
}

static void RunTests() {
    check::Case("the right size for everybody from a child to a giant, whichever way they face");
    for (float height = 1.25f; height < 2.06f; height += 0.05f) for (int turned = 0; turned < 4; turned++) {
        Measure m; m.Start();
        double t = 5.0;
        CHECK(Hold(m, Stand(height, 1.3f * (float)turned), t, 1.2));
        CHECK(kDone == m.say);
        CHECK(abs(m.eyes - (int)(100 * kEyesOfHeight * height + 0.5f)) <= 2);
        CHECK(abs(m.reach - (int)(100 * (height - kBeyondHands) + 0.5f)) <= 3);
        const int down = BeltDown(m.eyes, false);
        CHECK(down >= 40 && down <= 80 && BeltDown(m.eyes, true) <= down);
    }
    CHECK(62 == BeltDown(163, false) || 63 == BeltDown(163, false));

    check::Case("it says what is wrong, and nothing is measured until it is right");
    Measure m; m.Start();
    double t = 1.0;
    Input in;
    CHECK(!Hold(m, in, t, 1.0) && kHandsUnseen == m.say);
    in = Stand(1.75f); for (int k = 0; k < 2; k++) in.hand[k][0] = in.head[0] + (k ? 0.3f : -0.3f);
    CHECK(!Hold(m, in, t, 1.0) && kSpread == m.say);
    CHECK(!Hold(m, Stand(1.75f, 0, 0.55f), t, 1.0) && kSpread == m.say);          // held out ahead
    CHECK(!Hold(m, Stand(1.75f, 0, 0, 0.75f), t, 1.0) && kLevel == m.say);        // hanging down
    CHECK(!Hold(m, Stand(1.75f, 0, 0, -0.30f), t, 1.0) && kLevel == m.say);       // up in the air
    in = Stand(1.75f); in.hand[1][1] += 0.3f;
    CHECK(!Hold(m, in, t, 1.0) && kLevel == m.say);
    in = Stand(1.75f); in.lookDown = 40.0f;
    CHECK(!Hold(m, in, t, 1.0) && kLook == m.say);
    CHECK(!Hold(m, Stand(1.75f), t, 1.0, false) && kPull == m.say);
    CHECK(!Hold(m, Stand(1.75f), t, 0.4) && kStill == m.say && m.held > 0.3f && m.held < 1.0f);
    CHECK(!Hold(m, Stand(1.75f), t, 0.1, false) && 0.0f == m.held);               // let go too soon
    CHECK(Hold(m, Stand(1.75f), t, 1.0));
    CHECK(!Hold(m, Stand(1.95f), t, 1.0));                                         // done is done
    m.Stop();
    CHECK(!m.on);

    check::Case("a floor that cannot be true, or a chair, changes nothing");
    for (int how = 0; how < 3; how++) {
        Measure c; c.Start();
        t = 1.0;
        in = Stand(1.80f);
        if (0 == how) in.floor = -0.6f;
        if (1 == how) in.floorKnown = false;
        if (2 == how) { in.seated = true; in.floor = 0.1f; }
        CHECK(Hold(c, in, t, 1.2) && abs(c.eyes - 168) <= 2);
    }

    check::Case("in feet and inches");
    CHECK("6 ft 0 in" == FeetAndInches(182.9f) && "5 ft 9 in" == FeetAndInches(175.3f));
    CHECK("Not measured yet" == Outcome(0, 0));
    CHECK(std::string::npos != Outcome(164, 155).find("5 ft 9 in"));
    for (int s = kHandsUnseen; s <= kDone; s++) CHECK(Words(s, false)[0]);

}
CHECK_MAIN()
