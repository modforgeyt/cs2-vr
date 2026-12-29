// Playing a map: the hands, the gun, the buttons. Part of MirvVrXr.cpp, included inside its
// anonymous namespace; it is a file of its own only so that it can be read as one.

// --- the aim --------------------------------------------------------------------------

AfxVrGameFacts g_Facts;
XrVector3f OnGun(float forward, float up, float right);
float SightsUp();
AfxVrPlay::HandFilter g_FilterYaw, g_FilterPitch;
AfxVrPlay::SteadyAim g_SteadyYaw, g_SteadyPitch;
AfxVrPlay::ThrowTracker g_Throw;
double g_LastKickAt = -100.0;                 // when something last kicked the camera
double g_HurtAt = -100.0;
bool ParallelToTheBarrel();                    // see MirvVrXrShots.inl
bool g_SteadyLive = false;                    // the hand drove the aim this frame
float g_HandYaw = 0.0f, g_HandPitch = 0.0f;   // where it pointed, tremor and all taken out

// A grenade on its way out of the hand: the aim goes where it was swung, then the button
// comes up, and the aim stays until the game has let go of it.
struct Release {
    bool pending = false;      // the button is still down, the aim is on its way
    int frames = 0;
    double until = 0.0;        // and holds after it is up
    float yaw = 0.0f, pitch = 0.0f;
} g_Release;

// A knife that was swung: the aim goes where the blade went, then the attack is pressed for a
// moment, and the aim stays until the game has seen it.
AfxVrPlay::KnifeSwing g_Swing;
AfxVrPlay::KnifePace g_KnifePace;
struct Strike {
    bool pending = false;
    bool stab = false;
    int frames = 0;
    unsigned weapon = 0;
    double asked = 0.0, downUntil = 0.0, until = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
} g_Strike;
// A lying bomb about to be picked up: the game's use key takes what the game is aiming at.
struct BombAim { bool on = false; int frames = 0; float yaw = 0.0f, pitch = 0.0f; } g_BombAim;
// The Dual Berettas. CS2 has one aim: for the length of a shot it is the left hand's.
AfxVrPair::Turns g_PairTurns;
AfxVrPair::Rounds g_PairRounds;              // what each has left
AfxVrPair::Hip g_PairHip[2];                 // and each hand on its way down to its magazines
void PlaySound_(AfxVrSounds::Sound sound);
struct LeftAim { float yaw = 0.0f, pitch = 0.0f; bool shot = false; } g_LeftAim;
double NowSeconds();
unsigned g_HeldWeapon = 0;                    // what was in the hand when a fire button went down

double NowSeconds() {
    static LARGE_INTEGER start = StageStart();
    return SecondsSince(start);
}

struct GameNumbers {
    float yaw = 0.022f, pitch = 0.022f, sensitivity = 1.25f, zoom = 1.0f;
} g_Numbers;

void ReadGameNumbers() {
    static double next = 0.0;
    double now = NowSeconds();
    if (now < next) return;
    next = now + 1.0;
    g_Numbers.yaw = AfxVr_ReadNumber("m_yaw", 0.001f, 1.0f, 0.022f);
    g_Numbers.pitch = AfxVr_ReadNumber("m_pitch", -1.0f, 1.0f, 0.022f);
    if (fabsf(g_Numbers.pitch) < 0.001f) g_Numbers.pitch = 0.022f;
    g_Numbers.sensitivity = AfxVr_ReadNumber("sensitivity", 0.01f, 100.0f, 1.25f);
    g_Numbers.zoom = AfxVr_ReadNumber("zoom_sensitivity_ratio", 0.01f, 10.0f, 1.0f);
}

// The gun in the right hand, from where its controller points.
XrQuaternionf TiltedAim(const XrQuaternionf & q) { return AimOfGun(1, q); }

XrPosef MiddleOf(const XrView views[2]) {
    XrPosef head;
    const float a[4] = { views[0].pose.orientation.x, views[0].pose.orientation.y, views[0].pose.orientation.z, views[0].pose.orientation.w };
    const float b[4] = { views[1].pose.orientation.x, views[1].pose.orientation.y, views[1].pose.orientation.z, views[1].pose.orientation.w };
    float m[4];
    AfxVrPlay::MiddleQuat(a, b, m);
    head.orientation.x = m[0]; head.orientation.y = m[1]; head.orientation.z = m[2]; head.orientation.w = m[3];
    head.position.x = 0.5f * (views[0].pose.position.x + views[1].pose.position.x);
    head.position.y = 0.5f * (views[0].pose.position.y + views[1].pose.position.y);
    head.position.z = 0.5f * (views[0].pose.position.z + views[1].pose.position.z);
    return head;
}

