// One hand on the gun or two, joined to the headset. The rules are in MirvVrHold.h. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.

extern bool g_VrMenuOpen;                    // in MirvVrXrMenu.inl

AfxVrHold::Kind KindInHand() {
    const AfxVrBody::Gun * gun = kAimHand == g_AimMethod ? GunInHand() : nullptr;
    return gun ? AfxVrHold::KindOf(gun->index) : AfxVrHold::kNone;
}

// Whether the left hand is where it can hold the gun, and how far from there. The gun is where
// it is seen.
bool LeftAtFront(float * away) {
    const AfxVrHold::Kind kind = KindInHand();
    if (AfxVrHold::kNone == kind || !g_HandValid[0] || !g_LeftTracked || !g_HandValid[1] || !g_AimValid[1]) return false;
    const float at[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
    const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
    const float from[3] = { grip.x, grip.y, grip.z };
    const XrQuaternionf q = TiltedAim(g_AimPose[1].orientation);
    const float aim[4] = { q.x, q.y, q.z, q.w };
    float in[3];
    AfxVrBody::InGun(at, from, aim, in[0], in[1], in[2]);
    const float off = AfxVrHold::FromFront(kind, GunInHand()->length, in);
    if (away) *away = off;
    return off < AfxVrHold::kFrontReach;
}

// Right after the hands are found and before anything asks where the gun points: from here on
// it points where it is held.
void HoldTheGun() {
    using namespace AfxVrHold;
    static double last = 0.0;
    const double now = NowSeconds();
    const float dt = (float)(now - last);
    last = now;
    UpdateTheGun();
    const bool grabbed = g_FrontGrabbed, shot = g_HoldShot;
    g_FrontGrabbed = g_HoldShot = false;
    const Kind kind = KindInHand();
    const bool playing = AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet && !g_Stage.On() && !g_VrMenuOpen && kNone != kind;
    if (!playing || !g_AimValid[1] || !g_HandValid[1]) {
        if (!playing) g_Hold.Stop();
        return;
    }

    Input in;
    in.now = now;
    in.dt = dt;
    in.kind = kind;
    in.weapon = g_Facts.weaponId ? g_Facts.weaponId : (unsigned)GunInHand()->index;
    in.length = GunInHand()->length;
    in.leftThere = g_HandValid[0] && g_LeftTracked;
    in.leftGone = LeftHandGone();
    in.grab = grabbed;
    in.squeezed = g_SoftSqueeze[0].down;
    in.scoped = g_Facts.scoped;
    in.busy = g_Settings.handReload && (g_Reload.inHand || g_Reload.gripping || AfxVrBody::kReady != g_Reload.StepNow());
    in.shot = shot;
    in.sights = SightsUp();
    in.strength = Strength(g_Settings.sway);

    // Where the left hand and the eyes are in the gun, as the wrist alone holds it.
    const XrQuaternionf wrist = TiltedAim(g_AimPose[1].orientation);
    const float aim[4] = { wrist.x, wrist.y, wrist.z, wrist.w };
    const XrVector3f grip = OnGun(0.0f, 0.0f, 0.0f);
    const float from[3] = { grip.x, grip.y, grip.z };
    const float left[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
    AfxVrBody::InGun(left, from, aim, in.left[0], in.left[1], in.left[2]);
    {
        std::lock_guard<std::mutex> lock(g_ViewMutex);
        for (int e = 0; e < 2; e++) {
            in.eye[e][0] = 1.0f;                 // in front of the gun: at no sights
            if (!g_ViewsValid) continue;
            const float eye[3] = { g_Views[e].pose.position.x, g_Views[e].pose.position.y, g_Views[e].pose.position.z };
            AfxVrBody::InGun(eye, from, aim, in.eye[e][0], in.eye[e][1], in.eye[e][2]);
        }
    }

    const int events = g_Hold.Step(in);
    if (events & kTook) { Buzz(0, 0.5f, 30.0f); Buzz(1, 0.2f, 15.0f); }
    if (events & kLetGo) Buzz(0, 0.2f, 12.0f);
    if (0.0f == g_Hold.up && 0.0f == g_Hold.right) return;

    const XrQuaternionf turn = QuatMul(QuatAxisAngle(0.0f, 1.0f, 0.0f, -g_Hold.right), QuatAxisAngle(1.0f, 0.0f, 0.0f, g_Hold.up));
    // Back from the gun to the controller that holds it.
    const XrQuaternionf none = { 0.0f, 0.0f, 0.0f, 1.0f }, down = AimOfGun(1, none), back = { -down.x, -down.y, -down.z, down.w };
    g_AimPose[1].orientation = QuatMul(QuatMul(wrist, turn), back);
    if (g_GunPoseValid) g_GunAim.orientation = QuatMul(QuatMul(TiltedAim(g_GunAim.orientation), turn), back);
}

// Once a frame while playing, after the hands have been to the belt and the gun's own parts.
void TakeTheFront() {
    float away = 0.0f;
    const bool at = LeftAtFront(&away) && !g_Hold.both && !g_Reload.inHand && !g_Radio.held;
    const bool free = at && !g_SoftSqueeze[0].down;
    if (free && !g_LeftAtFrontNow) { Buzz(0, 0.15f, 10.0f); g_FrontHints++; }
    g_LeftAtFrontNow = free;
    if (!at || !g_LeftGrabs || g_LeftTaken) return;
    // The radio hangs near a raised gun. The hand is at what it is nearer to.
    const float left[3] = { g_HandPose[0].position.x, g_HandPose[0].position.y, g_HandPose[0].position.z };
    if (g_Settings.radio && AfxVrBody::Distance(left, g_Spots.radio) < away) return;
    g_FrontGrabbed = g_LeftTaken = true;
}
