// Tests for MirvVrBody.h: the belt, and reloading by hand against a pretend server.
#include <string.h>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrBody.h"

using namespace AfxVrBody;

// CS2's half: it reloads when told to, takes its time, and counts the rounds.
struct Server {
    int clip = 12, size = 30, reserve = 90;
    bool reloading = false, shells = false;
    double since = 0.0;
    void Reload(double now) { if (!reloading && clip < size && reserve > 0) { reloading = true; since = now; } }
    void Tick(double now) {
        if (!reloading) return;
        if (shells) {
            if (now - since >= 0.5) { since = now; clip++; reserve--; if (clip >= size || 0 == reserve) reloading = false; }
        } else if (now - since >= 2.4) {
            int n = size - clip < reserve ? size - clip : reserve;
            clip += n; reserve -= n; reloading = false;
        }
    }
    void Switch() { reloading = false; }
};

struct Rig {
    HandReload hand;
    Server server;
    const Gun * gun;
    unsigned weapon = 77;
    double now = 10.0;
    float f = -0.4f, u = -0.5f, r = -0.3f;      // the left hand, on the gun's own axes
    bool squeeze = false, was = false, pouch = false, known = true, bolts = false, shot = false;
    int all = 0;

    explicit Rig(int index) : gun(GunByIndex(index)) {}
    int Frame(bool eject = false) {
        now += 1.0 / 90.0;
        server.Tick(now);
        ReloadInput in;
        in.now = now; in.gun = gun; in.weapon = weapon; in.clip = server.clip; in.reserve = server.reserve;
        in.reloading = known && server.reloading; in.reloadingKnown = known; in.ejectButton = eject;
        in.boltEveryShot = bolts; in.shot = shot; shot = false;
        in.handValid = true; in.grab = squeeze && !was; in.holding = squeeze; was = squeeze;
        in.atPouch = pouch; in.forward = f; in.up = u; in.right = r;
        int e = hand.Step(in);
        if (e & kEventAskReload) server.Reload(now);
        all |= e;
        return e;
    }
    int Frames(int n) { int e = 0; for (int i = 0; i < n; i++) e |= Frame(); return e; }
    int Grab() { squeeze = true; int e = Frames(3); squeeze = false; return e | Frames(2); }
    int Take() { pouch = true; f = -0.4f; u = -0.5f; r = -0.3f; int e = Grab(); pouch = false; return e; }
    int Load() { f = gun->loadForward; u = gun->loadUp - 0.05f; r = 0.0f; return Frames(3); }
    int Cock(float pull = 0.08f) {
        f = gun->cockForward; u = gun->cockUp; r = gun->cockRight;
        squeeze = true;
        int e = Frames(2);
        for (int i = 0; i < 10; i++) { f -= pull / 10.0f; e |= Frame(); }
        squeeze = false;
        return e | Frames(2);
    }
};