// Where the right hand points, as world angles.
//
// Not the hand's direction copied onto the eye: the hand is half a metre from the eye, so
// two parallel lines miss by that much at every distance. Aim the eye at a point fifteen
// metres along the hand's ray instead, and the two cross where it matters.
bool HandAimWorld(float & outYaw, float & outPitch, int hand = 1) {
    if (!g_AimValid[hand] || !g_HandValid[hand]) return false;

    XrPosef head;
    {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        if (!g_ViewsValid) return false;
        head = MiddleOf(g_Views);
    }

    const XrQuaternionf q = AimOfGun(hand, g_AimPose[hand].orientation);
    float d[3];
    AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -1.0f, d[0], d[1], d[2]);

    if (ParallelToTheBarrel()) {
        // The shot starts at the gun itself, so the two lines are one.
        outYaw = AfxVrMath::NormalizeDegrees((float)(atan2(-d[0], -d[2]) * 180.0 / M_PI) + AfxVr_YawOffsetDegrees());
        outPitch = (float)(-asin(d[1] > 1.0f ? 1.0f : d[1] < -1.0f ? -1.0f : d[1]) * 180.0 / M_PI);
        if (outPitch >  88.0f) outPitch =  88.0f;
        if (outPitch < -88.0f) outPitch = -88.0f;
        return true;
    }

    // From the line of the sights, which is what somebody behind them looks along.
    const float reach = 15.0f;
    XrVector3f from;
    AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, SightsUp(), 0.0f, from.x, from.y, from.z);
    from.x += g_HandPose[hand].position.x; from.y += g_HandPose[hand].position.y; from.z += g_HandPose[hand].position.z;
    double ex = from.x + d[0] * reach - head.position.x;
    double ey = from.y + d[1] * reach - head.position.y;
    double ez = from.z + d[2] * reach - head.position.z;

    double horizontal = sqrt(ex * ex + ez * ez);
    if (horizontal < 1e-4) return false;

    const double r2d = 180.0 / M_PI;
    outYaw = AfxVrMath::NormalizeDegrees((float)(atan2(-ex, -ez) * r2d) + AfxVr_YawOffsetDegrees());
    outPitch = (float)(-atan2(ey, horizontal) * r2d);     // Source counts pitch downwards
    if (outPitch >  88.0f) outPitch =  88.0f;             // short of the game's own stop at 89
    if (outPitch < -88.0f) outPitch = -88.0f;
    return true;
}

void StopHandAim() {
    g_SteadyYaw.synced = false;
    g_SteadyPitch.synced = false;
    g_FilterYaw.Reset();
    g_FilterPitch.Reset();
    g_SteadyLive = false;
    g_Release = Release();
    g_Swing.Reset();
    g_Strike = Strike();
    g_PairTurns.Reset();
    g_ServoYaw.Cancel();
    g_ServoPitch.Cancel();
}

// One frame of the hand driving the aim: the counts to send.
void AimWithHand(float dt, int & sentX, int & sentY) {
    float yaw = 0.0f, pitch = 0.0f;
    // Dead, and the camera belongs to somebody else: pushing the mouse at it does nothing
    // but teach the reckoning nonsense.
    if ((g_Facts.valid && !g_Facts.alive) || !HandAimWorld(yaw, pitch)) {
        g_SteadyLive = false;
        g_SteadyYaw.synced = g_SteadyPitch.synced = false;
        return;
    }
    g_SteadyPitch.wraps = false;
    g_FilterPitch.wraps = false;
    yaw = g_FilterYaw.Step(yaw, dt);
    pitch = g_FilterPitch.Step(pitch, dt);

    g_HandYaw = yaw;
    g_HandPitch = pitch;

    const double now = NowSeconds();
    if (g_Release.pending || now < g_Release.until) { yaw = g_Release.yaw; pitch = g_Release.pitch; }
    else if (g_Strike.pending || now < g_Strike.until) { yaw = g_Strike.yaw; pitch = g_Strike.pitch; }
    else if (g_PairTurns.AimsLeft()) { yaw = g_LeftAim.yaw; pitch = g_LeftAim.pitch; }
    else if (g_BombAim.on) { yaw = g_BombAim.yaw; pitch = g_BombAim.pitch; }

    float base[3];
    AfxVr_GetBaseAngles(base);
    const bool quiet = now - g_LastKickAt > 0.7;
    const float fov = AfxVr_BaseFovDegrees();
    // A mouse moved right lowers a Source yaw; moved down it raises the pitch.
    sentX = g_SteadyYaw.Step(yaw, base[1],
        -AfxVrPlay::DegreesPerCount(g_Numbers.yaw, g_Numbers.sensitivity, g_Facts.scoped, fov, g_Numbers.zoom), quiet);
    sentY = g_SteadyPitch.Step(pitch, base[0],
        AfxVrPlay::DegreesPerCount(g_Numbers.pitch, g_Numbers.sensitivity, g_Facts.scoped, fov, g_Numbers.zoom), quiet);
    g_SteadyLive = true;

    static double lastLogged = 0.0;
    if (g_HandAimLog && now - lastLogged >= 5.0) {
        lastLogged = now;
        advancedfx::Message(
            "AFXVR: aim %.1f/%.1f  reckoned %.1f/%.1f  camera %.1f/%.1f  %i frame(s) late  a count is %.4f deg x%.2f  weapon %s%s\n",
            yaw, pitch, g_SteadyYaw.aim, g_SteadyPitch.aim, base[1], base[0], g_SteadyYaw.lag,
            g_Numbers.yaw * g_Numbers.sensitivity, g_SteadyYaw.scale,
            g_Facts.weapon[0] ? g_Facts.weapon : "?", g_Facts.scoped ? ", scoped" : "");
    }
}

