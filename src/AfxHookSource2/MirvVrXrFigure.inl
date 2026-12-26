// The player's own body joined to the headset, the game and the picture. How it moves is in
// MirvVrFigure.h. Part of MirvVrXr.cpp, included inside its anonymous namespace.

// Whether CS2's own arms were left out of the eyes' pictures lately. If they never are, though
// a gun is out, their entity is not the one it is taken for: then those stay, and the body goes
// without its own rather than showing four.
bool OwnArms() {
    if (!g_Settings.ownArms) return false;
    static unsigned hidden = 0, none = 0;        // and for how many pictures there were none
    static double since = 0.0, seen = -100.0;
    static bool given = false;
    const double now = NowSeconds();
    const unsigned count = g_AfxVrHidden.arms.load(std::memory_order_relaxed);
    if (count != hidden) { hidden = count; seen = now; none = 0; } else none++;
    const bool out = g_Facts.weapon[0] && g_FigureShown && !g_Mode.sheet;
    if (!out) { since = now; none = 0; }
    if (now - seen < 1.0 || none < 8) {
        if (given) advancedfx::Message("AFXVR: CS2's own arms are found again, so your body has its own.\n");
        given = false;
    } else if (!given && now - since > 3.0 && none > 60) {
        given = true;
        advancedfx::Message("AFXVR: CS2's own arms cannot be left out%s, so they stay and your body goes without.\n", g_Facts.armsId ? "" : " (this version of CS2 keeps them somewhere else)");
    }
    return !given;
}

// Which things of the game's own are not drawn, for the thread that draws them.
void HideTheGames(bool body, bool arms) {
    g_HiddenFor = 1;
    g_AfxVrHidden.pawnId.store(body ? g_Facts.pawnId : 0, std::memory_order_relaxed);
    g_AfxVrHidden.armsId.store(arms ? g_Facts.armsId : 0, std::memory_order_relaxed);
}

// A point of the body at rest, where it is now.
void OnFigure(int bone, const float rest[3], float out[3]) {
    const float * m = g_Scene.body.pose.bone[bone];
    for (int r = 0; r < 3; r++) out[r] = m[r * 4] * rest[0] + m[r * 4 + 1] * rest[1] + m[r * 4 + 2] * rest[2] + m[r * 4 + 3];
}

// From the belt's middle, as MirvVrGear has it, to the body at rest.
void AtRest(const float at[3], float out[3]) {
    out[0] = at[0]; out[1] = g_Figure.build.eyes.y - 0.62f + at[1]; out[2] = g_Figure.build.eyes.z + MirvVrGear::kBehind + at[2];
}

XrQuaternionf TurnOf(const MirvVrFigure::Turn3 & t) {
    // By its largest part, so that nothing small is divided by.
    const float m[3][3] = { { t.x.x, t.y.x, t.z.x }, { t.x.y, t.y.y, t.z.y }, { t.x.z, t.y.z, t.z.z } };
    XrQuaternionf q;
    const float sum = m[0][0] + m[1][1] + m[2][2];
    if (sum > 0.0f) { const float s = 2.0f * sqrtf(1.0f + sum); q.w = 0.25f * s; q.x = (m[2][1] - m[1][2]) / s; q.y = (m[0][2] - m[2][0]) / s; q.z = (m[1][0] - m[0][1]) / s; }
    else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s = 2.0f * sqrtf(1.0f + m[0][0] - m[1][1] - m[2][2]); q.w = (m[2][1] - m[1][2]) / s; q.x = 0.25f * s; q.y = (m[0][1] + m[1][0]) / s; q.z = (m[0][2] + m[2][0]) / s; }
    else if (m[1][1] > m[2][2]) { const float s = 2.0f * sqrtf(1.0f + m[1][1] - m[0][0] - m[2][2]); q.w = (m[0][2] - m[2][0]) / s; q.x = (m[0][1] + m[1][0]) / s; q.y = 0.25f * s; q.z = (m[1][2] + m[2][1]) / s; }
    else { const float s = 2.0f * sqrtf(1.0f + m[2][2] - m[0][0] - m[1][1]); q.w = (m[1][0] - m[0][1]) / s; q.x = (m[0][2] + m[2][0]) / s; q.y = (m[1][2] + m[2][1]) / s; q.z = 0.25f * s; }
    return q;
}

// Where everything on the belt is, for the hands: on the body that is seen, or where it would be.
void FindSpots(const float eyes[3]) {
    using namespace AfxVrBody;
    const float down = g_Settings.beltDown * 0.01f;
    SpotsOf(eyes, g_Body.yaw, down, g_Spots);
    if (!g_FigureShown) return;
    const auto find = [](const Place & p, bool chest, float out[3]) {
        const float at[3] = { p.right, g_Figure.build.eyes.y + p.up, g_Figure.build.eyes.z - p.forward };
        OnFigure(chest ? MirvVrFigure::kChest : MirvVrFigure::kPelvis, at, out);
    };
    for (int i = 0; i < kSlotCount; i++) find(SlotPlace(i, 0.62f, true), i >= kSlotHe, g_Spots.slot[i]);
    find(PouchPlace(0.62f), false, g_Spots.pouch);
    find(RadioPlace(0.62f, true), true, g_Spots.radio);
}

void StopFigure() {
    g_FigureMoves.Stop();
    g_FigureShown = false;
    g_Scene.body = MirvVrProps::Body();
    HideTheGames(false, false);
}

