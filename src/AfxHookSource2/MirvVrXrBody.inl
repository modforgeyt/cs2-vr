// The belt and the reload, joined to the headset, the game and the picture. The rules are in
// MirvVrBody.h. Part of MirvVrXr.cpp, included inside its anonymous namespace.

AfxVrBody::HandReload g_Reload;
AfxVrBody::GrenadeHands g_Grenade;
AfxVrBomb::Keypad g_Pad;                     // the bomb's; see MirvVrXrBomb.inl
AfxVrBomb::BombHands g_Bomb;
AfxVrBomb::ServerLink g_Link;
AfxVrBomb::HandsTeller g_Teller;
bool g_PadShown = false, g_FingerShown = false, g_NoteInHand = false;
bool g_RightAtBomb = false, g_LeftAtBomb = false;     // a hand is at the lying bomb
XrPosef g_PadPose = {}, g_FingerPose = {}, g_NotePose = {};
float g_PadWidth = 0.12f;
AfxVrBody::BodyYaw g_Body;
MirvVrProps::Scene g_Scene;                  // engine thread; travels with the frame's record
unsigned g_BeltFilled = 0;                   // which slots have something in them
int g_BeltItem[AfxVrBody::kSlotCount] = {};
int g_HandAtSlot = AfxVrBody::kSlotNone;     // what the right hand is reaching for
bool g_HandAtPouch = false;                  // and whether the left one is at the magazines
bool g_RightTaken = false, g_LeftTaken = false;     // this squeeze was for the belt or the gun
bool g_PrevRightSqueeze = false, g_PrevLeftSqueeze = false;
// A button that was held back has to come up once before it counts again.
struct HeldBack { bool locked = false, was = false; };
HeldBack g_TriggerBack, g_OtherFireBack;
double g_LeftSeenAt = -100.0;
const double kLeftGoneSeconds = 2.0;
bool g_ShotNow = false;                      // set by FeelTheGame, for a bolt worked by hand

// The line of words over a slot or the gun.
std::string g_HintText;
XrPosef g_HintPose = {};
double g_HintUntil = 0.0;
std::string g_HintOnce;                      // said for a moment, ahead of the standing advice

// A magazine that has been let go of.
struct Falling { bool on = false; float at[3] = {}, speed[3] = {}; XrQuaternionf turn = {}; double since = 0.0; int feed = 0; float length = 0.0f; };
Falling g_Falling[4];

const AfxVrBody::Gun * GunInHand() {
    if (!g_Facts.valid || !g_Facts.alive || !g_Facts.weapon[0]) return nullptr;
    return AfxVrBody::GunByIndex(g_Facts.item);
}

bool BeltWorks() {
    return g_Settings.belt && g_Facts.valid && g_Facts.alive && g_Facts.carriedCount > 0 && g_AimMethod == kAimHand;
}

// Not seen by the base stations for a while. A controller that is switched off or flat can go
// on being reported where it was last, and a gun must not wait for it.
bool LeftHandGone() { return NowSeconds() - g_LeftSeenAt > kLeftGoneSeconds; }

// Without a left hand to do it, or a gun the mod knows, the button reloads as it always did.
bool HandReloadWorks() {
    const AfxVrBody::Gun * gun = GunInHand();
    return g_Settings.handReload && gun && AfxVrBody::kFeedNone != gun->feed && g_Facts.clip >= 0
        && g_AimMethod == kAimHand && !LeftHandGone();
}

// The same for a grenade: without a left hand the trigger throws it as it always did.
bool GrenadeByHand() {
    return g_Settings.grenadeByHand && AfxVrBody::IsThrown(GunInHand()) && g_AimMethod == kAimHand && !LeftHandGone();
}

XrPosef HeadNow(bool & valid) {
    std::lock_guard<std::mutex> lock(g_ViewMutex);
    valid = g_ViewsValid;
    return valid ? MiddleOf(g_Views) : XrPosef();
}

// Planting by hand: a terrorist with a left hand to type with.
bool BombByHand() {
    return g_Settings.bombByHand && g_Facts.valid && g_Facts.alive && 2 == g_Facts.team && g_AimMethod == kAimHand && !LeftHandGone();
}
bool HoldingBomb() { return GunInHand() && AfxVrBody::kSlotBomb == GunInHand()->slot; }
bool CarryingBomb() {
    for (int i = 0; i < g_Facts.carriedCount; i++) if (49 == g_Facts.carried[i]) return true;
    return false;
}
// When the note with the code hangs on the belt: behind the left hip, past the magazines.
bool NoteOnBelt() { return BombByHand() && (HoldingBomb() || g_Facts.bombLying); }
AfxVrBody::Place NotePlace() { return AfxVrBody::OnBelt(-124.0f, 0.24f, g_Settings.beltDown * 0.01f, 0.03f); }
bool g_HandAtNote = false;

void SayOnce(const char * text, double seconds = 1.6) {
    g_HintOnce = text;
    g_HintUntil = NowSeconds() + seconds;
}