// Where a shot fired now would go, as far as the mod can tell: the aim, and whatever the
// gun's kick has added to it.
void AimNow(float & yaw, float & pitch) {
    float base[3];
    AfxVr_GetBaseAngles(base);
    yaw = base[1];
    pitch = base[0];
    if (!g_SteadyLive || kAimHand != g_AimMethod) return;
    const bool quiet = NowSeconds() - g_LastKickAt > 0.7;
    yaw = AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim + (quiet ? 0.0f : g_SteadyYaw.kick));
    pitch = (float)g_SteadyPitch.aim + (quiet ? 0.0f : g_SteadyPitch.kick);
}

// --- the gun in the hand --------------------------------------------------------------

void EngineThread_PlaceGun(const XrPosef & head, float eyeFov) {
    const bool show = AfxVrMath::kVrModePlay == g_Mode.mode && g_PlayFrameBody && kAimHand == g_AimMethod
        && g_GunPoseValid && !g_Stage.On() && (!g_Facts.valid || g_Facts.alive);
    if (!show) {
        AfxVr_SetGun(false, nullptr, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        return;
    }

    float angles[3];
    XrQuatToSourceAngles(TiltedAim(g_GunAim.orientation), angles[0], angles[1], angles[2]);
    angles[1] = AfxVrMath::NormalizeDegrees(angles[1] + AfxVr_YawOffsetDegrees());

    // The kick, on the gun and nowhere else: the head never gets it.
    if (g_SteadyLive && NowSeconds() - g_LastKickAt <= 0.7) {
        angles[0] += g_SteadyPitch.kick;
        angles[1] += g_SteadyYaw.kick;
    }

    float hand[3], right, forward, up;
    AfxVrMath::RoomOffsetToWorld(AfxVr_YawOffsetDegrees(),
        g_GunGrip.position.x - head.position.x,
        g_GunGrip.position.y - head.position.y,
        g_GunGrip.position.z - head.position.z, hand);
    AfxVrPlay::GunOffsets(hand, angles, right, forward, up);
    AfxVr_SetGun(true, angles, right, forward, up,
                 eyeFov, AspectOfImage());
}

bool g_OnRange = false;                      // see MirvVrXrRange.inl
void BuildRange(const XrPosef & head, float dt);
#include "MirvVrXrBody.inl"
#include "MirvVrXrFigure.inl"

// --- the buttons ----------------------------------------------------------------------

AfxVrPlay::TapOrHold g_ReloadOrDrop;
AfxVrPlay::Flick g_WeaponFlick;
AfxVrPlay::TapOrHold g_PadHold;
bool g_UpperTapped = false;                  // the left B, or Y, was tapped: see ProcessInput
bool g_Crouching = false, g_PrevPad = false;
bool g_ScoreboardUp = false;
bool g_ListOpen = false;                     // who is alive: a tap on the left A, or X
AfxVrPlay::TapOrHold g_ListOrScore;
XrPosef g_ScorePose = {};

// The trigger that closed a menu is still down when the game gets the hands back, and must
// not be the first shot: nothing is pressed until every trigger has been up once.
bool g_HandsFree = false;

bool AimArrived(float yaw, float pitch);
#include "MirvVrXrShots.inl"
#include "MirvVrXrRange.inl"
#include "MirvVrXrBomb.inl"
#include "MirvVrXrRadio.inl"
#include "MirvVrXrHold.inl"

bool KnifeInHand() {
    const AfxVrBody::Gun * gun = GunInHand();
    return gun && AfxVrBody::kSlotKnife == gun->slot;
}

// Whether the game looks where it was asked to. Asked for is not arrived: that takes it some
// frames, and what its own gun kicks is put aside.
bool AimArrived(float yaw, float pitch) {
    float base[3];
    AfxVr_GetBaseAngles(base);
    return fabsf(AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim - yaw)) < 1.0f && fabsf((float)g_SteadyPitch.aim - pitch) < 1.0f
        && fabsf(AfxVrMath::NormalizeDegrees(base[1] - yaw)) < 1.0f + 1.2f * fabsf(g_SteadyYaw.kick)
        && fabsf(base[0] - pitch) < 1.0f + 1.2f * fabsf(g_SteadyPitch.kick);
}