// How the body stands this frame. False if there is none to be seen.
bool EngineThread_BuildFigure(const XrPosef & head, const float eyes[3], float dt) {
    using namespace MirvVrFigure;
    const int thing = 2 == g_Facts.team ? (int)MirvVrGear::kFigureT : (int)MirvVrGear::kFigureCt;
    static int was = 0;
    if (!g_Settings.body || kAimHand != g_AimMethod) { StopFigure(); was = 0; return false; }
    if (thing != was) { g_FigureMoves.Stop(); was = thing; }
    MirvVrProps::UseCharacter(thing, g_Settings.gameModels ? g_Facts.character : "");

    g_Scene.body.thing = thing;             // so that it is made, if it is not there yet
    g_Scene.body.pose.valid = false;
    if (!MirvVrProps::FigureBuild(thing, g_Figure)) { g_FigureShown = false; HideTheGames(false, false); return false; }

    float base[3], offset[3];
    AfxVr_GetBaseOrigin(base);
    AfxVr_GetEyeOffset(offset);
    const float metre = AfxVrMath::kUnitsPerMetre;
    Input in;
    for (int k = 0; k < 3; k++) in.eyes[k] = eyes[k];
    in.yaw = g_Body.yaw;
    { float pitch, yaw, roll; XrQuatToSourceAngles(head.orientation, pitch, yaw, roll); in.look = pitch; }
    in.down = g_Settings.beltDown * 0.01f;
    in.dt = dt;
    in.onGround = g_Facts.onGround;
    // The game's own floor, for the room's is wherever the player's real one is. Their eyes are
    // where the camera is, so that is measured down from them.
    float above = g_Facts.feetKnown ? (base[2] + offset[2] - g_Facts.feetZ) / metre : 1.626f;
    if (!(above > 0.3f && above < 2.6f)) above = 1.626f;
    // Between one frame and the next the camera of a crouch glides and the feet do not jump.
    in.floor = head.position.y - above;
    const float turn = AfxVr_YawOffsetDegrees() * (float)(M_PI / 180.0), c = cosf(turn), s = sinf(turn);
    in.mapTurn = turn;
    in.mapAt[0] = -(base[1] + offset[1]) / metre - (c * head.position.x + s * head.position.z);
    in.mapAt[1] = -(base[0] + offset[0]) / metre - (-s * head.position.x + c * head.position.z);

    const AfxVrBody::Gun * gun = GunInHand();
    const bool grenade = AfxVrBody::IsThrown(gun);
    for (int h = 0; h < 2; h++) {
        Hand & o = in.hand[h];
        o.valid = g_HandValid[h] && (h ? g_AimValid[1] : !LeftHandGone());
        const XrVector3f & at = g_HandPose[h].position;
        o.at[0] = at.x; o.at[1] = at.y; o.at[2] = at.z;
        o.gun = 1 == h && gun && gun->slot <= AfxVrBody::kSlotZeus && AfxVrBody::kSlotKnife != gun->slot && !grenade;
        const XrQuaternionf q = o.gun ? TiltedAim(g_AimPose[1].orientation) : g_HandPose[h].orientation;
        o.turn[0] = q.x; o.turn[1] = q.y; o.turn[2] = q.z; o.turn[3] = q.w;
        float v = 0.0f;
        o.squeeze = GetFloatOf(g_SqueezeAction, h, v) ? v : 0.0f;
        v = 0.0f;
        o.trigger = GetFloatOf(g_TriggerAction, h, v) ? v : 0.0f;
        // Whatever it holds, it holds.
        if (1 == h && gun && !o.gun) o.squeeze = o.trigger = 1.0f;
        if (0 == h && (g_Reload.inHand || g_Reload.gripping || g_Grenade.lighter || g_Grenade.gripping || g_Grenade.ring)) o.squeeze = o.trigger = fmaxf(o.squeeze, 0.75f);
        if (0 == h && g_Hold.both) {
            // Where it holds the gun, not a finger's width beside it.
            const bool pistol = AfxVrHold::kPistol == KindInHand();
            const XrVector3f p = pistol ? OnGun(0.005f, -0.035f, -0.030f) : OnGun(g_Hold.along, 0.005f, 0.0f);
            const XrQuaternionf aim = TiltedAim(g_AimPose[1].orientation);
            const XrQuaternionf t = pistol ? QuatMul(aim, QuatAxisAngle(1.0f, 0.0f, 0.0f, 1.0f)) : QuatMul(aim, QuatAxisAngle(0.0f, 0.0f, 1.0f, 1.2f));
            o.at[0] = p.x; o.at[1] = p.y; o.at[2] = p.z;
            o.turn[0] = t.x; o.turn[1] = t.y; o.turn[2] = t.z; o.turn[3] = t.w;
            o.squeeze = pistol ? 0.8f : 0.65f; o.trigger = 0.6f;
        }
        if (0 == h && g_Radio.held) { o.squeeze = 0.62f; o.trigger = 0.55f; }      // round it, not through it
    }
    g_FigureMoves.Solve(g_Figure.build, in, g_Scene.body.pose);
    g_FigureShown = g_Scene.body.pose.valid;
    g_Scene.body.build = g_Figure.which;
    g_Scene.floorKnown = g_Facts.feetKnown && g_Facts.onGround;
    g_Scene.floor = in.floor;
    const bool arms = OwnArms();
    HideTheGames(g_FigureShown, g_FigureShown && g_Settings.ownArms);
    if (g_FigureShown && !arms) {
        // Each sleeve ends at its shoulder.
        for (int h = 0; h < 2; h++) for (int k = kUpperArm; k < kThigh; k++) {
            float * m = g_Scene.body.pose.bone[Of(h, k)];
            const V3 & at = g_Scene.body.pose.frame[Of(h, kUpperArm)].at;
            for (int i = 0; i < 12; i++) m[i] = 0.0f;
            m[3] = at.x; m[7] = at.y; m[11] = at.z;
        }
    }
    return g_FigureShown;
}
