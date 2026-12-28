// Tests for MirvVrStage.h: standing in front of the two sides to pick from, and at the eyes of
// one's own character when the teams come on.
#include <string.h>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrStage.h"

using namespace AfxVrStage;

static bool Near(float a, float b, float within = 0.02f) { return fabsf(a - b) < within; }
static Mark M(Kind kind, float x, float y, float yaw, int ordinal = 1, bool mine = false) { Mark m; m.kind = kind; m.at[0] = x; m.at[1] = y; m.at[2] = 100; m.yaw = yaw; m.ordinal = ordinal; m.mine = mine; return m; }
static Character C(float x, float y, float yaw, int team) { Character c; c.at[0] = x; c.at[1] = y; c.at[2] = 100; c.yaw = yaw; c.team = team; return c; }
static Character E(Character c, float x, float y, float z) { c.eyesKnown = true; c.eyes[0] = x; c.eyes[1] = y; c.eyes[2] = z; return c; }
static Camera Cam(float x, float y, float z, float yaw) { Camera c; c.known = true; c.at[0] = x; c.at[1] = y; c.at[2] = z; c.yaw = yaw; return c; }

// --- a class as Microsoft's compiler lays it out ---
static unsigned char g_Image[512];
static bool ReadImage(const void * from, void * to, size_t size) {
    const unsigned char * p = (const unsigned char *)from;
    if (p < g_Image || p + size > g_Image + sizeof(g_Image)) return false;
    memcpy(to, p, size);
    return true;
}

static void TestNames() {
    check::Case("which of the game's classes matter");
    CHECK(kSelectT == KindOf(".?AVC_CSGO_TeamSelectTerroristPosition@@") && kSelectCt == KindOf(".?AVC_CSGO_TeamSelectCounterTerroristPosition@@"));
    CHECK(kIntroT == KindOf("CCSGO_TeamIntroTerroristPosition") && kIntroCt == KindOf("CCSGO_TeamIntroCounterTerroristPosition"));
    CHECK(kIntroT == KindOf("C_CSGO_WingmanIntroTerroristPosition") && kIntroCt == KindOf("C_CSGO_RushIntroCounterTerroristPosition"));
    CHECK(kCharacter == KindOf(".?AVC_CSGO_TeamPreviewModel@@") && kRules == KindOf(".?AVC_CSGameRulesProxy@@"));
    for (const char * no : { ".?AVC_CSGO_EndOfMatchCharacterPosition@@", ".?AVC_CSGO_PreviewPlayer@@", ".?AVC_CSPlayerPawn@@", "", "C_CSGO_TeamSelectCamera" }) CHECK(kOther == KindOf(no));
    CHECK(kOther == KindOf(nullptr));

    check::Case("the name beside a class's functions, and nothing where there is none");
    const uint32_t locator[6] = { 1, 0, 0, 200, 0, 64 };
    const unsigned char * at = g_Image + 64;
    memcpy(g_Image + 16, &at, sizeof(at));
    memcpy(g_Image + 64, locator, sizeof(locator));
    memcpy(g_Image + 200 + 2 * sizeof(void *), ".?AVC_CSGO_TeamPreviewModel@@", sizeof(".?AVC_CSGO_TeamPreviewModel@@"));
    char name[96];
    const void * functions = g_Image + 16 + sizeof(void *);
    CHECK(ClassName(ReadImage, functions, name) && 0 == strcmp(name, ".?AVC_CSGO_TeamPreviewModel@@"));
    CHECK(!ClassName(ReadImage, nullptr, name) && !ClassName(ReadImage, g_Image + sizeof(g_Image) + 64, name));
    g_Image[64] = 0; CHECK(!ClassName(ReadImage, functions, name) && !name[0]); g_Image[64] = 1;
    g_Image[200 + 2 * sizeof(void *)] = 7; CHECK(!ClassName(ReadImage, functions, name) && !name[0]);
    memset(g_Image + 200, 'x', sizeof(g_Image) - 200); CHECK(!ClassName(ReadImage, functions, name));
#ifdef _MSC_VER
    struct C_CSGO_TeamPreviewModel { virtual ~C_CSGO_TeamPreviewModel() {} } real;
    CHECK(ClassName([](const void * f, void * t, size_t n) { memcpy(t, f, n); return true; }, *(void **)&real, name) && kCharacter == KindOf(name));
#endif
}