// The knife swung by hand. Presses nothing itself: says for a moment that the trigger, or B,
// is down.
void SwingTheKnife(bool & fire, bool & alt) {
    const double now = NowSeconds();
    static unsigned weapon = 0;
    static double drawnAt = 0.0;
    const bool knife = KnifeInHand();
    if (!knife || weapon != g_Facts.weaponId) {
        weapon = knife ? g_Facts.weaponId : 0;
        drawnAt = now;
        g_Swing.Reset();
        g_Strike = Strike();
        if (!knife) return;
        g_KnifePace = AfxVrPlay::KnifePace();
    }

    AfxVrPlay::KnifeSwing::Input in;
    // A hand at the belt, or squeezing for something, is not fighting; nor is one that has
    // only just drawn the knife.
    in.valid = 0 != g_Settings.knifeSwing && kAimHand == g_AimMethod && g_HandValid[1] && g_AimValid[1] && g_RightTracked
        && !g_SoftSqueeze[1].down && AfxVrBody::kSlotNone == g_HandAtSlot && AfxVrBody::kSlotNone == g_PutBackTo && now - drawnAt > 0.3;
    XrPosef head = {};
    if (in.valid) {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        in.valid = g_ViewsValid;
        if (in.valid) head = MiddleOf(g_Views);
    }
    const float eyes[3] = { head.position.x, head.position.y, head.position.z };
    if (in.valid) {
        // A little further ahead than the blade leans: a fist that is pushed forward stabs, without
        // the wrist having to be bent as far as it goes.
        const XrQuaternionf q = QuatMul(g_HandPose[1].orientation, QuatAxisAngle(1.0f, 0.0f, 0.0f, -0.95f));
        AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -1.0f, in.points[0], in.points[1], in.points[2]);
        const float palm[3] = { g_HandPose[1].position.x, g_HandPose[1].position.y, g_HandPose[1].position.z };
        for (int k = 0; k < 3; k++) { in.blade[k] = palm[k] + 0.18f * in.points[k]; in.head[k] = eyes[k]; }
        float pitch, roll;
        XrQuatToSourceAngles(head.orientation, pitch, in.headYaw, roll);
        in.when = (double)g_FrameState.predictedDisplayTime / 1e9;
        in.speed = AfxVrPlay::SwingSpeed(g_Settings.knifeSwing);
    }
    int kind = g_Swing.Step(in);
    if (kind) {
        // On its way to the belt after all?
        float soon[3];
        for (int k = 0; k < 3; k++) soon[k] = in.blade[k] - 0.18f * in.points[k] + 0.1f * g_Swing.velocity[k];
        if (g_BeltFilled && AfxVrBody::kSlotNone != AfxVrBody::SlotAt(soon, g_Spots, g_BeltFilled)) kind = 0;
    }
    if (kind && !g_FireHeld && !g_AltFireHeld && g_KnifePace.Wait(now) < 0.35) {
        g_Strike = Strike();
        g_Strike.pending = true;
        g_Strike.stab = AfxVrPlay::KnifeSwing::kStab == kind;
        g_Strike.weapon = weapon;
        g_Strike.asked = now;
        g_Strike.yaw = AfxVrMath::NormalizeDegrees(g_Swing.yaw + AfxVr_YawOffsetDegrees());
        g_Strike.pitch = g_Swing.pitch > 88.0f ? 88.0f : (g_Swing.pitch < -88.0f ? -88.0f : g_Swing.pitch);
    }

    if (g_Strike.pending) {
        g_Strike.frames++;
        const bool aimed = (AimArrived(g_Strike.yaw, g_Strike.pitch) && g_Strike.frames >= 3) || g_Strike.frames >= 10;
        if (aimed && g_KnifePace.Wait(now) <= 0.0) {
            g_Strike.pending = false;
            g_Strike.downUntil = now + 0.06;
            g_Strike.until = now + 0.12;
            g_KnifePace.Attacked(now, g_Strike.stab);
            Buzz(1, 0.6f, 30.0f);
            advancedfx::Message("AFXVR: knife %s at %.1f/%.1f, blade %.1f m/s\n", g_Strike.stab ? "stab" : "slash", g_Strike.yaw, g_Strike.pitch, g_Swing.peak);
        } else if (now - g_Strike.asked > 0.6) {
            g_Strike = Strike();
        }
    }
    if (now < g_Strike.downUntil) (g_Strike.stab ? alt : fire) = true;
    else if (fire || alt) g_KnifePace.Attacked(now, alt);
}

