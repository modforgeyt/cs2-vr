// The display of MirvVrHud.h joined to the game, the head and the picture. Part of MirvVrXr.cpp,
// included inside its anonymous namespace.

TextLayer g_HudLayer[AfxVrHud::kPanels] = {
    { kHudSwapchain + 0, AfxVrHud::PanelWidth(0), AfxVrHud::PanelHeight(0) },
    { kHudSwapchain + 1, AfxVrHud::PanelWidth(1), AfxVrHud::PanelHeight(1) },
    { kHudSwapchain + 2, AfxVrHud::PanelWidth(2), AfxVrHud::PanelHeight(2) },
};
AfxVrHud::Follow g_HudFollow;

// Drawing words takes a millisecond or two, which a frame has no room for each time a shot is
// fired: a thread of its own does it, and always the newest state.
struct HudPainter {
    std::mutex mutex;
    std::condition_variable wake;
    AfxVrHud::State wanted;
    bool fresh = false, started = false;
    void Run() {
        std::string drawn[AfxVrHud::kPanels];
        bool told = false;
        for (;;) {
            AfxVrHud::State state;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return fresh; });
                fresh = false;
                state = wanted;
            }
            for (int p = 0; p < AfxVrHud::kPanels; p++) {
                const std::string key = AfxVrHud::Key(state, p);
                if (key == drawn[p]) continue;
                MirvVrText::Picture picture;
                if (!MirvVrText::DrawHud(p, state, picture)) continue;
                drawn[p] = key;
                std::lock_guard<std::mutex> lock(g_TextMutex);
                std::swap(g_HudLayer[p].picture, picture);
                g_HudLayer[p].drawn++;
            }
            if (!told && !state.icons.empty() && state.health > 0) {
                told = true;
                advancedfx::Message("AFXVR: the display in a match: %s.\n", MirvVrText::HudIcons().c_str());
            }
        }
    }
    void Want(AfxVrHud::State && state) {
        std::lock_guard<std::mutex> lock(mutex);
        wanted = std::move(state);
        fresh = true;
        if (!started) { started = true; std::thread([this] { Run(); }).detach(); }
        wake.notify_one();
    }
};
// Never taken down: its thread waits in it for as long as the game runs.
HudPainter & Painter() { static HudPainter * painter = new HudPainter; return *painter; }

bool HudWanted() {
    return g_Settings.vrHud && AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet && !g_Stage.On() && !g_ScoreboardUp && !g_VrMenuOpen && !LookingThroughScope() && g_Facts.valid;
}

