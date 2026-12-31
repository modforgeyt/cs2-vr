// The VR menu and the fps counter: two small pictures of our own, hung in the room. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.
//
// The engine thread decides and draws them into memory, only when something changed; the
// render thread copies a new picture into its swapchain when there is one. An OpenXR
// swapchain keeps showing its last released image, so a menu that does not change costs a
// quad and nothing else.

struct TextLayer {
    int chain;
    int width, height;
    MirvVrText::Picture picture;    // under g_TextMutex
    unsigned drawn = 0;             // under g_TextMutex
    unsigned shown = 0;             // render thread only; 0 is nothing yet
};
std::mutex g_TextMutex;
TextLayer g_MenuLayer = { kMenuSwapchain, AfxVrSettings::kMenuWidth, AfxVrSettings::kMenuHeight };
TextLayer g_FpsLayer = { kFpsSwapchain, kFpsWidth, kFpsHeight };
TextLayer g_HintLayer = { kHintSwapchain, kHintWidth, kHintHeight };
TextLayer g_PadLayer = { kPadSwapchain, AfxVrBomb::kPadWidth, AfxVrBomb::kPadHeight };
TextLayer g_NoteLayer = { kNoteSwapchain, MirvVrText::kNoteWidth, MirvVrText::kNoteHeight };
const float kSignWidthMetres = 0.62f;
const float kDarkMetres = 3.2f, kDarkAway = 0.40f;
TextLayer g_SignLayer = { kSignSwapchain, AfxVrStage::kSignWidth, AfxVrStage::kSignHeight };
TextLayer g_DarkLayer = { kDarkSwapchain, kDarkTexels, kDarkTexels };

bool g_VrMenuOpen = false;
XrPosef g_VrMenuPose = {};
int g_VrMenuPage = AfxVrSettings::kPageGraphics;
AfxVrSettings::MenuHit g_VrMenuHover;
bool g_VrMenuPressed = false;
bool g_VrMenuDirty = true;
CursorSnapshot g_VrMenuCursor;                // engine thread; travels with the frame's record
const float kVrMenuWidthMetres = 0.95f;
const float kVrMenuDistanceMetres = 1.15f;

// --- the refresh rate -----------------------------------------------------------------

// An extension, and not every runtime has it. Without it the rate is SteamVR's own setting.
PFN_xrEnumerateDisplayRefreshRatesFB g_xrEnumerateRates = nullptr;
PFN_xrGetDisplayRefreshRateFB g_xrGetRate = nullptr;
PFN_xrRequestDisplayRefreshRateFB g_xrRequestRate = nullptr;
std::vector<int> g_Rates;
int g_CurrentRate = 0;

// How many pictures a second the headset shows: what it was asked, or else what it tells.
int HeadsetRate() { return g_CurrentRate > 0 ? g_CurrentRate : g_PicturesASecond.load(); }

void ReadRates() {
    g_Rates.clear();
    if (!g_xrEnumerateRates || !g_xrGetRate || XR_NULL_HANDLE == g_Session) return;
    uint32_t n = 0;
    if (XR_FAILED(g_xrEnumerateRates(g_Session, 0, &n, nullptr)) || 0 == n || n > 32) return;
    std::vector<float> rates(n);
    if (XR_FAILED(g_xrEnumerateRates(g_Session, n, &n, rates.data()))) return;
    for (uint32_t i = 0; i < n; i++) g_Rates.push_back((int)(rates[i] + 0.5f));
    std::sort(g_Rates.begin(), g_Rates.end());
    float now = 0.0f;
    if (XR_SUCCEEDED(g_xrGetRate(g_Session, &now))) g_CurrentRate = (int)(now + 0.5f);
}