// Whether the left one of a pair can fire where its own hand points. Without a left hand the right
// trigger has the rounds of both.
bool LeftGunAims() {
    return kAimHand == g_AimMethod && g_SteadyLive && g_AimValid[0] && g_HandValid[0] && !LeftHandGone();
}

// The pair: a trigger for each gun, or the right one for both in turn. A gun with nothing left only
// clicks, and its slide stays open, while the other one goes on with what it has.
void FireThePair(bool & fire) {
    using namespace AfxVrPair;
    static bool was[2] = { false, false };
    const bool pull[2] = { GetPressed(g_SeekBackAction), fire };
    const bool shot = g_LeftAim.shot;
    g_LeftAim.shot = false;
    if (!IsDual(GunInHand()) || g_AutoReload.busy) { g_PairTurns.Reset(); was[0] = pull[0]; was[1] = pull[1]; return; }

    g_PairTurns.Begin(NowSeconds());
    const bool aims = LeftGunAims(), own = aims && !g_Settings.onePull;
    for (int hand = 0; hand < 2; hand++) {
        if (!pull[hand] || was[hand] || (0 == hand && !own) || (g_Facts.reloadingKnown && g_Facts.reloading)) continue;
        int waiting[2];
        g_PairTurns.OnTheirWay(waiting);
        int gun = own ? hand : g_PairRounds.Next(waiting);
        if (!own && g_PairRounds.Filling(gun) && !g_PairRounds.Filling(1 - gun) && g_PairRounds.In(1 - gun) > waiting[1 - gun]) gun = 1 - gun;
        if (g_PairRounds.BothEmpty() && g_PairRounds.Empty(gun)) ReloadThePair(3);      // as CS2 does by itself
        else if (g_PairRounds.Filling(gun)) Buzz(hand, 0.25f, 12.0f);
        else if (own && g_PairRounds.Empty(gun)) {
            Buzz(hand, 0.25f, 12.0f);
            PlaySound_(AfxVrSounds::kDry);
            char text[64];
            if (g_Settings.handReload && (0 != g_Facts.reserve || g_EndlessAmmo)) sprintf_s(text, "%s gun empty: reach to your %s hip", 0 == gun ? "Left" : "Right", 0 == gun ? "left" : "right");
            else sprintf_s(text, "%s gun empty, %i in the other", 0 == gun ? "Left" : "Right", g_PairRounds.In(1 - gun));
            SayOnce(text);
        } else g_PairTurns.Want(gun, aims);
    }
    was[0] = pull[0];
    was[1] = pull[1];

    float yaw, pitch;
    const bool left = aims && HandAimWorld(yaw, pitch, 0);
    if (left) { g_LeftAim.yaw = yaw; g_LeftAim.pitch = pitch; }
    else if (g_PairTurns.AimsLeft()) g_PairTurns.Reset();
    // With shots from the barrel the server has to have heard which of the two is next.
    const bool said = !g_Barrels.along || (!g_TellShot && g_Barrels.hand == (g_PairTurns.AimsLeft() ? 0 : 1));
    fire = g_PairTurns.Step(NowSeconds(), said && left && AimArrived(yaw, pitch), said && AimArrived(g_HandYaw, g_HandPitch), g_SteadyYaw.lag + (g_Barrels.along ? 14 : 6), shot);
}

