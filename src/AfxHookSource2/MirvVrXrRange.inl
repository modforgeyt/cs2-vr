// The practice range: MirvVrRange.h joined to the hands, the gun and the picture. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.
//
// CS2 runs underneath in an offline match with nobody else in it, and does everything about the
// gun: its sound, its kick, its rounds. The room is drawn over the whole of its map, round the
// player, and what a shot hits in it is reckoned here from where the gun pointed. Nothing of it
// goes into the game, and nothing is sent anywhere.

AfxVrRange::Range g_Range;
AfxVrRange::Place g_RangePlace;
AfxVrRange::When g_RangeWhen;
AfxVrRange::Aims g_RangeAims[2];             // where each gun pointed lately
bool g_RangePlaced = false;
int g_RangeItems = 0;                        // how many of the scene's things are the range's: the first ones
float g_RangeTurned = 0.0f;                  // how far the stick had turned the player when it was placed

// How much further a shot goes up than the picture shows. CS2 lifts the eyes by less than it
// lifts the shots, by about this much.
const float kClimb = 2.2f;
// And how long after it left the gun a shot is heard of here: a tick of the match and a frame.
const double kShotLate = 0.030;

// Drawing words takes longer than a frame has: a thread of its own does it.
struct RangePainter {
    std::mutex mutex;
    std::condition_variable wake;
    AfxVrRange::Score wanted;
    bool fresh = false, started = false;
    void Run() {
        for (;;) {
            AfxVrRange::Score score;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return fresh; });
                fresh = false;
                score = wanted;
            }
            MirvVrText::Picture picture;
            if (MirvVrText::DrawRange(score, picture)) MirvVrProps::ShowScore(picture.rgba, picture.width, picture.height);
        }
    }
    void Want(const AfxVrRange::Score & score) {
        std::lock_guard<std::mutex> lock(mutex);
        if (started && score == wanted) return;
        wanted = score;
        fresh = true;
        if (!started) { started = true; std::thread([this] { Run(); }).detach(); }
        wake.notify_one();
    }
};
// Never taken down, like the display's.
RangePainter & ScorePainter() { static RangePainter * painter = new RangePainter; return *painter; }

// Once a frame, when it is decided what the headset shows.
void DecideTheRange(const char * level) {
    const bool playing = AfxVrMath::kVrModePlay == g_Mode.mode && !g_Stage.On() && g_Facts.valid && g_Facts.alive && (2 == g_Facts.team || 3 == g_Facts.team);
    const bool wanted = g_RangeWhen.wanted, was = g_OnRange;
    g_OnRange = g_RangeWhen.Step(playing, level);
    if (g_OnRange && !was) {
        static bool said = false;
        if (!said) {
            said = true;
            g_Range.Reset((unsigned)GetTickCount64());
            advancedfx::Message("AFXVR: range: open.\n");
            SayOnce("Shoot the blue plate to start a round", 6.0);
        }
        g_RangeAims[0].Clear();
        g_RangeAims[1].Clear();
    }
    if (wanted && !g_RangeWhen.wanted) advancedfx::Message("AFXVR: range: closed, this is another match.\n");
}

// The room round whoever stands there now, its lanes the way they look.
void PlaceTheRange(const XrPosef & head, float dt) {
    const float eyes[3] = { head.position.x, head.position.y, head.position.z };
    const float down = g_Scene.floorKnown ? g_Scene.floor : eyes[1] - 1.65f, turned = AfxVr_YawOffsetDegrees();
    if (!g_RangePlaced) {
        float pitch, yaw, roll;
        XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
        g_RangePlaced = true;
        g_RangeTurned = turned;
        g_RangePlace.yaw = yaw * (float)(M_PI / 180.0);
        g_RangePlace.at[0] = eyes[0]; g_RangePlace.at[1] = down; g_RangePlace.at[2] = eyes[2];
        return;
    }
    // The stick turns the player in CS2, so here it turns the room round them.
    const float by = AfxVrMath::NormalizeDegrees(turned - g_RangeTurned);
    if (0.0f != by) { g_RangePlace.Turn(-by * (float)(M_PI / 180.0), eyes); g_RangeTurned = turned; }
    if (g_Scene.floorKnown) g_RangePlace.at[1] += (down - g_RangePlace.at[1]) * (1.0f - expf(-dt * 14.0f));
}

