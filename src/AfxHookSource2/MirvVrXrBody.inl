// The belt and the reload, joined to the headset, the game and the picture. The rules are in
// MirvVrBody.h. Part of MirvVrXr.cpp, included inside its anonymous namespace.

static_assert(MirvVrGear::kSlots == AfxVrBody::kSlotCount, "the slots of the belt");

AfxVrBody::HandReload g_Reload;
// The weapon in the hand as it is drawn; see MirvVrXrGun.inl.
AfxVrBody::Gun g_GunNow = {};                // with its parts where they are on that model
double g_ShotAt = -10.0, g_LeftShotAt = -10.0;      // when the gun in each hand last fired
bool VrGun();
bool IsDual(const AfxVrBody::Gun * gun);
XrQuaternionf HeldTurn();
XrPosef GunSeen(int hand);
MirvVrFigure::V3 ThrownHalf(int item);
XrPosef BombInHand();
void WatchTheHiding();
// An empty gun that reloads by itself, for whoever wants that: nothing is asked of the hands.
struct AutoReload { bool busy = false, asked = false; double since = 0.0; unsigned weapon = 0; } g_AutoReload;
AfxVrBody::GrenadeHands g_Grenade;
AfxVrBomb::Keypad g_Pad;                     // the bomb's; see MirvVrXrBomb.inl
AfxVrBomb::BombHands g_Bomb;
AfxVrBomb::ServerLink g_Link;
AfxVrBomb::HandsTeller g_Teller;
AfxVrRadio::Radio g_Radio;                   // on the chest; see MirvVrXrRadio.inl
AfxVrRadio::Microphone g_Microphone;
bool g_TalkNow = false;                      // said anew in every frame that wants the microphone open
bool g_HandAtRadio = false, g_LeftGrabs = false;
AfxVrHold::Hold g_Hold;                      // one hand on the gun or two; see MirvVrXrHold.inl
bool g_FrontGrabbed = false, g_HoldShot = false, g_LeftAtFrontNow = false;
int g_FrontHints = 0;                        // how often its hint has come up
float g_WalkNow = 0.0f;
bool LeftAtFront(float * away);
std::string g_RadioSays;
double g_RadioSaysUntil = 0.0;
void DrawRadio(const XrPosef & head);
bool InLeftHand(XrVector3f & at, XrQuaternionf & turn);
void RadioColour(float out[3]);
bool g_PadShown = false, g_FingerShown = false, g_NoteShown = false;
bool g_RightAtBomb = false, g_LeftAtBomb = false;     // a hand is at the lying bomb
XrPosef g_PadPose = {}, g_FingerPose = {}, g_NotePose = {};
float g_NoteWidth = 0.10f;
float g_PadWidth = 0.12f;
AfxVrBody::BodyYaw g_Body;
AfxVrBody::Spots g_Spots = {};               // where everything on the belt is in the room
MirvVrFigure::Body g_FigureMoves;            // the body itself; see MirvVrXrFigure.inl
MirvVrProps::Figure g_Figure;
bool g_FigureShown = false;
int g_HiddenFor = 0;                         // frames for which what is hidden of the game's stays so
void FindSpots(const float eyes[3]);
void StopFigure();
bool EngineThread_BuildFigure(const XrPosef & head, const float eyes[3], float dt);
void OnFigure(int bone, const float rest[3], float out[3]);
void AtRest(const float at[3], float out[3]);
XrQuaternionf TurnOf(const MirvVrFigure::Turn3 & t);
MirvVrProps::Scene g_Scene;                  // engine thread; travels with the frame's record
unsigned g_BeltFilled = 0;                   // which slots have something in them
int g_BeltItem[AfxVrBody::kSlotCount] = {};
int g_HandAtSlot = AfxVrBody::kSlotNone;     // what the right hand is reaching for
int g_PutBackTo = AfxVrBody::kSlotNone;      // it is at the empty place of what it holds: what comes out instead
bool g_EndlessAmmo = false;                  // the mode has it: CS2 never counts down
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
struct Falling { bool on = false; float at[3] = {}, speed[3] = {}; XrQuaternionf turn = {}; double since = 0.0; int feed = 0, item = 0, thing = 0; };
Falling g_Falling[8];

// The rounds that pulling a slide throws away, as far as a server that is not here goes.
AfxVrBody::ClipCall g_ClipCall;
double g_ClipQuietUntil = -1.0;              // CS2's number of rounds may fall with no shot fired

const AfxVrBody::Gun * GunInHand() {
    if (!g_Facts.valid || !g_Facts.alive || !g_Facts.weapon[0]) return nullptr;
    // Its parts are where they are on the model in the hand.
    const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(g_Facts.item);
    return gun && gun->index == g_GunNow.index ? &g_GunNow : gun;
}

bool BeltWorks() {
    return g_Settings.belt && g_Facts.valid && g_Facts.alive && g_Facts.carriedCount > 0 && g_AimMethod == kAimHand;
}

// Not seen by the base stations for a while. A controller that is switched off or flat can go
// on being reported where it was last, and a gun must not wait for it.
AfxVrHold::Kind KindInHand();
bool LeftHandGone() { return NowSeconds() - g_LeftSeenAt > kLeftGoneSeconds; }

// Without a left hand to do it, or a gun the mod knows, the button reloads as it always did.
bool HandReloadWorks() {
    const AfxVrBody::Gun * gun = GunInHand();
    return g_Settings.handReload && !g_AutoReload.busy && gun && AfxVrBody::kFeedNone != gun->feed && !IsDual(gun) && g_Facts.clip >= 0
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

void SayOnce(const char * text, double seconds = 1.6) {
    g_HintOnce = text;
    g_HintUntil = NowSeconds() + seconds;
}

XrVector3f Turned(const XrQuaternionf & q, float x, float y, float z) {
    XrVector3f v;
    AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, x, y, z, v.x, v.y, v.z);
    return v;
}

// A point on the gun, in the room, from the middle of the hand on its grip.
XrVector3f OnGun(float forward, float up, float right) {
    XrVector3f v = Turned(HeldTurn(), right, up, -forward);
    v.x += g_HandPose[1].position.x; v.y += g_HandPose[1].position.y; v.z += g_HandPose[1].position.z;
    return v;
}

Falling & LetFall(const XrVector3f & at, const XrQuaternionf & turn, const AfxVrBody::Gun * gun) {
    const int most = sizeof(g_Falling) / sizeof(g_Falling[0]);
    int oldest = 0;
    for (int i = 0; i < most; i++) { if (!g_Falling[i].on) { oldest = i; break; } if (g_Falling[i].since < g_Falling[oldest].since) oldest = i; }
    Falling & f = g_Falling[oldest];
    f = Falling();
    f.on = true;
    f.at[0] = at.x; f.at[1] = at.y; f.at[2] = at.z;
    f.turn = turn;
    f.since = NowSeconds();
    f.feed = gun ? gun->feed : AfxVrBody::kFeedMagazine;
    f.item = gun ? gun->index : 7;
    return f;
}