void ApplyRate() {
    if (!g_xrRequestRate || 0 == g_Settings.refreshRate || g_Settings.refreshRate == g_CurrentRate) return;
    // Only ever one the headset itself listed.
    if (g_Rates.end() == std::find(g_Rates.begin(), g_Rates.end(), g_Settings.refreshRate)) return;
    if (XR_SUCCEEDED(g_xrRequestRate(g_Session, (float)g_Settings.refreshRate))) {
        g_CurrentRate = g_Settings.refreshRate;
        advancedfx::Message("AFXVR: asked for %d Hz.\n", g_Settings.refreshRate);
    }
}

// --- settings that take hold at once ---------------------------------------------------

void ApplyLiveSettings() {
    g_SnapTurnDegrees = (float)g_Settings.snapTurn;
    g_CrosshairEnabled = g_Settings.crosshair;
    g_PanelSpread = g_Settings.hudSpread;

    static float scale = 1.0f;
    float wanted = AfxVrSettings::LiveViewportScale(g_StartedWith, g_Settings);
    if (fabsf(wanted - scale) > 0.001f) {
        scale = wanted;
        char command[64];
        sprintf_s(command, "mat_viewportscale %.3f", wanted);
        QueueCommand(command);
    }
}

// --- bots, or none ----------------------------------------------------------------------

// Only does anything in a match that this PC hosts: CS2 takes these from nobody else.
void ApplyBots() {
    if (g_BotsFixed) return;
    char text[16] = "";
    const DWORD n = GetEnvironmentVariableA("AFXVR_MATCH_PLAYERS", text, sizeof(text));
    const int players = n > 0 && n < sizeof(text) ? AfxVrSettings::ClampInt(atoi(text), 2, 20) : 10;
    if (g_Settings.bots) {
        QueueCommand("bot_quota_mode fill");
        QueueCommand(("bot_quota " + std::to_string(players)).c_str());
    } else {
        QueueCommand("bot_quota_mode normal");
        QueueCommand("bot_quota 0");
        QueueCommand("bot_kick all", 2);
    }
}

// --- the body calibration ---------------------------------------------------------------

AfxVrMeasure::Measure g_Measure;
double g_MeasureSeen = -1.0;       // since when both hands are there, for offering it the first time

void OpenVrMenu(bool open);

// --- the sounds of the menus ---

std::string g_SoundCommand[AfxVrSounds::kSoundCount];
std::atomic<bool> g_SoundsFound{ false };

// Which of them this game has: read once, on a thread of its own, for the list is long.
void FindSounds() {
    static bool asked = false;
    if (asked) return;
    asked = true;
    const std::string folder = AfxVr_ModelFolder();
    if (folder.empty()) return;
    std::thread([folder] {
        MirvVrModels::Package package;
        if (package.Open(folder + "/pak01_dir.vpk", { AfxVrSounds::kFolder, AfxVrSounds::kGuns, AfxVrSounds::kMetal, AfxVrSounds::kCreatures })) {
            const std::vector<std::string> names = package.Names();
            for (int i = 0; i < AfxVrSounds::kSoundCount; i++) g_SoundCommand[i] = AfxVrSounds::Command(AfxVrSounds::Best((AfxVrSounds::Sound)i, names));
        }
        g_SoundsFound = true;
    }).detach();
}

