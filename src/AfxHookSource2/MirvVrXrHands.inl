// The player's settings, and the controllers as things that are squeezed and felt. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.

// --- what the player set, and where it is kept ----------------------------------------

AfxVrSettings::Settings g_Settings;            // as they are now
AfxVrSettings::Settings g_StartedWith;         // as the game was started with them
bool g_SettingsLoaded = false;

bool SettingsPath(const wchar_t * name, wchar_t * out, size_t size) {
    wchar_t folder[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"AFXVR_SETTINGS", folder, MAX_PATH);
    if (0 == n || n >= MAX_PATH) return false;
    return 0 <= _snwprintf_s(out, size, _TRUNCATE, L"%ls\\%ls", folder, name);
}

void LoadSettingsOnce() {
    if (g_SettingsLoaded) return;
    g_SettingsLoaded = true;
    MirvVrText::Prepare();
    MirvVrProps::Prepare();

    wchar_t path[MAX_PATH * 2];
    FILE * f = nullptr;
    if (SettingsPath(L"cs2vr.ini", path, _countof(path)) && 0 == _wfopen_s(&f, path, L"rb") && f) {
        char text[4096];
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
        g_Settings = AfxVrSettings::Parse(std::string(text, n));
    }
    g_StartedWith = g_Settings;
}

// Written beside itself and swapped in, so that a crash half way leaves the old file.
void SaveSettings() {
    wchar_t path[MAX_PATH * 2], fresh[MAX_PATH * 2];
    if (!SettingsPath(L"cs2vr.ini", path, _countof(path)) || !SettingsPath(L"cs2vr.new", fresh, _countof(fresh))) return;
    FILE * f = nullptr;
    if (0 != _wfopen_s(&f, fresh, L"wb") || !f) return;
    std::string text = AfxVrSettings::Serialize(g_Settings);
    bool ok = text.size() == fwrite(text.data(), 1, text.size(), f);
    ok = 0 == fclose(f) && ok;
    if (ok) MoveFileExW(fresh, path, MOVEFILE_REPLACE_EXISTING);
}

// The launcher leaves this mark before a start and doubts the graphics settings if it is
// still there at the next one.
void PictureHasReachedTheHeadset() {
    static bool done = false;
    if (done) return;
    done = true;
    wchar_t path[MAX_PATH * 2];
    if (SettingsPath(L"starting", path, _countof(path))) DeleteFileW(path);
}

// --- the hands ------------------------------------------------------------------------

// Where each hand IS, as opposed to where it points: the palm, which is where a gun's grip
// belongs. And both once more a frame ahead, because the gun is placed for the next one.
XrAction g_GripAction = XR_NULL_HANDLE;
XrSpace g_GripSpace[2] = { XR_NULL_HANDLE, XR_NULL_HANDLE };
XrPosef g_GunGrip = {}, g_GunAim = {};
XrPosef g_HandPose[2] = {};                   // both palms, for the frame being drawn
bool g_HandValid[2] = { false, false };
bool g_LeftTracked = false;                   // seen, and not only remembered
bool g_RightTracked = false;
bool g_GunPoseValid = false;
AfxVrPose::Handle g_Handle[2];                // how the controller lies in it: see MirvVrPose.h

// How a gun lies in that hand: along where the controller points, brought to where a barrel is
// when a grip is held that way, and with the player's own tilt on it.
XrQuaternionf AimOfGun(int hand, const XrQuaternionf & aim) {
    return QuatMul(aim, QuatAxisAngle(1.0f, 0.0f, 0.0f, (g_Settings.aimTilt - g_Handle[hand].Down()) * (float)(M_PI / 180.0)));
}

XrAction g_TriggerAction = XR_NULL_HANDLE;    // 0..1, each hand
XrAction g_SqueezeAction = XR_NULL_HANDLE;
XrAction g_PadAction = XR_NULL_HANDLE;        // where a thumb is on a trackpad
XrAction g_PadPressAction = XR_NULL_HANDLE;   // and how hard it presses
XrAction g_BuzzAction = XR_NULL_HANDLE;
XrAction g_TriggerTouchAction = XR_NULL_HANDLE, g_ThumbTouchAction = XR_NULL_HANDLE;    // a finger on it
XrAction g_GraspAction = XR_NULL_HANDLE;      // how far the hand is closed, 0..1
XrAction g_LookAction = XR_NULL_HANDLE;       // the right menu button, on controllers with one on each hand

AfxVrPlay::SoftButton g_SoftTrigger[2], g_SoftSqueeze[2], g_SoftPad[2];

bool GetFloatOf(XrAction action, int hand, float & out) {
    if (XR_NULL_HANDLE == action) return false;
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    info.subactionPath = g_HandPath[hand];
    XrActionStateFloat state = { XR_TYPE_ACTION_STATE_FLOAT };
    if (XR_FAILED(xrGetActionStateFloat_(g_Session, &info, &state)) || !state.isActive) return false;
    out = state.currentState;
    return true;
}

bool GetPadOf(int hand, float & x, float & y) {
    if (XR_NULL_HANDLE == g_PadAction) return false;
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = g_PadAction;
    info.subactionPath = g_HandPath[hand];
    XrActionStateVector2f state = { XR_TYPE_ACTION_STATE_VECTOR2F };
    if (XR_FAILED(xrGetActionStateVector2f_(g_Session, &info, &state)) || !state.isActive) return false;
    x = state.currentState.x;
    y = state.currentState.y;
    return true;
}

