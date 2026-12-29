// The weapon in the hand, drawn by the mod itself. Part of MirvVrXr.cpp, included inside its
// anonymous namespace.
//
// CS2 holds a first person gun where it looks right on a monitor: beside a camera, at the end of
// its own arms, bobbing as they walk. Moving that into a hand can only be done by a guess, a
// different one for every gun, and its slide and its magazine cannot be moved at all. So the gun
// is drawn here, with CS2's own model where it can be read, its grip in the hand; and what CS2
// draws of it is left out of the picture. All that fires, hits and counts stays CS2's.

MirvVrGear::GunPlaces g_Places;              // of the weapon in the hand; see UpdateTheGun
bool g_PlacesKnown = false;
float g_SlideBack = 0.0f;                    // how far back its slide is seen, metres
float g_LeftSlideBack = 0.0f;                // and that of the left one of a pair

bool IsDual(const AfxVrBody::Gun * gun) { return gun && 2 == gun->index; }
AfxVrPair::Rounds g_PairRounds;              // what each of the Dual Berettas has left
// CS2 opens both while it reloads them, and each stays open once it is empty.
bool PairOpen(int gun) { return (g_Facts.reloadingKnown && g_Facts.reloading) || (g_PairRounds.Known() && 0 == g_PairRounds.In(gun)); }

// Whether CS2's own gun can be left out, going by whether it lately was: see OwnArms.
bool g_GunGiven = false;
bool VrGun() {
    if (!g_Settings.vrGun || kAimHand != g_AimMethod || !g_Facts.valid || !g_Facts.alive || !g_Facts.weapon[0]) return false;
    return g_PlacesKnown && !g_GunGiven;
}
void WatchTheHiding() {
    static unsigned was = 0, none = 0;
    static double since = 0.0;
    const double now = NowSeconds();
    const unsigned count = g_AfxVrHidden.guns.load(std::memory_order_relaxed);
    const bool wanted = 0 != g_AfxVrHidden.gun.load(std::memory_order_relaxed) && !g_Mode.sheet && !g_Facts.scoped && g_PlayFrameBody;
    if (count != was) {
        was = count;
        none = 0;
        since = now;
        if (g_GunGiven) { g_GunGiven = false; advancedfx::Message("AFXVR: CS2's own gun is found again, so the one in your hand is the mod's.\n"); }
        return;
    }
    if (!wanted) { none = 0; since = now; return; }
    if (++none > 90 && now - since > 3.0 && !g_GunGiven) {
        g_GunGiven = true;
        advancedfx::Message("AFXVR: CS2's own gun cannot be left out of the picture in this version, so that one is moved to your hand instead.\n");
    }
}

// The turn of what is in the right hand. A gun points; a knife goes on along the fist, leaning
// ahead; anything thrown stands upright in it.
XrQuaternionf HeldTurn() {
    const AfxVrBody::Gun * gun = GunInHand();
    const XrQuaternionf & grip = g_HandPose[1].orientation;
    if (gun && AfxVrBody::kSlotKnife == gun->slot) return QuatMul(grip, QuatAxisAngle(1.0f, 0.0f, 0.0f, -MirvVrFigure::kKnifeLean));
    if (AfxVrBody::IsThrown(gun)) return QuatMul(grip, QuatAxisAngle(1.0f, 0.0f, 0.0f, -1.5707963f));
    return TiltedAim(g_AimPose[1].orientation);
}

// How high the eye is over the hand when it looks along the sights.
float SightsUp() {
    if (VrGun() && AfxVrHold::kNone != KindInHand()) {
        const float up = g_Places.sights - g_Places.grip[1];
        if (up > 0.03f && up < 0.20f) return up;
    }
    return AfxVrHold::kPistol == KindInHand() ? 0.075f : 0.100f;
}

// Once a frame, before anything asks where a part of the gun is.
void UpdateTheGun() {
    const AfxVrBody::Gun * gun = g_Facts.valid && g_Facts.alive && g_Facts.weapon[0] ? AfxVrBody::GunByIndex(g_Facts.item) : nullptr;
    g_PlacesKnown = false;
    if (!gun) { g_GunNow = AfxVrBody::Gun(); return; }
    g_GunNow = *gun;
    MirvVrProps::UseWeapon(g_Facts.item, g_Facts.weaponModel, g_Facts.weaponShown);
    MirvVrGear::GunPlaces places;
    if (!g_Settings.vrGun || !MirvVrProps::PlacesOf(g_Facts.item, places)) return;
    g_Places = places;
    g_PlacesKnown = true;
    if (g_GunGiven || AfxVrBody::kFeedNone == gun->feed) return;
    const auto from = [&places](const float p[3], float & forward, float & up, float & right) { forward = places.grip[2] - p[2]; up = p[1] - places.grip[1]; right = p[0] - places.grip[0]; };
    float right = 0.0f;
    from(places.magazine, g_GunNow.loadForward, g_GunNow.loadUp, right);
    from(places.slide, g_GunNow.cockForward, g_GunNow.cockUp, right);
    g_GunNow.cockRight = AfxVrBody::IsPump(gun) || fabsf(right) < 0.008f ? 0.0f : right;
}

