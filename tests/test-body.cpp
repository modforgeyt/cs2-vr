// Tests for MirvVrBody.h: the belt, and reloading by hand against a pretend server.
#include <string.h>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrBody.h"
#include "../src/AfxHookSource2/MirvVrHold.h"

using namespace AfxVrBody;

// CS2's half since March 2026: it reloads when told to, takes its time, throws away what was
// left in the magazine and takes a whole one off its reserve.
struct Server {
    int clip = 5, size = 30, reserve = 3;
    bool reloading = false, shells = false, endless = false;
    double since = 0.0;
    void Reload(double now) { if (!reloading && clip < size && reserve > 0) { reloading = true; since = now; } }
    void Tick(double now) {
        if (!reloading) return;
        if (shells) {
            if (now - since >= 0.5) { since = now; clip++; if (!endless) reserve--; if (clip >= size || 0 == reserve) reloading = false; }
        } else if (now - since >= 2.4) {
            clip = size; if (!endless) reserve--; reloading = false;
        }
    }
    void Switch() { reloading = false; }
    // The add-on's cs2vr_clip, or the mod in the player's own game: down, never up.
    void Lower(int to) { if (!reloading && to >= 0 && to < clip) clip = to; }
    void Fill(int index) {
        const Ammo a = AmmoFor(GunByIndex(index));
        size = a.rounds; reserve = a.spare; clip = size / 2; shells = kFeedShells == GunByIndex(index)->feed; reloading = false;
    }
};

struct Rig {
    HandReload hand;
    Server server;
    const Gun * gun;
    unsigned weapon = 77;
    double now = 10.0;
    float f = -0.4f, u = -0.5f, r = -0.3f;      // the left hand, on the gun's own axes
    bool squeeze = false, was = false, pouch = false, known = true, bolts = false, shot = false;
    bool two = false, waste = true, own = false;            // own: CS2's number is lowered at once
    int all = 0, thrown = 0, cocked = 0;