XrVector3f Turned(const XrQuaternionf & q, float x, float y, float z) {
    XrVector3f v;
    AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, x, y, z, v.x, v.y, v.z);
    return v;
}

// A point on the gun, in the room. The player's own adjustment of the gun moves it along.
XrVector3f OnGun(float forward, float up, float right) {
    const float inch = 0.0254f;
    const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
    XrVector3f v = Turned(q, right + g_Settings.gunRight * inch, up + g_Settings.gunUp * inch, -(forward + g_Settings.gunForward * inch));
    v.x += g_HandPose[1].position.x; v.y += g_HandPose[1].position.y; v.z += g_HandPose[1].position.z;
    return v;
}

void LetFall(const XrVector3f & at, const XrQuaternionf & turn, const AfxVrBody::Gun * gun) {
    int oldest = 0;
    for (int i = 0; i < 4; i++) { if (!g_Falling[i].on) { oldest = i; break; } if (g_Falling[i].since < g_Falling[oldest].since) oldest = i; }
    Falling & f = g_Falling[oldest];
    f = Falling();
    f.on = true;
    f.at[0] = at.x; f.at[1] = at.y; f.at[2] = at.z;
    f.turn = turn;
    f.since = NowSeconds();
    f.feed = gun ? gun->feed : AfxVrBody::kFeedMagazine;
    f.length = gun ? gun->length : 0.5f;
}

void StopBody() {
    g_RightTaken = g_LeftTaken = false;
    g_PrevRightSqueeze = g_PrevLeftSqueeze = false;
    g_TriggerBack.locked = g_OtherFireBack.locked = true;
    g_Reload.LetGo();
    g_Grenade.LetGo();
    g_HandAtSlot = AfxVrBody::kSlotNone;
    g_HandAtPouch = false;
}