// Where a gun points in the range, with its kick. Through a scope one looks along CS2's own aim,
// so there the shot is that of the eyes.
bool RangeAim(int hand, const XrPosef & head, float climb, float from[3], float way[3]) {
    XrVector3f at, along;
    float yaw, up;
    if (g_Facts.scoped) {
        float pitch;
        AimNow(yaw, pitch);
        at = head.position;
        yaw = (yaw - AfxVr_YawOffsetDegrees()) * (float)(M_PI / 180.0);
        up = -pitch * (float)(M_PI / 180.0);
    } else {
        if (!g_HandValid[hand] || !g_AimValid[hand]) return false;
        BarrelOf(hand, at, along);
        yaw = atan2f(-along.x, -along.z);
        up = asinf(along.y > 1.0f ? 1.0f : along.y < -1.0f ? -1.0f : along.y);
    }
    if (g_SteadyLive && NowSeconds() - g_LastKickAt <= 0.7) {
        const float more = (g_Facts.scoped ? climb - 1.0f : climb) * (float)(M_PI / 180.0);
        yaw += g_SteadyYaw.kick * more;
        up -= g_SteadyPitch.kick * more;
    }
    const float c = cosf(up), room[3] = { at.x, at.y, at.z }, d[3] = { -sinf(yaw) * c, sinf(up), -cosf(yaw) * c };
    g_RangePlace.In(room, from);
    g_RangePlace.Way(d, way);
    return true;
}

void HearTheRange(AfxVrRange::Range::Sound sound) {
    switch (sound) {
    case AfxVrRange::Range::kDing: PlaySound_(AfxVrSounds::kSteel); break;
    case AfxVrRange::Range::kTick: PlaySound_(AfxVrSounds::kPress); break;
    case AfxVrRange::Range::kGo:   PlaySound_(AfxVrSounds::kOpen); Buzz(0, 0.6f, 60.0f); Buzz(1, 0.6f, 60.0f); break;
    case AfxVrRange::Range::kEnd_: PlaySound_(AfxVrSounds::kSteel); PlaySound_(AfxVrSounds::kOpen); Buzz(0, 0.8f, 90.0f); break;
    case AfxVrRange::Range::kGobble: PlaySound_(AfxVrSounds::kBird); break;
    default: break;
    }
}

// What has been fired since the last look.
void ShootOnTheRange(const XrPosef & head) {
    static double heard[2] = { -100.0, -100.0 };
    const double now = NowSeconds(), shot[2] = { g_LeftShotAt, g_ShotAt };
    const AfxVrBody::Gun * gun = GunInHand();
    for (int h = 0; h < 2; h++) {
        float from[3], way[3];
        if (FiresBullets(gun) && (1 == h || IsDual(gun)) && RangeAim(h, head, kClimb, from, way)) g_RangeAims[h].Add(now, from, way);
        if (shot[h] == heard[h]) continue;
        const bool fresh = now - shot[h] < 0.25;
        heard[h] = shot[h];
        AfxVrRange::Aims::One aim;
        if (!fresh || !FiresBullets(gun) || !g_RangeAims[h].Before(shot[h] - kShotLate, aim)) continue;
        AfxVrRange::Range::Sound sound;
        const AfxVrRange::Hit hit = g_Range.Shoot(aim.from, aim.way, now, sound);
        HearTheRange(sound);
        advancedfx::Message("AFXVR: range: %s, target %d, %d points, %.1f m, %.2f/%.2f/%.2f, kick %.2f/%.2f\n", g_Facts.weapon, hit.target, hit.points, hit.along,
            hit.at[0], hit.at[1], hit.at[2], g_SteadyYaw.kick, g_SteadyPitch.kick);
    }
}

