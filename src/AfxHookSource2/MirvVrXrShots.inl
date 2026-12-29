// Shots that start at the barrel: MirvVrBarrel.h joined to the hands and to the game. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.
//
// The server decides where a shot starts, so all of this is only for one that has said that it
// starts mine at the gun. Then CS2's aim is turned parallel to the barrel, the server is told
// where the end of the barrel is, the player's own CS2 draws the shot from there, and the
// crosshair is where the barrel points. Everywhere else everything stays as it is.

AfxVrBarrel::Barrels g_Barrels;              // as they are this frame
AfxVrBarrel::Pull g_Pull;
AfxVrBarrel::Crouch g_RealCrouch;
bool g_CrouchButton = false;
bool g_BarrelAim = false;                    // the aim is asked to be parallel
bool g_BarrelThere = false;                  // and has been, since then
double g_BarrelSince = 0.0;
bool g_TellShot = false;                     // the server has to hear of the gun now
bool g_ShotsCrashed = false;                 // the last start ended with this on

// Of the barrel that fires next, in the room, for the crosshair and for looking along it.
struct Sighting { bool on = false, hidden = false; XrVector3f at = {}, way = {}; float along = 10.0f; } g_Sighting;

bool FiresBullets(const AfxVrBody::Gun * gun) { return gun && (AfxVrBody::kSlotPrimary == gun->slot || AfxVrBody::kSlotPistol == gun->slot); }

// Asked for: on in the menu, and nothing it needs is off.
bool WantsBarrel() { return g_Settings.gunShots && g_Settings.vrTag && g_Settings.showHands && kAimHand == g_AimMethod; }

bool ParallelToTheBarrel() { return g_BarrelAim; }

// Once a frame, before the aim. Through a scope one looks along CS2's own aim, so there it is
// left alone, and the shot with it.
void DecideTheBarrel() {
    // On the range nobody has to be asked: what is hit there is reckoned from the barrel itself.
    const bool on = (g_OnRange ? kAimHand == g_AimMethod : WantsBarrel() && g_Link.Barrel() && g_Facts.shotsFromGun) && g_Facts.valid && g_Facts.alive
        && FiresBullets(GunInHand()) && !g_Facts.scoped;
    if (on != g_BarrelAim) {
        g_BarrelAim = on;
        g_BarrelThere = false;
        g_BarrelSince = NowSeconds();
        g_FilterYaw.Reset();
        g_FilterPitch.Reset();
        if (!on) g_Pull.Reset();
    }
}

// Where the end of a gun's barrel is in the room, and which way it points. Without the jolt of
// the last shot, which is only for the eyes.
void BarrelOf(int hand, XrVector3f & at, XrVector3f & way) {
    const XrQuaternionf turn = AimOfGun(hand, g_AimPose[hand].orientation);
    const AfxVrBody::Gun * gun = GunInHand();
    XrVector3f off;
    if (VrGun()) off = Turned(turn, g_Places.muzzle[0] - g_Places.grip[0], g_Places.muzzle[1] - g_Places.grip[1], g_Places.muzzle[2] - g_Places.grip[2]);
    else off = Turned(turn, 0.0f, 0.06f, -0.75f * (gun ? gun->length : 0.24f));
    at = { g_HandPose[hand].position.x + off.x, g_HandPose[hand].position.y + off.y, g_HandPose[hand].position.z + off.z };
    way = Turned(turn, 0.0f, 0.0f, -1.0f);
}