// Once a frame while playing, before the buttons: what each hand is at, and what its squeeze
// was for. `eject` is the right stick, clicked.
void HandsOnBody(float dt, bool eject) {
    using namespace AfxVrBody;
    const double now = NowSeconds();
    if (g_HandValid[0] && g_LeftTracked) g_LeftSeenAt = now;

    static bool wasAlive = false;
    const bool alive = g_Facts.valid && g_Facts.alive;
    if (alive && !wasAlive) { g_Reload.Reset(); g_Grenade.Reset(); }     // a new life, and new guns
    wasAlive = alive;

    XrPosef head;
    {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        if (!g_ViewsValid) return;
        head = MiddleOf(g_Views);
    }
    float pitch, yaw, roll;
    XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
    g_Body.Step(yaw, -pitch, dt);
    const float eyes[3] = { head.position.x, head.position.y, head.position.z };

    // --- what hangs where ---
    g_BeltFilled = 0;
    if (BeltWorks()) {
        for (int i = 0; i < g_Facts.carriedCount; i++) {
            const Gun * gun = GunByIndex(g_Facts.carried[i]);
            if (!gun || kSlotNone == gun->slot) continue;
            const Gun * held = GunInHand();
            if (held && held->slot == gun->slot && held->slot != kSlotNone) continue;       // it is in the hand
            g_BeltFilled |= 1u << gun->slot;
            g_BeltItem[gun->slot] = gun->index;
        }
    }

    // --- the right hand and the belt ---
    const bool right = g_SoftSqueeze[1].down, left = g_SoftSqueeze[0].down;
    int slot = kSlotNone;
    if (g_HandValid[1] && g_BeltFilled) {
        const float at[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        slot = SlotAt(at, eyes, g_Body.yaw, g_Settings.beltDown * 0.01f, g_BeltFilled);
    }
    if (slot != g_HandAtSlot && kSlotNone != slot && !right) Buzz(1, 0.25f, 12.0f);
    g_HandAtSlot = slot;
    if (right && !g_PrevRightSqueeze) {
        g_RightTaken = kSlotNone != slot;
        if (g_RightTaken) {
            QueueCommand(SlotCommand(slot));
            Buzz(1, 0.7f, 45.0f);
        }
    }
    if (!right) g_RightTaken = false;
    g_PrevRightSqueeze = right;

    // --- the left hand and the note ---
    bool atNote = false;
    if (NoteOnBelt() && g_HandValid[0]) {
        const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
        float note[3], pouch[3];
        ToRoom(NotePlace(), eyes, g_Body.yaw, note);
        ToRoom(PouchPlace(g_Settings.beltDown * 0.01f), eyes, g_Body.yaw, pouch);
        atNote = Distance(at, note) < 0.15f && Distance(at, note) < Distance(at, pouch);
    }
    if (atNote && !g_HandAtNote && !left) Buzz(0, 0.25f, 12.0f);
    g_HandAtNote = atNote;
    const bool grabs = left && !g_PrevLeftSqueeze;
    if (grabs && atNote) { g_NoteInHand = g_LeftTaken = true; Buzz(0, 0.6f, 30.0f); }
    if (!left) g_NoteInHand = false;

    // --- the left hand and the grenade ---
    const Gun * thrown = GrenadeByHand() ? GunInHand() : nullptr;
    bool atPouch = false;
    {
        GrenadeInput in;
        in.now = now;
        in.gun = thrown;
        in.weapon = !thrown ? 0 : g_Facts.weaponId ? g_Facts.weaponId : (unsigned)thrown->index;
        in.handValid = g_HandValid[0] && g_HandValid[1] && g_AimValid[1];
        in.grab = grabs && !g_NoteInHand;
        in.holding = left;
        if (thrown && in.handValid) {
            const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
            if (IsMolotov(thrown)) {
                float pouch[3];
                ToRoom(PouchPlace(g_Settings.beltDown * 0.01f), eyes, g_Body.yaw, pouch);
                in.atPouch = atPouch = Distance(at, pouch) < 0.17f && !atNote;
            }
            const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
            const float from[3] = { grip.x, grip.y, grip.z };
            const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
            const float aim[4] = { q.x, q.y, q.z, q.w };
            InGun(at, from, aim, in.forward, in.up, in.right);
        }
        if (atPouch && !g_HandAtPouch && !left) Buzz(0, 0.25f, 12.0f);
        const int events = g_Grenade.Step(in);
        if (thrown && in.grab) g_LeftTaken = g_Grenade.consumed;
        if (events & kNadeGrip) Buzz(0, 0.4f, 15.0f);
        if (events & kNadePulled) { Buzz(0, 1.0f, 40.0f); Buzz(1, 0.5f, 25.0f); }
        if (events & kNadeLighter) Buzz(0, 0.6f, 30.0f);
        if (events & kNadeLit) { Buzz(0, 0.7f, 60.0f); Buzz(1, 0.7f, 60.0f); }
        if (events & (kNadePulled | kNadeLit)) advancedfx::Message("AFXVR: %s %s by hand\n", thrown->name, events & kNadeLit ? "lit" : "pin pulled");
    }

    // --- the left hand and the gun ---
    const bool byHand = HandReloadWorks();
    if (!byHand) {
        if (!left) g_LeftTaken = false;
        g_PrevLeftSqueeze = left;
        g_HandAtPouch = atPouch;
        const bool over = !g_Settings.handReload || LeftHandGone();
        if (over ? g_Reload.GiveUp() : g_Reload.LetGo()) LetFall(g_HandPose[0].position, g_HandPose[0].orientation, nullptr);
        static bool toldGone = false;
        const bool gone = g_Settings.handReload && LeftHandGone() && GunInHand() && kFeedNone != GunInHand()->feed;
        if (gone && !toldGone) SayOnce("No left controller: click the right stick to reload", 4.0);
        toldGone = gone;
        if (eject) QueueKeyTap('R');
        g_ShotNow = false;
        return;
    }
    const Gun * gun = GunInHand();
    ReloadInput in;
    in.now = now;
    in.gun = gun;
    in.weapon = g_Facts.weaponId ? g_Facts.weaponId : (unsigned)gun->index;
    in.clip = g_Facts.clip;
    in.reserve = g_Facts.reserve;
    in.reloading = g_Facts.reloading;
    in.reloadingKnown = g_Facts.reloadingKnown;
    in.ejectButton = eject;
    in.shot = g_ShotNow;
    in.boltEveryShot = g_Settings.boltEveryShot;
    g_ShotNow = false;
    in.handValid = g_HandValid[0] && g_HandValid[1] && g_AimValid[1];
    in.grab = grabs && !g_NoteInHand;
    in.holding = left;
    if (in.handValid) {
        const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
        float pouch[3];
        ToRoom(PouchPlace(g_Settings.beltDown * 0.01f), eyes, g_Body.yaw, pouch);
        in.atPouch = Distance(at, pouch) < 0.17f && !atNote;
        const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
        const float from[3] = { grip.x, grip.y, grip.z };
        const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
        const float aim[4] = { q.x, q.y, q.z, q.w };
        InGun(at, from, aim, in.forward, in.up, in.right);
    }
    if (in.atPouch && !g_HandAtPouch && !left && !g_Reload.inHand) Buzz(0, 0.25f, 12.0f);
    g_HandAtPouch = in.atPouch;
    g_PrevLeftSqueeze = left;

    if (eject && kFeedShells == gun->feed) SayOnce("Grab a shell at your left hip");

    const int events = g_Reload.Step(in);
    if (in.grab) g_LeftTaken = g_Reload.consumed;
    if (!left) g_LeftTaken = false;

    if (events & kEventAskReload) QueueKeyTap('R');
    if (events & kEventEject) {
        Buzz(1, 0.6f, 30.0f);
        LetFall(OnGun(gun->loadForward, gun->loadUp, 0.0f), g_AimPose[1].orientation, gun);
    }
    if (events & kEventTake) Buzz(0, 0.6f, 30.0f);
    if (events & kEventLoad) { Buzz(0, 1.0f, 40.0f); Buzz(1, 0.5f, 30.0f); }
    if (events & kEventGrip) Buzz(0, 0.4f, 15.0f);
    if (events & kEventCock) { Buzz(0, 1.0f, 50.0f); Buzz(1, 0.7f, 40.0f); }
    if (events & kEventDrop) LetFall(g_HandPose[0].position, g_HandPose[0].orientation, gun);
    if (events & kEventRefused) { Buzz(0, 0.3f, 60.0f); SayOnce(0 == g_Facts.reserve ? "No ammo left" : "It is already full"); }
    if (events) {
        advancedfx::Message("AFXVR: hands on %s:%s%s%s%s%s%s%s  clip %i, reserve %i, CS2 %s\n", gun->name,
            events & kEventEject ? " magazine out" : "", events & kEventTake ? " ammo taken" : "", events & kEventLoad ? " loaded" : "",
            events & kEventCock ? " cocked" : "", events & kEventRefused ? " refused" : "", events & kEventDrop ? " dropped" : "",
            events & kEventAskReload ? " asked CS2" : "", g_Facts.clip, g_Facts.reserve,
            !g_Facts.reloadingKnown ? "not known" : g_Facts.reloading ? "reloading" : "not reloading");
    }
}

// Whether a button that fires may reach the game. A pull that may not says why.
bool FireAllowed(bool pressed, HeldBack & button) {
    const bool may = !HandReloadWorks() || g_Reload.CanFire();
    if (!may) {
        button.locked = true;
        if (pressed && !button.was) Buzz(1, 0.25f, 12.0f);
    } else if (!pressed) {
        button.locked = false;
    }
    button.was = pressed;
    return pressed && may && !button.locked;
}

// --- drawing it -------------------------------------------------------------------------

void AddPart(int shape, const XrVector3f & at, const XrQuaternionf & q, float hx, float hy, float hz, unsigned rgb, float solid) {
    if (g_Scene.count >= MirvVrProps::kMostParts || solid <= 0.02f) return;
    MirvVrProps::Part & p = g_Scene.parts[g_Scene.count++];
    p.shape = shape;
    p.at[0] = at.x; p.at[1] = at.y; p.at[2] = at.z;
    p.turn[0] = q.x; p.turn[1] = q.y; p.turn[2] = q.z; p.turn[3] = q.w;
    p.half[0] = hx; p.half[1] = hy; p.half[2] = hz;
    p.colour[0] = (float)((rgb >> 16) & 255) / 255.0f;
    p.colour[1] = (float)((rgb >> 8) & 255) / 255.0f;
    p.colour[2] = (float)(rgb & 255) / 255.0f;
    p.colour[3] = solid;
}

// A thing made of parts: where its middle is and which way it is turned.
struct Thing {
    XrVector3f at;
    XrQuaternionf turn;
    float solid;
    void Add(int shape, float x, float y, float z, float hx, float hy, float hz, unsigned rgb) const {
        XrVector3f d = Turned(turn, x, y, z);
        const XrVector3f p = { at.x + d.x, at.y + d.y, at.z + d.z };
        AddPart(shape, p, turn, hx, hy, hz, rgb, solid);
    }
    void Box(float x, float y, float z, float hx, float hy, float hz, unsigned rgb) const { Add(MirvVrProps::kBox, x, y, z, hx, hy, hz, rgb); }
    void Tube(float x, float y, float z, float r, float half, unsigned rgb) const { Add(MirvVrProps::kCylinder, x, y, z, r, r, half, rgb); }
};

const unsigned kSteel = 0x3c4148, kDark = 0x23262b, kBrass = 0xc79a3c, kLit = 0x57c7ff;

// What the left hand carries: a magazine, a shell, a box of belted rounds or a loader. Its
// top is up and its rounds point ahead.
void AddAmmo(const Thing & t, int feed, float gunLength, int item, unsigned body) {
    using namespace AfxVrBody;
    switch (feed) {
    case kFeedShells:
        t.Tube(0, 0, 0.0f, 0.011f, 0.030f, 0xb5332c);
        t.Tube(0, 0, 0.026f, 0.0118f, 0.008f, kBrass);
        break;
    case kFeedBelt:
        t.Box(0, -0.02f, 0, 0.040f, 0.050f, 0.060f, 0x4a5239);
        for (int i = 0; i < 4; i++) t.Tube(-0.030f + 0.015f * (float)i, 0.038f, -0.01f, 0.005f, 0.028f, kBrass);
        break;
    case kFeedCylinder:
        t.Tube(0, 0, 0.018f, 0.018f, 0.004f, kDark);
        for (int i = 0; i < 6; i++) { float a = 1.0471976f * (float)i; t.Tube(0.012f * cosf(a), 0.012f * sinf(a), 0, 0.0045f, 0.018f, kBrass); }
        break;
    default:
        if (gunLength < 0.30f) {
            t.Box(0, -0.045f, 0, 0.011f, 0.050f, 0.016f, body);
            t.Box(0, 0.010f, 0, 0.0065f, 0.006f, 0.014f, kBrass);
        } else {
            // Two straight pieces for most, a bent one for the AK's.
            const float lean = 7 == item || 13 == item || 39 == item ? 0.012f : 0.003f;
            t.Box(0, -0.030f, 0, 0.013f, 0.035f, 0.031f, body);
            t.Box(0, -0.092f, -lean, 0.013f, 0.032f, 0.031f, body);
            t.Box(0, 0.012f, 0, 0.007f, 0.007f, 0.026f, kBrass);
        }
        break;
    }
}

// What hangs in a slot, muzzle down. Told apart by size, shape and colour, and by the name
// that comes up when a hand is over it.
void AddHung(const Thing & t, const AfxVrBody::Gun * gun, bool lit) {
    using namespace AfxVrBody;
    const unsigned body = lit ? kLit : kSteel, dark = lit ? 0x2f86b8 : kDark;
    const float n = gun->length;
    switch (gun->slot) {
    case kSlotPrimary:
        t.Box(0, 0, 0, 0.020f, 0.028f, n * 0.28f, body);
        t.Tube(0, 0.008f, -n * 0.40f, 0.010f, n * 0.14f, dark);
        t.Box(0, -0.012f, n * 0.38f, 0.016f, 0.030f, n * 0.11f, dark);
        if (kFeedShells != gun->feed) t.Box(0, -0.065f, -n * 0.05f, 0.012f, 0.045f, 0.028f, dark);
        else t.Tube(0, -0.022f, -n * 0.30f, 0.014f, n * 0.12f, dark);
        if (gun->everyShot && kFeedMagazine == gun->feed && n > 0.6f) t.Tube(0, 0.045f, 0, 0.016f, 0.09f, dark);
        break;
    case kSlotPistol:
        t.Box(0, 0.012f, -n * 0.18f, 0.013f, 0.016f, n * 0.42f, body);
        t.Box(0, -0.045f, n * 0.14f, 0.013f, 0.048f, 0.022f, dark);
        break;
    case kSlotZeus:
        t.Box(0, 0.010f, -0.02f, 0.017f, 0.020f, 0.065f, lit ? kLit : 0xd9b52a);
        t.Box(0, -0.045f, 0.025f, 0.014f, 0.045f, 0.020f, dark);
        break;
    case kSlotKnife:
        t.Box(0, 0, 0.045f, 0.010f, 0.014f, 0.055f, dark);
        t.Box(0, 0, -0.012f, 0.014f, 0.022f, 0.006f, dark);
        t.Box(0, 0, -0.080f, 0.003f, 0.014f, 0.065f, lit ? kLit : 0xb9c0c8);
        break;
    case kSlotBomb:
        t.Box(0, 0, 0, 0.075f, 0.045f, 0.022f, lit ? kLit : 0x6b5f45);
        t.Box(0, 0.010f, 0.024f, 0.030f, 0.022f, 0.004f, dark);
        t.Box(0, 0.020f, 0.029f, 0.022f, 0.006f, 0.002f, 0xd03a2e);
        break;
    default: {
        const unsigned colours[] = { 0x4d5d3a, 0x7f8891, 0x5f6f86, 0x8a6f3c, 0xb0552c };      // HE, flash, smoke, decoy, fire
        const unsigned c = lit ? kLit : colours[AfxVrSettings::ClampInt(gun->slot - kSlotHe, 0, 4)];
        const XrQuaternionf up = QuatMul(t.turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.5707963f));
        Thing u = { t.at, up, t.solid };
        u.Tube(0, 0, 0, kSlotHe == gun->slot ? 0.030f : 0.023f, kSlotHe == gun->slot ? 0.034f : 0.050f, c);
        t.Box(0, kSlotHe == gun->slot ? 0.045f : 0.060f, 0, 0.010f, 0.012f, 0.010f, dark);
        break;
    }
    }
}