// The room and all in it, before anything else of the scene.
void BuildRange(const XrPosef & head, float dt) {
    using namespace AfxVrRange;
    g_RangeItems = 0;
    g_Scene.indoors = g_OnRange;
    if (!g_OnRange) return;
    PlaceTheRange(head, dt);
    HearTheRange(g_Range.Step(dt, NowSeconds()));
    ShootOnTheRange(head);
    ScorePainter().Want(g_Range.score);
    static int litWas = -1;
    static State stateWas = kFree;
    if (stateWas != g_Range.score.state) {
        stateWas = g_Range.score.state;
        if (kRunning == stateWas) advancedfx::Message("AFXVR: range: a round of %d.\n", kRoundTargets);
        else if (kDone == stateWas) advancedfx::Message("AFXVR: range: done in %.1f s, %d beside.\n", g_Range.score.time, g_Range.score.wrong);
    }
    static bool outWas = false;
    if (outWas != g_Range.bird.out) { outWas = g_Range.bird.out; advancedfx::Message("AFXVR: range: the door, %s.\n", outWas ? "out" : "home"); }
    if (litWas != g_Range.lit) { litWas = g_Range.lit; if (litWas >= 0) advancedfx::Message("AFXVR: range: target %d is lit.\n", litWas); }
    g_Scene.lightYaw = g_RangePlace.yaw * (float)(180.0 / M_PI);

    const XrQuaternionf turn = Yawed(g_Scene.lightYaw);
    const auto put = [&](int thing, float x, float y, float z, const XrQuaternionf & own) -> MirvVrProps::Item * {
        const float in[3] = { x, y, z };
        float out[3];
        g_RangePlace.Out(in, out);
        return AddItem(thing, { out[0], out[1], out[2] }, QuatMul(turn, own), 1.0f);
    };
    const XrQuaternionf straight = { 0.0f, 0.0f, 0.0f, 1.0f };
    const float d2r = (float)(M_PI / 180.0);
    put(MirvVrGear::kRangeRoom, 0, 0, 0, straight);
    if (MirvVrProps::Item * s = put(MirvVrGear::kRangeScore, 0, kScoreUp, -kScoreAway, QuatAxisAngle(1.0f, 0.0f, 0.0f, kScoreLean * d2r))) {
        s->size[0] = kScoreWide; s->size[1] = kScoreHigh;
        s->self = 1.0f;
        for (float & t : s->tint) t = 0.72f;
    }

    const State state = g_Range.score.state;
    for (int i = 0; i < kCount; i++) {
        const Target & t = kTargets[i];
        const float z = DepthOf(i);
        const bool lit = i == g_Range.lit;
        MirvVrProps::Item * item;
        if (kBoard == t.kind) item = put(MirvVrGear::kTargetMan, t.x, 0, z, straight);
        else {
            put(MirvVrGear::kTargetStand, t.x, 0, z, straight);
            item = put(kStart == t.kind ? MirvVrGear::kTargetStart : MirvVrGear::kTargetPlate, t.x, kHang, z, QuatAxisAngle(1.0f, 0.0f, 0.0f, g_Range.swing[i].angle));
        }
        if (item && lit) { item->self = 0.45f; item->tint[0] = 0.75f; item->tint[1] = 1.25f; item->tint[2] = 0.75f; }
        // The lamp over it: green for the one to shoot, amber while it counts, blue to begin.
        if (MirvVrProps::Item * lamp = put(MirvVrGear::kTargetLamp, t.x, kBoard == t.kind ? 1.745f : 1.500f, z, straight)) {
            const bool begin = kStart == t.kind && (kFree == state || kDone == state);
            const unsigned colour = lit ? 0x46e070 : kCounting == state && kStart != t.kind ? 0xf0a030 : begin ? 0x4aa3ff : 0x3a4048;
            Tint(lamp, colour);
            if (lit || begin || (kCounting == state && kStart != t.kind)) { lamp->self = 1.0f; if (lit) for (float & k : lamp->size) k = 1.5f; }
        }
    }

    // The door behind the player, and who comes through it.
    const Bird & bird = g_Range.bird;
    put(MirvVrGear::kRangeDoor, kDoorHinge, 0, kBackWall - 0.022f, QuatAxisAngle(0.0f, 1.0f, 0.0f, 1.75f * bird.door));
    MirvVrGear::GunPlaces none;
    static bool asked = false;
    // Made ahead of time, or the door opens for nobody the first time.
    if (!asked) { asked = true; for (int thing = MirvVrGear::kBirdBody; thing <= MirvVrGear::kBirdLeg; thing++) MirvVrProps::PlacesOf(thing - MirvVrGear::kWeapon, none); }
    if (bird.out) {
        const XrQuaternionf looks = QuatAxisAngle(0.0f, 1.0f, 0.0f, bird.yaw);
        const float step = sinf(bird.walked * 15.0f), walks = bird.up > 0.0f ? 0.0f : 1.0f - bird.fan;
        const auto part = [&](int thing, float x, float y, float z, const XrQuaternionf & own) {
            const XrVector3f on = Turned(looks, x, y, z);
            return put(thing, bird.x + on.x, bird.up + on.y + 0.006f * fabsf(step), bird.z + on.z, QuatMul(looks, own));
        };
        // The head goes ahead and waits, as theirs do.
        const float nod = 0.022f * sinf(bird.walked * 30.0f);
        part(MirvVrGear::kBirdBody, 0, 0, 0, QuatAxisAngle(0.0f, 0.0f, 1.0f, 0.045f * step * walks));
        part(MirvVrGear::kBirdHead, 0, 0.545f, -0.150f + nod, QuatAxisAngle(1.0f, 0.0f, 0.0f, -0.10f * bird.fan));
        if (MirvVrProps::Item * fan = part(MirvVrGear::kBirdFan, 0, 0.465f, 0.185f, QuatAxisAngle(1.0f, 0.0f, 0.0f, (100.0f - 88.0f * bird.fan) * d2r))) fan->size[0] = 0.22f + 0.78f * bird.fan;
        for (int s = -1; s <= 1; s += 2) part(MirvVrGear::kBirdLeg, 0.075f * (float)s, 0.276f, 0.020f, QuatAxisAngle(1.0f, 0.0f, 0.0f, 0.50f * (float)s * step * walks));
    }

    // The holes, the newest of them if there is not room for all.
    for (const Mark & m : g_Range.marks) {
        if (-2 == m.target || g_Scene.count > MirvVrProps::kMostItems - 130) continue;
        MirvVrProps::Item * hole;
        if (m.target < 0) {
            const XrQuaternionf side = 1 == m.wall ? QuatAxisAngle(0.0f, 1.0f, 0.0f, (m.at[0] > 0 ? -90.0f : 90.0f) * d2r)
                : 2 == m.wall ? QuatAxisAngle(1.0f, 0.0f, 0.0f, (m.at[1] > 1.0f ? 90.0f : -90.0f) * d2r) : m.at[2] > 0 ? QuatAxisAngle(0.0f, 1.0f, 0.0f, 180.0f * d2r) : straight;
            // In front of the padding, where there is some.
            const float out = 1 == m.wall ? (m.at[1] < 1.10f ? 0.064f : 0.004f) : 2 == m.wall ? 0.006f : m.at[2] > 0 ? 0.004f : 0.064f;
            const float dx = 1 == m.wall ? (m.at[0] > 0 ? -out : out) : 0.0f, dy = 2 == m.wall ? (m.at[1] > 1.0f ? -out : out) : 0.0f, dz = 3 == m.wall ? (m.at[2] > 0 ? -out : out) : 0.0f;
            hole = put(MirvVrGear::kTargetHole, m.at[0] + dx, m.at[1] + dy, m.at[2] + dz, side);
            if (hole) for (float & k : hole->size) k = 1.7f;
        } else if (kBoard == kTargets[m.target].kind) {
            hole = put(MirvVrGear::kTargetHole, kTargets[m.target].x + m.u, m.v, DepthOf(m.target) + kBoardHalf + 0.0045f, straight);
        } else {
            // On a plate it swings with it, and is a splash of lead.
            const XrQuaternionf hung = QuatAxisAngle(1.0f, 0.0f, 0.0f, g_Range.swing[m.target].angle);
            const XrVector3f on = Turned(hung, m.u, m.v - kDrop, kPlateHalf + 0.0045f);
            hole = put(MirvVrGear::kTargetHole, kTargets[m.target].x + on.x, kHang + on.y, DepthOf(m.target) + on.z, hung);
            if (hole) { for (float & k : hole->tint) k = 9.0f; for (float & k : hole->size) k = 1.5f; }
        }
    }
    g_RangeItems = g_Scene.count;
}

// The crosshair on the range is where the barrel points in it, as far as what is there.
void SightOnTheRange(const XrPosef & head) {
    if (!g_OnRange) return;
    g_Scene.line = false;
    g_Sighting = Sighting();
    const AfxVrBody::Gun * gun = GunInHand();
    const int hand = IsDual(gun) && g_PairTurns.AimsLeft() ? 0 : 1;
    float from[3], way[3];
    if (!FiresBullets(gun) || g_Facts.scoped || !RangeAim(hand, head, 1.0f, from, way)) return;
    BarrelOf(hand, g_Sighting.at, g_Sighting.way);
    g_Sighting.on = true;
    g_Sighting.along = g_Range.Along(from, way).along;
    if (g_Sighting.along < 0.3f) g_Sighting.along = 0.3f;
}