static void TestPair() {
    check::Case("in front of the two, on the camera's side, looking at them level");
    Seen s; Pair p;
    CHECK(!FindPair(s, Camera(), p));
    s.marks = { M(kSelectT, 0, 50, 0), M(kSelectCt, 0, -50, 0) };
    CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));                      // nobody there: a map without the scene
    s.characters = { C(0, 50, 0, 2), C(0, -50, 0, 3) };
    CHECK(FindPair(s, Cam(300, 0, 170, 180), p));
    CHECK(Near(p.spot.at[0], 90) && Near(p.spot.at[1], 0) && Near(p.spot.at[2], 164) && Near(fabsf(p.spot.yaw), 180));
    CHECK(Near(p.feet[0][1], 50) && Near(p.feet[1][1], -50) && Near(p.feet[1][2], 100));
    CHECK(p.ctOnTheLeft);                                               // looking along -x, the left hand is at -y
    check::Case("the sign has them the way round they stand");
    CHECK(kCt == SignBox(0, true).is && kT == SignBox(1, true).is && kT == SignBox(0, false).is && kAuto == SignBox(2, true).is);
    CHECK(kCt == HitSign(0.2f, 0.4f, true) && kT == HitSign(0.2f, 0.4f, false) && kWatch == HitSign(0.8f, 0.75f, true) && kNone == HitSign(0.2f, 0.05f, true) && kNone == HitSign(-1, 0.4f, true) && kNone == HitSign(sqrtf(-1.0f), 0.4f, true));

    check::Case("from the other side they are the other way round");
    CHECK(FindPair(s, Cam(-300, 0, 170, 0), p) && Near(p.spot.at[0], -90) && Near(p.spot.yaw, 0) && !p.ctOnTheLeft);

    check::Case("never behind CS2's camera, further off when they are wide apart");
    CHECK(FindPair(s, Cam(70, 0, 170, 180), p) && Near(p.spot.at[0], 70));
    s.characters = { C(0, 100, 0, 2), C(0, -100, 0, 3) }; s.marks = { M(kSelectT, 0, 100, 0), M(kSelectCt, 0, -100, 0) };
    CHECK(FindPair(s, Cam(300, 0, 170, 180), p) && Near(p.spot.at[0], 160));

    check::Case("without a camera, on the side they look to; with neither, not at all");
    CHECK(FindPair(s, Camera(), p) && Near(p.spot.at[0], 160));
    CHECK(FindPair(s, Cam(5000, 0, 170, 180), p) && Near(p.spot.at[0], 160));       // that camera is somewhere else
    s.characters[1].yaw = 180; CHECK(!FindPair(s, Camera(), p));

    check::Case("both marks on one spot: the animation says where they stand, or it is given up");
    s.marks = { M(kSelectT, 0, 0, 0), M(kSelectCt, 0, 0, 0) };
    s.characters = { C(0, 0, 0, 3), C(0, 0, 0, 2) };
    CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));
    s.characters = { E(C(0, 0, 0, 3), 0, -40, 160), E(C(0, 0, 0, 2), 5, 40, 165) };
    CHECK(FindPair(s, Cam(300, 0, 170, 180), p) && Near(p.feet[0][1], 40) && Near(p.feet[1][1], -40) && Near(p.feet[0][2], 100));

    check::Case("who is who when the models do not tell: by the mark they stand on");
    s.marks = { M(kSelectT, 0, 50, 0), M(kSelectCt, 0, -50, 0) };
    s.characters = { C(0, -50, 0, 0), C(0, 50, 0, 0) };
    CHECK(FindPair(s, Cam(300, 0, 170, 180), p) && Near(p.feet[0][1], 50) && Near(p.feet[1][1], -50));
    s.characters = { C(0, -20, 0, 0), C(0, 50, 0, 0) }; CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));
    s.characters = { C(0, 50, 0, 2), C(0, -50, 0, 2) }; CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));

    check::Case("numbers that are none");
    s.characters = { C(0, 50, 0, 2), C(sqrtf(-1.0f), -50, 0, 3) }; CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));
    s.characters = { C(0, 50, 0, 2), E(C(0, -50, 0, 3), 1e30f, 0, 0) }; CHECK(!FindPair(s, Cam(300, 0, 170, 180), p));
    float at[3] = { 0, 0, 100 }, eyes[3] = { 3, 2, 163 };
    CHECK(SaneEyes(at, eyes)); eyes[2] = 100; CHECK(!SaneEyes(at, eyes)); eyes[2] = sqrtf(-1.0f); CHECK(!SaneEyes(at, eyes)); eyes[2] = 163; eyes[0] = 900; CHECK(!SaneEyes(at, eyes));
}