void PlaySound_(AfxVrSounds::Sound sound) {
    static double last = 0.0;
    static bool told = false;
    if (!g_SoundsFound) return;
    if (!told) {
        told = true;
        advancedfx::Message("AFXVR: the menus sound with CS2's own: %s, %s.\n", g_SoundCommand[0].empty() ? "nothing" : g_SoundCommand[0].c_str(), g_SoundCommand[1].empty() ? "nothing" : g_SoundCommand[1].c_str());
    }
    // Sweeping over ten rows is not ten sounds.
    const double now = NowSeconds();
    if (g_SoundCommand[sound].empty() || (AfxVrSounds::kOver == sound && now - last < 0.07)) return;
    last = now;
    MirvVrXrInternal::QueueCommand(g_SoundCommand[sound].c_str(), 0);
}
bool MeasureInputNow(AfxVrMeasure::Input & in) {
    bool valid = false;
    const XrPosef head = HeadNow(valid);
    in.now = NowSeconds();
    in.valid = valid && g_HandValid[0] && g_HandValid[1];
    in.seated = g_Settings.seated;
    if (!in.valid) return false;
    float pitch, yaw, roll;
    XrQuatToSourceAngles(head.orientation, pitch, yaw, roll);
    in.lookDown = pitch;
    in.head[0] = head.position.x; in.head[1] = head.position.y; in.head[2] = head.position.z;
    for (int h = 0; h < 2; h++) {
        in.hand[h][0] = g_HandPose[h].position.x; in.hand[h][1] = g_HandPose[h].position.y; in.hand[h][2] = g_HandPose[h].position.z;
        in.trigger[h] = g_SoftTrigger[h].down;
    }
    // Where the runtime believes the floor to be, if it has been told.
    XrSpaceLocation floor = { XR_TYPE_SPACE_LOCATION };
    if (XR_NULL_HANDLE != g_StageSpace && xrLocateSpace_ && XR_SUCCEEDED(xrLocateSpace_(g_StageSpace, g_Space, g_FrameState.predictedDisplayTime, &floor)) && (floor.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        in.floorKnown = true;
        in.floor = floor.pose.position.y;
    }
    return true;
}

void StartMeasuring() {
    g_Measure.Start();
    g_Settings.measureAsked = true;
    g_VrMenuDirty = true;
}

void EngineThread_Measure() {
    AfxVrMeasure::Input in;
    const bool seen = MeasureInputNow(in);
    if (!g_Measure.on) {
        // Once by itself, as soon as somebody stands there with both controllers in their hands
        // and is not in the middle of a match.
        if (g_Settings.measureAsked || g_Settings.eyes || AfxVrMath::kVrModeMenu != g_Mode.mode || g_VrMenuOpen || kAimHand != g_AimMethod || !seen) { g_MeasureSeen = -1.0; return; }
        if (g_MeasureSeen < 0.0) g_MeasureSeen = in.now;
        if (in.now - g_MeasureSeen < 2.5) return;
        OpenVrMenu(true);
        if (g_VrMenuOpen) StartMeasuring();
        return;
    }
    if (!g_VrMenuOpen) { g_Measure.Stop(); return; }
    if (AfxVrMeasure::kDone == g_Measure.say) {
        if (in.now - g_Measure.doneAt > 4.0) { g_Measure.Stop(); g_VrMenuPage = AfxVrSettings::kPageBody; g_VrMenuDirty = true; }
        return;
    }
    const int say = g_Measure.say;
    const float held = g_Measure.held;
    if (g_Measure.Step(in)) {
        g_Settings.eyes = g_Measure.eyes;
        g_Settings.reach = g_Measure.reach;
        g_Settings.beltDown = AfxVrMeasure::BeltDown(g_Measure.eyes, g_Settings.seated);
        SaveSettings();
        Buzz(0, 1.0f, 60.0f);
        Buzz(1, 1.0f, 60.0f);
        advancedfx::Message("AFXVR: measured: %s; the belt is %i cm under the eyes.\n", AfxVrMeasure::Outcome(g_Measure.eyes, g_Measure.reach).c_str(), g_Settings.beltDown);
    }
    if (say != g_Measure.say || fabsf(held - g_Measure.held) > 0.05f) g_VrMenuDirty = true;
}

// --- opening, closing, pressing ---------------------------------------------------------

double g_VrMenuSince = 0.0;        // it grows out of nothing in a moment: that is what the eye follows

void OpenVrMenu(bool open) {
    if (open) {
        bool valid = false;
        XrPosef head = HeadNow(valid);
        if (!valid) return;
        g_VrMenuPose = InFrontOf(head, kVrMenuDistanceMetres);
        g_VrMenuDirty = true;
        ReadRates();
    } else {
        SaveSettings();
    }
    if (open != g_VrMenuOpen) PlaySound_(open ? AfxVrSounds::kOpen : AfxVrSounds::kClose);
    g_VrMenuOpen = open;
    g_VrMenuSince = NowSeconds();
    g_Measure.Stop();
    g_VrMenuCursor = CursorSnapshot();
    // Whatever was held belongs to the game, and the game is not being played now.
    ReleaseHeldKeys();
    ReleaseGameButtons();
}

// The private server the launcher was told about. The address was checked there and is
// checked again here: it comes out of a file, and it is about to be a console command.
void JoinSavedServer() {
    AfxVrSettings::ServerAddress address;
    if (!AfxVrSettings::ParseServerAddress(g_Settings.server, address)) return;
    char password[128] = "";
    DWORD n = GetEnvironmentVariableA("AFXVR_SERVER_PASSWORD", password, sizeof(password));
    if (n >= sizeof(password)) password[0] = '\0';
    if (password[0] && AfxVrSettings::IsPlainPassword(password)) QueueCommand((std::string("password ") + password).c_str());
    QueueCommand(("connect " + address.Text()).c_str(), 2);
    g_SceneWanted = false;
    g_MatchConfigWanted = false;      // the bot match's rules are not this server's
    OpenVrMenu(false);
}

void PressVrMenu(const AfxVrSettings::MenuHit & hit) {
    using namespace AfxVrSettings;
    if (hit.tab >= 0) { g_VrMenuPage = hit.tab; g_VrMenuDirty = true; return; }
    if (hit.item < 0) return;
    g_VrMenuDirty = true;

    if (kItemClose == hit.item) { OpenVrMenu(false); return; }
    if (g_Measure.on) return;
    switch (hit.item) {
    case kItemMeasure: StartMeasuring(); return;
    case kItemRecenter:
        AfxVr_Recenter();
        g_RoomRefValid = false;
        g_HudYaw.valid = false;
        OpenVrMenu(false);
        return;
    case kItemCs2Settings:
        if (AfxVrMath::kVrModeMenu == g_Mode.mode) {
            g_SceneWanted = true;
            g_MenuRoom.failed = false;           // asked for by hand, so tried again
            g_MenuRoom.quietUntil = 0.0;
            OpenVrMenu(false);
            return;
        }
        g_MenuOverride = !g_MenuOverride;
        OpenVrMenu(false);
        return;
    case kItemJoin: JoinSavedServer(); return;
    case kItemLeave:
        QueueCommand("disconnect");
        // From a match one comes out in the room, and from the room at the menu on its screen.
        g_SceneWanted = AfxVrMath::kVrModePlay == g_Mode.mode;
        g_MenuRoom.quietUntil = 0.0;
        OpenVrMenu(false);
        return;
    case kItemReset: {
        const Settings was = g_Settings;
        std::string server = g_Settings.server;
        const bool autoUpdate = g_Settings.autoUpdate;       // not a VR setting
        g_Settings = Settings();
        g_Settings.server = server;
        g_Settings.autoUpdate = autoUpdate;
        // The player is no other than before.
        g_Settings.eyes = was.eyes;
        g_Settings.reach = was.reach;
        g_Settings.measureAsked = true;
        if (was.eyes) g_Settings.beltDown = AfxVrMeasure::BeltDown(was.eyes, false);
        if (was.bots != g_Settings.bots) ApplyBots();
        break;
    }
    default:
        Adjust(g_Settings, hit.item, hit.direction, g_Rates, g_CurrentRate);
        break;
    }
    if (kItemRefresh == hit.item) ApplyRate();
    if (kItemBots == hit.item) ApplyBots();
    if (kItemSeated == hit.item && g_Settings.eyes) g_Settings.beltDown = AfxVrMeasure::BeltDown(g_Settings.eyes, g_Settings.seated);
    ApplyLiveSettings();
    SaveSettings();
}

// Point at the menu and press it, with either hand. True while a hand is on it, which is
// when the screen behind must not be clicked as well.
bool EngineThread_PointAtVrMenu() {
    CursorSnapshot cursor;
    AfxVrSettings::MenuHit hover;
    bool on = false;

    if (g_VrMenuOpen) {
        const float centre[3] = { g_VrMenuPose.position.x, g_VrMenuPose.position.y, g_VrMenuPose.position.z };
        const float quad[4] = { g_VrMenuPose.orientation.x, g_VrMenuPose.orientation.y, g_VrMenuPose.orientation.z, g_VrMenuPose.orientation.w };
        const float height = kVrMenuWidthMetres * (float)AfxVrSettings::kMenuHeight / (float)AfxVrSettings::kMenuWidth;

        // The right hand first; the left one gets its turn when the right is elsewhere,
        // which is how the gun is moved about while it is being looked at.
        for (int h = 1; h >= 0 && !on; h--) {
            if (!g_AimValid[h]) continue;
            const XrQuaternionf q = g_AimPose[h].orientation;
            float origin[3] = { g_AimPose[h].position.x, g_AimPose[h].position.y, g_AimPose[h].position.z }, d[3];
            AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -1.0f, d[0], d[1], d[2]);
            float t = 0.0f, u = 0.0f, v = 0.0f;
            if (!AfxVrMath::RayQuadHit(origin, d, centre, quad, kVrMenuWidthMetres, height, t, u, v)) continue;

            on = true;
            hover = AfxVrSettings::HitMenu(g_VrMenuPage, u, v);
            if (g_Measure.on && AfxVrSettings::kItemClose != hover.item) hover = AfxVrSettings::MenuHit();
            cursor.hit = true;
            cursor.pose.orientation = g_VrMenuPose.orientation;
            t -= 0.01f;                     // a centimetre this side of it
            cursor.pose.position.x = origin[0] + d[0] * t;
            cursor.pose.position.y = origin[1] + d[1] * t;
            cursor.pose.position.z = origin[2] + d[2] * t;
            cursor.from = g_AimPose[h].position;

            const bool pressed = g_SoftTrigger[h].down || GetPressed(1 == h ? g_SeekForwardAction : g_SeekBackAction);
            if (pressed && !g_VrMenuPressed) {
                if (hover.tab >= 0 || hover.item >= 0) { Buzz(h, 0.4f, 15.0f); if (AfxVrSettings::kItemClose != hover.item) PlaySound_(AfxVrSounds::kPress); }
                g_VrMenuPressed = true;
                PressVrMenu(hover);
            } else if (!pressed) {
                g_VrMenuPressed = false;
            }
        }
        if (!on) g_VrMenuPressed = g_SoftTrigger[0].down || g_SoftTrigger[1].down;
    }

    if (hover.item != g_VrMenuHover.item || hover.tab != g_VrMenuHover.tab || hover.direction != g_VrMenuHover.direction) {
        if (hover.item >= 0 || hover.tab >= 0) PlaySound_(AfxVrSounds::kOver);
        g_VrMenuHover = hover;
        g_VrMenuDirty = true;
    }
    g_VrMenuCursor = cursor;
    return on;
}

