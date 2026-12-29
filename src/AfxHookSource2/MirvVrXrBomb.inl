// The bomb's keypad and note joined to the hands, the game and the picture, and the line to a
// private server's add-on. The rules are in MirvVrBomb.h. Part of MirvVrXr.cpp, included
// inside its anonymous namespace.

AfxVrBomb::BombInput g_BombSeen;             // what it went by this frame
double g_BombUseUntil = 0.0;

// Turned to the eyes, wherever it is.
void FaceTheEyes(XrPosef & pose, const XrVector3f & eyes) {
    const float dx = eyes.x - pose.position.x, dy = eyes.y - pose.position.y, dz = eyes.z - pose.position.z;
    AfxVrMath::YawThenPitchQuat(atan2f(dx, dz), -atan2f(dy, sqrtf(dx * dx + dz * dz)),
        pose.orientation.x, pose.orientation.y, pose.orientation.z, pose.orientation.w);
}

// The lying bomb from the eyes, in metres in the room: how far, and which way.
float LyingBomb(XrVector3f & way) {
    float base[3], offset[3];
    AfxVr_GetBaseOrigin(base);
    AfxVr_GetEyeOffset(offset);
    float d[3];
    for (int k = 0; k < 3; k++) d[k] = g_Facts.bombAt[k] - base[k] - offset[k];
    const float a = AfxVr_YawOffsetDegrees() * (float)(M_PI / 180.0), c = cosf(a), s = sinf(a);
    const float forward = d[0] * c + d[1] * s, left = -d[0] * s + d[1] * c;
    way.x = -left / AfxVrMath::kUnitsPerMetre;
    way.y = d[2] / AfxVrMath::kUnitsPerMetre;
    way.z = -forward / AfxVrMath::kUnitsPerMetre;
    const float away = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
    if (!(away > 0.01f)) return 0.0f;
    way.x /= away; way.y /= away; way.z /= away;
    return away;
}

void StopBomb() {
    g_PadShown = g_FingerShown = g_NoteShown = false;
    g_RightAtBomb = g_LeftAtBomb = false;
    g_BombUseUntil = 0.0;
    g_BombAim = BombAim();
    g_Pad.armed = false;
    g_Bomb.doing = AfxVrBomb::BombHands::kNothing;
}

// Where the keys of the bomb are while it is in the hand: on top of it, turned to the eyes of
// whoever holds it.
XrPosef BombInHand() {
    XrPosef pad;
    const XrQuaternionf turn = TiltedAim(g_AimPose[1].orientation);
    const XrVector3f d = Turned(turn, -0.050f, 0.030f, -0.055f);
    pad.position = { g_HandPose[1].position.x + d.x, g_HandPose[1].position.y + d.y, g_HandPose[1].position.z + d.z };
    pad.orientation = QuatMul(turn, QuatAxisAngle(1.0f, 0.0f, 0.0f, -0.6f));
    return pad;
}