// The jolt of a shot, as it is seen. Only the picture: where the shots go is the hand's and CS2's
// affair, and this has died away before the next one matters.
void Jolt(double at, float & back, float & up) {
    const float t = (float)(NowSeconds() - at);
    back = up = 0.0f;
    if (!(t >= 0.0f && t < 0.25f)) return;
    const AfxVrHold::Kind kind = KindInHand();
    const float much = (AfxVrHold::kPistol == kind || IsDual(GunInHand()) ? 1.0f : AfxVrHold::kSmg == kind ? 0.6f : AfxVrHold::kShotgun == kind || AfxVrHold::kSniper == kind ? 1.8f : 0.9f) * (g_Hold.both ? 0.7f : 1.0f);
    const float shape = t < 0.018f ? t / 0.018f : expf(-(t - 0.018f) * 22.0f);
    back = 0.012f * much * shape;
    up = 0.035f * much * shape;
}

// The gun in a hand as it is seen: turned, and where the middle of the hand on its grip is.
XrPosef GunSeen(int hand) {
    XrPosef p;
    p.orientation = AimOfGun(hand, g_AimPose[hand].orientation);
    p.position = g_HandPose[hand].position;
    if (1 == hand && g_SteadyLive && NowSeconds() - g_LastKickAt <= 0.7) {
        // CS2's own kick, which the hand has to hold against.
        p.orientation = QuatMul(QuatMul(p.orientation, QuatAxisAngle(0.0f, 1.0f, 0.0f, g_SteadyYaw.kick * (float)(M_PI / 180.0))), QuatAxisAngle(1.0f, 0.0f, 0.0f, -g_SteadyPitch.kick * (float)(M_PI / 180.0)));
    }
    float back, up;
    Jolt(hand ? g_ShotAt : g_LeftShotAt, back, up);
    if (back > 0.0f) {
        p.orientation = QuatMul(p.orientation, QuatAxisAngle(1.0f, 0.0f, 0.0f, up));
        const XrVector3f b = Turned(p.orientation, 0.0f, 0.0f, back);
        p.position.x += b.x; p.position.y += b.y; p.position.z += b.z;
    }
    return p;
}

// How far a slide or a bolt goes back, and whether a shot moves it by itself.
float SlideTravel(const AfxVrBody::Gun * gun) {
    if (AfxVrBody::IsPump(gun)) return 0.085f;
    if (gun->length < 0.30f) return 64 == gun->index ? 0.0f : 0.030f;
    return gun->everyShot ? 0.075f : 0.065f;
}
bool SlideCycles(const AfxVrBody::Gun * gun) { return gun->length < 0.30f ? 64 != gun->index && 30 != gun->index : 7 == gun->index || 13 == gun->index || 39 == gun->index || 25 == gun->index; }

void SlideTo(float & back, float want, float dt) {
    if (want >= back) back = want;
    else back += (want - back) * (1.0f - expf(-dt * 45.0f));
    if (back < 0.0005f && 0.0f == want) back = 0.0f;
}

void MoveTheSlide(const AfxVrBody::Gun * gun, int step, bool byHand, float dt) {
    float want = 0.0f;
    const float travel = SlideTravel(gun);
    if (IsDual(gun)) {
        SlideTo(g_LeftSlideBack, PairOpen(AfxVrPair::kLeft) ? travel * 0.9f : 0.0f, dt);
        SlideTo(g_SlideBack, PairOpen(AfxVrPair::kRight) ? travel * 0.9f : 0.0f, dt);
        return;
    }
    g_LeftSlideBack = 0.0f;
    if (byHand && g_Reload.gripping) want = g_Reload.gripBack;
    else if (byHand && g_Reload.riding) want = g_Reload.rideBack;
    // An empty pistol stays open until it has been loaded and let go.
    else if (gun->length < 0.30f && SlideCycles(gun) && AfxVrBody::kReady != step && (0 == g_Facts.clip || AfxVrBody::kUncocked == step)) want = travel * 0.9f;
    want = want < 0.0f ? 0.0f : want > travel ? travel : want;
    if (byHand && g_Reload.gripping) g_SlideBack = want;
    SlideTo(g_SlideBack, want, dt);
}