// Trigger and B: fire, the other fire, and - with a grenade in the hand - the throw.
void FireButtons() {
    bool fire = FireAllowed(GetPressed(g_SeekForwardAction), g_TriggerBack);     // right trigger
    bool alt = GetPressed(g_SlowMoAction) && !IsDual(GunInHand());                 // B
    // The revolver's other fire is a shot like any other, so it waits for the reload as well.
    if (g_Facts.valid && 64 == g_Facts.item) alt = FireAllowed(alt, g_OtherFireBack);
    const double now = NowSeconds();
    const bool grenade = g_Facts.valid && AfxVrPlay::IsGrenade(g_Facts.weapon);
    SwingTheKnife(fire, alt);
    FireThePair(fire);

    // A grenade in hand waits for its pin or its flame. One whose button is down already is
    // left alone: letting go of it is the throw. A button still down from another weapon
    // comes up, and does not count here.
    const bool heldHere = (g_FireHeld || g_AltFireHeld) && g_HeldWeapon == g_Facts.weaponId;
    if (grenade && GrenadeByHand() && !g_Release.pending) {
        const bool trigger = GetPressed(g_SeekForwardAction), other = GetPressed(g_SlowMoAction);
        static bool pressed = false;
        if (g_Grenade.armed || heldHere) {
            // The trigger may be down before the pin comes out, as fingers hold the lever.
            fire = trigger;
            alt = other;
        } else {
            if ((trigger || other) && !pressed) {
                Buzz(1, 0.25f, 12.0f);
                if (const char * advice = g_Grenade.Advice(GunInHand())) SayOnce(advice);
            }
            g_TriggerBack.locked = trigger;
            g_OtherFireBack.locked = other;
            fire = alt = false;
        }
        pressed = trigger || other;
    }

    // The bomb in the hand waits for its code, and a trigger pulled to pick one up is no shot.
    if (BombByHand() && (HoldingBomb() || g_RightAtBomb)) {
        g_TriggerBack.locked = GetPressed(g_SeekForwardAction);
        g_OtherFireBack.locked = GetPressed(g_SlowMoAction);
        fire = g_Bomb.fire && HoldingBomb();
        alt = false;
    }

    if (g_Release.pending) {
        g_Release.frames++;
        const bool there = fabsf(AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim - g_Release.yaw)) < 0.5f
                        && fabsf((float)g_SteadyPitch.aim - g_Release.pitch) < 0.5f;
        if ((there && g_Release.frames >= g_SteadyYaw.lag + 1) || g_Release.frames >= 10) {
            g_Release.pending = false;
            // The game throws a tenth of a second after the button comes up.
            g_Release.until = now + 0.25;
            if (g_FireHeld)    { g_FireHeld = false;    QueueMouseButton(false, false); }
            if (g_AltFireHeld) { g_AltFireHeld = false; QueueMouseButton(true, false); }
            g_Grenade.Thrown();
            Buzz(1, 0.6f, 30.0f);
        }
        return;
    }

    if (grenade && heldHere && !fire && !alt) {
        g_Grenade.Thrown();
        float velocity[3], yaw = 0.0f, pitch = 0.0f;
        if (g_SteadyLive && g_Throw.Velocity(velocity) && AfxVrPlay::SwingDirection(velocity, yaw, pitch)) {
            g_Release.pending = true;
            g_Release.frames = 0;
            g_Release.yaw = AfxVrMath::NormalizeDegrees(yaw + AfxVr_YawOffsetDegrees());
            g_Release.pitch = AfxVrPlay::AimPitchForThrow(pitch);
            if (g_Release.pitch >  88.0f) g_Release.pitch =  88.0f;
            if (g_Release.pitch < -88.0f) g_Release.pitch = -88.0f;
            return;
        }
    }
    if (FiresBullets(GunInHand())) {
        // Where the gun is goes ahead of the shot.
        bool tell = false;
        fire = g_Pull.Step(fire, g_Barrels.along, tell);
        if (tell) g_TellShot = true;
    } else g_Pull.Reset();
    if (fire || alt) { if (!g_FireHeld && !g_AltFireHeld) g_HeldWeapon = g_Facts.weaponId; }
    if (fire != g_FireHeld)   { g_FireHeld = fire;   QueueMouseButton(false, fire); }
    if (alt != g_AltFireHeld) { g_AltFireHeld = alt; QueueMouseButton(true, alt); }
}

// One line a shot in console.log, so that a first evening with it can be looked at
// afterwards: how far the game's aim was from the hand, and how far the camera was from
// what the reckoning said, which while firing is the gun's kick.
void LogShot(bool left) {
    static int most = 600;
    if (most <= 0) return;
    most--;
    float base[3];
    AfxVr_GetBaseAngles(base);
    advancedfx::Message("AFXVR: shot %s%s%s, %i left, aim off the hand %.2f/%.2f, kick %.2f/%.2f, %i frame(s) late\n",
        g_Facts.weapon, left ? " in the left hand" : "", g_Facts.scoped ? " scoped" : "", g_Facts.clip,
        AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim - g_HandYaw), (float)g_SteadyPitch.aim - g_HandPitch,
        AfxVrMath::NormalizeDegrees(base[1] - (float)g_SteadyYaw.aim), base[0] - (float)g_SteadyPitch.aim, g_SteadyYaw.lag);
}

