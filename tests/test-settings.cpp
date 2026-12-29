// Tests for MirvVrSettings.h: the settings file, the presets and the in-headset menu.
#include "check.h"
#include "../src/AfxHookSource2/MirvVrSettings.h"

using namespace AfxVrSettings;

static void TestFile() {
    check::Case("settings survive the file, and a damaged file cannot stop anything");

    Settings s;
    ApplyPreset(s, kPresetQuality);
    s.gunUp = -2.5f; s.server = "192.168.1.20:27015"; s.crosshair = false; s.refreshRate = 120;
    Settings r = Parse(Serialize(s));
    CHECK(r.preset == kPresetQuality && r.resolution == 120 && r.msaa == 4 && r.occlusion == 2);
    CHECK(r.gunUp < -2.4f && r.gunUp > -2.6f);
    CHECK(!r.crosshair && 120 == r.refreshRate);
    CHECK_STR(r.server.c_str(), "192.168.1.20:27015");

    Settings bad = Parse("resolution=999999\nmsaa=7\nshadows=-4\nrefreshRate=5000\ngunUp=nan\nhudSpread=inf\nsnapTurn=-1\nnonsense\n=\nresolution\n");
    CHECK(150 == bad.resolution && 4 == bad.msaa && 0 == bad.shadows && 240 == bad.refreshRate);
    CHECK(0.0f == bad.gunUp && 1.0f == bad.hudSpread && 0 == bad.snapTurn);

    s = Settings();
    s.mirror = s.vrGun = s.bots = s.vrHud = false; s.hudSize = 85; s.autoReload = s.seated = true; s.eyes = 168; s.reach = 151; s.gunForward = 1.5f; s.aimTilt = -3.0f;
    r = Parse(Serialize(s));
    CHECK(!r.mirror && !r.vrGun && !r.bots && !r.vrHud && 85 == r.hudSize && r.autoReload && r.seated && 168 == r.eyes && 151 == r.reach && 1.5f == r.gunForward && -3.0f == r.aimTilt);
    CHECK(90 == Parse("eyes=3\n").eyes && 0 == Parse("eyes=0\n").eyes && 215 == Parse("eyes=9999\n").eyes);
    // What made up for the old, wrong place of the hands is not carried over.
    CHECK(0.0f == Parse("gunForward=4\naimTilt=20\n").gunForward && 0.0f == Parse("aimTilt=20\n").aimTilt);

    Settings none = Parse("");
    CHECK(100 == none.resolution && 30 == none.snapTurn && none.vibration);
}

static void TestSizes() {
    check::Case("the eye size is never nonsense");
    for (int p = -100; p < 1000; p += 7) {
        int w = 0, h = 0;
        EyeSize(p, w, h);
        CHECK(w >= 1000 && w <= 3100 && h >= 1100 && h <= 3400 && 0 == w % 8 && 0 == h % 8);
    }
    int w = 0, h = 0;
    EyeSize(100, w, h);
    CHECK(2016 == w && 2240 == h);
}

static void TestVideoFile() {
    check::Case("only keys CS2 already has are changed in its video file");
    std::string t = "\"video.cfg\"\n{\n\t\"Version\"\t\t\"16\"\n\t\"setting.defaultres\"\t\t\"2560\"\n"
                    "\t\"setting.defaultresheight\"\t\t\"1440\"\n\t\"setting.fullscreen\"\t\t\"1\"\n"
                    "\t\"setting.msaa_samples\"\t\t\"8\"\n}\n";
    Settings s;
    ApplyToVideoFile(t, s);
    CHECK(std::string::npos != t.find("\"setting.defaultres\"\t\t\"2016\""));
    CHECK(std::string::npos != t.find("\"setting.defaultresheight\"\t\t\"2240\""));
    CHECK(std::string::npos != t.find("\"setting.fullscreen\"\t\t\"0\""));
    CHECK(std::string::npos != t.find("\"setting.msaa_samples\"\t\t\"4\""));
    CHECK(std::string::npos != t.find("\"Version\"\t\t\"16\""));
    CHECK(std::string::npos == t.find("shaderquality"));
    std::string cut = "\"setting.fullscreen\" \"1";
    CHECK(!SetVideoValue(cut, "setting.fullscreen", "0"));
}

