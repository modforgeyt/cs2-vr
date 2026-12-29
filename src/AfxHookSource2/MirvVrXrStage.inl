// CS2's scenes with characters in them, stood in: MirvVrStage.h joined to the game, the hands and
// the picture. Part of MirvVrXr.cpp, included inside its anonymous namespace.
//
// The characters are CS2's own, in CS2's own map and light, so there is nothing to draw but a
// sign. Its window for picking a side is not shown over them: pointing at one of the two says
// the same. Without the scene, on a map that has none, that window comes up as it always has.

AfxVrStage::Seen g_StageSeen;
XrPosef g_SignPose = {};
MirvVrText::SignState g_Sign;
CursorSnapshot g_StageCursor;                // engine thread; travels with the frame's record
bool g_StagePressed = false;
double g_SideAskedAt = -100.0;
AfxVrStage::Choice g_SideAsked = AfxVrStage::kNone;
unsigned g_AlignNotBefore = 0;               // how many views of the game's must have come first

// A place in the map, in the room.
XrVector3f InRoom(const float at[3], const XrPosef & head) {
    float base[3], offset[3], d[3];
    AfxVr_GetBaseOrigin(base);
    AfxVr_GetEyeOffset(offset);
    for (int k = 0; k < 3; k++) d[k] = at[k] - base[k] - offset[k];
    const float a = AfxVr_YawOffsetDegrees() * (float)(M_PI / 180.0), c = cosf(a), s = sinf(a), m = AfxVrMath::kUnitsPerMetre;
    const float forward = d[0] * c + d[1] * s, left = -d[0] * s + d[1] * c;
    return { head.position.x - left / m, head.position.y + d[2] / m, head.position.z - forward / m };
}

void StandAt(const AfxVrStage::Spot & spot) {
    AfxVr_SetStand(true, spot.at, spot.yaw);
    AfxVr_AddYaw(AfxVrMath::NormalizeDegrees(spot.yaw - BodyForwardWorldDegrees()));
    AfxVr_ResetMove();
    g_RoomRefValid = false;
}

void LeaveStage() {
    AfxVr_SetStand(false, nullptr, 0.0f);
    AfxVr_ResetMove();
    g_RoomRefValid = false;
    // Then the way the player faces, as soon as the game's own view is back.
    g_AlignToPlayerPending = true;
    g_AlignNotBefore = AfxVr_PlausibleViewCount() + 1;
    g_StageCursor = CursorSnapshot();
    g_SideAsked = AfxVrStage::kNone;
}