// The map on the player's left arm: its case and strap, and whether it is being looked at.
AfxVrHud::Watch g_Watch;
bool g_WatchWorn = false;
XrPosef g_WatchPose = {};                      // the middle of the ring, facing out of the arm
void BuildWatch(const XrPosef & head) {
    using namespace MirvVrFigure;
    g_WatchWorn = g_Settings.vrHud && g_Settings.wristMap && g_FigureShown && g_ArmsShown && !LeftHandGone() && AfxVrMath::kVrModePlay == g_Mode.mode && !g_Mode.sheet;
    if (!g_WatchWorn) { g_Watch.on = false; return; }
    // Where the back of the hand is on this forearm when it is not wrung.
    static unsigned known = 0;
    static V3 back = Vec(0, 0, 1);
    if (known != g_Figure.which || !known) {
        static Frame rest[kBones];
        Rest(g_Figure.build, rest);
        back = rest[Of(0, kForearm)].turn.Undo(rest[Of(0, kHand)].turn.z);
        back = Unit(Vec(back.x, 0, back.z), Vec(0, 0, 1));
        known = g_Figure.which;
    }
    const Frame * f = g_Scene.body.pose.frame;
    Turn3 t;                                   // the hand to x, the face to y
    t.x = f[Of(0, kForearmB)].turn.y;
    t.y = f[Of(0, kForearmB)].turn.Do(back);
    t.z = Cross(t.x, t.y);
    const MirvVrGear::Girth & g = g_Figure.girth;
    const V3 bone = f[Of(0, kHand)].at - t.x * MirvVrGear::kWatchUp, on = bone + t.y * (g.armOut + 0.001f), face = on + t.y * MirvVrGear::kWatchFace;
    if (!Sane(face)) { g_WatchWorn = g_Watch.on = false; return; }
    const XrQuaternionf turn = TurnOf(t);
    AddItem(MirvVrGear::kWatch, { on.x, on.y, on.z }, turn, 1.0f);
    const V3 middle = bone + t.y * (0.5f * (g.armOut - g.armIn));
    if (MirvVrProps::Item * strap = AddItem(2 == g_Facts.team ? MirvVrGear::kWatchStrapT : MirvVrGear::kWatchStrapCt, { middle.x, middle.y, middle.z }, turn, 1.0f)) {
        strap->size[1] = 0.5f * (g.armOut + g.armIn) / MirvVrGear::kArm;
        strap->size[2] = g.armSide / MirvVrGear::kArm;
    }

    // The map stands upright for the eyes, however the arm is held: its case is round.
    const V3 beyond = face + t.y;
    const XrVector3f up = Turned(head.orientation, 0.0f, 1.0f, 0.0f), look = Turned(head.orientation, 0.0f, 0.0f, -1.0f);
    // Upright as it is seen: along the line in its face that the eyes see as straight up.
    const V3 head1 = Vec(up.x, up.y, up.z), to = Unit(face - Vec(head.position.x, head.position.y, head.position.z), t.y * -1.0f);
    const float slant = Dot(to, t.y);
    const V3 along = slant < -0.2f ? head1 - to * (Dot(head1, t.y) / slant) : head1;
    float q[4];
    AfxVrMath::FaceEyesQuat(&face.x, &beyond.x, &along.x, q);
    g_WatchPose.orientation = { q[0], q[1], q[2], q[3] };
    g_WatchPose.position = { face.x, face.y, face.z };

    // What is in the right hand may be in front of it.
    const AfxVrBody::Gun * gun = GunInHand();
    if (gun && g_HandValid[1] && g_AimValid[1]) {
        const XrPosef seen = GunSeen(1);
        const XrVector3f ahead = Turned(seen.orientation, 0.0f, 0.0f, -1.0f);
        const float from[3] = { seen.position.x - 0.12f * ahead.x, seen.position.y - 0.12f * ahead.y, seen.position.z - 0.12f * ahead.z };
        const float to[3] = { seen.position.x + gun->length * ahead.x, seen.position.y + gun->length * ahead.y, seen.position.z + gun->length * ahead.z };
        g_Watch.Step(&head.position.x, &look.x, &face.x, &t.y.x, from, to);
    } else g_Watch.Step(&head.position.x, &look.x, &face.x, &t.y.x);
}

void EngineThread_BuildHud(const XrPosef & head, float dt) {
    BuildWatch(head);
    if (AfxVrMath::kVrModePlay != g_Mode.mode) { g_HudFollow.valid = false; return; }
    float pitch, yaw, roll;
    XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
    g_HudFollow.Step(yaw, -pitch, dt);
    if (!HudWanted()) return;

    AfxVrHud::State s;
    AfxVr_ReadPlayers(s.players);
    s.health = g_Facts.alive ? g_Facts.health : 0;
    s.armour = g_Facts.armour;
    s.money = g_Facts.money;
    s.team = g_Facts.team;
    s.worn = g_WatchWorn;
    s.colour = (int)AfxVr_ReadNumber("cl_hud_color", 0.0f, 11.0f, 0.0f);
    if (g_Settings.gameModels) { static const std::string folder = AfxVr_ModelFolder(); s.icons = folder; }
    static std::string last;
    std::string now;
    for (int p = 0; p < AfxVrHud::kPanels; p++) { now += AfxVrHud::Key(s, p); now += '|'; }
    if (now == last) return;
    last = now;
    Painter().Want(std::move(s));
}