static void TestRestart() {
    check::Case("what can change at once, and what waits for the next start");
    Settings started, now;
    CHECK(!NeedsRestart(started, now) && 1.0f == LiveViewportScale(started, now));
    now.resolution = 80;
    CHECK(!NeedsRestart(started, now));
    CHECK(LiveViewportScale(started, now) > 0.79f && LiveViewportScale(started, now) < 0.81f);
    now.resolution = 120;
    CHECK(NeedsRestart(started, now) && 1.0f == LiveViewportScale(started, now));
    now = started; now.msaa = 8;
    CHECK(NeedsRestart(started, now));
}

static void TestMenu() {
    check::Case("every row can be pressed, stays in range, and is where it is drawn");
    std::vector<int> rates = { 80, 90, 120, 144 };
    const std::vector<MenuRow> & rows = MenuRows();
    CHECK(kItemClose == (int)rows.size());      // every item but the button that closes it

    for (int page = 0; page < kPageCount; page++) {
        int index = 0;
        for (size_t i = 0; i < rows.size(); i++) {
            if (rows[i].page != page) continue;
            float v = (kMenuRowTop + index * RowHeight(page) + RowHeight(page) / 2) / (float)kMenuHeight;
            CHECK(kMenuRowTop + (index + 1) * RowHeight(page) <= kMenuRowsEnd);
            MenuHit plus = HitMenu(page, (kMenuWidth - kMenuMargin - 10) / (float)kMenuWidth, v);
            CHECK(plus.item == rows[i].item && plus.direction == (rows[i].adjustable ? 1 : 0));
            if (IsSwitch(rows[i].item)) {
                CHECK(rows[i].adjustable && rows[i].item == HitMenu(page, 0.1f, v).item && 1 == HitMenu(page, 0.1f, v).direction);
                Settings one, two; Adjust(two, rows[i].item, 1, rates, 144);
                CHECK(IsOn(one, rows[i].item) != IsOn(two, rows[i].item));
            } else if (rows[i].adjustable) {
                MenuHit minus = HitMenu(page, (kMenuWidth - kMenuMargin - 4 * kMenuButton + 10) / (float)kMenuWidth, v);
                CHECK(minus.item == rows[i].item && -1 == minus.direction);
                // the label itself is not a button
                CHECK(-1 == HitMenu(page, 0.1f, v).item);
            }
            index++;
        }
    }
    for (int page = 0; page < kPageCount; page++) CHECK(page == HitMenu(0, (float)(TabAt(page).x + TabAt(page).w / 2) / kMenuWidth, 0.12f).tab);
    CHECK(TabAt(kPageCount - 1).x + TabAt(kPageCount - 1).w <= kMenuWidth - kMenuMargin);
    for (int item = 0; item < kItemCount; item++) {
        Settings s; const float from = Along(s, item);
        if (from < 0) continue;
        for (int i = 0; i < 40; i++) Adjust(s, item, 1, rates, 144);
        CHECK(Along(s, item) > 0.999f && Along(s, item) < 1.001f && from > 0.0f && from < 1.0f);
        for (int i = 0; i < 40; i++) Adjust(s, item, -1, rates, 144);
        CHECK(Along(s, item) > -0.001f && Along(s, item) < 0.001f);
    }
    CHECK(kItemClose == HitMenu(0, 0.93f, 0.04f).item && -1 == HitMenu(0, 0.5f, 0.04f).item);
    CHECK(-1 == HitMenu(0, 2.0f, 0.5f).item && -1 == HitMenu(0, 0.99f, 0.999f).item);

    Settings s;
    for (int item = 0; item < kItemCount; item++) {
        for (int i = 0; i < 60; i++) Adjust(s, item, i < 30 ? 1 : -1, rates, 144);
        Settings same = s;
        Clamp(same);
        CHECK(Serialize(same) == Serialize(s));
    }

    Settings p;
    Adjust(p, kItemShadows, 1, rates, 144);
    CHECK(kPresetCustom == p.preset && 2 == p.shadows);
    Adjust(p, kItemPreset, -1, rates, 144);
    CHECK(kPresetQuality == p.preset);
    Adjust(p, kItemRefresh, -1, rates, 144);
    CHECK(120 == p.refreshRate && kPresetQuality == p.preset);
    Adjust(p, kItemRefresh, 1, std::vector<int>(), 0);
    CHECK(120 == p.refreshRate);
    CHECK_STR(ValueText(p, kItemRefresh, 0).c_str(), "120 Hz");
    CHECK_STR(ValueText(Settings(), kItemRefresh, 0).c_str(), "SteamVR");
}