static void TestGuns() {
    check::Case("every gun is known, and has a place and a way to load it");
    const int all[] = { 1,2,3,4,7,8,9,10,11,13,14,16,17,19,23,24,25,26,27,28,29,30,32,33,34,35,36,38,39,40,60,61,63,64 };
    for (int i : all) {
        const Gun * g = GunByIndex(i);
        CHECK(g && kFeedNone != g->feed && (kSlotPrimary == g->slot || kSlotPistol == g->slot));
    }
    CHECK(GunByIndex(507) && kSlotKnife == GunByIndex(507)->slot);
    CHECK(GunByIndex(31) && kFeedNone == GunByIndex(31)->feed);
    CHECK(!GunByIndex(0) && !GunByIndex(9999));
    CHECK(64 == IndexByClass("weapon_revolver") && 42 == IndexByClass("weapon_knife_karambit") && 0 == IndexByClass("weapon_x"));
    for (int s = 0; s < kSlotCount; s++) CHECK(SlotCommand(s));

    check::Case("every knife is a knife, and one that is not known yet is as well");
    static const struct { int index; const char * name; } knives[] = {
        { 42, "weapon_knife" }, { 59, "weapon_knife_t" }, { 500, "weapon_bayonet" }, { 503, "weapon_knife_css" },
        { 505, "weapon_knife_flip" }, { 506, "weapon_knife_gut" }, { 507, "weapon_knife_karambit" },
        { 508, "weapon_knife_m9_bayonet" }, { 509, "weapon_knife_tactical" }, { 512, "weapon_knife_falchion" },
        { 514, "weapon_knife_survival_bowie" }, { 515, "weapon_knife_butterfly" }, { 516, "weapon_knife_push" },
        { 517, "weapon_knife_cord" }, { 518, "weapon_knife_canis" }, { 519, "weapon_knife_ursus" },
        { 520, "weapon_knife_gypsy_jackknife" }, { 521, "weapon_knife_outdoor" }, { 522, "weapon_knife_stiletto" },
        { 523, "weapon_knife_widowmaker" }, { 525, "weapon_knife_skeleton" }, { 526, "weapon_knife_kukri" },
        { 650, "weapon_knife_of_next_year" }, { 0, "weapon_knife" },
    };
    for (size_t i = 0; i < sizeof(knives) / sizeof(knives[0]); i++) {
        // By its number, by its class alone, and when the game gives every knife the one class.
        const int ways[] = { Identify(knives[i].index, knives[i].name), Identify(0, knives[i].name), Identify(knives[i].index, "weapon_knife") };
        for (int w = 0; w < 3; w++) {
            const Gun * g = GunByIndex(ways[w]);
            CHECK(g && kSlotKnife == g->slot && kFeedNone == g->feed);
        }
        CHECK(strlen(knives[i].name) < 40);     // AfxVrGameFacts::weapon
    }

    check::Case("what a weapon is comes from its number first, then its class");
    CHECK(60 == Identify(60, "weapon_m4a1") && 61 == Identify(61, "weapon_hkp2000") && 64 == Identify(64, "weapon_deagle"));
    CHECK(7 == Identify(900, "weapon_ak47") && 16 == Identify(0, "weapon_m4a1"));
    CHECK(900 == Identify(900, "weapon_x") && 0 == Identify(0, nullptr) && 900 == Identify(900, nullptr));
}

static void TestReload() {
    const int guns[] = { 1,2,3,4,7,8,9,10,11,13,14,16,17,19,23,24,26,27,28,30,32,33,34,36,38,39,40,60,61,63,64 };
    for (int index : guns) {
        check::Case(GunByIndex(index)->name);
        Rig r(index);
        r.Frames(5);
        CHECK(r.hand.CanFire());
        int e = r.Frame(true);
        CHECK((e & kEventEject) && (e & kEventAskReload));
        CHECK(!r.hand.CanFire());
        CHECK(r.server.reloading);
        CHECK(!(r.Load() & kEventLoad));            // an empty hand loads nothing
        CHECK(r.Take() & kEventTake);
        CHECK(r.Load() & kEventLoad);
        CHECK(!r.hand.CanFire());
        e = r.Cock();
        CHECK((e & kEventGrip) && (e & kEventCock));
        CHECK(r.hand.CanFire());
        r.Frames(400);
        CHECK(30 == r.server.clip && r.hand.CanFire());
        // Never sooner than the game.
        CHECK(!(r.all & kEventRefused));
    }
}

static void TestSlowHand() {
    check::Case("CS2 is done long before the hand: the gun still waits for it");
    Rig r(7);
    r.Frame(true);
    r.Frames(600);
    CHECK(30 == r.server.clip && !r.hand.CanFire());
    r.Take(); r.Load();
    r.Frames(300);
    CHECK(!r.hand.CanFire());
    CHECK(!(r.Cock(0.03f) & kEventCock));           // a nudge is not a pull
    CHECK(!r.hand.CanFire());
    CHECK(r.Cock() & kEventCock);
    CHECK(r.hand.CanFire());

    check::Case("a magazine taken before the old one is out");
    Rig p(4);
    CHECK(p.Take() & kEventTake);
    CHECK(!(p.Load() & kEventLoad));
    p.Frame(true);
    p.Load();
    CHECK(p.all & kEventLoad);
    p.Cock();
    CHECK(p.hand.CanFire());

    check::Case("pulling the old magazine out by hand");
    Rig h(16);
    h.f = h.gun->loadForward; h.u = h.gun->loadUp; h.r = 0.0f;
    h.squeeze = true;
    h.Frames(3);
    CHECK(h.hand.CanFire());
    int e = 0;
    for (int i = 0; i < 15; i++) { h.u -= 0.02f; e |= h.Frame(); }
    CHECK((e & kEventEject) && !h.hand.CanFire());
}