// One gun, its grip in a hand.
MirvVrProps::Item * AddGun(int hand, bool noMagazine, float slide) {
    const XrPosef p = GunSeen(hand);
    const XrVector3f off = Turned(p.orientation, -g_Places.grip[0], -g_Places.grip[1], -g_Places.grip[2]);
    const XrVector3f at = { p.position.x + off.x, p.position.y + off.y, p.position.z + off.z };
    MirvVrProps::Item * item = AddItem(MirvVrGear::kWeapon + g_Facts.item, at, p.orientation, 1.0f);
    if (!item) return nullptr;
    item->noMagazine = noMagazine;
    // The slide of a fired gun is back and home again before it is seen twice.
    const float t = (float)(NowSeconds() - (hand ? g_ShotAt : g_LeftShotAt));
    const AfxVrBody::Gun * gun = GunInHand();
    if (SlideCycles(gun) && t >= 0.0f && t < 0.075f) { const float s = SlideTravel(gun) * (t < 0.030f ? 1.0f : 1.0f - (t - 0.030f) / 0.045f); if (s > slide) slide = s; }
    item->slide = slide;

    // The flash, for as long as a frame or three, never the same twice.
    if (t >= 0.0f && t < 0.040f && 23 != gun->index && 60 != gun->index && 61 != gun->index && 31 != gun->index) {
        const float * m = g_Places.muzzle;
        const XrVector3f d = Turned(p.orientation, m[0], m[1], m[2]);
        const XrVector3f where = { at.x + d.x, at.y + d.y, at.z + d.z };
        const float big = (gun->length < 0.30f ? 1.5f : 2.3f) * (1.0f - 12.0f * t), some = 0.85f + 0.1f * (float)(g_Scene.stamp % 4);
        for (int i = 0; i < 2; i++) {
            if (MirvVrProps::Item * f = AddItem(MirvVrGear::kFlame, where, QuatMul(p.orientation, QuatMul(QuatAxisAngle(0.0f, 0.0f, 1.0f, 1.3f * (float)(g_Scene.stamp % 5)), QuatAxisAngle(1.0f, 0.0f, 0.0f, -1.5707963f))), i ? 1.0f : 0.6f)) {
                f->size[0] = f->size[2] = big * some * (i ? 0.7f : 1.3f);
                f->size[1] = big * (i ? 1.2f : 1.9f);
                if (i) { f->tint[1] = 1.8f; f->tint[2] = 2.4f; }
            }
        }
    }
    return item;
}

// The size of a thrown thing, for the hand that closes round it: its body, without its lever.
MirvVrFigure::V3 ThrownHalf(int item) {
    using MirvVrFigure::Vec;
    switch (item) {
    case 44: return Vec(0.0305f, 0.040f, 0.0305f);
    case 43: return Vec(0.0205f, 0.058f, 0.0205f);
    case 46: return Vec(0.0320f, 0.095f, 0.0320f);
    default: return Vec(0.0285f, 0.066f, 0.0285f);
    }
}
// Everything in the right hand that is no gun.
void AddHeld() {
    const AfxVrBody::Gun * gun = GunInHand();
    if (!gun || !VrGun()) return;
    const XrQuaternionf turn = HeldTurn();
    XrVector3f at = g_HandPose[1].position;
    if (AfxVrBody::kSlotKnife == gun->slot) {
        const XrVector3f off = Turned(turn, -g_Places.grip[0], -g_Places.grip[1] - 0.008f, -g_Places.grip[2]);
        at.x += off.x; at.y += off.y; at.z += off.z;
        AddItem(MirvVrGear::kWeapon + g_Facts.item, at, turn, 1.0f);
    } else if (AfxVrBody::IsThrown(gun)) {
        const MirvVrFigure::V3 p = MirvVrFigure::ThrownAt(ThrownHalf(gun->index));
        const XrVector3f off = Turned(g_HandPose[1].orientation, p.z, -p.y, -p.x);
        at.x += off.x; at.y += off.y; at.z += off.z;
        AddItem(MirvVrGear::kWeapon + g_Facts.item, at, turn, 1.0f);
    } else if (AfxVrBody::kSlotBomb == gun->slot) {
        // Under its keys, on end, its face to whoever holds it.
        const XrPosef pad = BombInHand();
        float half[3] = { 0.095f, 0.054f, 0.030f };
        MirvVrProps::HalfSize(MirvVrGear::kWeapon + 49, half);
        const XrVector3f off = Turned(pad.orientation, 0.0f, 0.0f, -half[2] - 0.001f);
        at = { pad.position.x + off.x, pad.position.y + off.y, pad.position.z + off.z };
        AddItem(MirvVrGear::kWeapon + 49, at, QuatMul(pad.orientation, QuatMul(QuatAxisAngle(0.0f, 0.0f, 1.0f, 1.5707963f), QuatAxisAngle(0.0f, 1.0f, 0.0f, 3.14159265f))), 1.0f);
    }
}