// The numbers that say whether it is fast enough, and if not, whose fault that is.
std::string SpeedLine() {
    char line[96];
    sprintf_s(line, "%.0f fps   game %.1f ms   card %.1f ms", g_SubmitFps, g_LastCpuMs, g_LastGpuMs);
    return line;
}
// The same for the page where something can be done about it.
std::string SpeedAdvice() {
    const char * advice = AfxVrSpeed::Advice(g_SubmitFps, (float)HeadsetRate(), g_LastCpuMs, g_LastGpuMs);
    if (!advice[0]) return SpeedLine();
    char line[128];
    sprintf_s(line, "%.0f of %d fps. %s", g_SubmitFps, HeadsetRate(), advice);
    return line;
}

void EngineThread_DrawText() {
    static double nextStatus = 0.0;
    const double now = NowSeconds();
    if (now >= nextStatus) {
        nextStatus = now + 1.0;
        if (g_VrMenuOpen) g_VrMenuDirty = true;
        if (g_Settings.showFps) {
            MirvVrText::Picture picture;
            if (MirvVrText::DrawLine(SpeedLine(), kFpsWidth, kFpsHeight, picture)) {
                std::lock_guard<std::mutex> lock(g_TextMutex);
                std::swap(g_FpsLayer.picture, picture);
                g_FpsLayer.drawn++;
            }
        }
    }

    if (!g_VrMenuOpen || !g_VrMenuDirty) return;
    g_VrMenuDirty = false;
    MirvVrText::MenuState state;
    state.page = g_VrMenuPage;
    state.hover = g_VrMenuHover;
    state.settings = g_Settings;
    state.measuring = g_Measure.on;
    state.measure = g_Measure;
    state.index = g_IndexInHand;
    state.menuButton = !g_IndexInHand;
    state.currentRate = g_CurrentRate;
    state.needsRestart = AfxVrSettings::NeedsRestart(g_StartedWith, g_Settings);
    state.status = AfxVrSettings::kPagePlay == g_VrMenuPage
        ? (g_Settings.server.empty() ? "No server yet: join one from cs2vr.exe first." : "My server: " + g_Settings.server)
        : AfxVrSettings::kPageBody == g_VrMenuPage ? AfxVrMeasure::Outcome(g_Settings.eyes, g_Settings.reach) + (g_Settings.eyes ? "" : ". Calibrate my body does it in two seconds.")
        : AfxVrSettings::kPageGun == g_VrMenuPage ? ShotsInWords()
        : AfxVrSettings::kPageGraphics == g_VrMenuPage ? SpeedAdvice()
        : AfxVrSettings::kPageButtons == g_VrMenuPage && g_Settings.handReload ? "Dual Berettas: reach down to a hip to reload that gun. No button." : SpeedLine();
    MirvVrText::Picture picture;
    if (MirvVrText::DrawMenu(state, picture)) {
        std::lock_guard<std::mutex> lock(g_TextMutex);
        std::swap(g_MenuLayer.picture, picture);
        g_MenuLayer.drawn++;
    }
}