// Where a panel hangs. Its middle is `left` and `up` of where the display points, and it faces
// the eyes.
XrPosef HudPose(const XrVector3f & eyes, float follow[2], float left, float up) {
    const float d2r = (float)(M_PI / 180.0);
    const XrQuaternionf base = QuatMul(QuatAxisAngle(0.0f, 1.0f, 0.0f, follow[0] * d2r), QuatAxisAngle(1.0f, 0.0f, 0.0f, follow[1] * d2r));
    XrPosef pose;
    pose.orientation = QuatMul(base, QuatMul(QuatAxisAngle(0.0f, 1.0f, 0.0f, left * d2r), QuatAxisAngle(1.0f, 0.0f, 0.0f, up * d2r)));
    const XrVector3f out = Turned(pose.orientation, 0.0f, 0.0f, -AfxVrHud::kHudMetres);
    pose.position = { eyes.x + out.x, eyes.y + out.y, eyes.z + out.z };
    return pose;
}
float HudMetres(float degrees) { return 2.0f * AfxVrHud::kHudMetres * tanf(0.5f * degrees * (float)(M_PI / 180.0)); }

// Render thread: the panels, and CS2's own map in its ring if there is a picture of it.
int BuildHudQuads(ID3D11DeviceContext * pContext, const FrameRecord & frame, bool havePanel, XrCompositionLayerFlags panelFlags, XrCompositionLayerQuad * out, int room) {
    if (!frame.hud || !frame.renderedValid) return 0;
    int count = 0;
    const XrVector3f eyes = MiddleOf(frame.rendered).position;
    float follow[2] = { frame.hudYaw, frame.hudPitch };
    for (int p = 0; p < AfxVrHud::kPanels && count < room; p++) {
        if (!frame.alive && AfxVrHud::kHealth == p) continue;
        if (!frame.hudList && AfxVrHud::kTeams == p) continue;
        const bool worn = AfxVrHud::kMap == p && frame.hudWorn;
        if (worn && !frame.hudRead) continue;
        const AfxVrHud::Place place = AfxVrHud::PlaceOf(p);
        XrPosef pose = HudPose(eyes, follow, place.left * frame.hudSpread, place.up * frame.hudSpread);
        const float wide = worn ? AfxVrHud::WatchWide() : HudMetres(place.wide * frame.hudSize);
        const float dot = wide / (float)AfxVrHud::PanelWidth(p);
        if (worn) {
            // By the middle of the ring, which is not that of its picture.
            pose = frame.hudWatch;
            const XrVector3f up = Turned(pose.orientation, 0.0f, (AfxVrHud::kRingY - 0.5f * (float)AfxVrHud::PanelHeight(p)) * dot, 0.0f);
            pose.position.x += up.x; pose.position.y += up.y; pose.position.z += up.z;
        }
        if (AfxVrHud::kMap == p) {
            if (!havePanel || count + 1 >= room) continue;
            // As wide as the ring's hole is when CS2's circle fills it.
            const float side = 2.0f * AfxVrHud::kRingHole * dot * AfxVrHud::kMapSide / AfxVrHud::kMapAcross;
            const int h = (int)((float)g_SwapchainHeight * AfxVrHud::kMapSide), w = h < (int)g_SwapchainWidth ? h : (int)g_SwapchainWidth;
            if (h <= 0) continue;
            XrCompositionLayerQuad & quad = out[count++];
            quad = XrCompositionLayerQuad{ XR_TYPE_COMPOSITION_LAYER_QUAD };
            quad.layerFlags = panelFlags;
            quad.space = g_Space;
            quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            quad.pose = pose;
            const XrVector3f low = Turned(pose.orientation, (AfxVrHud::kRingX - 0.5f * (float)AfxVrHud::PanelWidth(p)) * dot, -(AfxVrHud::kRingY - 0.5f * (float)AfxVrHud::PanelHeight(p)) * dot, 0.0f);
            quad.pose.position.x += low.x; quad.pose.position.y += low.y; quad.pose.position.z += low.z;
            quad.subImage.swapchain = g_Swapchain[kPanelSwapchain];
            quad.subImage.imageRect.offset = { 0, 0 };
            quad.subImage.imageRect.extent = { w, h };
            quad.size.width = side;
            quad.size.height = side;
        }
        if (ShowText(g_HudLayer[p], pContext)) out[count++] = TextQuad(g_HudLayer[p], pose, wide);
    }
    return count;
}