// A ring to put a finger through, and the pin on it.
void AddPin(const Thing & t, unsigned rgb) {
    for (int i = 0; i < 8; i++) {
        const float a = 0.7853982f * (float)i;
        t.Box(0.016f * cosf(a), 0.016f * sinf(a), 0, 0.0055f, 0.0055f, 0.0025f, rgb);
    }
    t.Tube(0, -0.016f, -0.020f, 0.0025f, 0.018f, rgb);
}

void AddFlame(const Thing & t, float size, float now) {
    const float flicker = 1.0f + 0.15f * sinf(now * 31.0f) + 0.10f * sinf(now * 47.0f);
    t.Box(0, 0.008f * size, 0, 0.007f * size, 0.011f * size * flicker, 0.007f * size, 0xff8a1f);
    t.Box(0, 0.020f * size, 0, 0.004f * size, 0.010f * size * flicker, 0.004f * size, 0xffd75a);
}

void AddLighter(const Thing & t, bool burning, unsigned body) {
    t.Box(0, 0, 0, 0.012f, 0.026f, 0.007f, body);
    t.Box(0, 0.031f, 0, 0.009f, 0.006f, 0.006f, kBrass);
    if (!burning) return;
    const XrVector3f d = Turned(t.turn, 0.0f, 0.038f, 0.0f);
    const Thing top = { { t.at.x + d.x, t.at.y + d.y, t.at.z + d.z }, t.turn, t.solid };
    AddFlame(top, 1.0f, (float)NowSeconds());
}