// A round that was in the gun flies out to its right, as it does when it is fired.
void ThrowOut(const AfxVrBody::Gun * gun) {
    using namespace AfxVrBody;
    const bool pistol = gun->length < 0.30f;
    const XrQuaternionf aim = TiltedAim(g_AimPose[1].orientation);
    const float ahead = pistol ? 0.035f : gun->loadForward < 0.05f ? 0.06f : 0.6f * gun->loadForward;
    Falling & f = LetFall(OnGun(ahead, pistol ? 0.065f : 0.055f, 0.022f), aim, gun);
    f.thing = kFeedShells == gun->feed || 27 == gun->index ? MirvVrGear::kShell : pistol || 17 == gun->index || 23 == gun->index || 24 == gun->index || 26 == gun->index || 34 == gun->index ? MirvVrGear::kPistolRound : MirvVrGear::kRifleRound;
    static int n = 0;
    const float some = 0.15f * (float)(n++ % 3 - 1);
    const XrVector3f v = Turned(aim, 1.5f + some, 0.9f - some, 0.35f + some);
    f.speed[0] = v.x; f.speed[1] = v.y + 0.7f; f.speed[2] = v.z;
}

// Reloads the Dual Berettas: 1 the left one, 2 the right one, 3 both.
void ReloadThePair(int guns) {
    if (g_AutoReload.busy) return;
    const AfxVrPair::Reload what = g_PairRounds.Ask(NowSeconds(), guns, 0 != g_Facts.reserve || g_EndlessAmmo);
    if (AfxVrPair::kPressReload == what) QueueKeyTap('R');
    if (AfxVrPair::kNoneLeft == what) SayOnce("No ammo left for it");
    if (AfxVrPair::kFull != what) for (int hand = 0; hand < 2; hand++) if (guns >> hand & 1) Buzz(hand, AfxVrPair::kNoneLeft == what ? 0.3f : 0.7f, 45.0f);
    if (AfxVrPair::kFull != what) advancedfx::Message("AFXVR: Dual Berettas, %s: %s. %i left, %i right, CS2 counts %i, %i magazines\n", 1 == guns ? "the left one" : 2 == guns ? "the right one" : "both",
        AfxVrPair::kNoneLeft == what ? "no ammo" : AfxVrPair::kPressReload == what ? "CS2 reloads" : "reloading", g_PairRounds.In(0), g_PairRounds.In(1), g_Facts.clip, g_Facts.reserve);
}

// Each hand of the pair at its own hip: the right one where the pistol hangs, the left one where the
// magazines are. Reaching down is all of it, no button.
void ReloadAtTheHips() {
    const double now = NowSeconds();
    static bool was = false;
    if (!IsDual(GunInHand())) { was = false; return; }
    if (!was) { g_PairHip[0].Reset(); g_PairHip[1].Reset(); was = true; }
    for (int hand = 0; hand < 2; hand++) {
        if (!g_HandValid[hand] || (0 == hand && LeftHandGone())) continue;
        const float * at = &g_HandPose[hand].position.x;
        if (g_PairHip[hand].Step(now, AfxVrBody::Distance(at, hand ? g_Spots.slot[AfxVrBody::kSlotPistol] : g_Spots.pouch)) && g_Settings.handReload) ReloadThePair(1 << hand);
    }
    for (int hand = 0; hand < 2; hand++) if (g_PairRounds.Filled() >> hand & 1) Buzz(hand, 1.0f, 40.0f);
}

// Presses CS2's own reload for a gun that is empty, and keeps the hands' steps out of the way
// until it is loaded.
void ReloadByItself() {
    AutoReload & a = g_AutoReload;
    const AfxVrBody::Gun * gun = GunInHand();
    const double now = NowSeconds();
    if (!g_Settings.autoReload || !gun || AfxVrBody::kFeedNone == gun->feed || g_Facts.clip < 0 || (a.busy && a.weapon != g_Facts.weaponId)) {
        if (a.busy) g_Reload.Reset();
        a = AutoReload();
        return;
    }
    const bool pair = IsDual(gun) && g_PairRounds.Known();
    const bool empty = pair ? g_PairRounds.BothEmpty() : g_Facts.clip - g_Reload.Held() <= 0;
    if (!a.busy) {
        // A hand that has begun does it itself.
        const bool begun = g_Reload.inHand || g_Reload.gripping || AfxVrBody::kUncocked == g_Reload.StepNow();
        if (!empty || begun || 0 == g_Facts.reserve || now < a.since) return;
        a.busy = true;
        a.asked = false;
        a.weapon = g_Facts.weaponId;
        a.since = now;
        g_Reload.GiveUp();
        return;
    }
    if (!a.asked && now - a.since > 0.15) { a.asked = true; if (!g_Facts.reloading) QueueKeyTap('R'); }
    const bool done = a.asked && (pair ? !g_PairRounds.BothEmpty() : g_Facts.clip > 0) && !g_Facts.reloading && now - a.since > 0.4;
    if (!done && now - a.since < 9.0) return;
    a = AutoReload();
    a.since = now + (done ? 0.0 : 2.0);
    g_Reload.Reset();
}

void StopBody() {
    g_RightTaken = g_LeftTaken = false;
    // A grip that is still squeezed when the hands come back has to come up once before it takes
    // anything: a radio that was held when a menu came up must not be talking when it is gone.
    g_PrevRightSqueeze = g_PrevLeftSqueeze = true;
    g_TriggerBack.locked = g_OtherFireBack.locked = true;
    g_Reload.LetGo();
    g_Grenade.LetGo();
    g_HandAtSlot = g_PutBackTo = AfxVrBody::kSlotNone;
    g_HandAtPouch = false;
    g_Radio.Stop();
    g_Hold.Stop();
    g_FrontGrabbed = g_LeftAtFrontNow = false;
    g_TalkNow = g_HandAtRadio = g_LeftGrabs = false;
}

// What the belt hangs from. See AfxVrBody::BodyEyes.
void BeltEyes(const XrPosef & head, float out[3]) {
    const float eyes[3] = { head.position.x, head.position.y, head.position.z };
    const float turn[4] = { head.orientation.x, head.orientation.y, head.orientation.z, head.orientation.w };
    AfxVrBody::BodyEyes(eyes, turn, g_Body.yaw, out);
}