// The words over the gun or the belt, drawn when they change.
void EngineThread_DrawHint() {
    static std::string drawn;
    if (g_HintText.empty() || g_HintText == drawn) return;
    MirvVrText::Picture picture;
    if (!MirvVrText::DrawLine(g_HintText, kHintWidth, kHintHeight, picture)) return;
    drawn = g_HintText;
    std::lock_guard<std::mutex> lock(g_TextMutex);
    std::swap(g_HintLayer.picture, picture);
    g_HintLayer.drawn++;
}

// The keypad when something on it changed, and the note once.
void EngineThread_DrawBomb() {
    static std::string drawn;
    static bool noted = false;
    if (g_PadShown) {
        const bool wrong = g_Pad.Wrong(NowSeconds());
        char state[64];
        sprintf_s(state, "%s %d %d %d %d", g_Pad.typed.c_str(), g_Pad.under, g_Pad.down, wrong ? 1 : 0, g_Pad.right ? 1 : 0);
        MirvVrText::Picture picture;
        if (drawn != state && MirvVrText::DrawKeypad(g_Pad, wrong, picture)) {
            drawn = state;
            std::lock_guard<std::mutex> lock(g_TextMutex);
            std::swap(g_PadLayer.picture, picture);
            g_PadLayer.drawn++;
        }
    }
    if (g_NoteShown && !noted) {
        MirvVrText::Picture picture;
        if (!MirvVrText::DrawNote(picture)) return;
        noted = true;
        std::lock_guard<std::mutex> lock(g_TextMutex);
        std::swap(g_NoteLayer.picture, picture);
        g_NoteLayer.drawn++;
    }
}