static void TestRefused() {
    check::Case("a full gun is not taken apart for long");
    Rig r(7);
    r.server.clip = 30;
    r.Frame(true);
    int e = r.Frames(90);
    CHECK((e & kEventRefused) && r.hand.CanFire());

    check::Case("nothing left to load");
    Rig n(7);
    n.server.reserve = 0;
    CHECK(n.Frame(true) & kEventRefused);
    CHECK(n.hand.CanFire());
    CHECK(!(n.Take() & kEventTake));

    check::Case("the last magazine: CS2 has already counted it when the hand gets there");
    Rig l(7);
    l.server.clip = 5; l.server.reserve = 10;
    l.Frame(true);
    l.Frames(400);
    CHECK(0 == l.server.reserve && 15 == l.server.clip);
    CHECK(l.Take() & kEventTake);
    CHECK(l.Load() & kEventLoad);
    l.Cock();
    CHECK(l.hand.CanFire());
}

static void TestSwitch() {
    check::Case("put away half loaded, it comes back half loaded");
    Rig r(7);
    r.Frame(true);
    r.Frames(30);
    r.server.Switch(); r.weapon = 78; r.gun = GunByIndex(4); r.server.clip = 20;
    r.Frames(20);
    CHECK(r.hand.CanFire());
    r.weapon = 77; r.gun = GunByIndex(7); r.server.clip = 12;
    r.Frames(20);
    CHECK(!r.hand.CanFire());
    r.Take();
    int e = r.Load();
    CHECK((e & kEventLoad) && (e & kEventAskReload));     // CS2's own was broken off
    r.Cock();
    r.Frames(300);
    CHECK(r.hand.CanFire() && 30 == r.server.clip);

    check::Case("CS2 reloads an empty gun by itself: the hand still has to");
    Rig a(7);
    a.server.clip = 0;
    a.Frames(3);
    a.server.Reload(a.now);
    CHECK(a.Frames(3) & kEventEject);
    CHECK(!a.hand.CanFire());
    a.Take(); a.Load(); a.Cock();
    CHECK(a.hand.CanFire());

    check::Case("knives and grenades have nothing to load");
    Rig k(42);
    CHECK(kEventNone == k.Frame(true));
    CHECK(k.hand.CanFire());
}

static void TestShells() {
    for (int index : { 35, 29, 25 }) {
        check::Case(GunByIndex(index)->name);
        Rig r(index);
        r.server.shells = true; r.server.size = 8; r.server.clip = 3; r.server.reserve = 32;
        r.Frames(5);
        CHECK(!(r.Frame(true) & kEventEject));         // no magazine to drop
        CHECK(r.Take() & kEventTake);
        int e = r.Load();
        CHECK((e & kEventLoad) && (e & kEventAskReload));
        r.Frames(60);
        CHECK(r.Take() & kEventTake);
        e = r.Load();
        CHECK((e & kEventLoad) && !(e & kEventAskReload));     // it is already at it
        CHECK(!r.hand.CanFire());
        CHECK(r.Cock() & kEventCock);
        CHECK(r.hand.CanFire());
        r.Frames(400);
        CHECK(8 == r.server.clip && r.hand.CanFire());
    }
    check::Case("a bolt worked after every shot, for whoever wants it");
    Rig b(9);
    b.bolts = true; b.shot = true;
    b.Frame();
    CHECK(!b.hand.CanFire());
    b.Cock();
    CHECK(b.hand.CanFire());
    b.bolts = false; b.shot = true; b.Frame();
    CHECK(b.hand.CanFire());
}