// The rounds that were thrown away, taken off CS2's own number where that can be done: at once in
// a match that runs here, by its add-on on a server that has one. Anywhere else the hand's own
// count holds the trigger, and CS2's number stays too high until the next magazine.
void CountTheThrown(const AfxVrBody::ReloadInput & in) {
    const bool here = g_Facts.ownClip >= 0;
    const int held = g_Reload.Held();
    if (here && held > 0 && !in.reloading && AfxVr_ThrowRounds(g_Facts, held)) {
        g_Reload.Booked(held);
        g_Facts.ownClip -= held;
        g_ClipQuietUntil = in.now + 1.0;
    }
    int booked = 0;
    const int left = g_ClipCall.Step(in.now, !here && g_Link.Rounds() && in.waste, in.weapon, g_Facts.clip, g_Reload.Held(), in.reloading, in.shot, booked);
    g_Reload.Booked(booked);
    if (left < 0) return;
    g_ClipQuietUntil = in.now + 1.0;
    QueueCommand(("cs2vr_clip " + std::to_string(in.gun->index) + " " + std::to_string(left)).c_str());
}

// Once a frame while playing, before the buttons: what each hand is at, and what its squeeze
// was for. `eject` is the right stick, clicked.
void HandsOnBody(float dt, bool eject) {
    using namespace AfxVrBody;
    const double now = NowSeconds();
    g_LeftGrabs = false;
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
    float eyes[3];
    BeltEyes(head, eyes);
    FindSpots(eyes);
    static double nextEndless = 0.0;
    if (now >= nextEndless) { nextEndless = now + 1.0; g_EndlessAmmo = AfxVr_ReadNumber("sv_infinite_ammo", 0.0f, 9.0f, 0.0f) > 0.5f; }

    // --- what hangs where ---
    g_BeltFilled = 0;
    const Gun * held = GunInHand();
    if (BeltWorks()) {
        for (int i = 0; i < g_Facts.carriedCount; i++) {
            const Gun * gun = GunByIndex(g_Facts.carried[i]);
            if (!gun || kSlotNone == gun->slot) continue;
            if (held && held->index == gun->index) continue;       // it is in the hand
            g_BeltFilled |= 1u << gun->slot;
            g_BeltItem[gun->slot] = gun->index;
        }
    }

    // --- the right hand and the belt ---
    const bool right = g_SoftSqueeze[1].down, left = g_SoftSqueeze[0].down;
    int slot = kSlotNone;
    if (g_HandValid[1] && g_BeltFilled) {
        const float at[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        slot = SlotAt(at, g_Spots, g_BeltFilled, g_HandAtSlot, g_Settings.radio);
        // A hand that reaches down to reload takes nothing that hangs beside the pistol's place.
        if (IsDual(held) && kSlotNone != slot && Distance(at, g_Spots.slot[kSlotPistol]) < Distance(at, g_Spots.slot[slot])) slot = kSlotNone;
    }
    int putBackTo = kSlotNone;
    // The hip where the pair is reloaded is also where it hangs. It is put away there when it is full,
    // or nothing is left for it, and not by the reach that has just reloaded it.
    const bool reloads = IsDual(held) && g_Settings.handReload && (!g_PairHip[1].Away() || g_PairRounds.Filling(1) || (g_PairRounds.In(1) < AfxVrPair::kEach && 0 != g_Facts.reserve));
    if (g_HandValid[1] && g_AimValid[1] && held && BeltWorks() && kSlotNone == slot && !reloads) {
        const float at[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        float down, side, over;
        XrQuatToSourceAngles(g_AimPose[1].orientation, down, side, over);
        if (PutsBack(held->slot, at, g_Spots, down)) putBackTo = AfterPutBack(held->slot, g_BeltFilled);
    }
    if (kSlotNone != putBackTo && kSlotNone == g_PutBackTo && !right) Buzz(1, 0.25f, 12.0f);
    g_PutBackTo = putBackTo;
    if (slot != g_HandAtSlot && kSlotNone != slot && !right) Buzz(1, 0.25f, 12.0f);
    g_HandAtSlot = slot;
    if (right && !g_PrevRightSqueeze) {
        const int take = kSlotNone != slot ? slot : putBackTo;
        g_RightTaken = kSlotNone != take;
        if (g_RightTaken) {
            QueueCommand(SlotCommand(take));
            Buzz(1, 0.7f, 45.0f);
        }
    }
    if (!right) g_RightTaken = false;
    g_PrevRightSqueeze = right;

    const bool grabs = g_LeftGrabs = left && !g_PrevLeftSqueeze;

    // A squeeze that is nearer to the radio than to a ring, a magazine or a slide is for the radio.
    const bool atRadio = g_Settings.radio && g_HandValid[0] && !g_Reload.inHand && !g_Reload.gripping && !g_Grenade.lighter
        && AtRadio(&g_HandPose[0].position.x, g_Spots, g_BeltFilled, AfxVrRadio::kReach);
    const float toRadio = Distance(&g_HandPose[0].position.x, g_Spots.radio);

    // --- the left hand and the grenade ---
    const Gun * thrown = GrenadeByHand() ? GunInHand() : nullptr;
    bool atPouch = false;
    {
        GrenadeInput in;
        in.now = now;
        in.gun = thrown;
        in.weapon = !thrown ? 0 : g_Facts.weaponId ? g_Facts.weaponId : (unsigned)thrown->index;
        in.handValid = g_HandValid[0] && g_HandValid[1] && g_AimValid[1];
        in.grab = grabs;
        in.holding = left;
        if (thrown && in.handValid) {
            const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
            if (IsMolotov(thrown)) {
                in.atPouch = atPouch = Distance(at, g_Spots.pouch) < kPouchReach;
            }
            const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
            const float from[3] = { grip.x, grip.y, grip.z };
            const XrQuaternionf q = HeldTurn();
            const float aim[4] = { q.x, q.y, q.z, q.w };
            InGun(at, from, aim, in.forward, in.up, in.right);
            const float u = in.up - FuseUp(thrown);
            if (atRadio && toRadio < sqrtf(in.forward * in.forward + u * u + in.right * in.right)) in.grab = false;
        }
        if (atPouch && !g_HandAtPouch && !left) Buzz(0, 0.25f, 12.0f);
        const int events = g_Grenade.Step(in);
        if (thrown && grabs) g_LeftTaken = in.grab && g_Grenade.consumed;
        if (events & kNadeGrip) Buzz(0, 0.4f, 15.0f);
        if (events & kNadePulled) { Buzz(0, 1.0f, 40.0f); Buzz(1, 0.5f, 25.0f); }
        if (events & kNadeLighter) Buzz(0, 0.6f, 30.0f);
        if (events & kNadeLit) { Buzz(0, 0.7f, 60.0f); Buzz(1, 0.7f, 60.0f); }
        if (events & (kNadePulled | kNadeLit)) advancedfx::Message("AFXVR: %s %s by hand\n", thrown->name, events & kNadeLit ? "lit" : "pin pulled");
    }

    // --- the left hand and the gun ---
    ReloadByItself();
    const bool byHand = HandReloadWorks();
    if (!byHand) {
        if (!left) g_LeftTaken = false;
        g_PrevLeftSqueeze = left;
        g_HandAtPouch = atPouch;
        const bool over = !g_Settings.handReload || LeftHandGone();
        if (over) g_Reload.GiveUp(); else g_Reload.LetGo();      // what it held is back on the belt
        static bool toldGone = false;
        const bool gone = g_Settings.handReload && LeftHandGone() && GunInHand() && kFeedNone != GunInHand()->feed;
        if (gone && !toldGone) SayOnce("No left controller: click the right stick to reload", 4.0);
        toldGone = gone;
        if (eject && IsDual(GunInHand())) ReloadThePair(3);
        else if (eject && !g_AutoReload.busy) QueueKeyTap('R');
        ReloadAtTheHips();
        g_ShotNow = false;
        return;
    }
    const Gun * gun = GunInHand();
    ReloadInput in;
    in.now = now;
    in.gun = gun;
    in.weapon = g_Facts.weaponId ? g_Facts.weaponId : (unsigned)gun->index;
    // On the player's own server its number is the true one; the player's side may be behind.
    in.clip = g_Facts.ownClip >= 0 && g_Facts.ownClip < g_Facts.clip ? g_Facts.ownClip : g_Facts.clip;
    in.reserve = g_Facts.reserve;
    in.reloading = g_Facts.reloading;
    in.reloadingKnown = g_Facts.reloadingKnown;
    in.ejectButton = eject;
    in.shot = g_ShotNow;
    in.boltEveryShot = g_Settings.boltEveryShot;
    in.waste = g_Settings.rackWaste;
    in.endless = g_EndlessAmmo;
    in.twoHands = g_Hold.both;
    g_ShotNow = false;
    in.handValid = g_HandValid[0] && g_HandValid[1] && g_AimValid[1];
    in.grab = grabs;
    in.holding = left;
    if (in.handValid) {
        const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
        in.atPouch = Distance(at, g_Spots.pouch) < kPouchReach;
        const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
        const float from[3] = { grip.x, grip.y, grip.z };
        const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
        const float aim[4] = { q.x, q.y, q.z, q.w };
        InGun(at, from, aim, in.forward, in.up, in.right);
        XrVector3f ammoAt;
        XrQuaternionf ammoTurn;
        if (g_Reload.inHand && InLeftHand(ammoAt, ammoTurn)) {
            const float a[3] = { ammoAt.x, ammoAt.y, ammoAt.z };
            InGun(a, from, aim, in.ammo[0], in.ammo[1], in.ammo[2]);
            in.ammoKnown = true;
        }
        float away = 0.0f;
        const float f = in.forward - gun->loadForward, u = in.up - gun->loadUp;
        const float toLoad = sqrtf(f * f + u * u + in.right * in.right);
        away = 9.0f;
        in.atFront = LeftAtFront(&away) && away < toLoad;
        in.toFront = away;
        const float cf = in.forward - gun->cockForward, cu = in.up - gun->cockUp, cr = in.right - gun->cockRight;
        if (atRadio && toRadio < toLoad && toRadio < sqrtf(cf * cf + cu * cu + cr * cr)) in.grab = false;
    }
    if (in.atPouch && !g_HandAtPouch && !left && !g_Reload.inHand) Buzz(0, 0.25f, 12.0f);
    g_HandAtPouch = in.atPouch;
    g_PrevLeftSqueeze = left;

    if (eject && kFeedShells == gun->feed) SayOnce("Grab a shell at your left hip");

    const int events = g_Reload.Step(in);
    CountTheThrown(in);
    if (grabs) g_LeftTaken = in.grab && g_Reload.consumed;
    if (!left) g_LeftTaken = false;

    if (events & kEventAskReload) QueueKeyTap('R');
    if (events & kEventEject) {
        Buzz(1, 0.6f, 30.0f);
        LetFall(OnGun(gun->loadForward, gun->loadUp, 0.0f), TiltedAim(g_AimPose[1].orientation), gun);
    }
    if (events & kEventTake) Buzz(0, 0.6f, 30.0f);
    if (events & kEventLoad) { Buzz(0, 1.0f, 40.0f); Buzz(1, 0.5f, 30.0f); }
    if (events & kEventGrip) Buzz(0, 0.4f, 15.0f);
    if (events & kEventCock) { Buzz(0, 1.0f, 50.0f); Buzz(1, 0.7f, 40.0f); }
    if (events & kEventThrown) {
        ThrowOut(gun);
        if (g_Settings.hints) SayOnce(g_Reload.rounds < 0 ? "One round out" : 0 == g_Reload.rounds ? "That was the last one" : (std::to_string(g_Reload.rounds) + " left").c_str(), 1.0);
    }
    // The hand that has worked a pump holds the gun up with it.
    if ((events & kEventCock) && IsPump(gun) && left && !g_Hold.both) g_FrontGrabbed = true;
    // A fresh one is never thrown away: CS2 has not counted it, so it is on the belt again.
    if (events & kEventDrop) { Buzz(0, 0.4f, 20.0f); if (g_Settings.hints && !in.atPouch && in.grab) SayOnce("Back on your belt", 1.0); }
    if (events & kEventRefused) { Buzz(0, 0.3f, 60.0f); SayOnce(g_Reload.full ? "It is already full" : "No ammo left for it"); }
    if (events) {
        advancedfx::Message("AFXVR: hands on %s:%s%s%s%s%s%s%s%s  clip %i, reserve %i%s, belt %i, CS2 %s\n", gun->name,
            events & kEventEject ? " magazine out" : "", events & kEventTake ? " ammo taken" : "", events & kEventLoad ? " loaded" : "",
            events & kEventCock ? " cocked" : "", events & kEventThrown ? " and a round thrown out" : "", events & kEventRefused ? " refused" : "", events & kEventDrop ? " put back" : "",
            events & kEventAskReload ? " asked CS2" : "", g_Facts.clip, g_Facts.reserve, g_EndlessAmmo ? " (endless)" : "", g_Reload.Left(g_Facts.reserve, gun),
            !g_Facts.reloadingKnown ? "not known" : g_Facts.reloading ? "reloading" : "not reloading");
    }
}

// Whether a button that fires may reach the game. A pull that may not says why.
bool FireAllowed(bool pressed, HeldBack & button) {
    const bool may = !HandReloadWorks() || (g_Reload.CanFire() && !g_ClipCall.Waits(NowSeconds()));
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

// Adds one thing to what is drawn; see MirvVrGear.h for what there is.
MirvVrProps::Item * AddItem(int thing, const XrVector3f & at, const XrQuaternionf & q, float solid) {
    if (g_Scene.count >= MirvVrProps::kMostItems || solid <= 0.02f) return nullptr;
    MirvVrProps::Item & p = g_Scene.items[g_Scene.count++];
    p.thing = thing;
    p.at[0] = at.x; p.at[1] = at.y; p.at[2] = at.z;
    p.turn[0] = q.x; p.turn[1] = q.y; p.turn[2] = q.z; p.turn[3] = q.w;
    for (int k = 0; k < 3; k++) p.size[k] = p.tint[k] = 1.0f;
    p.solid = solid;
    p.lit = p.self = 0.0f;
    p.worn = false;
    return &p;
}

void Tint(MirvVrProps::Item * p, unsigned rgb) {
    if (!p) return;
    for (int k = 0; k < 3; k++) p->tint[k] = powf((float)((rgb >> (16 - 8 * k)) & 255) / 255.0f, 2.2f);
}

// Where something is and which way it is turned.
struct Thing {
    XrVector3f at;
    XrQuaternionf turn;
    float solid;
    XrVector3f Point(float x, float y, float z) const { const XrVector3f d = Turned(turn, x, y, z); const XrVector3f p = { at.x + d.x, at.y + d.y, at.z + d.z }; return p; }
    // A plain block that shines by itself: for signs, and for where something has to go.
    void Glow(int thing, float x, float y, float z, float hx, float hy, float hz, unsigned rgb) const {
        MirvVrProps::Item * p = AddItem(thing, Point(x, y, z), turn, solid);
        if (!p) return;
        p->size[0] = hx; p->size[1] = hy; p->size[2] = hz;
        p->self = 1.0f;
        Tint(p, rgb);
    }
    void Box(float x, float y, float z, float hx, float hy, float hz, unsigned rgb) const { Glow(MirvVrGear::kBlock, x, y, z, hx, hy, hz, rgb); }
};

const unsigned kLit = 0x57c7ff;

int FeedOf(const AfxVrBody::Gun * gun) {
    using namespace AfxVrBody;
    if (!gun) return MirvVrGear::kNoFeed;
    switch (gun->feed) {
    case kFeedShells: return MirvVrGear::kShells;
    case kFeedBelt: return MirvVrGear::kBoxes;
    case kFeedCylinder: return MirvVrGear::kLoaders;
    case kFeedMagazine: return kSlotPistol == gun->slot && 30 != gun->index ? MirvVrGear::kShortMagazines : MirvVrGear::kLongMagazines;
    default: return MirvVrGear::kNoFeed;
    }
}

// What the left hand carries: a magazine, a shell, a box of belted rounds or a loader. Its
// top is up and its rounds point ahead.
int AmmoThing(int feed, int item) {
    using namespace AfxVrBody;
    return kFeedShells == feed ? (int)MirvVrGear::kShell : kFeedBelt == feed ? (int)MirvVrGear::kBox : kFeedCylinder == feed ? (int)MirvVrGear::kLoader : MirvVrGear::kMagazine + item;
}
void AddAmmo(const Thing & t, int feed, int item) {
    using namespace AfxVrBody;
    const int thing = AmmoThing(feed, item);
    // A shell points ahead in the hand, and a loader its rounds at the cylinder.
    const bool ahead = kFeedShells == feed || kFeedCylinder == feed;
    float half[3];
    const float up = !ahead && MirvVrProps::HalfSize(thing, half) ? 0.03f - half[1] : 0.0f;       // held near its top
    AddItem(thing, t.Point(0.0f, up, 0.0f), ahead ? QuatMul(t.turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.5707963f)) : t.turn, t.solid);
}

void AddFlame(const Thing & t, float size, float now) {
    const float flicker = 1.0f + 0.15f * sinf(now * 31.0f) + 0.10f * sinf(now * 47.0f);
    for (int i = 0; i < 2; i++) {
        MirvVrProps::Item * p = AddItem(MirvVrGear::kFlame, t.at, t.turn, t.solid * (i ? 1.0f : 0.55f));
        if (!p) return;
        p->size[0] = p->size[2] = size * (i ? 0.55f : 1.0f);
        p->size[1] = size * flicker * (i ? 0.70f : 1.0f);
        if (i) { p->tint[1] = 2.0f; p->tint[2] = 3.0f; }
    }
}

void AddLighter(const Thing & t, bool burning) {
    AddItem(MirvVrGear::kLighter, t.at, t.turn, t.solid);
    if (!burning) return;
    const Thing top = { t.Point(-0.002f, 0.037f, 0.0f), t.turn, t.solid };
    AddFlame(top, 1.0f, (float)NowSeconds());
}

XrQuaternionf Facing(const XrVector3f & at, const XrPosef & head) {
    const float p[3] = { at.x, at.y, at.z }, eyes[3] = { head.position.x, head.position.y, head.position.z };
    const XrVector3f u = Turned(head.orientation, 0.0f, 1.0f, 0.0f);
    const float up[3] = { u.x, u.y, u.z };
    float q[4];
    AfxVrMath::FaceEyesQuat(p, eyes, up, q);
    const XrQuaternionf out = { q[0], q[1], q[2], q[3] };
    return out;
}

// A number in bars like a clock's, for the pouch. `t` faces the eyes. Below nought is a dash,
// and `endless` the sign for that.
void AddNumber(const Thing & t, int number, bool endless, unsigned rgb) {
    const float w = 0.011f, h = 0.011f, thick = 0.0028f;
    if (endless) {
        for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 8; i++) {
            const float a = 0.7853982f * (float)i;
            t.Box(0.014f * (float)side + 0.014f * cosf(a), 0.012f * sinf(a), 0, 0.0042f, 0.0042f, 0.0015f, rgb);
        }
        return;
    }
    if (number < 0) { t.Box(0, 0, 0, w, thick, 0.0015f, rgb); return; }
    // Bars: top, upper right, lower right, bottom, lower left, upper left, middle.
    static const unsigned char bars[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    if (number > 99) number = 99;
    const int digits = number > 9 ? 2 : 1;
    for (int d = 0; d < digits; d++) {
        const unsigned char on = bars[0 == d ? number % 10 : number / 10];
        const float x = 0.5f * 0.034f * (float)(digits - 1) - 0.034f * (float)d;
        if (on & 0x01) t.Box(x, 2.0f * h, 0, w, thick, 0.0015f, rgb);
        if (on & 0x02) t.Box(x + w, h, 0, thick, h, 0.0015f, rgb);
        if (on & 0x04) t.Box(x + w, -h, 0, thick, h, 0.0015f, rgb);
        if (on & 0x08) t.Box(x, -2.0f * h, 0, w, thick, 0.0015f, rgb);
        if (on & 0x10) t.Box(x - w, -h, 0, thick, h, 0.0015f, rgb);
        if (on & 0x20) t.Box(x - w, h, 0, thick, h, 0.0015f, rgb);
        if (on & 0x40) t.Box(x, 0, 0, w, thick, 0.0015f, rgb);
    }
}

const char * AmmoWord(int feed, bool one) {
    switch (feed) {
    case AfxVrBody::kFeedShells:   return one ? "shell" : "shells";
    case AfxVrBody::kFeedBelt:     return one ? "box" : "boxes";
    case AfxVrBody::kFeedCylinder: return one ? "loader" : "loaders";
    default:                       return one ? "magazine" : "magazines";
    }
}

// How much is left for the gun in hand, above the pouches and outside them, so that it covers
// none of them for somebody who looks down.
void AddSign(const Thing & t, const AfxVrBody::Gun * gun, int left, const XrPosef & head) {
    using namespace AfxVrBody;
    const XrVector3f up = t.Point(0.0f, kFeedShells == gun->feed ? 0.065f : 0.085f, -0.125f);
    const Thing sign = { up, Facing(up, head), t.solid };
    sign.Box(0, 0, -0.004f, left > 9 || g_EndlessAmmo ? 0.042f : 0.025f, 0.034f, 0.0015f, 0x14181d);
    AddNumber(sign, left, g_EndlessAmmo, g_EndlessAmmo || left < 0 ? 0xeceff3 : (0 == left ? 0xff5040 : (1 == left && kFeedShells != gun->feed ? 0xf0b03c : 0xeceff3)));
}

XrQuaternionf Yawed(float degrees) { return QuatAxisAngle(0.0f, 1.0f, 0.0f, degrees * (float)(M_PI / 180.0)); }

#include "MirvVrXrGun.inl"

// Everything that is on the body and in the left hand this frame, and the words that go
// with it.
void EngineThread_BuildBody(const XrPosef & head, float dt) {
    using namespace AfxVrBody;
    WatchTheHiding();
    g_Scene.count = 0;
    g_Scene.stamp++;
    g_Scene.yaw = g_Body.yaw;
    g_Scene.detail = g_Settings.gear;
    static int from = -1;
    if (from != (g_Settings.gameModels ? 1 : 0)) {
        from = g_Settings.gameModels ? 1 : 0;
        MirvVrProps::UseGame(from ? AfxVr_ModelFolder() : std::string());
    }
    g_HintText.clear();
    BuildRange(head, dt);
    const double now = NowSeconds();
    const bool playing = AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet && !g_Stage.On() && g_Facts.valid && g_Facts.alive;
    if (!playing) { g_Body.valid = false; for (Falling & f : g_Falling) f.on = false; StopFigure(); return; }

    float pitch, yaw, roll;
    XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
    float eyes[3];                   // what the belt hangs from
    BeltEyes(head, eyes);
    const float down = g_Settings.beltDown * 0.01f;
    {
        const Place middle = { 0.0f, -down, -MirvVrGear::kBehind };
        ToRoom(middle, eyes, g_Body.yaw, g_Scene.middle);
    }
    g_Scene.behind = g_Settings.bodyBehind && !g_OnRange;
    const bool body = EngineThread_BuildFigure(head, eyes, dt) && g_Settings.body;
    FindSpots(eyes);
    if (body) { const float none[3] = {}; float rest[3]; AtRest(none, rest); OnFigure(MirvVrFigure::kPelvis, rest, g_Scene.middle); }
    const Gun * gun = GunInHand();
    const bool byHand = HandReloadWorks() && g_HandValid[0] && g_HandValid[1];
    const int step = byHand ? g_Reload.StepNow() : kReady;
    const Gun * thrown = GrenadeByHand() && g_HandValid[0] && g_HandValid[1] ? gun : nullptr;
    const bool wantsLighter = IsMolotov(thrown) && !g_Grenade.armed && !g_Grenade.lighter;

    // --- the belt ---
    // On a body it is always there. Without one, when it is looked at or reached for, and out of
    // the way otherwise.
    static float shown = 0.0f;
    bool wanted = pitch > 25.0f || kSlotNone != g_HandAtSlot || kSlotNone != g_PutBackTo || g_HandAtPouch || (kEmpty == step && !g_Reload.inHand) || wantsLighter;
    if (g_HandValid[1]) {
        const float at[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        for (int s = 0; s < kSlotCount && !wanted; s++) {
            if (0 != (g_BeltFilled & (1u << s))) wanted = Distance(at, g_Spots.slot[s]) < 0.24f;
        }
    }
    if (g_Settings.radio && g_HandValid[0]) {
        const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
        wanted = wanted || g_Radio.held || Distance(at, g_Spots.radio) < 0.20f;
    }
    shown += (wanted ? 1.0f : -1.0f) * dt * 6.0f;
    shown = shown < 0.0f ? 0.0f : (shown > 1.0f ? 1.0f : shown);
    if (body) shown = 1.0f;

    const bool belt = BeltWorks() || byHand || wantsLighter;
    if (shown > 0.0f && (belt || g_Settings.radio)) {
        MirvVrGear::Worn worn;
        worn.team = 2 == g_Facts.team ? MirvVrGear::kT : MirvVrGear::kCt;
        worn.height = body ? 1.0f : down / 0.62f;
        worn.body = body;
        worn.girth = g_Figure.girth;
        for (int i = 0; i < kSlotCount; i++) if (0 != (g_BeltFilled & (1u << i))) worn.item[i] = g_BeltItem[i];
        int left = 0;
        const bool pair = IsDual(gun);
        if (byHand || pair) {
            left = pair ? (g_EndlessAmmo ? -1 : g_Facts.reserve) : g_Reload.Left(g_Facts.reserve, gun);
            worn.feed = FeedOf(gun);
            worn.gun = gun->index;
            worn.places = AmmoFor(gun).spare;
            worn.left = left < 0 ? 1 : left;
        }
        worn.lighter = IsMolotov(thrown) && !g_Grenade.lighter;
        worn.radioClip = g_Settings.radio;
        worn.radio = !g_Radio.held;
        static MirvVrGear::Placed placed[MirvVrGear::kMostPlaced];
        const int count = MirvVrGear::Dress(worn, MirvVrProps::HalfSize, placed);
        const XrQuaternionf q = Yawed(g_Body.yaw);
        const Place at = { 0.0f, -down, -MirvVrGear::kBehind };
        float p[3];
        ToRoom(at, eyes, g_Body.yaw, p);
        const Thing middle = { { p[0], p[1], p[2] }, q, 1.0f };
        const bool ammoLit = g_HandAtPouch || (kEmpty == step && !g_Reload.inHand) || wantsLighter;
        for (int i = 0; i < count; i++) {
            const MirvVrGear::Placed & o = placed[i];
            const bool radio = MirvVrGear::kAtRadio == o.slot || MirvVrGear::kRadioClipT == o.thing || MirvVrGear::kRadioClipCt == o.thing;
            if (!belt && !radio) continue;
            const XrQuaternionf turn = { o.turn[0], o.turn[1], o.turn[2], o.turn[3] };
            XrVector3f where = middle.Point(o.at[0], o.at[1], o.at[2]);
            XrQuaternionf way = q;
            if (body) {
                // It hangs on the hips, or on the chest.
                const int bone = radio || MirvVrGear::kBodyRigT == o.thing || MirvVrGear::kBodyRigCt == o.thing || (o.slot >= kSlotHe && o.slot <= kSlotFire) ? MirvVrFigure::kChest : MirvVrFigure::kPelvis;
                float rest[3], room[3];
                AtRest(o.at, rest);
                OnFigure(bone, rest, room);
                where.x = room[0]; where.y = room[1]; where.z = room[2];
                way = TurnOf(g_Scene.body.pose.frame[bone].turn);
            }
            MirvVrProps::Item * item = AddItem(o.thing, where, QuatMul(way, turn), shown);
            if (!item) continue;
            for (int k = 0; k < 3; k++) item->size[k] = o.size[k];
            item->worn = true;
            if (MirvVrGear::kRadioLight == o.thing) RadioColour(item->tint);
            if (radio) item->lit = g_HandAtRadio && MirvVrGear::kAtRadio == o.slot ? 1.0f : 0.0f;
            else if (o.slot >= 0) item->lit = o.slot == g_HandAtSlot || (MirvVrGear::kAtPouch == o.slot && ammoLit) ? 1.0f : 0.0f;
        }
        if (byHand || pair) {
            const Thing t = { { g_Spots.pouch[0], g_Spots.pouch[1], g_Spots.pouch[2] }, Yawed(g_Body.yaw + 88.0f), 0.95f * shown };
            AddSign(t, gun, left, head);
        }
    }

    if (g_RightAtBomb || g_LeftAtBomb) {
        const float * h = g_RightAtBomb ? &g_HandPose[1].position.x : &g_HandPose[0].position.x;
        const Thing t = { { h[0], h[1] - 0.05f, h[2] }, Yawed(g_Body.yaw), 0.5f };
        if (MirvVrProps::Item * item = AddItem(MirvVrGear::kWeapon + 49, t.at, QuatMul(t.turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.3f)), 0.6f)) item->lit = 1.0f;
    }

    // --- the gun ---
    const bool drawn = VrGun() && gun && g_HandValid[1] && g_AimValid[1];
    if (drawn && gun->slot <= kSlotZeus && kSlotKnife != gun->slot) {
        MoveTheSlide(gun, step, byHand, dt);
        AddGun(1, (byHand && kEmpty == step) || (IsDual(gun) && g_PairRounds.Filling(1)), g_SlideBack);
        if (IsDual(gun) && g_HandValid[0] && g_AimValid[0] && !LeftHandGone()) AddGun(0, g_PairRounds.Filling(0), g_LeftSlideBack);
    } else {
        g_SlideBack = 0.0f;
        if (drawn) AddHeld();
    }
    if (byHand) {
        if (g_Reload.inHand) {
            XrVector3f at = g_HandPose[0].position;
            XrQuaternionf q = g_HandPose[0].orientation;
            InLeftHand(at, q);
            AddItem(AmmoThing(gun->feed, gun->index), at, q, 1.0f);
        }
        const float beat = 0.5f + 0.5f * sinf((float)now * 6.0f);
        const XrQuaternionf aim = TiltedAim(g_AimPose[1].orientation);
        if (g_Settings.hints && g_Reload.inHand && (kEmpty == step || kFeedShells == gun->feed)) {
            // Where it goes: the same thing, glowing.
            if (MirvVrProps::Item * item = AddItem(AmmoThing(gun->feed, gun->index), OnGun(gun->loadForward, gun->loadUp, 0.0f), kFeedShells == gun->feed || kFeedCylinder == gun->feed ? QuatMul(aim, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.5707963f)) : aim, 0.35f + 0.35f * beat)) item->lit = 1.0f;
        }
        if (kUncocked == step || g_Reload.gripping) {
            // What to pull. On our own gun its slide or its handle moves, and this only says which
            // that is; CS2's cannot be moved, so there it stands for it and comes back with the hand.
            const float back = g_Reload.gripping ? (g_Reload.gripBack > 0.0f ? g_Reload.gripBack : 0.0f) : 0.0f;
            const bool own = drawn && g_Places.hasSlide;
            if (!own || !g_Reload.gripping) {
                const Thing t = { OnGun(gun->cockForward - (own ? g_SlideBack : back), gun->cockUp, gun->cockRight), aim, g_Reload.gripping ? 1.0f : 0.30f + 0.45f * beat };
                const float s = own ? 0.7f : 1.0f;
                if (kFeedShells == gun->feed || 27 == gun->index) t.Box(0, 0, 0, 0.026f * s, 0.024f * s, 0.050f, kLit);
                else if (gun->length < 0.30f) t.Box(0, 0, 0, 0.016f, 0.014f, 0.022f, kLit);
                else t.Box(0, 0, 0, 0.012f, 0.009f, 0.014f, kLit);
            }
        }
    }

    // --- the grenade ---
    if (thrown) {
        const float beat = 0.5f + 0.5f * sinf((float)now * 6.0f);
        const XrQuaternionf aim = HeldTurn();
        Thing left = { g_HandPose[0].position, g_HandPose[0].orientation, 1.0f };
        InLeftHand(left.at, left.turn);
        const Thing top = { OnGun(0.0f, FuseUp(thrown), 0.0f), aim, g_Grenade.armed ? 1.0f : 0.45f + 0.45f * beat };
        if (IsMolotov(thrown)) {
            if (g_Grenade.lighter) AddLighter(left, true);
            if (g_Grenade.armed) AddFlame(top, 1.6f, (float)now);
            else if (g_Grenade.lighter) top.Box(0, 0, 0, 0.012f, 0.022f, 0.012f, kLit);
        } else if (g_Grenade.gripping || g_Grenade.ring) {
            AddItem(MirvVrGear::kPin, left.at, left.turn, left.solid);
        } else if (!g_Grenade.armed) {
            if (MirvVrProps::Item * item = AddItem(MirvVrGear::kPin, top.at, top.turn, top.solid)) item->lit = 1.0f;
        }
    }

    // --- what was let go of ---
    for (Falling & f : g_Falling) {
        if (!f.on) continue;
        const float age = (float)(now - f.since);
        if (age > 0.9f) { f.on = false; continue; }
        f.speed[1] -= 9.8f * dt;
        for (int k = 0; k < 3; k++) f.at[k] += f.speed[k] * dt;
        f.turn = QuatMul(f.turn, f.thing ? QuatAxisAngle(0.0f, 1.0f, 0.0f, -14.0f * dt) : QuatAxisAngle(1.0f, 0.0f, 0.0f, 3.0f * dt));
        const Thing t = { { f.at[0], f.at[1], f.at[2] }, f.turn, age < 0.6f ? 1.0f : (0.9f - age) / 0.3f };
        if (!f.thing) { AddAmmo(t, f.feed, f.item); continue; }
        // A shell stands upright by itself, and lies in a gun.
        AddItem(f.thing, t.at, MirvVrGear::kShell == f.thing ? QuatMul(t.turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.5707963f)) : t.turn, t.solid);
    }

    // --- the words ---
    XrVector3f at = {};
    if (now < g_HintUntil && g_HandValid[1]) {
        g_HintText = g_HintOnce;
        at = OnGun(0.10f, 0.20f, 0.0f);
    } else if (kSlotNone != g_HandAtSlot) {
        const float * p = g_Spots.slot[g_HandAtSlot];
        at = { p[0], p[1] + 0.14f, p[2] };
        const Gun * hung = GunByIndex(g_BeltItem[g_HandAtSlot]);
        g_HintText = hung ? hung->name : "";
    } else if (kSlotNone != g_PutBackTo && gun) {
        at = g_HandPose[1].position;
        at.y += 0.12f;
        g_HintText = std::string("Put it back: ") + gun->name;
    } else if (byHand && g_HandAtPouch && !g_Reload.inHand) {
        const float * p = g_Spots.pouch;
        at = { p[0], p[1] + 0.17f, p[2] };
        const int left = g_Reload.Left(g_Facts.reserve, gun);
        if (g_EndlessAmmo) g_HintText = "Endless ammo in this mode";
        else if (left < 0) g_HintText = gun->name;
        else g_HintText = (0 == left ? std::string("No") : std::to_string(left)) + " " + AmmoWord(gun->feed, 1 == left) + " left";
    } else if ((g_RightAtBomb || g_LeftAtBomb) && g_Settings.hints) {
        g_HintText = "Pull the trigger to pick it up";
        at = g_RightAtBomb ? g_HandPose[1].position : g_HandPose[0].position;
        at.y += 0.08f;
    } else if (g_PadShown && g_Settings.hints) {
        g_HintText = "Hammer the keys to plant it";
        at = g_PadPose.position;
        at.y += 0.15f;
    } else if (thrown && g_Settings.hints && g_Grenade.Advice(thrown)) {
        g_HintText = g_Grenade.Advice(thrown);
        at = g_HandPose[1].position; at.y += 0.24f;
    } else if (byHand && g_Settings.hints) {
        const char * advice = g_Reload.Advice(gun);
        if (advice) { g_HintText = advice; at = OnGun(0.10f, 0.20f, 0.0f); }
    }
    if (g_HintText.empty() && g_LeftAtFrontNow && g_Settings.hints && g_FrontHints <= 8 && AfxVrHold::kPistol != KindInHand()) {
        g_HintText = "Squeeze to hold it with both hands";
        at = OnGun(0.10f, 0.20f, 0.0f);
    }
    if (!g_HintText.empty()) {
        // Turned to the eyes, wherever it is.
        g_HintPose.position = at;
        g_HintPose.orientation = Facing(at, head);
    }
    DrawRadio(head);
}

