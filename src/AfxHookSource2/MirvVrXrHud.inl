// The display of MirvVrHud.h joined to the game, the head and the picture. Part of MirvVrXr.cpp,
// included inside its anonymous namespace.

TextLayer g_HudLayer[AfxVrHud::kPanels] = {
    { kHudSwapchain + 0, AfxVrHud::PanelWidth(0), AfxVrHud::PanelHeight(0) },
    { kHudSwapchain + 1, AfxVrHud::PanelWidth(1), AfxVrHud::PanelHeight(1) },
    { kHudSwapchain + 2, AfxVrHud::PanelWidth(2), AfxVrHud::PanelHeight(2) },
    { kHudSwapchain + 3, AfxVrHud::PanelWidth(3), AfxVrHud::PanelHeight(3) },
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
            if (!told && !state.icons.empty() && state.main) {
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

void EngineThread_BuildHud(const XrPosef & head, float dt) {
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
    s.colour = (int)AfxVr_ReadNumber("cl_hud_color", 0.0f, 11.0f, 0.0f);
    if (g_Settings.gameModels) { static const std::string folder = AfxVr_ModelFolder(); s.icons = folder; }
    AfxVrHud::Sort(g_Facts.carried, g_Facts.carriedCount, s);
    if (g_Facts.alive) {
        s.hand = g_Facts.item;
        if (g_Facts.clip >= 0) {
            const int held = HandReloadWorks() ? g_Reload.Held() : 0;
            s.rounds = g_Facts.clip > held ? g_Facts.clip - held : 0;
            s.noMagazine = HandReloadWorks() && AfxVrBody::kEmpty == g_Reload.StepNow();
        }
        s.spare = g_Facts.reserve;
    }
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
        if (!frame.alive && (AfxVrHud::kGuns == p || AfxVrHud::kHealth == p)) continue;
        const AfxVrHud::Place place = AfxVrHud::PlaceOf(p);
        const XrPosef pose = HudPose(eyes, follow, place.left * frame.hudSpread, place.up * frame.hudSpread);
        const float wide = HudMetres(place.wide * frame.hudSize);
        const float dot = wide / (float)AfxVrHud::PanelWidth(p);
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