// Once a frame, when it is decided what the headset shows and before anything goes by it.
void EngineThread_Stage(const AfxVrMath::ModeResult & mode, const char * level) {
    using namespace AfxVrStage;
    static double nextLook = 0.0;
    static std::string levelWas;
    static bool told = false;
    const double now = NowSeconds();
    if (!g_Settings.teamScenes || AfxVrMath::kVrModePlay != mode.mode || levelWas != level) {
        // Another map, or none: straight out, there is nothing left to stand in.
        if (g_Stage.On()) LeaveStage();
        g_Stage.Stop();
        g_StageSeen = Seen();
        nextLook = 0.0;
        told = false;
        levelWas = level;
        return;
    }

    bool known = false;
    const bool coming = AfxVr_TeamsComingOn(known);
    if (now >= nextLook) {
        // Nearly always there is no scene, and then nothing is looked for.
        const bool look = mode.sheet || coming || g_Stage.On();
        if (look || !known) AfxVr_FindStage(g_StageSeen); else g_StageSeen = Seen();
        nextLook = now + (look ? 0.15 : 1.0);
    }

    Stage::Input in;
    in.now = now;
    in.wanted = true;
    in.window = mode.sheet;
    float angles[3];
    in.camera.known = AfxVr_GetGameCamera(in.camera.at, angles);
    in.camera.yaw = in.camera.known ? angles[1] : 0.0f;
    in.pair = mode.sheet && FindPair(g_StageSeen, in.camera, in.two);
    in.teams = !mode.sheet && (known ? coming && !g_StageSeen.characters.empty() : ComingOn(g_StageSeen));
    if (in.teams) in.mine = FindMine(g_StageSeen, in.camera, g_Facts.team, in.eyes);

    // Once a map, in words, so that a scene that does not come about can be found out about.
    if (mode.sheet && !told && 2 != g_Facts.team && 3 != g_Facts.team && !g_StageSeen.marks.empty()) {
        told = true;
        int t = 0, ct = 0;
        for (const Mark & m : g_StageSeen.marks) { t += kSelectT == m.kind; ct += kSelectCt == m.kind; }
        advancedfx::Message("AFXVR: picking a side: %d and %d marks, %d characters, %s.\n", t, ct, (int)g_StageSeen.characters.size(), in.pair ? "standing in front of them" : "CS2's window");
    }

    switch (g_Stage.Step(in)) {
    case Stage::kStandThere: {
        StandAt(g_Stage.spot);
        ReleaseHeldKeys();
        if (Stage::kPicking == g_Stage.state) {
            g_StagePressed = true;               // a trigger that is still down picks nobody
            bool views = false;
            const XrPosef head = HeadNow(views);
            // Low in front of them, as on a stand, where it hides neither of the two.
            const float yaw = RoomForwardYawRadians();
            g_SignPose.position = { head.position.x - sinf(yaw) * 0.75f, head.position.y - 0.60f, head.position.z - cosf(yaw) * 0.75f };
            FaceTheEyes(g_SignPose, head.position);
        } else {
            const char * const how[] = { "where CS2's camera was, for none of them is surely the player", "at the eyes of the player's own character", "at the eyes of the player's own character, by its order" };
            advancedfx::Message("AFXVR: the teams come on: %s (%.0f %.0f %.0f facing %.0f; %d characters).\n", how[g_Stage.mine],
                g_Stage.spot.at[0], g_Stage.spot.at[1], g_Stage.spot.at[2], g_Stage.spot.yaw, (int)g_StageSeen.characters.size());
        }
        break;
    }
    case Stage::kLetGo: LeaveStage(); break;
    default: break;
    }
}

