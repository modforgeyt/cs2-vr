// Playing a map: the hands, the gun, the buttons. Part of MirvVrXr.cpp, included inside its
// anonymous namespace; it is a file of its own only so that it can be read as one.

// --- the aim --------------------------------------------------------------------------

AfxVrGameFacts g_Facts;
AfxVrPlay::HandFilter g_FilterYaw, g_FilterPitch;
AfxVrPlay::SteadyAim g_SteadyYaw, g_SteadyPitch;
AfxVrPlay::ThrowTracker g_Throw;
double g_LastKickAt = -100.0;                 // when something last kicked the camera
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

// The pointing pose with the player's own tilt on it.
XrQuaternionf TiltedAim(const XrQuaternionf & q) {
    if (0.0f == g_Settings.aimTilt) return q;
    return QuatMul(q, QuatAxisAngle(1.0f, 0.0f, 0.0f, g_Settings.aimTilt * (float)(M_PI / 180.0)));
}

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
bool HandAimWorld(float & outYaw, float & outPitch) {
    if (!g_AimValid[1]) return false;

    XrPosef head;
    {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        if (!g_ViewsValid) return false;
        head = MiddleOf(g_Views);
    }

    const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
    float d[3];
    AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -1.0f, d[0], d[1], d[2]);

    const float reach = 15.0f;
    double ex = g_AimPose[1].position.x + d[0] * reach - head.position.x;
    double ey = g_AimPose[1].position.y + d[1] * reach - head.position.y;
    double ez = g_AimPose[1].position.z + d[2] * reach - head.position.z;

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
        && g_GunPoseValid && (!g_Facts.valid || g_Facts.alive);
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
    AfxVr_SetGun(true, angles, right + g_Settings.gunRight, forward + g_Settings.gunForward, up + g_Settings.gunUp,
                 eyeFov, AspectOfImage());
}

#include "MirvVrXrBody.inl"

// --- the buttons ----------------------------------------------------------------------

AfxVrPlay::TapOrHold g_ReloadOrDrop;
AfxVrPlay::Flick g_WeaponFlick;
bool g_PrevBuy = false, g_PrevPad = false;
bool g_ScoreboardUp = false;
XrPosef g_ScorePose = {};
bool g_TalkHeld = false;

void SetTalking(bool want) {
    if (want == g_TalkHeld) return;
    g_TalkHeld = want;
    QueueCommand(want ? "+voicerecord" : "-voicerecord");
}

// The trigger that closed a menu is still down when the game gets the hands back, and must
// not be the first shot: nothing is pressed until every trigger has been up once.
bool g_HandsFree = false;

// Trigger and B: fire, the other fire, and - with a grenade in the hand - the throw.
void FireButtons() {
    const bool fire = FireAllowed(GetPressed(g_SeekForwardAction), g_TriggerBack);     // right trigger
    bool alt = GetPressed(g_SlowMoAction);                 // B
    // The revolver's other fire is a shot like any other, so it waits for the reload as well.
    if (g_Facts.valid && 64 == g_Facts.item) alt = FireAllowed(alt, g_OtherFireBack);
    const double now = NowSeconds();
    const bool grenade = g_Facts.valid && AfxVrPlay::IsGrenade(g_Facts.weapon);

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
            Buzz(1, 0.6f, 30.0f);
        }
        return;
    }

    if (grenade && (g_FireHeld || g_AltFireHeld) && !fire && !alt) {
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
    if (fire != g_FireHeld)   { g_FireHeld = fire;   QueueMouseButton(false, fire); }
    if (alt != g_AltFireHeld) { g_AltFireHeld = alt; QueueMouseButton(true, alt); }
}

// One line a shot in console.log, so that a first evening with it can be looked at
// afterwards: how far the game's aim was from the hand, and how far the camera was from
// what the reckoning said, which while firing is the gun's kick.
void LogShot() {
    static int left = 600;
    if (left <= 0) return;
    left--;
    float base[3];
    AfxVr_GetBaseAngles(base);
    advancedfx::Message("AFXVR: shot %s%s, %i left, aim off the hand %.2f/%.2f, kick %.2f/%.2f, %i frame(s) late\n",
        g_Facts.weapon, g_Facts.scoped ? " scoped" : "", g_Facts.clip,
        AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim - g_HandYaw), (float)g_SteadyPitch.aim - g_HandPitch,
        AfxVrMath::NormalizeDegrees(base[1] - (float)g_SteadyYaw.aim), base[0] - (float)g_SteadyPitch.aim, g_SteadyYaw.lag);
}