    explicit Rig(int index) : gun(GunByIndex(index)) { server.Fill(index); }
    int Left() const { return hand.Left(server.reserve, gun); }
    int Frame(bool eject = false) {
        now += 1.0 / 90.0;
        server.Tick(now);
        ReloadInput in;
        in.now = now; in.gun = gun; in.weapon = weapon; in.clip = server.clip; in.reserve = server.reserve;
        in.reloading = known && server.reloading; in.reloadingKnown = known; in.ejectButton = eject;
        in.boltEveryShot = bolts; in.shot = shot; shot = false;
        in.handValid = true; in.grab = squeeze && !was; in.holding = squeeze; was = squeeze;
        in.atPouch = pouch; in.forward = f; in.up = u; in.right = r;
        const float at[3] = { f, u, r };
        in.toFront = AfxVrHold::FromFront(AfxVrHold::KindOf(gun->index), gun->length, at);
        const float x = f - gun->loadForward, y = u - gun->loadUp;
        in.atFront = in.toFront < AfxVrHold::kFrontReach && in.toFront < sqrtf(x * x + y * y + r * r);
        if (!squeeze) two = false;
        in.twoHands = two; in.waste = waste; in.endless = server.endless;
        int e = hand.Step(in);
        if (e & kEventAskReload) server.Reload(now);
        if (own && hand.Held() > 0 && !server.reloading) { const int n = hand.Held(); server.Lower(server.clip - n); hand.Booked(n); }
        all |= e;
        thrown += 0 != (e & kEventThrown);
        cocked += 0 != (e & kEventCock);
        // As TakeTheFront has it.
        if (in.grab && !hand.consumed && !hand.inHand && in.toFront < AfxVrHold::kFrontReach) two = true;
        return e;
    }
    // What CS2 has, less what the hand has thrown away since.
    int Really() const { return server.clip - hand.Held(); }
    bool Shoot() { if (!hand.CanFire() || server.reloading || server.clip < 1) return false; server.clip--; shot = true; Frame(); return true; }
    int Move(float forward, int frames) { int e = 0; const float step = forward / (float)frames; for (int i = 0; i < frames; i++) { f += step; e |= Frame(); } return e; }
    void ToSlide() { f = gun->cockForward; u = gun->cockUp; r = gun->cockRight; }
    void ToFront() { float a, b; AfxVrHold::FrontOf(AfxVrHold::KindOf(gun->index), gun->length, a, b); f = 0.5f * (a + b); u = AfxVrHold::kPistol == AfxVrHold::KindOf(gun->index) ? -0.03f : AfxVrHold::kFrontUp; r = 0.0f; }
    // One pull and back, by whichever hand hold this gun is worked from.
    int Rack() {
        if (IsPump(gun)) { if (!two) { ToFront(); squeeze = false; Frames(2); squeeze = true; Frames(12); } }
        else { ToSlide(); squeeze = false; Frames(2); squeeze = true; Frames(2); }
        const int e = Move(-0.09f, 14) | Frames(3);
        return e | Move(0.09f, 14) | Frames(3);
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
        CHECK(AmmoFor(g).rounds > 0 && AmmoFor(g).spare >= 2);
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
        CHECK(r.server.size == r.server.clip && r.hand.CanFire());
        CHECK(AmmoFor(r.gun).spare - 1 == r.server.reserve && r.server.reserve == r.Left());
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

    check::Case("a magazine taken while the old one is in: that one falls out by itself");
    Rig p(4);
    const int took = p.Take();
    CHECK((took & kEventTake) && (took & kEventEject));
    p.Load();
    CHECK(p.all & kEventLoad);
    p.Cock();
    CHECK(p.hand.CanFire());
    p.Frames(300);
    CHECK(2 == p.server.reserve && 2 == p.Left());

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
    check::Case("a full gun is not taken apart");
    Rig r(7);
    r.server.clip = 30;
    int e = r.Frame(true);
    CHECK((e & kEventRefused) && !(e & kEventEject) && r.hand.full && r.hand.CanFire() && 3 == r.Left());
    // CS2 says no for a reason of its own
    Rig w(7);
    w.server.size = 15; w.server.clip = 15;
    CHECK(w.Frame(true) & kEventEject);
    w.Take();
    CHECK(2 == w.Left());
    e = w.Frames(90);
    CHECK((e & kEventRefused) && w.hand.CanFire() && !w.hand.inHand && 3 == w.Left());

    check::Case("nothing left to load");
    Rig n(7);
    n.server.reserve = 0;
    CHECK(n.Frame(true) & kEventRefused);
    CHECK(n.hand.CanFire());
    CHECK(!(n.Take() & kEventTake) && !n.hand.full && 0 == n.Left());

    check::Case("the last magazine: CS2 has already counted it when the hand gets there");
    Rig l(7);
    l.server.reserve = 1;
    l.Frame(true);
    l.Frames(400);
    CHECK(0 == l.server.reserve && 30 == l.server.clip && 1 == l.Left());
    CHECK(l.Take() & kEventTake);
    CHECK(0 == l.Left());
    CHECK(l.Load() & kEventLoad);
    l.Cock();
    CHECK(l.hand.CanFire());
}

static void TestSwitch() {
    check::Case("put away half loaded, it comes back half loaded");
    Rig r(7);
    r.Frame(true);
    r.Frames(30);
    const Server ak = r.server;
    r.server.Switch(); r.weapon = 78; r.gun = GunByIndex(4); r.server.Fill(4);
    r.Frames(20);
    CHECK(r.hand.CanFire());
    CHECK(3 == r.Left());
    r.weapon = 77; r.gun = GunByIndex(7); r.server = ak; r.server.reloading = false;
    r.Frames(20);
    CHECK(!r.hand.CanFire());
    r.Take();
    int e = r.Load();
    CHECK((e & kEventLoad) && (e & kEventAskReload));     // CS2's own was broken off
    r.Cock();
    r.Frames(300);
    CHECK(r.hand.CanFire() && 30 == r.server.clip && 2 == r.Left() && 2 == r.server.reserve);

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
        r.server.clip = 3;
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
        CHECK(r.server.size == r.server.clip && r.hand.CanFire());
        CHECK(32 - (r.server.size - 3) == r.server.reserve && r.server.reserve == r.Left());
        // Full: the shell stays in the hand, and goes back.
        r.Take();
        CHECK((r.Load() & kEventRefused) && r.hand.full && r.hand.inHand && r.server.reserve - 1 == r.Left());
        r.pouch = true; CHECK(r.Grab() & kEventDrop); r.pouch = false;
        CHECK(r.server.reserve == r.Left() && r.hand.CanFire());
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

// Pulling the slide of a gun that is loaded already: the first pull is for nothing, and each one
// after it throws a round away.
static void TestWaste() {
    const int guns[] = { 1,2,3,4,7,8,9,10,11,13,14,16,17,19,23,24,25,26,27,28,29,30,32,33,34,35,36,38,39,40,60,61,63,64 };
    for (int own = 0; own < 2; own++) for (int index : guns) {
        check::Case(GunByIndex(index)->name);
        Rig r(index);
        r.own = 1 == own;
        r.server.clip = r.server.size;
        r.Frames(5);
        const int full = r.server.size;
        if (kFeedCylinder == r.gun->feed) {
            for (int i = 0; i < 4; i++) r.Rack();
            CHECK(0 == r.thrown && full == r.Really() && r.hand.CanFire());
            continue;
        }
        CHECK((r.Rack() & kEventCock) && 0 == r.thrown && full == r.Really());
        for (int i = 1; i <= 3 && i < full; i++) { CHECK(r.Rack() & kEventThrown); CHECK(i == r.thrown && full - i == r.Really() && r.hand.CanFire()); }
        CHECK(own ? 0 == r.hand.Held() : r.server.clip == full);
        // The hand never let go: over and over is one squeeze.
        const int before = r.thrown;
        r.squeeze = true;
        for (int i = 0; i < 2 && r.Really() > 1; i++) { r.Move(-0.09f, 10); r.Move(0.09f, 10); r.Frames(5); }
        if (full > 6) CHECK(before + 2 == r.thrown);
        r.squeeze = false;
        r.Frames(3);
        // A shot loads the next round: the pull after it throws that one out. Behind a bolt or a
        // pump it is the pull that loads it.
        if (r.Really() > 1) {
            CHECK(r.Shoot());
            const int was = r.thrown;
            r.Frames(30);
            r.Rack();
            CHECK(was + (r.gun->everyShot ? 0 : 1) == r.thrown);
        }
        // A new magazine out of the belt: all of it is there, and the first pull is free again.
        if (kFeedShells != r.gun->feed) {
            r.squeeze = false; r.f = -0.6f; r.Frames(3);
            const int left = r.Left();
            r.Frame(true);
            CHECK(kEmpty == r.hand.StepNow());
            r.Take(); CHECK(r.Load() & kEventLoad);
            r.thrown = 0;
            CHECK(r.Cock() & kEventCock);
            CHECK(0 == r.thrown && r.hand.CanFire());
            r.Frames(400);
            CHECK(r.server.size == r.server.clip && 0 == r.hand.Held() && r.hand.CanFire());
            CHECK(left - 1 == r.Left());
            r.Rack(); CHECK(1 == r.thrown && full - 1 == r.Really());
        }
    }

    check::Case("until it is empty, and not one more; then the magazine drops out like any empty one");
    for (int own = 0; own < 2; own++) for (int index : { 7, 4, 9, 39, 33 }) {
        Rig r(index);
        r.own = 1 == own;
        r.server.clip = 3; r.server.reserve = 0;
        r.Frames(5);
        for (int i = 0; i < 8; i++) r.Rack();
        r.squeeze = false; r.Frames(200);
        CHECK(3 == r.thrown && 9 > r.cocked && 0 == r.Really());
        CHECK(own || !r.hand.CanFire());
        Rig q(index);
        q.own = 1 == own;
        q.server.clip = 2;
        q.Frames(5);
        const int left = q.Left();
        for (int i = 0; i < 3; i++) q.Rack();
        q.squeeze = false;
        CHECK(2 == q.thrown);
        if (own) q.server.Reload(q.now);                // CS2 sees to an empty one itself
        q.f = -0.6f; q.Frames(60);
        CHECK(kEmpty == q.hand.StepNow());
        q.Take(); q.Load(); q.Cock(); q.Frames(400);
        CHECK(q.server.size == q.server.clip && 0 == q.hand.Held() && q.hand.CanFire() && left - 1 == q.Left() && q.Left() == q.server.reserve);
    }

    check::Case("fired down to what was thrown away, the trigger stops");
    {
        Rig r(7);
        r.server.clip = 6; r.server.reserve = 0;
        r.Frames(3);
        for (int i = 0; i < 3; i++) r.Rack();
        r.squeeze = false; r.Frames(3);
        int shots = 0;
        while (shots < 50 && r.Shoot()) shots++;
        CHECK(4 == shots && 2 == r.server.clip && !r.hand.CanFire());
    }

    check::Case("half a pull, a twitch, a pull to the side, a hand that only rests there: nothing");
    for (int index : guns) {
        if (IsPump(GunByIndex(index)) || kFeedCylinder == GunByIndex(index)->feed) continue;
        Rig r(index);
        r.server.clip = r.server.size;
        r.Frames(3); r.Rack(); r.squeeze = false; r.Frames(2);
        CHECK(0 == r.thrown);
        r.ToSlide(); r.squeeze = true; r.Frames(3);
        r.Move(-0.025f, 6); r.Move(0.025f, 6);                                             // half
        for (int i = 0; i < 90; i++) { r.f += 0.008f * sinf((float)i); r.u += 0.004f * sinf(1.7f * (float)i); r.Frame(); }
        CHECK(0 == r.thrown);
        r.squeeze = false; r.Frames(2);
        r.ToSlide(); r.squeeze = true; r.Frames(3);
        for (int i = 0; i < 20; i++) { r.u += 0.012f; r.f -= 0.006f; r.Frame(); }        // up and away
        CHECK(0 == r.thrown);
        r.squeeze = false; r.Frames(2);
        // Held all the way back, with a shake in it, is one.
        r.ToSlide(); r.squeeze = true; r.Frames(3);
        r.Move(-0.08f, 8);
        for (int i = 0; i < 180; i++) { r.f += 0.012f * sinf(0.9f * (float)i); r.Frame(); }
        CHECK(1 == r.thrown);
        // And without a squeeze, any number of times past it, none.
        r.squeeze = false; r.Frames(2);
        for (int i = 0; i < 5; i++) { r.ToSlide(); r.Move(-0.12f, 8); r.Move(0.12f, 8); }
        CHECK(1 == r.thrown);
    }

    check::Case("the hand that holds the gun up throws nothing out: aimed, run with, raised, let go of, taken again");
    {
        int by = 0;
        unsigned seed = 7;
        auto Dice = [&seed]() { seed = seed * 1103515245u + 12345u; return (float)((seed >> 16) & 1023) / 511.5f - 1.0f; };
        for (int index : guns) {
            if (AfxVrHold::kNone == AfxVrHold::KindOf(index)) continue;
            Rig r(index);
            r.server.clip = r.server.size;
            r.Frames(3); r.Rack(); r.squeeze = false; r.Frames(3);
            r.thrown = 0;
            for (int hold = 0; hold < 25; hold++) {
                r.ToFront();
                r.f += 0.05f * Dice(); r.u += 0.03f * Dice(); r.r += 0.03f * Dice();
                r.squeeze = true;
                const float at[3] = { r.f, r.u, r.r };
                float to[3] = { 0.0f, 0.0f, 0.0f };
                for (int i = 0; i < 200; i++) {
                    if (0 == i % 25) for (int k = 0; k < 3; k++) to[k] = 0.035f * Dice();      // arms move, 7 cm end to end
                    r.f += (at[0] + to[0] - r.f) * 0.12f + 0.003f * Dice(); r.u += (at[1] + to[1] - r.u) * 0.12f; r.r += (at[2] + to[2] - r.r) * 0.12f;
                    r.Frame();
                }
                r.squeeze = false;
                for (int i = 0; i < 10; i++) { r.f -= 0.02f; r.u -= 0.03f; r.Frame(); }
            }
            by += r.thrown;
        }
        CHECK(0 == by);
        printf("  %d thrown out by accident in %d holds\n", by, 25 * 33);
    }

    check::Case("a pump from the hold: back alone, slowly, or letting go throws nothing");
    for (int index : { 27, 29, 35 }) {
        Rig r(index);
        r.server.clip = r.server.size;
        r.Frames(3); r.Rack();
        CHECK(r.two && 0 == r.thrown && 1 == r.cocked);
        r.Move(-0.10f, 10); r.Frames(120); CHECK(0 == r.thrown);                    // the hand has moved along it
        r.Move(0.10f, 10); r.Frames(60); CHECK(0 == r.thrown);
        r.Move(-0.10f, 300); r.Move(0.10f, 300); CHECK(0 == r.thrown);              // slow
        for (int i = 0; i < 10; i++) { r.f -= 0.02f; r.u -= 0.02f; r.Frame(); }
        r.squeeze = false; r.Frames(5); CHECK(0 == r.thrown);
        CHECK(r.Rack() & kEventThrown); CHECK(1 == r.thrown);
        // A shot with the pump worked by hand: one stroke loads it, from the hold.
        r.bolts = true; r.Shoot();
        CHECK(!r.hand.CanFire());
        r.Rack();
        CHECK(r.hand.CanFire() && 1 == r.thrown);
        CHECK(r.Rack() & kEventThrown);
    }

    check::Case("shells: one thrown out, one put in, also when CS2 thinks the tube is full");
    for (int index : { 35, 29, 25 }) {
        Rig r(index);
        r.server.clip = r.server.size;
        r.Frames(3); r.Rack(); r.Rack(); r.Rack();
        r.squeeze = false; r.Frames(3);
        CHECK(2 == r.thrown && r.server.size - 2 == r.Really());
        r.Take(); CHECK(r.Load() & kEventLoad);
        CHECK(r.server.size - 1 == r.Really());
        r.squeeze = false; r.f = -0.6f; r.Frames(3);
        r.Take(); CHECK(r.Load() & kEventLoad);
        CHECK(r.server.size == r.Really());
        r.f = -0.6f; r.Take(); CHECK(r.Load() & kEventRefused);
        // All of them out, and one in.
        Rig e(index);
        e.server.clip = 1; e.Frames(3); e.Rack(); e.Rack(); e.squeeze = false; e.Frames(100);
        CHECK(1 == e.thrown && !e.hand.CanFire() && e.hand.Advice(e.gun));
        e.Take(); e.Load(); e.Cock(); e.squeeze = false; e.Frames(60);
        CHECK(e.hand.CanFire() && e.Really() >= 1);
    }

    check::Case("a magazine that CS2 would not have taken is gone from the belt all the same");
    {
        Rig r(7);
        r.server.clip = 30; r.Frames(3);
        for (int i = 0; i < 3; i++) {
            r.Rack(); r.Rack(); r.squeeze = false; r.f = -0.6f; r.Frames(3);
            CHECK(3 - i == r.Left());
            CHECK(r.Frame(true) & kEventEject); CHECK(r.Take() & kEventTake); CHECK(r.Load() & kEventLoad); r.Cock();
            CHECK(2 - i == r.Left() && 3 == r.server.reserve && r.hand.CanFire());
        }
        r.Rack(); r.squeeze = false; r.f = -0.6f; r.Frames(3);
        CHECK((r.Frame(true) & kEventRefused) && !(r.Take() & kEventTake));
        r.server.reserve = 4; r.Frames(2); r.server.reserve = 3; r.Frames(2);           // a new round
        CHECK(3 == r.Left() && 0 == r.hand.Owed());
        Rig e(7);
        e.server.endless = true; e.server.clip = 30; e.Frames(3);
        for (int i = 0; i < 5; i++) { e.Rack(); e.Rack(); e.squeeze = false; e.f = -0.6f; e.Frames(3); e.Frame(true); CHECK(e.Take() & kEventTake); e.Load(); e.Cock(); CHECK(3 == e.Left() && e.hand.CanFire()); }
    }

    check::Case("thrown out while CS2 is still reloading: they are gone when it is done");
    {
        Rig r(7);
        r.Frame(true); r.Take(); r.Load(); r.Cock();
        CHECK(r.server.reloading);
        r.Rack(); r.Rack(); r.squeeze = false;
        CHECK(2 == r.thrown);
        r.Frames(300);
        CHECK(30 == r.server.clip && 28 == r.Really());
        // Put away and taken out again they are still gone; a new round gives them back.
        const Server ak = r.server;
        r.weapon = 78; r.gun = GunByIndex(4); r.server.Fill(4); r.Frames(20); CHECK(0 == r.hand.Held());
        r.weapon = 77; r.gun = GunByIndex(7); r.server = ak; r.Frames(20);
        CHECK(28 == r.Really());
        r.server.reserve = 3; r.Frames(2);
        CHECK(30 == r.Really());
    }

    check::Case("a shot that CS2 takes back gives no round back; its flag before its rounds asks for nothing twice");
    {
        Rig r(7);
        r.server.clip = 20; r.Frames(3); r.Rack(); r.Rack(); r.Rack(); r.squeeze = false; r.Frames(3);
        CHECK(2 == r.hand.Held());
        r.server.clip = 19; r.Frame(); r.server.clip = 20; r.Frames(3);
        CHECK(2 == r.hand.Held());
        Rig l(7);
        l.server.clip = 12; l.Frame(true); l.Take(); l.Load(); l.Cock();
        l.Frames(60);
        l.server.reloading = false; l.Frames(5); l.server.clip = 30; l.server.reserve--; l.Frames(3);
        const int e = l.Frames(300);
        CHECK(!(e & kEventAskReload) && l.hand.CanFire() && 30 == l.server.clip && l.server.reserve == l.Left());
    }

    check::Case("switched off, a second pull does nothing at all");
    {
        Rig r(7);
        r.waste = false; r.server.clip = 20; r.Frames(3);
        for (int i = 0; i < 4; i++) r.Rack();
        CHECK(0 == r.cocked && 20 == r.Really() && !(r.all & kEventGrip));
    }
}

// The line to a server's add-on about them.
static void TestClipCall() {
    check::Case("the add-on is told how many are left, and CS2's number follows");
    for (int lag = 1; lag < 30; lag += 4) {
        Rig r(7);
        ClipCall call;
        r.server.clip = 20; r.Frames(3);
        int due = -1, to = 0, lines = 0, wrong = 0;
        auto Go = [&](int frames, bool listens) {
            for (int i = 0; i < frames; i++) {
                const bool shot = r.shot;
                r.Frame();
                int booked = 0;
                const int say = call.Step(r.now, true, r.weapon, r.server.clip, r.hand.Held(), r.server.reloading, shot, booked);
                r.hand.Booked(booked);
                if (say >= 0) { lines++; to = say; due = lag; }
                if (listens && due >= 0 && 0 == due--) r.server.Lower(to);
                if (r.Really() < 0) wrong++;
            }
        };
        r.Rack(); r.Rack(); r.Rack(); r.squeeze = false; r.Frames(2);
        CHECK(2 == r.hand.Held());
        Go(120, true);
        CHECK(18 == r.server.clip && 0 == r.hand.Held() && 18 == r.Really() && lines <= 2);
        // Fired in between: neither is taken for the other.
        for (int i = 0; i < 3; i++) { r.server.clip--; r.shot = true; Go(9, true); }
        r.Rack(); r.squeeze = false;
        Go(60, true);
        r.server.clip--; r.shot = true; Go(120, true);
        CHECK(13 == r.server.clip && 0 == r.hand.Held() && 0 == wrong);
        // One that does not listen is told a few times, and the hand's number holds.
        r.Rack(); r.squeeze = false; lines = 0;
        Go(90 * 12, false);
        CHECK(lines <= 6 && 13 == r.server.clip && 12 == r.Really());
        CHECK(!call.Waits(r.now));
    }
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
    full.known = false; full.server.size = 20; full.server.clip = 20;
    full.Frame(true);
    CHECK((full.Frames(400) & kEventRefused) && full.hand.CanFire());
}

static void TestCount() {
    check::Case("the belt counts what the hands do, and ends where CS2 does");
    {
        Rig r(7);
        r.Frames(3); CHECK(3 == r.Left());
        r.Take(); CHECK(2 == r.Left());                                  // in the hand
        r.f = -0.6f; CHECK((r.Grab() & kEventDrop) && 3 == r.Left());    // let go of
        r.Take(); r.pouch = true; CHECK((r.Grab() & kEventDrop) && 3 == r.Left()); r.pouch = false;     // put back
        r.Frame(true); r.Frames(5); CHECK(3 == r.Left());                // the old one is out
        r.Take(); r.Load(); CHECK(2 == r.Left() && 3 == r.server.reserve);
        r.Cock(); CHECK(2 == r.Left());
        r.Frames(300); CHECK(2 == r.Left() && 2 == r.server.reserve && 30 == r.server.clip);
    }
    check::Case("a slow hand: CS2 has counted the one still on the belt");
    {
        Rig r(7);
        r.Frame(true); r.Frames(300);
        CHECK(2 == r.server.reserve && 3 == r.Left());
        r.Take(); CHECK(2 == r.Left());
        r.f = -0.6f; r.Grab(); CHECK(3 == r.Left());
        r.Take(); r.Load(); CHECK(2 == r.Left());
        r.Cock(); r.Frames(10); CHECK(2 == r.Left() && r.hand.CanFire());
    }
    check::Case("until there are none, and not one more");
    {
        Rig r(9);
        int put = 0;
        for (int i = 0; i < 6; i++) {
            r.server.clip = 1;
            r.Frame(true);
            if (!(r.Take() & kEventTake)) continue;
            if (r.Load() & kEventLoad) put++;
            r.Cock(); r.Frames(300);
        }
        CHECK(2 == put && 0 == r.server.reserve && 0 == r.Left() && 1 == r.server.clip && r.hand.CanFire());
    }
    check::Case("put in by hand, and CS2 broke its own off: it is asked again");
    {
        Rig r(7);
        r.Frame(true); r.Take(); r.Load(); r.Cock();
        const Server ak = r.server;
        r.weapon = 78; r.gun = GunByIndex(4); r.server.Fill(4); r.Frames(30);
        CHECK(3 == r.Left() && r.hand.CanFire());
        r.weapon = 77; r.gun = GunByIndex(7); r.server = ak; r.server.reloading = false; r.Frames(20);
        CHECK(2 == r.Left());
        r.Frames(300);
        CHECK(30 == r.server.clip && 2 == r.server.reserve && 2 == r.Left());
        // And if CS2 will not have it, the magazine is on the belt.
        Rig n(7);
        n.Frame(true); n.Take(); n.Load(); n.Cock();
        n.server.reloading = false; n.server.size = 0; n.Frames(700);
        CHECK(15 == n.server.clip && 3 == n.server.reserve && 3 == n.Left() && n.hand.CanFire());
    }
    check::Case("a new round fills everything up");
    {
        Rig r(7);
        r.server.reserve = 1;
        r.Frame(true); r.Frames(300); CHECK(1 == r.Left());
        r.server.clip = 30; r.server.reserve = 3; r.Frames(2);
        CHECK(3 == r.Left() && r.hand.CanFire());
    }
    check::Case("endless, and not known");
    {
        Rig r(7);
        r.server.endless = true;
        for (int i = 0; i < 5; i++) { r.server.clip = 5; r.Frame(true); r.Take(); CHECK(r.Load() & kEventLoad); r.Cock(); r.Frames(300); CHECK(30 == r.server.clip && 3 == r.Left() && r.hand.CanFire()); }
        Rig u(7);
        u.server.reserve = 3;
        CHECK(-1 == u.hand.Left(-1, u.gun));
    }
    check::Case("anything at all in any order: never below none, never above what fits, never apart from CS2");
    unsigned seed = 1;
    auto Dice = [&seed](int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); };
    int loads = 0, wrong = 0, stuck = 0, handed = 0;
    for (int run = 0; run < 1500; run++) {
        const int kinds[2] = { 0 == run % 3 ? 35 : (0 == run % 2 ? 7 : 16), 0 == run % 5 ? 64 : 4 };
        Rig r(kinds[0]);
        Server guns[2]; guns[0].Fill(kinds[0]); guns[1].Fill(kinds[1]);
        int on = 0;
        r.server = guns[0];
        r.own = 0 == run % 4;
        for (int step = 0; step < 60; step++) {
            switch (Dice(10)) {
            case 0: r.Frame(true); break;
            case 1: r.Take(); break;
            case 2: if (r.Load() & kEventLoad) loads++; break;
            case 3: r.Cock(); break;
            case 4: r.f = -0.6f; r.Grab(); break;
            case 5: r.Frames(1 + Dice(280)); break;
            case 6: if (r.hand.CanFire() && !r.server.reloading && r.server.clip > 0) { r.server.clip -= 1 + Dice(r.server.clip); r.Frame(); } break;
            case 7: r.server.Switch(); guns[on] = r.server; on ^= 1; r.server = guns[on]; r.gun = GunByIndex(kinds[on]); r.weapon = 77 + (unsigned)on; r.Frames(3); break;
            case 8: if (0 == Dice(4)) { r.server.Fill(kinds[on]); r.Frames(2); } break;
            case 9: for (int i = Dice(12); i >= 0; i--) r.Rack(); r.squeeze = false; r.Frames(1); break;
            }
            if (r.Really() < 0) wrong++;
            const int left = r.Left(), most = AmmoFor(r.gun).spare;
            if (left < 0 || left > most) wrong++;
        }
        // Left alone for a while with an empty hand, and finished if something is half done.
        if (r.hand.inHand) { r.f = -0.6f; r.Grab(); }
        r.Frames(700);
        bool none = false;                  // CS2 has one more than there really are, and it stays out
        if (kEmpty == r.hand.StepNow()) { if (r.Take() & kEventTake) { r.Load(); handed++; } else if (0 != r.Left()) stuck++; else none = true; }
        if (kUncocked == r.hand.StepNow()) r.Cock();
        r.Frames(700);
        if (r.Left() != (r.server.reserve > r.hand.Owed() ? r.server.reserve - r.hand.Owed() : 0) || (!r.hand.CanFire() && !(r.hand.Emptied() && (0 == r.Left() || kFeedShells == r.gun->feed)) && !none)) wrong++;
    }
    printf("  %d loaded, %d finished by hand, %d wrong, %d stuck\n", loads, handed, wrong, stuck);
    CHECK(0 == wrong); CHECK(0 == stuck); CHECK(loads > 1000 && handed > 300);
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

    check::Case("the radio and the grenade under it: a hand a few centimetres off still gets what it reaches for");
    for (int body = 0; body < 2; body++) for (float yaw = -160.0f; yaw < 180.0f; yaw += 80.0f) {
        Spots spots;
        SpotsOf(eyes, yaw, 0.62f, spots);
        for (int s = 0; s < kSlotCount; s++) ToRoom(SlotPlace(s, 0.62f, 1 == body), eyes, yaw, spots.slot[s]);
        ToRoom(RadioPlace(0.62f, 1 == body), eyes, yaw, spots.radio);
        for (int x = -2; x <= 2; x++) for (int y = -2; y <= 2; y++) for (int z = -2; z <= 2; z++) {
            const float off[3] = { 0.025f * (float)x, 0.025f * (float)y, 0.025f * (float)z };
            if (off[0] * off[0] + off[1] * off[1] + off[2] * off[2] > 0.0026f) continue;       // up to 5 cm
            float r[3];
            for (int k = 0; k < 3; k++) r[k] = spots.radio[k] + off[k];
            for (int now = kSlotNone; now <= kSlotFire; now++) { const int got = SlotAt(r, spots, all, now, true); CHECK(got < kSlotHe || got > kSlotFire); }
            CHECK(AtRadio(r, spots, all, 0.13f));
            for (int s = kSlotHe; s <= kSlotFire; s++) {
                float g[3];
                for (int k = 0; k < 3; k++) g[k] = spots.slot[s][k] + off[k];
                CHECK(!AtRadio(g, spots, all, 0.13f));
                CHECK(kSlotNone != SlotAt(g, spots, all, kSlotNone, true));
                if (kSlotHe != s) continue;
                CHECK(kSlotHe == SlotAt(g, spots, 1u << kSlotHe, kSlotNone, true));
            }
        }
        CHECK(AtRadio(spots.slot[kSlotHe], spots, 0, 0.13f));        // with that grenade gone, all round it is the radio's
    }

    check::Case("half way between two, it stays with the one it was at");
    {
        float a[3], b[3], mid[3];
        ToRoom(SlotPlace(kSlotHe, 0.62f), eyes, 0.0f, a); ToRoom(SlotPlace(kSlotFlash, 0.62f), eyes, 0.0f, b);
        for (int k = 0; k < 3; k++) mid[k] = 0.5f * (a[k] + b[k]);
        CHECK(kSlotHe == SlotAt(mid, eyes, 0.0f, 0.62f, all, kSlotHe) && kSlotFlash == SlotAt(mid, eyes, 0.0f, 0.62f, all, kSlotFlash));
        CHECK(kSlotFlash == SlotAt(b, eyes, 0.0f, 0.62f, all, kSlotHe));
    }

    check::Case("put back where it came from, muzzle down, and something else comes out");
    for (int s = 0; s < kSlotCount; s++) {
        ToRoom(SlotPlace(s, 0.62f), eyes, 20.0f, at);
        CHECK(PutsBack(s, at, eyes, 20.0f, 0.62f, 70.0f));
        CHECK(!PutsBack(s, at, eyes, 20.0f, 0.62f, 5.0f));              // fired from the hip
        const int next = AfterPutBack(s, all & ~(1u << s));
        CHECK(next != s && kSlotNone != next && SlotCommand(next));
    }
    CHECK(!PutsBack(kSlotNone, at, eyes, 20.0f, 0.62f, 70.0f) && kSlotNone == AfterPutBack(kSlotKnife, 0));
    CHECK(kSlotKnife == AfterPutBack(kSlotPrimary, all) && kSlotPrimary == AfterPutBack(kSlotHe, all) && kSlotPistol == AfterPutBack(kSlotBomb, all & ~1u));

    check::Case("looking down at the belt, or aside, does not move it");
    for (float body = -90.0f; body <= 90.0f; body += 90.0f) for (float look = 0.0f; look <= 75.0f; look += 25.0f) for (float aside = -40.0f; aside <= 40.0f; aside += 40.0f) {
        // A neck that stays where it is.
        const float neck[3] = { 0.1f, 1.5f, -0.3f }, y = (body + aside) * 3.14159265f / 360.0f, x = -look * 3.14159265f / 360.0f;
        const float q[4] = { cosf(y) * sinf(x), sinf(y) * cosf(x), -sinf(y) * sinf(x), cosf(y) * cosf(x) };
        const float a = (body + aside) * 3.14159265f / 180.0f, l = -look * 3.14159265f / 180.0f, up = 0.09f, ahead = 0.09f;
        const float flat = ahead * cosf(l) - up * sinf(l), high = up * cosf(l) + ahead * sinf(l);
        const float e[3] = { neck[0] - sinf(a) * flat, neck[1] + high, neck[2] - cosf(a) * flat };
        float out[3];
        BodyEyes(e, q, body, out);
        const float b = body * 3.14159265f / 180.0f;
        const float still[3] = { neck[0] - sinf(b) * ahead, neck[1] + up, neck[2] - cosf(b) * ahead };
        CHECK(Distance(out, still) < 0.002f);
    }

    check::Case("a hand holding a gun up to aim is nowhere near a slot");
    const float aiming[3] = { 0.45f, 1.42f, -0.6f };
    CHECK(kSlotNone == SlotAt(aiming, eyes, 0.0f, 0.62f, all));

    check::Case("the body follows a turn and not a glance");
    BodyYaw b;
    b.Step(0.0f, 0.0f, 0.01f);
    for (int i = 0; i < 50; i++) b.Step(30.0f, 0.0f, 0.01f);
    CHECK(fabsf(b.yaw) < 6.0f);
    const float was = b.yaw;
    for (int i = 0; i < 200; i++) b.Step(60.0f, -60.0f, 0.01f);
    CHECK(was == b.yaw);
    for (int i = 0; i < 1000; i++) b.Step(40.0f, 0.0f, 0.01f);           // and stays there: that is the body
    CHECK(fabsf(b.yaw - 40.0f) < 13.0f);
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
    TestWaste();
    TestClipCall();
    TestUnknown();
    TestCount();
    TestBelt();
    TestInGun();
    TestLeftHanging();

}
CHECK_MAIN()