// --- the render thread's half -----------------------------------------------------------

// Bring a layer's swapchain up to date. False while it has never had a picture.
bool ShowText(TextLayer & layer, ID3D11DeviceContext * pContext) {
    if (XR_NULL_HANDLE == g_Swapchain[layer.chain]) return false;

    std::vector<unsigned char> fresh;
    unsigned drawn = 0;
    {
        std::lock_guard<std::mutex> lock(g_TextMutex);
        drawn = layer.drawn;
        if (0 == drawn) return false;
        if (drawn == layer.shown) return true;
        fresh = layer.picture.rgba;
    }
    if (fresh.size() != (size_t)layer.width * (size_t)layer.height * 4) return 0 != layer.shown;
    if (DXGI_FORMAT_B8G8R8A8_UNORM == g_SwapchainFormat || DXGI_FORMAT_B8G8R8A8_UNORM_SRGB == g_SwapchainFormat) {
        for (size_t i = 0; i < fresh.size(); i += 4) std::swap(fresh[i], fresh[i + 2]);
    } else if (DXGI_FORMAT_R8G8B8A8_UNORM != g_SwapchainFormat && DXGI_FORMAT_R8G8B8A8_UNORM_SRGB != g_SwapchainFormat) {
        return false;                                   // not four bytes to a pixel
    }

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (!Check(xrAcquireSwapchainImage_(g_Swapchain[layer.chain], &acquire, &index), "xrAcquireSwapchainImage (text)")) return false;
    XrSwapchainImageWaitInfo wait = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    wait.timeout = XR_INFINITE_DURATION;
    const bool ready = Check(xrWaitSwapchainImage_(g_Swapchain[layer.chain], &wait), "xrWaitSwapchainImage (text)");
    if (ready) {
        pContext->UpdateSubresource(g_SwapchainImages[layer.chain][index], 0, nullptr, fresh.data(), (UINT)layer.width * 4, 0);
        layer.shown = drawn;
    }
    XrSwapchainImageReleaseInfo release = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage_(g_Swapchain[layer.chain], &release);
    return 0 != layer.shown;
}

