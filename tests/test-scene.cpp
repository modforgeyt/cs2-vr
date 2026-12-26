// Tests for MirvVrScene.h: loading the room behind CS2's main menu, and giving it up.
#include <string.h>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrScene.h"

using namespace AfxVrScene;

static bool Near(float a, float b) { return fabsf(a - b) < 0.01f; }

static void TestNames() {
    check::Case("the room by the player's own choice, and nothing else as a command");
    CHECK("de_mirage_vanity" == MapFor("de_mirage") && "warehouse_vanity" == MapFor("warehouse"));
    const char * bad[] = { "", "de_dust2;quit", "de dust2", "../x", "DE_DUST2", "\"", "de_dust2\n", "a_name_that_is_far_too_long_to_be_the_name_of_any_map_at_all" };
    for (const char * b : bad) CHECK("de_dust2_vanity" == MapFor(b));
    CHECK(IsSceneMap("de_dust2_vanity") && !IsSceneMap("de_dust2") && !IsSceneMap("") && !IsSceneMap(nullptr) && !IsSceneMap("_vanity") && !IsSceneMap("de_dust2_vanity2"));
}

static void TestSpot() {
    check::Case("in the character's place, looking where the camera looks");
    Marks m; Spot s;
    CHECK(!SpotFrom(m, s));
    m.character = true; m.characterAt[0] = 10; m.characterAt[1] = 20; m.characterAt[2] = 30; m.characterYaw = 170;
    CHECK(SpotFrom(m, s) && Near(s.at[0], 10) && Near(s.at[2], 94) && Near(s.yaw, -10));
    m.camera = true; m.cameraYaw = 90; CHECK(SpotFrom(m, s) && Near(s.yaw, 90) && Near(s.at[1], 20));
    m.character = false; m.cameraAt[2] = 50; CHECK(SpotFrom(m, s) && Near(s.at[1], 100) && Near(s.at[0], 0) && Near(s.at[2], 50));
    m.cameraAt[0] = sqrtf(-1.0f); CHECK(!SpotFrom(m, s)); m.cameraAt[0] = 1e30f; CHECK(!SpotFrom(m, s));

    check::Case("the place the player moved to, there and back");
    Spot a, b; a.at[0] = -123.4f; a.at[1] = 5; a.at[2] = 70.5f; a.yaw = -45;
    const std::string t = SpotText("de_nuke_vanity", a);
    CHECK(SpotFromText(t, "de_nuke_vanity", b) && Near(b.at[0], -123.4f) && Near(b.at[2], 70.5f) && Near(b.yaw, -45));
    CHECK(!SpotFromText(t, "de_dust2_vanity", b) && !SpotFromText("", "de_nuke_vanity", b) && !SpotFromText("de_nuke_vanity 1 2 3", "de_nuke_vanity", b)
        && !SpotFromText("de_nuke_vanity 1 2 99999 0", "de_nuke_vanity", b) && !SpotFromText("de_nuke_vanity nan 2 3 0", "de_nuke_vanity", b));
}

struct Run {
    Scene scene; Input in; int asks[8]; int last = 0;
    Run() { memset(asks, 0, sizeof(asks)); in.wanted = in.atMenu = in.menuUp = true; }
    void For(double s) { for (double e = in.now + s; in.now < e; in.now += 0.02) { const int a = scene.Step(in); if (a) { asks[a]++; last = a; } } }
};

static void TestSteps() {
    check::Case("loaded, stood in, and left for a match");
    { Run r; r.For(4.5); CHECK(0 == r.asks[kAskLoad]); r.For(1); CHECK(1 == r.asks[kAskLoad]); r.in.wanted = false; r.in.atMenu = false;
      r.For(3); r.in.level = "de_dust2_vanity"; r.For(3); CHECK(!r.scene.Ready()); r.in.views = true; r.For(1); CHECK(!r.scene.Ready()); r.in.spot = true; r.For(1.5); CHECK(r.scene.Ready() && 1 == r.asks[kAskDress] && r.scene.spot);
      r.For(60); CHECK(0 == r.asks[kAskMenuUp]); r.in.menuUp = false; r.For(5); CHECK(2 == r.asks[kAskMenuUp]); r.in.menuUp = true; r.For(5); CHECK(2 == r.asks[kAskMenuUp]);
      r.in.level = "de_mirage"; r.For(1); CHECK(!r.scene.Ready() && 1 == r.asks[kAskUndress]); r.in.level = ""; r.in.atMenu = true; r.For(60); CHECK(1 == r.asks[kAskLoad]);
      r.in.wanted = true; r.For(6); CHECK(2 == r.asks[kAskLoad]); }

    check::Case("nothing in the map says where to stand: it is stood in all the same");
    { Run r; r.For(6); r.in.level = "de_dust2_vanity"; r.in.views = true; r.For(6); CHECK(!r.scene.Ready()); r.For(4); CHECK(r.scene.Ready() && !r.scene.spot); }

    check::Case("given up once, for good: it never loads, it never draws, it throws the player out");
    { Run r; r.For(49); CHECK(0 == r.asks[kAskGiveUp]); r.For(3); CHECK(1 == r.asks[kAskGiveUp] && r.scene.failed); r.For(200); CHECK(1 == r.asks[kAskLoad]); }
    { Run r; r.For(6); r.in.level = "de_dust2_vanity"; r.For(59); CHECK(!r.scene.failed); r.For(3); CHECK(r.scene.failed && 1 == r.asks[kAskGiveUp]); }
    { Run r; r.For(6); r.in.level = "de_dust2_vanity"; r.For(5); r.in.level = ""; r.For(1); CHECK(r.scene.failed && 1 == r.asks[kAskGiveUp]); }

    check::Case("never in the way of a map, a server or a demo");
    { Run r; r.in.level = "de_dust2"; r.For(60); CHECK(0 == r.asks[kAskLoad]); }
    { Run r; r.For(3); r.in.level = "de_dust2"; r.For(60); CHECK(0 == r.asks[kAskLoad]); }
    { Run r; r.For(6); r.in.level = "de_dust2"; r.For(60); CHECK(1 == r.asks[kAskLoad] && 0 == r.asks[kAskGiveUp] && !r.scene.Busy()); }
    // something pressed in CS2's menu: a match may be on its way, and has no name yet
    { Run r; r.For(3); r.in.used = true; r.For(0.02); r.in.used = false; r.For(44); CHECK(0 == r.asks[kAskLoad]); r.For(3); CHECK(1 == r.asks[kAskLoad]); }
    { Run r; r.in.wanted = false; r.For(60); CHECK(0 == r.asks[kAskLoad]); }
    { Run r; for (int i = 0; i < 20; i++) { r.in.atMenu = 0 != (i & 1); r.For(3); } CHECK(0 == r.asks[kAskLoad]); }
}

static void RunTests() { TestNames(); TestSpot(); TestSteps(); }
CHECK_MAIN()