// What a hand would feel. The gun buzzes when it has fired, and both hands when hurt.
void FeelTheGame() {
    static AfxVrGameFacts was;
    if (g_Facts.valid && g_Facts.alive) {
        if (was.valid && was.alive) {
            const bool shot = g_Facts.shotsFired > was.shotsFired
                || (g_Facts.clip >= 0 && was.clip >= 0 && g_Facts.clip == was.clip - 1 && 0 == strcmp(g_Facts.weapon, was.weapon));
            if (shot) { g_ShotNow = true; LogShot(); g_LastKickAt = NowSeconds(); Buzz(1, 0.8f, 35.0f); }
            if (g_Facts.health < was.health) {
                float hurt = 0.3f + (float)(was.health - g_Facts.health) / 60.0f;
                if (hurt > 1.0f) hurt = 1.0f;
                // The camera is thrown about by a hit as well, and that is not aim either.
                g_LastKickAt = NowSeconds();
                Buzz(0, hurt, 90.0f);
                Buzz(1, hurt, 90.0f);
            }
        }
    }
    was = g_Facts;
}

// Everything held down is held by a button that is down, and every way out of playing goes
// through ReleaseHeldKeys and ReleaseGameButtons.
//
//                left hand                          right hand
//   stick        walk                               turn
//   stick click  slow walk on and off               magazine out; held, drop the weapon
//   trigger      use: defuse, open, pick up         fire, throw, plant
//   grip         take ammo, pull the slide;         take a weapon off the belt;
//                anywhere else, crouch              anywhere else, talk
//   A            scoreboard, while held             jump
//   B            buy menu                           the other fire: scope, silencer, burst
//   trackpad     VR menu; held, Escape              -
//
// With the belt or the hand reload turned off in the VR menu, the right stick's up and down
// and the right trackpad change weapon, and the stick's click reloads.
void PlayingInput(float dt) {
    float x = 0.0f, y = 0.0f;

    if (GetVec2(g_MoveAction, x, y)) WalkFromStick(x, y);
    else for (int i = kHeldForward; i <= kHeldRight; i++) SetHeldKey(i, false);

    int sentX = 0, sentY = 0;
    ReadGameNumbers();
    FeelTheGame();
    if (g_FireHeld && !AfxVrPlay::IsGrenade(g_Facts.weapon)) g_LastKickAt = NowSeconds();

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
        // Up is the weapon before, down the one after, as on a mouse wheel.
        int flick = g_WeaponFlick.Step(y, x);
        if (flick && !BeltWorks()) QueueMouseWheel(flick);
    }

    if (sentX || sentY) QueueMouseMove(sentX, sentY);

    // The right stick, clicked: the magazine out, or held, the weapon dropped.
    bool eject = false;
    switch (g_ReloadOrDrop.Step(GetPressed(g_RecenterAction), NowSeconds(), 0.7)) {
    case 1: eject = true; break;
    case 2: QueueKeyTap('G'); Buzz(1, 0.5f, 40.0f); break;
    default: break;
    }
    HandsOnBody(dt, eject);

    // A grip that took something is not also a crouch or a word on the radio.
    SetHeldKey(kHeldCrouch, !g_LeftTaken && GetPressed(g_FreeLookAction));   // left grip
    if (!GetPressed(g_SeekBackAction) && !GetPressed(g_SeekForwardAction) && !GetPressed(g_SlowMoAction)) g_HandsFree = true;
    SetHeldKey(kHeldUse,    g_HandsFree && GetPressed(g_SeekBackAction));   // left trigger
    SetHeldKey(kHeldJump,   GetPressed(g_PauseAction));      // right A
    SetTalking(!g_RightTaken && GetPressed(g_ModeAction));   // right grip

    if (g_HandsFree) FireButtons();

    bool walkPress = GetPressed(g_ResetAction);              // left stick click
    if (walkPress && !g_PrevWalkToggle) SetHeldKey(kHeldWalk, !g_HeldKey[kHeldWalk]);
    g_PrevWalkToggle = walkPress;

    const bool score = GetPressed(g_PrevAction);             // left A (X)
    if (score && !g_ScoreboardUp) {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        if (g_ViewsValid) g_ScorePose = InFrontOf(MiddleOf(g_Views), g_MenuDistanceMetres);
    }
    g_ScoreboardUp = score;
    SetHeldKey(kHeldScore, score);

    const bool buy = GetPressed(g_NextAction);               // left B (Y)
    if (buy && !g_PrevBuy) QueueKeyTap('B');
    g_PrevBuy = buy;

    const bool pad = g_SoftPad[1].down;
    if (pad && !g_PrevPad && !BeltWorks() && GetPadOf(1, x, y)) {
        static const unsigned short slots[5] = { '5', '1', '2', '3', '4' };
        QueueKeyTap(slots[AfxVrPlay::PadZone(x, y)]);
        Buzz(1, 0.3f, 15.0f);
    }
    g_PrevPad = pad;
}