// What a hand would feel. The gun buzzes when it has fired, and both hands when hurt.
void FeelTheGame() {
    static AfxVrGameFacts was;
    if (g_Facts.valid && g_Facts.alive) {
        if (was.valid && was.alive) {
            // The number of rounds falls for one that was thrown away as well, and a shot that was
            // counted already may be seen in it a moment later.
            static double countedAt = -10.0;
            const double at = NowSeconds();
            const bool counted = g_Facts.shotsFired > was.shotsFired;
            if (counted) countedAt = at;
            const bool shot = counted || (at > g_ClipQuietUntil && at - countedAt > 0.25 && g_Facts.clip >= 0 && was.clip >= 0 && g_Facts.clip == was.clip - 1 && 0 == strcmp(g_Facts.weapon, was.weapon));
            if (shot) {
                const bool left = IsDual(GunInHand()) && AfxVrPair::kLeft == g_PairTurns.Gun();
                g_ShotNow = g_HoldShot = g_LeftAim.shot = true;
                (left ? g_LeftShotAt : g_ShotAt) = g_LastKickAt = at;
                LogShot(left);
                Buzz(left && LeftGunAims() ? 0 : 1, 0.8f, 35.0f);
            }
            if (g_Facts.health < was.health) {
                float hurt = 0.3f + (float)(was.health - g_Facts.health) / 60.0f;
                if (hurt > 1.0f) hurt = 1.0f;
                // The camera is thrown about by a hit as well, and that is not aim either.
                g_LastKickAt = g_HurtAt = NowSeconds();
                Buzz(0, hurt, 90.0f);
                Buzz(1, hurt, 90.0f);
            }
        }
    }
    was = g_Facts;
    if (IsDual(GunInHand())) g_PairRounds.See(NowSeconds(), g_Facts.weaponId, g_Facts.clip, g_Facts.reloadingKnown && g_Facts.reloading, g_PairTurns.Gun());
    else g_PairRounds.PutAway();
}