static void TestUnknown() {
    check::Case("without CS2's word on whether it is reloading");
    Rig r(7);
    r.known = false;
    r.Frame(true);
    r.Frames(300);
    r.Take(); r.Load(); r.Cock();
    CHECK(r.hand.CanFire());
    Rig full(7);
    full.known = false; full.server.clip = 30;
    full.Frame(true);
    CHECK((full.Frames(400) & kEventRefused) && full.hand.CanFire());
}

static void TestBelt() {
    check::Case("each slot is reached at its own place, whichever way the body faces");
    const float eyes[3] = { 0.3f, 1.6f, -0.2f };
    const unsigned all = (1u << kSlotCount) - 1;
    for (float yaw = -170.0f; yaw < 180.0f; yaw += 35.0f) {
        for (int s = 0; s < kSlotCount; s++) {
            float at[3];
            ToRoom(SlotPlace(s, 0.62f), eyes, yaw, at);
            CHECK(s == SlotAt(at, eyes, yaw, 0.62f, all));
            CHECK(s != SlotAt(at, eyes, yaw, 0.62f, all & ~(1u << s)));
        }
        const float up[3] = { eyes[0], eyes[1] - 0.1f, eyes[2] };
        CHECK(kSlotNone == SlotAt(up, eyes, yaw, 0.62f, all));
    }
    float at[3];
    ToRoom(SlotPlace(kSlotPistol, 0.62f), eyes, 0.0f, at);
    CHECK(at[0] > eyes[0] + 0.15f && at[1] < 1.1f);                 // right hip
    ToRoom(SlotPlace(kSlotPistol, 0.62f), eyes, 90.0f, at);         // facing left, so the hip is ahead of -z
    CHECK(at[2] < eyes[2] - 0.15f);

    check::Case("a hand holding a gun up to aim is nowhere near a slot");
    const float aiming[3] = { 0.45f, 1.42f, -0.6f };
    CHECK(kSlotNone == SlotAt(aiming, eyes, 0.0f, 0.62f, all));

    check::Case("the body follows a turn and not a glance");
    BodyYaw b;
    b.Step(0.0f, 0.0f, 0.01f);
    for (int i = 0; i < 200; i++) b.Step(30.0f, 0.0f, 0.01f);
    CHECK(0.0f == b.yaw);
    for (int i = 0; i < 200; i++) b.Step(60.0f, -60.0f, 0.01f);
    CHECK(0.0f == b.yaw);
    for (int i = 0; i < 300; i++) b.Step(170.0f, 0.0f, 0.01f);
    CHECK(fabsf(BodyYaw::Wrap(b.yaw - 170.0f)) < 11.0f);
}

static void TestInGun() {
    check::Case("the gun's own directions");
    const float grip[3] = { 1.0f, 1.0f, 1.0f };
    const float straight[4] = { 0, 0, 0, 1 };
    float f, u, r;
    const float ahead[3] = { 1.1f, 1.2f, 0.5f };
    InGun(ahead, grip, straight, f, u, r);
    CHECK(fabsf(f - 0.5f) < 1e-5f && fabsf(u - 0.2f) < 1e-5f && fabsf(r - 0.1f) < 1e-5f);
    const float left[4] = { 0, sinf(3.14159265f / 4), 0, cosf(3.14159265f / 4) };      // turned 90 degrees left: ahead is -x
    const float there[3] = { 0.5f, 1.0f, 1.0f };
    InGun(there, grip, left, f, u, r);
    CHECK(fabsf(f - 0.5f) < 1e-5f && fabsf(u) < 1e-5f && fabsf(r) < 1e-5f);
}