// Whether anything is behind a yes-or-no action, and what it says.
bool GetBool(XrAction action, bool & down) {
    if (XR_NULL_HANDLE == action) return false;
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    XrActionStateBoolean state = { XR_TYPE_ACTION_STATE_BOOLEAN };
    if (XR_FAILED(xrGetActionStateBoolean_(g_Session, &info, &state)) || !state.isActive) return false;
    down = XR_TRUE == state.currentState;
    return true;
}

bool GetBoolOf(XrAction action, int hand, bool & down) {
    if (XR_NULL_HANDLE == action) return false;
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    info.subactionPath = g_HandPath[hand];
    XrActionStateBoolean state = { XR_TYPE_ACTION_STATE_BOOLEAN };
    if (XR_FAILED(xrGetActionStateBoolean_(g_Session, &info, &state)) || !state.isActive) return false;
    down = XR_TRUE == state.currentState;
    return true;
}

bool StickIsThere(XrAction action) {
    XrActionStateGetInfo info = { XR_TYPE_ACTION_STATE_GET_INFO };
    info.action = action;
    XrActionStateVector2f state = { XR_TYPE_ACTION_STATE_VECTOR2F };
    return XR_SUCCEEDED(xrGetActionStateVector2f_(g_Session, &info, &state)) && state.isActive;
}

// The controls that this controller has not got, made out of the ones it has.
AfxVrControls::Thumb g_Thumb[2];
AfxVrControls::Made g_Made[2];
bool g_HasPad[2] = { false, false };          // a trackpad, of any kind
bool g_IndexInHand = false;                   // both, as only a Valve Index has them
bool g_PadIsButtons[2] = { false, false };    // and it stands in for buttons

// What the fingers do on the controller, for the hand that is drawn. A controller that does not
// feel them has them on the trigger and on the stick.
struct Touch { bool offTrigger = false, thumbUp = false; float grasp = 0.0f; };
Touch g_Touch[2];

void ReadTouch() {
    for (int hand = 0; hand < 2; hand++) {
        Touch now;
        bool on = true;
        float v = 0.0f;
        now.offTrigger = GetBoolOf(g_TriggerTouchAction, hand, on) && !on && !(GetFloatOf(g_TriggerAction, hand, v) && v > 0.02f);
        on = true;
        now.thumbUp = GetBoolOf(g_ThumbTouchAction, hand, on) && !on;
        now.grasp = GetFloatOf(g_GraspAction, hand, v) ? v : 0.0f;
        g_Touch[hand] = now;
    }
}

// The analogue controls, once a frame, right after the sync.
void ReadSoftButtons() {
    for (int hand = 0; hand < 2; hand++) {
        float v = 0.0f;
        AfxVrControls::Raw raw;
        raw.pad = GetPadOf(hand, raw.padX, raw.padY);
        raw.stick = StickIsThere(hand ? g_TurnAction : g_MoveAction);
        bool unused = false;
        raw.buttons = GetBool(hand ? g_PauseAction : g_PrevAction, unused);
        raw.menu = false;
        GetBool(hand ? g_LookAction : g_MenuButtonAction, raw.menu);
        const bool index = raw.pad && raw.buttons;
        g_SoftTrigger[hand].Step(GetFloatOf(g_TriggerAction, hand, v) ? v : 0.0f, 0.45f, 0.30f);
        g_SoftSqueeze[hand].Step(GetFloatOf(g_SqueezeAction, hand, v) ? v : 0.0f, AfxVrControls::SqueezePress(index), AfxVrControls::SqueezeRelease(index));
        g_SoftPad[hand].Step(GetFloatOf(g_PadPressAction, hand, v) ? v : 0.0f, 0.30f, 0.10f);
        raw.padDown = g_SoftPad[hand].down;
        g_Made[hand] = g_Thumb[hand].Step(hand, raw);
        g_HasPad[hand] = raw.pad;
        g_PadIsButtons[hand] = raw.pad && !raw.buttons;
        if (raw.pad || raw.buttons) g_IndexInHand = raw.pad && raw.buttons;
    }
    ReadTouch();
}

// Without the focus nothing new is heard from the controllers, and what they last said must
// not go on being true: a trigger down when SteamVR's own menu came up would click for ever.
void ForgetSoftButtons() {
    for (int hand = 0; hand < 2; hand++) g_SoftTrigger[hand] = g_SoftSqueeze[hand] = g_SoftPad[hand] = AfxVrPlay::SoftButton();
    for (int hand = 0; hand < 2; hand++) { g_Thumb[hand].Forget(); g_Made[hand] = AfxVrControls::Made(); g_Touch[hand] = Touch(); }
}

void Buzz(int hand, float strength, float milliseconds) {
    if (!g_Settings.vibration || XR_NULL_HANDLE == g_BuzzAction || XR_NULL_HANDLE == g_Session) return;
    XrHapticActionInfo info = { XR_TYPE_HAPTIC_ACTION_INFO };
    info.action = g_BuzzAction;
    info.subactionPath = g_HandPath[hand];
    XrHapticVibration buzz = { XR_TYPE_HAPTIC_VIBRATION };
    buzz.amplitude = strength;
    buzz.duration = (XrDuration)(milliseconds * 1000000.0f);
    buzz.frequency = XR_FREQUENCY_UNSPECIFIED;
    xrApplyHapticFeedback_(g_Session, &info, (const XrHapticBaseHeader*)&buzz);
}