XrQuaternionf Yawed(float degrees) { return QuatAxisAngle(0.0f, 1.0f, 0.0f, degrees * (float)(M_PI / 180.0)); }

// Everything that is on the body and in the left hand this frame, and the words that go
// with it.
void EngineThread_BuildBody(const XrPosef & head, float dt) {
    using namespace AfxVrBody;
    g_Scene.count = 0;
    g_HintText.clear();
    const double now = NowSeconds();
    const bool playing = AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet && g_Facts.valid && g_Facts.alive;
    if (!playing) { g_Body.valid = false; for (int i = 0; i < 4; i++) g_Falling[i].on = false; return; }

    float pitch, yaw, roll;
    XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
    const float eyes[3] = { head.position.x, head.position.y, head.position.z };
    const float down = g_Settings.beltDown * 0.01f;
    const Gun * gun = GunInHand();
    const bool byHand = HandReloadWorks() && g_HandValid[0] && g_HandValid[1];
    const int step = byHand ? g_Reload.StepNow() : kReady;
    const Gun * thrown = GrenadeByHand() && g_HandValid[0] && g_HandValid[1] ? gun : nullptr;
    const bool wantsLighter = IsMolotov(thrown) && !g_Grenade.armed && !g_Grenade.lighter;

    // --- the belt ---
    // There when it is looked at or reached for and out of the way otherwise.
    static float shown = 0.0f;
    bool wanted = pitch > 25.0f || kSlotNone != g_HandAtSlot || g_HandAtPouch || (kEmpty == step && !g_Reload.inHand) || wantsLighter;
    if (g_HandValid[1]) {
        const float at[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        for (int s = 0; s < kSlotCount && !wanted; s++) {
            float place[3];
            if (0 == (g_BeltFilled & (1u << s))) continue;
            ToRoom(SlotPlace(s, down), eyes, g_Body.yaw, place);
            wanted = Distance(at, place) < 0.24f;
        }
    }
    shown += (wanted ? 1.0f : -1.0f) * dt * 6.0f;
    shown = shown < 0.0f ? 0.0f : (shown > 1.0f ? 1.0f : shown);

    if (shown > 0.0f && (BeltWorks() || byHand || wantsLighter)) {
        for (int i = 0; i < 9; i++) {
            const float degrees = -120.0f + 30.0f * (float)i;
            float p[3];
            ToRoom(OnBelt(degrees, 0.19f, down, 0.045f), eyes, g_Body.yaw, p);
            const XrVector3f at = { p[0], p[1], p[2] };
            AddPart(MirvVrProps::kBox, at, Yawed(g_Body.yaw - degrees), 0.052f, 0.020f, 0.004f, 0x2b2e26, 0.9f * shown);
        }
        for (int s = 0; s < kSlotCount; s++) {
            const Gun * hung = 0 != (g_BeltFilled & (1u << s)) ? GunByIndex(g_BeltItem[s]) : nullptr;
            if (!hung) continue;
            float p[3];
            const Place place = SlotPlace(s, down);
            ToRoom(place, eyes, g_Body.yaw, p);
            const float outward = atan2f(place.right, place.forward + 0.06f) * 57.29578f;
            // Turned to face out from the body, muzzle down and a little back.
            XrQuaternionf q = Yawed(g_Body.yaw - (s < kSlotBomb ? outward : 0.0f));
            if (s < kSlotBomb) q = QuatMul(q, QuatAxisAngle(1.0f, 0.0f, 0.0f, -1.25f));
            const Thing t = { { p[0], p[1], p[2] }, q, 0.95f * shown };
            AddHung(t, hung, s == g_HandAtSlot);
        }
        if (IsMolotov(thrown) && !g_Grenade.lighter) {
            float p[3];
            ToRoom(PouchPlace(down), eyes, g_Body.yaw, p);
            const Thing t = { { p[0], p[1], p[2] }, Yawed(g_Body.yaw + 88.0f), 0.95f * shown };
            AddLighter(t, false, wantsLighter ? kLit : kSteel);
        }
        if (byHand && 0 != g_Facts.reserve) {
            float p[3];
            ToRoom(PouchPlace(down), eyes, g_Body.yaw, p);
            const Thing t = { { p[0], p[1], p[2] }, Yawed(g_Body.yaw + 88.0f), 0.95f * shown };
            const bool lit = g_HandAtPouch || (kEmpty == step && !g_Reload.inHand);
            for (int i = -1; i <= 1; i++) {
                const XrVector3f d = Turned(t.turn, 0.045f * (float)i, 0.02f, 0.0f);
                const Thing one = { { p[0] + d.x, p[1] + d.y, p[2] + d.z }, t.turn, t.solid };
                AddAmmo(one, gun->feed, gun->length, gun->index, lit ? kLit : kSteel);
            }
        }
    }

    // --- the note ---
    if (NoteOnBelt()) {
        if (g_NoteInHand && g_HandValid[0]) {
            const XrQuaternionf q = QuatMul(g_AimPose[0].orientation, QuatAxisAngle(1.0f, 0.0f, 0.0f, -0.6f));
            const XrVector3f d = Turned(g_AimPose[0].orientation, 0.0f, 0.06f, -0.03f);
            g_NotePose.orientation = q;
            g_NotePose.position.x = g_HandPose[0].position.x + d.x;
            g_NotePose.position.y = g_HandPose[0].position.y + d.y;
            g_NotePose.position.z = g_HandPose[0].position.z + d.z;
        } else {
            float p[3];
            ToRoom(NotePlace(), eyes, g_Body.yaw, p);
            const Thing t = { { p[0], p[1], p[2] }, Yawed(g_Body.yaw + 124.0f), 0.95f };
            t.Box(0, 0, 0, 0.032f, 0.022f, 0.003f, g_HandAtNote ? kLit : 0xeee2b4);
            t.Box(0, 0, 0.004f, 0.022f, 0.004f, 0.001f, 0x96201a);
        }
    }
    if (g_RightAtBomb || g_LeftAtBomb) {
        const float * h = g_RightAtBomb ? &g_HandPose[1].position.x : &g_HandPose[0].position.x;
        const Thing t = { { h[0], h[1] - 0.05f, h[2] }, Yawed(g_Body.yaw), 0.5f };
        t.Box(0, 0, 0, 0.060f, 0.030f, 0.045f, kLit);
    }

    // --- the gun ---
    if (byHand) {
        if (g_Reload.inHand) {
            const XrQuaternionf q = QuatMul(g_AimPose[0].orientation, QuatAxisAngle(1.0f, 0.0f, 0.0f, 0.35f));
            const XrVector3f d = Turned(q, 0.0f, 0.03f, -0.03f);
            const Thing t = { { g_HandPose[0].position.x + d.x, g_HandPose[0].position.y + d.y, g_HandPose[0].position.z + d.z }, q, 1.0f };
            AddAmmo(t, gun->feed, gun->length, gun->index, kSteel);
        }
        const float beat = 0.5f + 0.5f * sinf((float)now * 6.0f);
        const XrQuaternionf aim = TiltedAim(g_AimPose[1].orientation);
        if (g_Settings.hints && g_Reload.inHand && (kEmpty == step || kFeedShells == gun->feed)) {
            const Thing t = { OnGun(gun->loadForward, gun->loadUp, 0.0f), aim, 0.35f + 0.35f * beat };
            t.Box(0, -0.02f, 0, 0.016f, 0.030f, 0.030f, kLit);
        }
        if (kUncocked == step) {
            // The handle to pull. CS2's own slide cannot be moved, so this one stands for it
            // and comes back with the hand.
            const float back = g_Reload.gripping ? (g_Reload.gripBack > 0.0f ? g_Reload.gripBack : 0.0f) : 0.0f;
            const Thing t = { OnGun(gun->cockForward - back, gun->cockUp, gun->cockRight), aim, g_Reload.gripping ? 1.0f : 0.45f + 0.45f * beat };
            if (kFeedShells == gun->feed || 27 == gun->index) t.Box(0, 0, 0, 0.022f, 0.020f, 0.050f, kLit);
            else if (gun->length < 0.30f) t.Box(0, 0, 0, 0.014f, 0.012f, 0.050f, kLit);
            else { t.Box(0, 0, 0, 0.010f, 0.008f, 0.030f, kLit); t.Tube(gun->cockRight < 0.0f ? -0.022f : 0.022f, 0, 0, 0.008f, 0.012f, kLit); }
        }
    }

    // --- the grenade ---
    if (thrown) {
        const float beat = 0.5f + 0.5f * sinf((float)now * 6.0f);
        const XrQuaternionf aim = TiltedAim(g_AimPose[1].orientation);
        const XrQuaternionf q = g_AimPose[0].orientation;
        const XrVector3f d = Turned(q, 0.0f, 0.02f, -0.04f);
        const Thing left = { { g_HandPose[0].position.x + d.x, g_HandPose[0].position.y + d.y, g_HandPose[0].position.z + d.z }, q, 1.0f };
        const Thing top = { OnGun(0.0f, FuseUp(thrown), 0.0f), aim, g_Grenade.armed ? 1.0f : 0.45f + 0.45f * beat };
        if (IsMolotov(thrown)) {
            if (g_Grenade.lighter) AddLighter(left, true, kSteel);
            if (g_Grenade.armed) AddFlame(top, 1.6f, (float)now);
            else if (g_Grenade.lighter) top.Box(0, 0, 0, 0.012f, 0.022f, 0.012f, kLit);
        } else if (g_Grenade.gripping || g_Grenade.ring) {
            AddPin(left, kBrass);
        } else if (!g_Grenade.armed) {
            AddPin(top, kLit);
        }
    }

    // --- what was let go of ---
    for (int i = 0; i < 4; i++) {
        Falling & f = g_Falling[i];
        if (!f.on) continue;
        const float age = (float)(now - f.since);
        if (age > 0.9f) { f.on = false; continue; }
        f.speed[1] -= 9.8f * dt;
        for (int k = 0; k < 3; k++) f.at[k] += f.speed[k] * dt;
        f.turn = QuatMul(f.turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, 3.0f * dt));
        const Thing t = { { f.at[0], f.at[1], f.at[2] }, f.turn, age < 0.6f ? 1.0f : (0.9f - age) / 0.3f };
        AddAmmo(t, f.feed, f.length, 0, kSteel);
    }

    // --- the words ---
    XrVector3f at = {};
    if (now < g_HintUntil && g_HandValid[1]) {
        g_HintText = g_HintOnce;
        at = OnGun(0.10f, 0.20f, 0.0f);
    } else if (kSlotNone != g_HandAtSlot) {
        float p[3];
        ToRoom(SlotPlace(g_HandAtSlot, down), eyes, g_Body.yaw, p);
        at = { p[0], p[1] + 0.14f, p[2] };
        const Gun * hung = GunByIndex(g_BeltItem[g_HandAtSlot]);
        g_HintText = hung ? hung->name : "";
    } else if ((g_RightAtBomb || g_LeftAtBomb) && g_Settings.hints) {
        g_HintText = "Pull the trigger to pick it up";
        at = g_RightAtBomb ? g_HandPose[1].position : g_HandPose[0].position;
        at.y += 0.08f;
    } else if (g_PadShown && g_Settings.hints && !g_NoteInHand) {
        g_HintText = g_HandAtNote ? "Bomb code" : "Type the code. The note is behind your left hip";
        at = g_PadPose.position;
        at.y += 0.15f;
    } else if (thrown && g_Settings.hints && g_Grenade.Advice(thrown)) {
        g_HintText = g_Grenade.Advice(thrown);
        at = OnGun(0.05f, 0.26f, 0.0f);
    } else if (byHand && g_Settings.hints) {
        const char * advice = g_Reload.Advice(gun);
        if (advice) { g_HintText = advice; at = OnGun(0.10f, 0.20f, 0.0f); }
    }
    if (!g_HintText.empty()) {
        // Turned to the eyes, wherever it is.
        const float dx = eyes[0] - at.x, dy = eyes[1] - at.y, dz = eyes[2] - at.z;
        const float flat = sqrtf(dx * dx + dz * dz);
        g_HintPose.position = at;
        AfxVrMath::YawThenPitchQuat(atan2f(dx, dz), -atan2f(dy, flat),
            g_HintPose.orientation.x, g_HintPose.orientation.y, g_HintPose.orientation.z, g_HintPose.orientation.w);
    }
}