static void TestPointing() {
    check::Case("a hand pointing at one of them");
    const float feet[2][3] = { { -0.9f, -1.7f, -2.3f }, { 0.9f, -1.7f, -2.3f } };
    const auto at = [&](float x, float y, float z) { const float from[3] = { 0.2f, -0.4f, -0.3f }; float w[3] = { x - from[0], y - from[1], z - from[2] }; const float l = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); for (float & k : w) k /= l; float d = 0; return PointedAt(from, w, feet, d); };
    CHECK(2 == at(-0.9f, -0.7f, -2.3f) && 3 == at(0.9f, -0.7f, -2.3f) && 3 == at(1.2f, -1.6f, -2.3f) && 2 == at(-0.9f, 0.1f, -2.3f));
    CHECK(0 == at(0, -0.7f, -2.3f) && 0 == at(-0.9f, 1.5f, -2.3f) && 0 == at(-0.9f, -0.7f, 2.3f) && 0 == at(2.5f, -0.7f, -2.3f));
    const float from[3] = {}, down[3] = { 0, -1, 0 }; float d = 0; CHECK(0 == PointedAt(from, down, feet, d));
}

static void TestMine() {
    check::Case("the player's own character, by the mark with their number on it");
    Seen s; Spot e;
    for (int i = 0; i < 5; i++) { s.marks.push_back(M(kIntroCt, 0, 40.0f * i, 0, i + 1, 3 == i)); s.characters.push_back(C(0, 40.0f * i, 0, 3)); }
    s.marks.push_back(M(kIntroT, 900, 0, 0, 2, true));                 // the other side's marks do not count
    CHECK(kByMark == FindMine(s, Cam(200, 80, 160, 180), 3, e));
    CHECK(Near(e.at[0], 9) && Near(e.at[1], 120) && Near(e.at[2], 164) && Near(e.yaw, 0));
    CHECK(kNotFound == FindMine(s, Cam(200, 80, 160, 180), 2, e) && kNotFound == FindMine(s, Camera(), 0, e) && kNotFound == FindMine(s, Camera(), 1, e));

    check::Case("with the eyes the animation has");
    s.characters[3] = E(s.characters[3], 12, 125, 158);
    CHECK(kByMark == FindMine(s, Camera(), 3, e) && Near(e.at[0], 17) && Near(e.at[1], 125) && Near(e.at[2], 158));

    check::Case("looking to the camera when the character's own number is no direction");
    s.characters[3].yaw = 180;
    CHECK(kByMark == FindMine(s, Cam(212, 125, 160, 180), 3, e) && Near(e.yaw, 0));
    s.characters[3].yaw = 40;
    CHECK(kByMark == FindMine(s, Cam(212, 125, 160, 180), 3, e) && Near(e.yaw, 40));

    check::Case("the place with somebody in it, of a map's two");
    s.marks.insert(s.marks.begin(), M(kIntroCt, -2000, 0, 0, 4, true));
    CHECK(kByMark == FindMine(s, Camera(), 3, e) && Near(e.at[2], 158));

    check::Case("everybody on one spot: by their order, and only with eyes to tell them apart");
    s.marks.clear(); s.characters.clear();
    for (int i = 0; i < 3; i++) { s.marks.push_back(M(kIntroCt, 0, 0, 0, 3 - i, 0 == i)); s.characters.push_back(E(C(0, 0, 0, 3), 0, 40.0f * i, 160)); }
    CHECK(kByOrder == FindMine(s, Camera(), 3, e) && Near(e.at[1], 80));
    for (Character & c : s.characters) c.eyesKnown = false;
    CHECK(kNotFound == FindMine(s, Camera(), 3, e));

    check::Case("nobody marked, nobody there");
    s.marks = { M(kIntroCt, 0, 0, 0, 1, false) }; s.characters = { C(0, 0, 0, 3) }; CHECK(kNotFound == FindMine(s, Camera(), 3, e));
    s.marks[0].mine = true; s.characters.clear(); CHECK(kNotFound == FindMine(s, Camera(), 3, e));
}