// Once a frame while playing, after the hands and before the buttons.
void BombWithHands(bool walking) {
    using namespace AfxVrBomb;
    const double now = NowSeconds();
    static double shownAt = -100.0, lyingAt = -100.0;
    static bool triggerWas = false, useWas = false;

    BombInput in;
    in.now = now;
    in.on = BombByHand();
    in.holding = HoldingBomb();
    in.carrying = !in.holding && CarryingBomb();
    in.lying = !in.holding && !in.carrying && g_Facts.bombLying;
    in.id = in.holding ? g_Facts.weaponId : (in.lying ? g_Facts.bombId : 0);
    in.inSite = g_Facts.inBombSite;
    in.siteKnown = g_Facts.bombSiteKnown;
    in.walk = walking;
    in.server = g_Link.Live() && (in.inSite || !in.siteKnown);
    const bool trigger = g_HandsFree && GetPressed(g_SeekForwardAction), use = g_HandsFree && !g_Radio.held && GetPressed(g_SeekBackAction);
    in.trigger = trigger;

    bool views = false;
    const XrPosef head = HeadNow(views);
    const bool hands = in.on && views && g_HandValid[0] && g_HandValid[1] && g_AimValid[0] && g_AimValid[1];
    if (in.lying) lyingAt = now;

    if (!in.on) g_Pad.Reset();         // half a code does not live on in the next life

    // --- where the pad is ---
    // On the bomb in the hand. A lying one is on the game's floor, which nobody's arm reaches
    // from a crouch that is a button, so its pad comes up to the hand, on the way to it.
    XrVector3f grab = {};
    g_PadShown = g_NoteShown = false;
    if (hands && in.holding) {
        g_PadShown = !g_Bomb.armed && BombHands::kNothing == g_Bomb.doing;
        g_PadPose = BombInHand();
        g_PadWidth = 0.105f;
        // The note with the code is stuck on the bomb, right under the keys, a little askew.
        g_NoteShown = BombHands::kPlanting != g_Bomb.doing;
        g_NoteWidth = 0.10f;
        const float under = 0.5f * (g_PadWidth * (float)kPadHeight / (float)kPadWidth
            + g_NoteWidth * (float)MirvVrText::kNoteHeight / (float)MirvVrText::kNoteWidth) + 0.008f;
        const XrVector3f d = Turned(g_PadPose.orientation, 0.0f, -under, 0.0f);
        g_NotePose.position = { g_PadPose.position.x + d.x, g_PadPose.position.y + d.y, g_PadPose.position.z + d.z };
        g_NotePose.orientation = QuatMul(g_PadPose.orientation, QuatAxisAngle(0.0f, 0.0f, 1.0f, -0.06f));
    } else if (hands && in.lying) {
        XrVector3f way;
        const float away = LyingBomb(way);
        const float reach = away < 0.60f ? away : 0.60f;
        grab.x = head.position.x + way.x * reach; grab.y = head.position.y + way.y * reach; grab.z = head.position.z + way.z * reach;
        g_PadShown = BombHands::kNothing == g_Bomb.doing;
        g_PadPose.position.x = head.position.x + way.x * 0.85f * reach;
        g_PadPose.position.y = head.position.y + way.y * 0.85f * reach + 0.25f;
        g_PadPose.position.z = head.position.z + way.z * 0.85f * reach;
        // One at the feet: out in front of the chest, and not under the chin.
        const float outX = g_PadPose.position.x - head.position.x, outZ = g_PadPose.position.z - head.position.z;
        const float out = sqrtf(outX * outX + outZ * outZ), least = 0.26f;
        if (out < least) {
            const float yaw = g_Body.yaw * (float)(M_PI / 180.0);
            g_PadPose.position.x -= sinf(yaw) * (least - out);
            g_PadPose.position.z -= cosf(yaw) * (least - out);
        }
        FaceTheEyes(g_PadPose, head.position);
        g_PadWidth = 0.14f;
        // Its note stays down there on it. As wide as it has to be to be read from up here.
        g_NoteShown = away > 0.2f;
        g_NoteWidth = 0.12f * away > 0.10f ? 0.12f * away : 0.10f;
        g_NotePose.position = { head.position.x + way.x * away, head.position.y + way.y * away + 0.08f, head.position.z + way.z * away };
        g_NotePose.orientation = Facing(g_NotePose.position, head);
        g_NotePose.orientation = QuatMul(g_NotePose.orientation, QuatAxisAngle(0.0f, 0.0f, 1.0f, -0.06f));
    }

    // --- the finger ---
    float front = 1.0f;
    g_FingerShown = false;
    if (g_PadShown) {
        if (now - shownAt > 4.0) g_Pad.Reset();
        shownAt = now;
        const XrVector3f f = Turned(g_AimPose[0].orientation, 0.0f, 0.0f, -0.05f);
        const XrVector3f tip = { g_AimPose[0].position.x + f.x, g_AimPose[0].position.y + f.y, g_AimPose[0].position.z + f.z };
        const float q[4] = { -g_PadPose.orientation.x, -g_PadPose.orientation.y, -g_PadPose.orientation.z, g_PadPose.orientation.w };
        float x, y;
        AfxVrMath::QuatRotate(q[0], q[1], q[2], q[3], tip.x - g_PadPose.position.x, tip.y - g_PadPose.position.y, tip.z - g_PadPose.position.z, x, y, front);
        const float u = x / g_PadWidth + 0.5f, v = 0.5f - y / (g_PadWidth * (float)kPadHeight / (float)kPadWidth);
        in.pad = g_Pad.Step(true, u, v, front, now);
        // The trigger does it as well, with the finger over the keys.
        static bool tapped = false;
        const bool tap = GetPressed(g_SeekBackAction);
        if (tap && !tapped && kPadNothing == in.pad && g_Pad.under >= 0 && front < 0.12f) in.pad = g_Pad.Type('0', now);
        tapped = tap;
        g_FingerShown = u > -0.3f && u < 1.3f && v > -0.3f && v < 1.3f && front > -0.05f && front < 0.20f;
        g_FingerPose.position = tip;
        g_FingerPose.orientation = g_PadPose.orientation;
        if (kPadKey == in.pad) Buzz(0, 0.5f, 15.0f);
        if (kPadWrong == in.pad) { Buzz(0, 1.0f, 150.0f); SayOnce("Wrong code. Try again", 2.5); }
        if (kPadRight == in.pad) { Buzz(0, 1.0f, 60.0f); Buzz(1, 0.6f, 60.0f); advancedfx::Message("AFXVR: bomb code typed%s.\n", in.lying ? " on the ground" : ""); }
        if (g_Pad.right && kPadRight != in.pad) g_Pad.Reset();
    } else if (g_Pad.right) {
        g_Pad.Reset();
    }

    // Walked into while typing, which picks it up: out it comes again, with what was typed.
    static bool drawn = false;
    if (!in.carrying) drawn = false;
    else if (!drawn && in.on && !g_Pad.typed.empty() && now - lyingAt < 0.5 && BombHands::kNothing == g_Bomb.doing) { drawn = true; QueueCommand("slot5"); }

    // --- taking it ---
    const bool lyingInReach = hands && in.lying;
    const XrVector3f & r = g_HandPose[1].position, & l = g_HandPose[0].position;
    const float toRight[3] = { r.x, r.y, r.z }, toLeft[3] = { l.x, l.y, l.z }, there[3] = { grab.x, grab.y, grab.z };
    // A trigger that went down elsewhere stays what it was until it comes up.
    if (!trigger || !triggerWas) g_RightAtBomb = lyingInReach && AfxVrBody::Distance(toRight, there) < 0.20f;
    const bool typing = g_FingerShown && front < 0.12f;
    if (!use || !useWas) g_LeftAtBomb = lyingInReach && !typing && AfxVrBody::Distance(toLeft, there) < 0.20f;
    in.grab = (g_RightAtBomb && trigger && !triggerWas) || (g_LeftAtBomb && use && !useWas);
    triggerWas = trigger;
    useWas = use;

    in.aimed = g_BombAim.on && ++g_BombAim.frames > g_SteadyYaw.lag + 1
        && fabsf(AfxVrMath::NormalizeDegrees((float)g_SteadyYaw.aim - g_BombAim.yaw)) < 1.5f
        && fabsf((float)g_SteadyPitch.aim - g_BombAim.pitch) < 1.5f;

    const int before = g_Bomb.doing;
    g_Bomb.Step(in);
    g_BombSeen = in;
    if (g_Bomb.doing != before && BombHands::kPlanting == g_Bomb.doing) advancedfx::Message("AFXVR: planting.\n");
    if (g_Bomb.say) SayOnce(g_Bomb.say, 2.5);
    switch (g_Bomb.ask) {
    case kAskUse:        g_BombUseUntil = now + 0.08; break;
    case kAskTakeOut:    QueueCommand("slot5"); break;
    case kAskServerArm:  QueueCommand("cs2vr_bomb arm"); break;
    case kAskServerTake: QueueCommand("cs2vr_bomb grab"); break;
    default: break;
    }

    if (g_Bomb.aim && g_Facts.bombLying) {
        // From the game's own eyes, which are what it looks for things to use with.
        float base[3];
        AfxVr_GetBaseOrigin(base);
        const float x = g_Facts.bombAt[0] - base[0], y = g_Facts.bombAt[1] - base[1], z = g_Facts.bombAt[2] + 3.0f - base[2];
        if (!g_BombAim.on) g_BombAim.frames = 0;
        g_BombAim.on = true;
        g_BombAim.yaw = atan2f(y, x) * 57.29578f;
        g_BombAim.pitch = -atan2f(z, sqrtf(x * x + y * y)) * 57.29578f;
        if (g_BombAim.pitch > 88.0f) g_BombAim.pitch = 88.0f;
    } else {
        g_BombAim = BombAim();
    }
}