// The barrels as the server gets them. `offset` is from the game's eyes to the player's.
void SetTheBarrels(const XrPosef & head, const float offset[3], const bool shown[2]) {
    using namespace AfxVrBarrel;
    const double now = NowSeconds();
    const bool pair = IsDual(GunInHand());
    // CS2's aim is another one for as long as it picks up a bomb.
    if (g_BarrelAim && !g_BarrelThere && AimArrived(g_HandYaw, g_HandPitch) && now - g_BarrelSince > 0.1) g_BarrelThere = true;
    g_Barrels.along = g_BarrelAim && g_BarrelThere && g_SteadyLive && !g_BombAim.on;
    // The shot before may still be on its way to the server.
    const int next = pair && g_PairTurns.AimsLeft() ? 0 : 1;
    const double since = now - (g_ShotAt > g_LeftShotAt ? g_ShotAt : g_LeftShotAt);
    if (next != g_Barrels.hand && (since < 0.0 || since > 0.06)) { g_Barrels.hand = next; if (g_Barrels.along) g_TellShot = true; }
    g_Sighting.on = false;
    for (int h = 0; h < 2; h++) {
        g_Barrels.there[h] = shown[h] && FiresBullets(GunInHand()) && (1 == h || pair);
        if (!g_Barrels.there[h]) continue;
        XrVector3f at, way;
        BarrelOf(h, at, way);
        AfxVrMath::RoomOffsetToWorld(AfxVr_YawOffsetDegrees(), at.x - head.position.x, at.y - head.position.y, at.z - head.position.z, g_Barrels.at[h]);
        for (int k = 0; k < 3; k++) g_Barrels.at[h][k] += offset[k];
        if (h == g_Barrels.hand && g_Barrels.along) { g_Sighting.on = true; g_Sighting.at = at; g_Sighting.way = way; }
    }
    if (!g_Barrels.there[g_Barrels.hand]) g_Barrels.along = false;
}
void NoBarrels() { g_Barrels = AfxVrBarrel::Barrels(); g_Sighting = Sighting(); g_TellShot = false; }

// A CS2 that crashed while shots were moved is not to do it again by itself. The mark is there
// while that could be the reason, and the starter takes it away after any other end.
void MarkShots(bool trying) {
    static bool there = false;
    if (trying == there) return;
    there = trying;
    wchar_t path[MAX_PATH * 2];
    if (!SettingsPath(L"shots", path, _countof(path))) return;
    if (!trying) { DeleteFileW(path); return; }
    FILE * f = nullptr;
    if (0 == _wfopen_s(&f, path, L"wb") && f) fclose(f);
}
void LoadShotsOnce() {
    bool crashed = false;
    for (const wchar_t * name : { L"shots", L"shots-off" }) {
        wchar_t path[MAX_PATH * 2];
        if (!SettingsPath(name, path, _countof(path)) || INVALID_FILE_ATTRIBUTES == GetFileAttributesW(path)) continue;
        DeleteFileW(path);
        crashed = true;
    }
    if (!crashed) return;
    g_ShotsCrashed = true;
    g_Settings.gunShots = false;
    SaveSettings();
    advancedfx::Message("AFXVR: shots: CS2 crashed last time while your shots started at the barrel, so that is off now."
        " Gun, Shots start at in the VR menu tries it again.\n");
}

// The player's own CS2, which draws the shot: see MirvVrShots.h.
void TellTheShots() {
    MirvVrShots::Now s;
    s.wanted = WantsBarrel() && g_Link.Barrel() && g_Facts.valid && g_Facts.alive && g_Facts.shotsFromGun;
    s.along = s.wanted && g_Barrels.along;
    float base[3], aim[3];
    AfxVr_GetBaseOrigin(base);
    AfxVr_GetBaseAngles(aim);
    s.eyes.x = base[0]; s.eyes.y = base[1]; s.eyes.z = base[2];
    s.pitch = aim[0]; s.yaw = aim[1];
    memcpy(s.barrel, g_Barrels.at[g_Barrels.hand], sizeof(s.barrel));
    // Calm is nothing moved for a moment: not the player, not the aim, and no kick from the shot before.
    static float still[2] = { 0.0f, 0.0f };
    static double since = 0.0;
    const double now = NowSeconds();
    if (fabsf(aim[0] - still[0]) > 1.0f || fabsf(AfxVrMath::NormalizeDegrees(aim[1] - still[1])) > 1.0f) { still[0] = aim[0]; still[1] = aim[1]; since = now; }
    s.calm = g_Facts.stillFor > 300 && now - since > 0.10 && now - g_ShotAt > 0.7 && now - g_LeftShotAt > 0.7 && now - g_HurtAt > 0.7;
    MirvVrShots::Tell(s);

    // A CS2 that ends within half a minute of that is not given the same again: see the starter.
    static unsigned moved = 0;
    static double movedAt = -100.0;
    if (MirvVrShots::Moved() != moved) { moved = MirvVrShots::Moved(); movedAt = now; }
    const MirvVrShots::State state = MirvVrShots::Get();
    static MirvVrShots::State was = MirvVrShots::kIdle;
    if (state != was) { was = state; movedAt = now; }
    MarkShots(state > MirvVrShots::kMissing && s.wanted && now - movedAt < 30.0);
}