// --- "VR" beside the name ----------------------------------------------------------------

// CS2 takes a name from Steam when it connects. What is asked for here is for this server
// alone and touches no profile; whether the server listens is the server's to say. The
// other line is a mark that a server's own plugin can read.
void TellTheServer(const char * level) {
    const bool inVr = g_SessionRunning && (XR_SESSION_STATE_FOCUSED == g_State || XR_SESSION_STATE_VISIBLE == g_State);
    const double now = NowSeconds();
    static bool tag = false;
    if (g_Facts.valid) tag = g_Facts.vrTag;
    const bool live = g_Link.Live();
    const bool say = inVr && g_Settings.vrTag;
    const char * line = g_Link.Step(now, level,
        say && (g_Facts.valid || AfxVrBomb::ServerLink::kOff != g_Link.state), tag, g_Facts.valid ? g_Facts.team : 0);
    if (line) {
        // The mark is only true while the headset has the picture.
        const bool yes = 0 == strcmp(line, "cs2vr_hello 1");
        if (yes || !say) QueueCommand(yes ? "setinfo cs2vr 1" : "setinfo cs2vr 0");
        QueueCommand(line, 1);
        if (yes) advancedfx::Message("AFXVR: told the server this player is in VR.\n");
    }
    if (live != g_Link.Live()) advancedfx::Message(live ? "AFXVR: the server's VR add-on is gone.\n" : "AFXVR: the server has the VR add-on.\n");

    // Without the add-on, the name itself is asked for, once a map. Not before: the add-on
    // leaves a name alone that says VR already, and then never answers.
    static std::string named;
    if (!level[0]) { named.clear(); return; }
    if (!say || named == level || !g_Facts.valid || !g_Link.NoAnswer()) return;
    named = level;
    const std::string name = AfxVrSettings::TaggedName(g_Facts.name);
    if (!name.empty()) QueueCommand(("setinfo name \"" + name + "\"").c_str(), 2);
}