// Everything held down is held by a button that is down, and every way out of playing goes
// through ReleaseHeldKeys and ReleaseGameButtons.
//
// Which button does what is in MirvVrControls.h, Bindings: the VR menu shows that list and a
// test sees to it that nothing in it does two things at once. What is changed here is changed
// there too.
//
// Vive wands have no stick to push down, and a thumb rests on the pad: there the left grip still
// crouches where there is nothing to take.
void PlayingInput(float dt) {
    float x = 0.0f, y = 0.0f;

    float walkX = 0.0f, walkY = 0.0f;
    if (g_OnRange) {
        // CS2's player stays where they are: what is round them is not CS2's.
        for (int i = kHeldForward; i <= kHeldRight; i++) SetHeldKey(i, false);
        static double said = -100.0;
        if (GetVec2(g_MoveAction, x, y) && x * x + y * y > 0.5f && NowSeconds() - said > 20.0) { said = NowSeconds(); SayOnce("You stay at the line here: step or turn to aim", 3.0); }
    } else if (GetVec2(g_MoveAction, x, y)) { WalkFromStick(x, y); walkX = x; walkY = y; }
    else for (int i = kHeldForward; i <= kHeldRight; i++) SetHeldKey(i, false);
    g_WalkNow = sqrtf(walkX * walkX + walkY * walkY);

    int sentX = 0, sentY = 0;
    ReadGameNumbers();
    FeelTheGame();
    if (g_FireHeld && !AfxVrPlay::IsGrenade(g_Facts.weapon) && !KnifeInHand()) g_LastKickAt = NowSeconds();

    DecideTheBarrel();
    if (kAimHand == g_AimMethod) {
        AimWithHand(dt, sentX, sentY);
    } else if (kAimStick == g_AimMethod) {
        StickAim(dt, sentX, sentY);
    }

    if (kAimStick != g_AimMethod && GetVec2(g_TurnAction, x, y)) {
        const float across = fabsf(x) > fabsf(y) ? x : 0.0f;
        if (0 < g_Settings.snapTurn) {
            float step = AfxVrMath::SnapTurn(g_SnapTurn, across, (float)g_Settings.snapTurn);
            if (step) { AfxVr_AddYaw(step); g_FilterYaw.Reset(); }
        } else {
            float t = ShapeStick(across);
            if (t) AfxVr_AddYaw(-t * g_TurnSpeed * dt);
        }
        // Up: without the belt the next weapon, else the one in the hand is looked over where
        // there is no trackpad for that. Down is the crouch, for as long as it is held.
        const int flick = g_WeaponFlick.Step(y, x);
        if (!BeltWorks()) { if (flick > 0 || (flick && g_Made[1].hasStick)) QueueMouseWheel(flick); }
        else if (flick > 0 && !g_HasPad[1]) { QueueKeyTap('F'); Buzz(1, 0.3f, 15.0f); }
    }

    if (sentX || sentY) QueueMouseMove(sentX, sentY);

    // The right stick, clicked: the magazine out, or held, the weapon dropped.
    // Not while the stick is held down: that thumb is crouching.
    bool eject = false, crouch = false;
    if (kAimStick != g_AimMethod && !g_Made[1].hasStick && GetVec2(g_TurnAction, x, y)) crouch = AfxVrPlay::StickDown(x, y, g_Crouching);
    g_Crouching = crouch;
    switch (g_ReloadOrDrop.Step(GetPressed(g_RecenterAction) && (g_ReloadOrDrop.down || !crouch), NowSeconds(), 1.0)) {
    case 1: eject = !crouch; break;
    case 2: QueueKeyTap('G'); Buzz(1, 0.5f, 40.0f); break;
    default: break;
    }
    HandsOnBody(dt, eject);

    TakeTheFront();
    RadioInHand();

    if (g_Made[1].hasStick) crouch = !g_LeftTaken && !g_Hold.both && GetPressed(g_FreeLookAction);
    g_CrouchButton = crouch;
    SetHeldKey(kHeldCrouch, crouch || g_RealCrouch.on);
    if (!GetPressed(g_SeekBackAction) && !GetPressed(g_SeekForwardAction) && !GetPressed(g_SlowMoAction)) g_HandsFree = true;
    BombWithHands(sqrtf(walkX * walkX + walkY * walkY) > 0.5f);
    // The left trigger; with a gun in each hand that one fires, and B does it.
    const bool pair = IsDual(GunInHand()) && kAimHand == g_AimMethod && !g_Settings.onePull;
    SetHeldKey(kHeldUse,    NowSeconds() < g_BombUseUntil
        || (g_HandsFree && GetPressed(pair ? g_SlowMoAction : g_SeekBackAction) && !g_Radio.held && !g_LeftAtBomb && !g_Bomb.HoldsBackUse(g_BombSeen)));
    SetHeldKey(kHeldJump,   GetPressed(g_PauseAction));      // right A

    if (g_HandsFree) FireButtons();

    // The left stick's click: slow walk, at the press.
    const bool walkPress = GetPressed(g_ResetAction);
    if (walkPress && !g_PrevWalkToggle) {
        SetHeldKey(kHeldWalk, !g_HeldKey[kHeldWalk]);
        Buzz(0, 0.4f, g_HeldKey[kHeldWalk] ? 40.0f : 15.0f);
        SayOnce(g_HeldKey[kHeldWalk] ? "Slow walk: nobody hears you" : "Slow walk off");
    }
    g_PrevWalkToggle = walkPress;

    // The left A, or X: a tap shows who is alive or takes that away, and held it is the scoreboard.
    if (1 == g_ListOrScore.Step(GetPressed(g_PrevAction), NowSeconds(), 0.35)) { g_ListOpen = !g_ListOpen; Buzz(0, 0.3f, 15.0f); }
    const bool score = g_ListOrScore.down && g_ListOrScore.fired;
    if (score && !g_ScoreboardUp) {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        if (g_ViewsValid) g_ScorePose = InFrontOf(MiddleOf(g_Views), g_MenuDistanceMetres);
    }
    g_ScoreboardUp = score;
    SetHeldKey(kHeldScore, score);

    if (g_UpperTapped) QueueKeyTap('B');                     // left B (Y); held, it is the VR menu

    // The right trackpad looks the weapon over. Without the belt a press there picks a weapon,
    // and holding it looks that one over.
    const bool pad = g_PadIsButtons[1] ? g_Made[1].look : g_SoftPad[1].down;
    if (BeltWorks() ? pad && !g_PrevPad : 2 == g_PadHold.Step(pad, NowSeconds(), 0.6)) {
        QueueKeyTap('F');
        Buzz(1, 0.3f, 15.0f);
    }
    if (pad && !g_PrevPad && !BeltWorks() && !g_PadIsButtons[1] && GetPadOf(1, x, y)) {
        static const unsigned short slots[5] = { '5', '1', '2', '3', '4' };
        QueueKeyTap(slots[AfxVrPlay::PadZone(x, y)]);
        Buzz(1, 0.3f, 15.0f);
    }
    g_PrevPad = pad;
}