// Along the barrel, for the crosshair. It says nothing at all while the gun is behind something,
// or while its line is: what the eyes cannot see is for the player to guess.
void LookAlongTheBarrel(const XrPosef & head) {
    using namespace AfxVrBarrel;
    static Watch sight;
    static unsigned seen = 0;
    const double now = NowSeconds();
    g_Scene.line = g_Sighting.on && g_Settings.crosshair;
    if (!g_Scene.line) { sight.Reset(); return; }
    const float at[3] = { g_Sighting.at.x, g_Sighting.at.y, g_Sighting.at.z }, way[3] = { g_Sighting.way.x, g_Sighting.way.y, g_Sighting.way.z };
    memcpy(g_Scene.lineAt, at, sizeof(at));
    memcpy(g_Scene.lineWay, way, sizeof(way));
    Found eyes[2];
    const unsigned count = MirvVrProps::LineSeen(eyes);
    if (count != seen) { seen = count; sight.Tell(now, eyes[0], eyes[1]); }
    if (sight.Known(now)) {
        g_Sighting.hidden = sight.Blind(now) || kLost == sight.now.sight;
        g_Sighting.along = kSpot == sight.now.sight || kFar == sight.now.sight ? (sight.now.along > 0.3f ? sight.now.along : 0.3f) : 10.0f;
    } else {
        float pitch, yaw, roll;
        XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
        g_Sighting.hidden = Reaches(g_Barrels.at[g_Barrels.hand], (yaw + AfxVr_YawOffsetDegrees()) * (float)(M_PI / 180.0));
        g_Sighting.along = 10.0f;
    }
}

// Somebody who really goes down. Returns how much higher than CS2's eyes the player's belong, in
// metres of the room: CS2 has gone down itself by that much. `down` is how far the head is under
// where it stood.
float CrouchForReal(float down, float dt) {
    float base[3];
    AfxVr_GetBaseOrigin(base);
    const bool on = g_Settings.realCrouch && !g_Settings.seated && AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet && !g_Stage.On()
        && g_Facts.valid && g_Facts.alive && g_Facts.feetKnown;
    const bool was = g_RealCrouch.on;
    if (!on && !g_Facts.alive) g_RealCrouch = AfxVrBarrel::Crouch();
    if (g_RealCrouch.Step(on, down, on ? base[2] - g_Facts.feetZ : -1.0f, g_CrouchButton, dt) && !was) {
        static bool said = false;
        if (!said && g_Settings.hints) { said = true; SayOnce("You crouch in CS2 too. Sitting down? VR menu, Play, Recenter", 4.0); }
    }
    return g_RealCrouch.back / (AfxVrMath::kUnitsPerMetre * (g_IpdScale > 0.01f ? g_IpdScale : 1.0f));
}

// The state of it in plain words, for the menu.
std::string ShotsInWords() {
    AfxVrBarrel::Standing s;
    s.on = g_Settings.gunShots;
    s.crashed = g_ShotsCrashed;
    s.hands = g_Settings.vrTag && g_Settings.showHands;
    s.playing = AfxVrMath::kVrModePlay == g_Mode.mode && g_Facts.valid;
    s.addon = g_Link.Live();
    s.asking = AfxVrBomb::ServerLink::kAsked == g_Link.state;
    s.knows = g_Link.can >= 4;
    s.moves = g_Facts.shotsFromGun;
    s.picture = MirvVrShots::kClear == MirvVrShots::Get() ? 1 : MirvVrShots::kMissing == MirvVrShots::Get() || MirvVrShots::kUnclear == MirvVrShots::Get() ? -1 : 0;
    return AfxVrBarrel::InWords(s);
}

// One line in the log for every change of that, and one when it stays the same for long.
void LogTheShots() {
    static std::string was;
    static double since = 0.0;
    static bool waited = false;
    const double now = NowSeconds();
    if (!g_Link.Live()) { was.clear(); return; }
    const std::string words = ShotsInWords();
    if (words != was) { was = words; since = now; waited = false; advancedfx::Message("AFXVR: shots: %s\n", words.c_str()); }
    if (!waited && WantsBarrel() && g_Link.Barrel() && !g_Facts.shotsFromGun && now - since > 90.0) {
        waited = true;
        advancedfx::Message("AFXVR: shots: the server has not said for a minute and a half that shots start at the gun. Nothing is moved until it does.\n");
    }
}