// Runs for a while and says what was done, with the last of it kept.
static int Run(Stage & g, Stage::Input & in, double seconds, Stage::Did & did) {
    int n = 0;
    for (double end = in.now + seconds; in.now < end; in.now += 1.0 / 90.0) { const Stage::Did d = g.Step(in); if (Stage::kNothing != d) { n++; did = d; } }
    return n;
}

static void TestStage() {
    check::Case("picking: a blink, there, a side taken, a blink, and back in the game");
    Stage g; Stage::Input in; Stage::Did did = Stage::kNothing;
    in.now = 100; in.wanted = true;
    CHECK(0 == Run(g, in, 1, did) && !g.On() && 0.0f == g.dark);
    in.window = true; in.pair = true; in.two.spot.at[0] = 90; in.two.ctOnTheLeft = true;
    CHECK(0 == Run(g, in, 0.05, did) && g.dark > 0.2f);
    CHECK(1 == Run(g, in, 0.3, did) && Stage::kStandThere == did && Stage::kPicking == g.state && Near(g.spot.at[0], 90) && g.two.ctOnTheLeft);
    CHECK(0 == Run(g, in, 1, did) && 0.0f == g.dark);
    check::Case("a list that is empty for a moment does not move anybody");
    in.pair = false; CHECK(0 == Run(g, in, 0.2, did) && 0.0f == g.dark && g.On()); in.pair = true; CHECK(0 == Run(g, in, 1, did));
    check::Case("a few inches do not either, another place does");
    in.two.spot.at[0] = 110; CHECK(0 == Run(g, in, 1, did) && Near(g.spot.at[0], 90));
    in.two.spot.at[0] = 900; CHECK(1 == Run(g, in, 1, did) && Stage::kStandThere == did && Near(g.spot.at[0], 900));
    in.window = in.pair = false; CHECK(1 == Run(g, in, 1, did) && Stage::kLetGo == did && !g.On() && 0.0f == g.dark);

    check::Case("the window of the shop is no scene, and neither is anything with the setting off");
    in.window = true; CHECK(0 == Run(g, in, 1, did) && 0.0f == g.dark);
    in.pair = true; in.wanted = false; CHECK(0 == Run(g, in, 1, did) && 0.0f == g.dark);

    check::Case("the teams come on: at one's own eyes, and it does not move");
    in = Stage::Input(); in.now = 200; in.wanted = true; in.teams = true; in.mine = kByMark; in.eyes.at[1] = 7; in.eyes.yaw = 30; in.camera = Cam(300, 0, 160, 180);
    CHECK(1 == Run(g, in, 1, did) && Stage::kComingOn == g.state && Near(g.spot.at[1], 7) && Near(g.spot.yaw, 30));
    in.eyes.at[1] = 60; in.camera.at[0] = 900; CHECK(0 == Run(g, in, 5, did) && Near(g.spot.at[1], 7) && 0.0f == g.dark);
    in.mine = kNotFound; CHECK(0 == Run(g, in, 2, did));                // found is found
    in.teams = false; CHECK(1 == Run(g, in, 1, did) && Stage::kLetGo == did);

    check::Case("nobody who is surely the player: CS2's view, standing still, and a cut is a blink");
    in.teams = true; CHECK(1 == Run(g, in, 2, did) && kNotFound == g.mine && Near(g.spot.at[0], 900) && Near(g.spot.yaw, 180));
    in.camera.at[0] = 1000; CHECK(0 == Run(g, in, 2, did) && Near(g.spot.at[0], 900));
    in.camera.at[0] = 1300; CHECK(1 == Run(g, in, 2, did) && Near(g.spot.at[0], 1300));
    in.mine = kByMark; CHECK(1 == Run(g, in, 2, did) && kByMark == g.mine && Near(g.spot.at[1], 60));
    g.Stop(); CHECK(!g.On() && 0.0f == g.dark);

    check::Case("nowhere to go: nobody is left in the dark");
    in.mine = kNotFound; in.camera = Camera(); CHECK(0 == Run(g, in, 3, did) && 0.0f == g.dark && !g.On());
}

static void RunTests() { TestNames(); TestPair(); TestPointing(); TestMine(); TestStage(); }
CHECK_MAIN()