// --- the server's add-on ------------------------------------------------------------------

// Where the hands are, for the others to see, if the server has said it can show them, and where
// the barrel is for one that starts shots there.
void EngineThread_TellHands() {
    using namespace AfxVrBomb;
    if (!g_Link.Live()) { g_Teller.last.clear(); NoBarrels(); return; }
    const double now = NowSeconds();
    const bool playing = AfxVrMath::kVrModePlay == g_Mode.mode && !g_Stage.On() && g_Facts.valid && g_Facts.alive;
    bool views = false;
    const XrPosef head = HeadNow(views);
    if (!g_Settings.showHands || !playing || !views || g_AimMethod != kAimHand) {
        NoBarrels();
        const std::string line = g_Teller.Stop(now);
        if (!line.empty()) QueueCommand(line.c_str());
        return;
    }

    // From the game's own eyes, which are what the server knows, and not the player's in the room.
    float offset[3];
    AfxVr_GetEyeOffset(offset);
    SentHand hands[2];
    for (int h = 0; h < 2; h++) {
        SentHand & s = hands[h];
        s.shown = g_HandValid[h] && g_AimValid[h] && !(0 == h && LeftHandGone());
        if (!s.shown) continue;
        AfxVrMath::RoomOffsetToWorld(AfxVr_YawOffsetDegrees(), g_HandPose[h].position.x - head.position.x,
            g_HandPose[h].position.y - head.position.y, g_HandPose[h].position.z - head.position.z, s.at);
        for (int k = 0; k < 3; k++) s.at[k] += offset[k];
        XrQuatToSourceAngles(AimOfGun(h, g_AimPose[h].orientation), s.angles[0], s.angles[1], s.angles[2]);
        s.angles[1] += AfxVr_YawOffsetDegrees();
    }

    int item = kSentNothing, state = 0;
    if (HandReloadWorks()) {
        const AfxVrBody::Gun * gun = GunInHand();
        const int step = g_Reload.StepNow();
        state = AfxVrBody::kEmpty == step ? 1 : (AfxVrBody::kUncocked == step ? 2 : 0);
        if (g_Reload.inHand) {
            switch (gun->feed) {
            case AfxVrBody::kFeedShells:   item = kSentShell; break;
            case AfxVrBody::kFeedBelt:     item = kSentBox; break;
            case AfxVrBody::kFeedCylinder: item = kSentLoader; break;
            default: item = gun->length < 0.30f ? kSentPistolMagazine : kSentRifleMagazine; break;
            }
        }
    }
    if (g_Grenade.gripping || g_Grenade.ring) item = kSentPin;
    if (g_Grenade.lighter) item = kSentLighter;
    const bool shown[2] = { hands[0].shown, hands[1].shown };
    SetTheBarrels(head, offset, shown);
    const std::string line = g_Teller.Step(now, hands, item, state, g_Link.can >= 4 ? &g_Barrels : nullptr, g_TellShot);
    if (!line.empty()) { QueueCommand(line.c_str()); g_TellShot = false; }
}