// Pointing at one of the two, or at the sign. After the hands are located.
void EngineThread_PointAtStage(bool busy) {
    using namespace AfxVrStage;
    g_StageCursor = CursorSnapshot();
    static Choice was = kNone;
    if (Stage::kPicking != g_Stage.state) { was = kNone; g_Sign.over = kNone; return; }
    bool views = false;
    const XrPosef head = HeadNow(views);
    if (!views) return;

    float feet[2][3];
    for (int side = 0; side < 2; side++) {
        const XrVector3f p = InRoom(g_Stage.two.feet[side], head);
        feet[side][0] = p.x; feet[side][1] = p.y; feet[side][2] = p.z;
    }
    const float centre[3] = { g_SignPose.position.x, g_SignPose.position.y, g_SignPose.position.z };
    const float turn[4] = { g_SignPose.orientation.x, g_SignPose.orientation.y, g_SignPose.orientation.z, g_SignPose.orientation.w };
    const float height = kSignWidthMetres * (float)kSignHeight / (float)kSignWidth;

    Choice over = kNone;
    bool down = false;
    for (int h = 1; h >= 0; h--) {
        const bool pressed = GetPressed(1 == h ? g_SeekForwardAction : g_SeekBackAction);
        if (busy || !g_AimValid[h] || kNone != over) { down = down || pressed; continue; }
        const XrQuaternionf q = g_AimPose[h].orientation;
        const float from[3] = { g_AimPose[h].position.x, g_AimPose[h].position.y, g_AimPose[h].position.z };
        float way[3], away = 0.0f, u = 0.0f, v = 0.0f;
        AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -1.0f, way[0], way[1], way[2]);
        down = down || pressed;
        // The sign's buttons are nearer, so they come first. Between them one points through it.
        const Choice button = AfxVrMath::RayQuadHit(from, way, centre, turn, kSignWidthMetres, height, away, u, v) ? HitSign(u, v, g_Stage.two.ctOnTheLeft) : kNone;
        const bool sign = kNone != button;
        const int side = sign ? 0 : PointedAt(from, way, feet, away);
        if (sign) over = button;
        else if (side) over = 2 == side ? kT : kCt;
        if (!sign && !side) continue;
        const float t = away - 0.01f;
        g_StageCursor.hit = true;
        g_StageCursor.from = g_AimPose[h].position;
        g_StageCursor.pose.position = { from[0] + way[0] * t, from[1] + way[1] * t, from[2] + way[2] * t };
        if (sign) g_StageCursor.pose.orientation = g_SignPose.orientation;
        else FaceTheEyes(g_StageCursor.pose, head.position);
        if (pressed && !g_StagePressed && kNone != over) {
            // What CS2's own window sends when one of its buttons is pressed.
            static const char * const asks[] = { "jointeam 0 1", "jointeam 1 1", "jointeam 2 1", "jointeam 3 1" };
            QueueCommand(asks[over]);
            Buzz(h, 0.5f, 30.0f);
            g_SideAsked = over;
            g_SideAskedAt = NowSeconds();
            advancedfx::Message("AFXVR: %s.\n", kT == over ? "joining T" : kCt == over ? "joining CT" : kAuto == over ? "CS2 picks the side" : "watching");
        }
    }
    g_StagePressed = down;

    // CS2 lights up the one its pointer is over, so its pointer goes to that one's half of its
    // window: nothing is pressed there.
    if (over != was) {
        was = over;
        if (kNone != over) { Buzz(1, 0.15f, 8.0f); PlaySound_(AfxVrSounds::kOver); }
        MoveMouseToSheet(kT == over ? 0.25f : kCt == over ? 0.75f : 0.5f, kT == over || kCt == over ? 0.5f : 0.02f, false, false);
    }

    g_Sign.over = over;
    g_Sign.ctOnTheLeft = g_Stage.two.ctOnTheLeft;
    const double since = NowSeconds() - g_SideAskedAt;
    g_Sign.says = since < 3.0 && kNone != g_SideAsked ? MirvVrText::SignState::kAsked
                : since < 9.0 && (kT == g_SideAsked || kCt == g_SideAsked) ? MirvVrText::SignState::kRefused : MirvVrText::SignState::kHow;
    std::vector<AfxVrHud::Player> players;
    AfxVr_ReadPlayers(players);
    g_Sign.count[0] = g_Sign.count[1] = 0;
    for (const AfxVrHud::Player & p : players) if (2 == p.team || 3 == p.team) g_Sign.count[p.team - 2]++;
}

// Turning by the right stick, the one thing the hands do while there is something to look at.
void StageInput() {
    float x = 0.0f, y = 0.0f;
    if (AfxVrStage::Stage::kComingOn != g_Stage.state || !GetVec2(g_TurnAction, x, y)) return;
    const float step = AfxVrMath::SnapTurn(g_SnapTurn, x, 0.0f < g_SnapTurnDegrees ? g_SnapTurnDegrees : 30.0f);
    if (step) AfxVr_AddYaw(step);
}

void EngineThread_DrawStage() {
    static MirvVrText::SignState drawn;
    static bool any = false;
    if (AfxVrStage::Stage::kPicking == g_Stage.state && (!any || !(drawn == g_Sign))) {
        MirvVrText::Picture picture;
        if (MirvVrText::DrawSign(g_Sign, picture)) {
            drawn = g_Sign;
            any = true;
            std::lock_guard<std::mutex> lock(g_TextMutex);
            std::swap(g_SignLayer.picture, picture);
            g_SignLayer.drawn++;
        }
    }
    static int dark = -1;
    const int now = (int)(255.0f * g_Stage.dark * g_Stage.dark * (3.0f - 2.0f * g_Stage.dark) + 0.5f);
    if (now != dark && (now > 0 || dark > 0)) {
        dark = now;
        MirvVrText::Picture picture;
        picture.width = picture.height = kDarkTexels;
        picture.rgba.assign((size_t)kDarkTexels * kDarkTexels * 4, 0);
        for (size_t i = 3; i < picture.rgba.size(); i += 4) picture.rgba[i] = (unsigned char)now;
        std::lock_guard<std::mutex> lock(g_TextMutex);
        std::swap(g_DarkLayer.picture, picture);
        g_DarkLayer.drawn++;
    }
}