// --- "VR" beside the name ----------------------------------------------------------------

// CS2 takes a name from Steam when it connects. What is asked for here is for this server
// alone and touches no profile; whether the server listens is the server's to say. A server
// with the add-on is told instead that this player is in VR, and shows the tag itself.
bool WantsBarrel();
void LogTheShots();
void TellTheServer(const char * level) {
    const bool inVr = g_SessionRunning && (XR_SESSION_STATE_FOCUSED == g_State || XR_SESSION_STATE_VISIBLE == g_State);
    const double now = NowSeconds();
    static bool tag = false;
    if (g_Facts.valid) tag = g_Facts.vrTag;
    const bool live = g_Link.Live();
    const bool say = inVr && g_Settings.vrTag;
    g_Link.wantsRadio = g_Settings.radio;
    g_Link.wantsBarrel = WantsBarrel();
    g_Link.wantsRounds = g_Settings.rackWaste && g_Settings.handReload;
    const char * line = g_Link.Step(now, level,
        say && (g_Facts.valid || AfxVrBomb::ServerLink::kOff != g_Link.state), tag,
        g_Facts.valid && (2 == g_Facts.team || 3 == g_Facts.team));
    if (line) {
        QueueCommand(line);
        if (0 != strcmp(line, "cs2vr_hello 0")) advancedfx::Message("AFXVR: told the server this player is in VR.\n");
    }
    if (live != g_Link.Live()) advancedfx::Message(live ? "AFXVR: the server's VR add-on is gone.\n" : "AFXVR: the server has the VR add-on%s%s%s.\n", g_Link.Radio() ? ", with the radio" : "", g_Link.Rounds() ? " and the count of rounds" : "", g_Link.Barrel() ? ", and it knows of shots from the gun" : "");
    LogTheShots();

    // Without the add-on, the name itself is asked for, once a map. Not before: the add-on
    // leaves a name alone that says VR already, and then never answers.
    static std::string named;
    if (!level[0]) { named.clear(); return; }
    if (!say || named == level || !g_Facts.valid || !g_Link.NoAnswer(now)) return;
    named = level;
    const std::string name = AfxVrSettings::TaggedName(g_Facts.name);
    if (!name.empty()) QueueCommand(("setinfo name \"" + name + "\"").c_str(), 2);
}