XrCompositionLayerQuad TextQuad(const TextLayer & layer, const XrPosef & pose, float widthMetres) {
    XrCompositionLayerQuad quad = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad.space = g_Space;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.pose = pose;
    quad.subImage.swapchain = g_Swapchain[layer.chain];
    quad.subImage.imageRect.offset = { 0, 0 };
    quad.subImage.imageRect.extent = { layer.width, layer.height };
    quad.size.width = widthMetres;
    quad.size.height = widthMetres * (float)layer.height / (float)layer.width;
    return quad;
}

XrCompositionLayerQuad DotQuad(const XrPosef & pose, float size) {
    XrCompositionLayerQuad dot = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    dot.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    dot.space = g_Space;
    dot.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    dot.pose = pose;
    dot.subImage.swapchain = g_Swapchain[kCursorSwapchain];
    dot.subImage.imageRect.extent = { (int32_t)kCursorTexels, (int32_t)kCursorTexels };
    dot.size.width = dot.size.height = size;
    return dot;
}

// A strip from `a` to `b`, its flat side to the eyes. It begins a little way from the hand.
bool BeamPose(const XrVector3f & a, const XrVector3f & b, const XrVector3f & eyes, XrPosef & pose, float & length) {
    using namespace MirvVrFigure;
    const V3 to = Vec(b.x, b.y, b.z), way = Unit(to - Vec(a.x, a.y, a.z), Vec(0, 0, -1)), from = Vec(a.x, a.y, a.z) + way * 0.06f;
    length = Long(to - from);
    if (!(length > 0.10f && length < 5.0f) || Dot(to - from, way) < 0.0f) return false;
    const V3 middle = (from + to) * 0.5f;
    const V3 seen = Vec(eyes.x, eyes.y, eyes.z) - middle, out = seen - way * Dot(seen, way);
    if (!(Long(out) > 0.02f)) return false;
    const V3 z = Unit(out, Vec(0, 1, 0));
    Turn3 turn = { Cross(way, z), way, z };
    pose.orientation = TurnOf(turn);
    pose.position = { middle.x, middle.y, middle.z };
    return true;
}