static void TestLeftHanging() {
    check::Case("what is in the left hand does not fit the next gun");
    HandReload h;
    ReloadInput in;
    in.gun = GunByIndex(7); in.weapon = 70; in.clip = 5; in.reserve = 60; in.reloadingKnown = true;
    in.handValid = in.grab = in.holding = in.atPouch = true;
    CHECK(h.Step(in) & kEventTake);
    in.gun = GunByIndex(4); in.weapon = 40; in.grab = false; in.atPouch = false; in.forward = -1.0f;
    CHECK((h.Step(in) & kEventDrop) && !h.inHand);

    check::Case("pulling a rifle's magazine is no crouch; holding a pistol with both hands may be");
    for (int index : { 7, 4 }) {
        HandReload g;
        ReloadInput at;
        at.gun = GunByIndex(index); at.weapon = 1; at.clip = 5; at.reserve = 60; at.reloadingKnown = true;
        at.handValid = at.grab = at.holding = true;
        at.forward = at.gun->loadForward; at.up = at.gun->loadUp;
        g.Step(at);
        CHECK(g.pulling && g.consumed == (7 == index));
    }

    check::Case("a gun that waited for a hand that is gone fires again");
    HandReload w;
    ReloadInput e;
    e.gun = GunByIndex(7); e.weapon = 1; e.clip = 5; e.reserve = 60; e.reloadingKnown = true; e.ejectButton = true;
    w.Step(e);
    CHECK(!w.CanFire());
    w.GiveUp();
    CHECK(w.CanFire());
}

static void TestGrenades() {
    check::Case("no throw before the pin is out, or before the rag burns");
    const int all[] = { 43, 44, 45, 47, 48, 46 };
    for (int index : all) {
        const Gun * g = GunByIndex(index);
        CHECK(IsThrown(g) && IsMolotov(g) == (46 == index));
        GrenadeHands h;
        GrenadeInput in;
        in.gun = g; in.weapon = 9; in.handValid = true;
        double t = 10.0;
        auto Go = [&](int frames) { int e = 0; for (int i = 0; i < frames; i++) { in.now = t += 1.0 / 90; e |= h.Step(in); in.grab = false; } return e; };
        auto Squeeze = [&]() { in.grab = in.holding = true; return Go(1); };
        CHECK(0 == Go(5) && !h.armed && h.Advice(g));
        // Squeezing in empty air is nothing, and is left for crouching.
        in.forward = -0.4f;
        CHECK(0 == Squeeze() && !h.consumed && !h.armed);
        in.holding = false; Go(2);
        if (46 == index) {
            in.atPouch = true;
            CHECK(kNadeLighter == Squeeze() && h.consumed && h.lighter && !h.armed);
            in.atPouch = false; in.forward = 0.02f; in.up = 0.13f;
            CHECK(0 == Go(20) && !h.armed);                            // passing by is not lighting
            in.forward = 0.3f; Go(3); in.forward = 0.02f;
            CHECK(0 == Go(20) && !h.armed);
            CHECK(kNadeLit == Go(20) && h.armed && !h.Advice(g));
        } else {
            in.forward = 0.03f; in.up = 0.05f; in.right = -0.04f;
            CHECK(kNadeGrip == Squeeze() && h.consumed && h.gripping && !h.armed);
            in.right = -0.07f; CHECK(0 == Go(5) && !h.armed);          // not far enough
            in.holding = false; Go(2); CHECK(!h.gripping && !h.armed); // let go: still in
            in.right = -0.04f; Squeeze(); in.right = -0.13f;
            CHECK(kNadePulled == Go(2) && h.armed && h.ring);
            in.holding = false; Go(2); CHECK(h.armed && !h.ring && !h.Advice(g));
        }
        // Thrown, and one more of the same comes to the hand: from the start again.
        h.Thrown(); CHECK(!h.armed && h.Advice(g));
        h.armed = true; in.holding = false; in.weapon = 10; Go(1); CHECK(!h.armed);   // another one
        h.armed = true; in.gun = nullptr; Go(1); CHECK(!h.armed); in.gun = g; Go(1); CHECK(!h.armed);   // put away
        // The left hand not seen for a moment does not pull anything.
        in.forward = 0.0f; in.right = 0.0f; in.up = FuseUp(g); Squeeze(); in.handValid = false; in.forward = 5.0f; Go(2);
        in.handValid = true; Go(3); CHECK(!h.armed);
    }
    CHECK(!IsThrown(GunByIndex(7)) && !IsThrown(GunByIndex(515)) && !IsThrown(GunByIndex(49)) && !IsThrown(nullptr));
}

static void RunTests() {
    TestGrenades();
    TestGuns();
    TestReload();
    TestSlowHand();
    TestRefused();
    TestSwitch();
    TestShells();
    TestUnknown();
    TestBelt();
    TestInGun();
    TestLeftHanging();

}
CHECK_MAIN()