static void TestBody() {
    check::Case("the belt's settings are kept, and bad ones put right");
    Settings s;
    s.belt = false; s.handReload = false; s.boltEveryShot = true; s.rackWaste = false; s.autoUpdate = false; s.beltDown = 70; s.hints = false; s.vrTag = false; s.grenadeByHand = false; s.knifeSwing = 3; s.bombByHand = false; s.showHands = false; s.menuRoom = false; s.gear = 2; s.gameModels = false; s.menuSpot = "de_nuke_vanity 1.0 2.0 3.0 -90.0";
    Settings r = Parse(Serialize(s));
    CHECK(!r.belt && !r.handReload && r.boltEveryShot && !r.rackWaste && !r.autoUpdate && 70 == r.beltDown && !r.hints && !r.vrTag && !r.grenadeByHand && 3 == r.knifeSwing && !r.bombByHand && !r.showHands && !r.menuRoom && 2 == r.gear && !r.gameModels && s.menuSpot == r.menuSpot);
    CHECK(40 == Parse("beltDown=-5\n").beltDown && 90 == Parse("beltDown=9999\n").beltDown);
    CHECK(Parse("").belt && Parse("").handReload);

    check::Case("shots from the barrel: on from the start, and it takes what it needs along");
    CHECK(Parse("").gunShots && Parse("").realCrouch);
    s = Settings(); s.gunShots = s.realCrouch = false; r = Parse(Serialize(s)); CHECK(!r.gunShots && !r.realCrouch);
    s.vrTag = s.showHands = false; Adjust(s, kItemGunShots, 1, std::vector<int>(), 0); CHECK(s.gunShots && s.vrTag && s.showHands && "The barrel" == ValueText(s, kItemGunShots, 0));
    Adjust(s, kItemGunShots, -1, std::vector<int>(), 0); CHECK(!s.gunShots && s.vrTag && s.showHands && "My eyes" == ValueText(s, kItemGunShots, 0));
    Adjust(s, kItemRealCrouch, 1, std::vector<int>(), 0); CHECK(s.realCrouch && IsSwitch(kItemRealCrouch) && IsOn(s, kItemRealCrouch));

    check::Case("a name with VR in front is safe on a console line");
    CHECK("[VR] Greg" == TaggedName("Greg"));
    CHECK("[VR] ab quit" == TaggedName("a\"b; quit"));
    CHECK("" == TaggedName("[VR] Greg") && "" == TaggedName("") && "" == TaggedName(nullptr) && "" == TaggedName("\";"));
    const std::string longer(200, 'x');
    CHECK(TaggedName(longer.c_str()).size() <= 60);
    std::string accents;
    for (int i = 0; i < 60; i++) accents += "\xc3\xa9";
    const std::string cut = TaggedName(accents.c_str());
    CHECK(1 == cut.size() % 2);                       // "[VR] " and whole letters of two bytes
}

static void RunTests() {
    TestBody(); TestFile(); TestSizes(); TestVideoFile(); TestRestart(); TestMenu(); }
CHECK_MAIN()