// The menu, its pointer and the counter, on top of everything else. Returns how many.
int BuildOwnQuads(ID3D11DeviceContext * pContext, const FrameRecord & frame, XrCompositionLayerQuad out[kMostOwnQuads]) {
    int count = 0;
    if (!frame.valid) return 0;
    if (frame.showFps && frame.renderedValid && ShowText(g_FpsLayer, pContext)) {
        // High and to the left of wherever the head looks, turned to face it.
        const XrPosef head = MiddleOf(frame.rendered);
        const XrQuaternionf q = head.orientation;
        XrPosef pose = head;
        float d[3];
        AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, -0.30f, 0.34f, -1.2f, d[0], d[1], d[2]);
        pose.position.x += d[0]; pose.position.y += d[1]; pose.position.z += d[2];
        out[count++] = TextQuad(g_FpsLayer, pose, 0.34f);
    }
    if (frame.note && ShowText(g_NoteLayer, pContext)) out[count++] = TextQuad(g_NoteLayer, frame.notePose, frame.noteWidth);
    if (frame.pad && ShowText(g_PadLayer, pContext)) {
        out[count++] = TextQuad(g_PadLayer, frame.padPose, frame.padWidth);
        if (frame.finger && FillCursorSwapchain(pContext)) out[count++] = DotQuad(frame.fingerPose, 0.010f);
    }
    if (frame.hint && ShowText(g_HintLayer, pContext)) out[count++] = TextQuad(g_HintLayer, frame.hintPose, 0.26f);
    const auto point = [&](const CursorSnapshot & cursor, float size, float thick) {
        // A line of light from the hand to where it points, and a dot at its end.
        XrCompositionLayerQuad beam = DotQuad(cursor.pose, size);
        if (BeamPose(cursor.from, cursor.pose.position, frame.renderedValid ? MiddleOf(frame.rendered).position : cursor.from, beam.pose, beam.size.height)) {
            beam.size.width = thick;
            out[count++] = beam;
        }
        out[count++] = DotQuad(cursor.pose, size);
    };
    if (frame.sign && ShowText(g_SignLayer, pContext)) {
        out[count++] = TextQuad(g_SignLayer, frame.signPose, kSignWidthMetres);
        if (frame.stageCursor.hit && FillCursorSwapchain(pContext)) point(frame.stageCursor, 0.035f, 0.007f);
    }
    if (frame.menuOpen && ShowText(g_MenuLayer, pContext)) {
        out[count++] = TextQuad(g_MenuLayer, frame.menuPose, kVrMenuWidthMetres * frame.menuGrown);
        if (frame.menuCursor.hit && FillCursorSwapchain(pContext)) point(frame.menuCursor, 0.022f, 0.007f);
    }
    // Eyes closed, over everything: straight ahead of them, and wider than any headset sees.
    if (frame.dark > 0.0f && frame.renderedValid && ShowText(g_DarkLayer, pContext)) {
        XrPosef pose = MiddleOf(frame.rendered);
        const XrQuaternionf q = pose.orientation;
        float d[3];
        AfxVrMath::QuatRotate(q.x, q.y, q.z, q.w, 0.0f, 0.0f, -kDarkAway, d[0], d[1], d[2]);
        pose.position.x += d[0]; pose.position.y += d[1]; pose.position.z += d[2];
        out[count++] = TextQuad(g_DarkLayer, pose, kDarkMetres);
    }
    return count;
}
