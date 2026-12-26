// Standing in CS2's main menu: the steps of MirvVrScene.h joined to the game. Part of
// MirvVrXr.cpp, included inside its anonymous namespace.
//
// The menu in front of the player stays CS2's own. With a map loaded CS2 shows it as its
// pause menu, which is the same menu without the Play button and with a few buttons that
// mean nothing here, so those are swapped over by the names CS2 gives them. Nothing is
// written to the install.

AfxVrScene::Spot g_SceneSpot;                // where the player stands
double g_SceneMovedAt = 0.0;                 // moved, and not saved yet
bool g_SceneMark = false;                    // the note for the next start that this one is trying

// A start that ends while the room is loading never took its note away, and the next one
// stays with the menu on its screen.
void MarkScene(bool trying) {
    if (trying == g_SceneMark) return;
    g_SceneMark = trying;
    wchar_t path[MAX_PATH * 2];
    if (!SettingsPath(L"menu-room", path, _countof(path))) return;
    if (!trying) { DeleteFileW(path); return; }
    FILE * f = nullptr;
    if (0 == _wfopen_s(&f, path, L"wb") && f) fclose(f);
}

void LoadSceneOnce() {
    char room[8] = "";
    g_SceneWanted = 1 == GetEnvironmentVariableA("AFXVR_MENU_ROOM", room, sizeof(room)) && '1' == room[0];
    wchar_t path[MAX_PATH * 2];
    if (!SettingsPath(L"menu-room", path, _countof(path)) || INVALID_FILE_ATTRIBUTES == GetFileAttributesW(path)) return;
    DeleteFileW(path);
    g_Settings.menuRoom = false;
    SaveSettings();
    advancedfx::Message("AFXVR: the last start ended while the menu's room was loading, so CS2's menu stays on its screen."
        " Play, Main menu in the VR menu tries it again.\n");
}

void DressMenu(bool dressed) {
    static const char * const shown[] = { "MainMenuNavBarPlay" };
    static const char * const away[] = { "PauseMenuBackground", "MainMenuNavBarResumeGame", "MainMenuNavBarSwitchTeams", "MainMenuNavBarVote" };
    for (const char * id : shown)
        QueueCommand((std::string("mirv_panorama panelStyle scope=all panelId=") + id + (dressed ? " visibility=visible" : " reset")).c_str(), 10);
    for (const char * id : away)
        QueueCommand((std::string("mirv_panorama panelStyle scope=all panelId=") + id + (dressed ? " visibility=collapse" : " reset")).c_str(), 10);
}

void SaveSceneSpot() {
    if (g_SceneMovedAt <= 0.0) return;
    g_SceneMovedAt = 0.0;
    float moved[3];
    AfxVr_GetMove(moved);
    AfxVrScene::Spot s = g_SceneSpot;
    for (int k = 0; k < 3; k++) s.at[k] += moved[k];
    g_Settings.menuSpot = AfxVrScene::SpotText(g_SceneMap, s);
    SaveSettings();
}

// Once a frame, before it is decided what the headset shows. Whether that is the room.
bool EngineThread_Scene(const char * level, bool demo) {
    using namespace AfxVrScene;
    static bool roomWas = g_Settings.menuRoom;
    static std::string levelWas;
    static unsigned viewsWas = 0;
    static double nextLook = 0.0;
    static bool found = false;
    static Marks marks;
    const double now = NowSeconds();

    // Changed in the VR menu: on from CS2's menu goes there, off comes back.
    if (roomWas != g_Settings.menuRoom && !g_VrMenuOpen) {
        roomWas = g_Settings.menuRoom;
        if (roomWas) { g_SceneWanted = !level[0]; g_MenuRoom.failed = false; g_MenuRoom.quietUntil = 0.0; }
        else if (g_MenuRoom.Ready()) QueueCommand("disconnect");
    }

    // A match, however it was started: CS2's menu comes after it only when asked for again. A
    // server between two maps has no map either, and must not lose its player.
    if (levelWas != level) {
        levelWas = level;
        if (level[0] && !IsSceneMap(level)) g_SceneWanted = false;
    }

    const unsigned views = AfxVr_PlausibleViewCount();
    if (Scene::kPlacing == g_MenuRoom.state && now >= nextLook) {
        nextLook = now + 0.5;
        AfxVr_FindMarks(marks);
        Spot s;
        found = SpotFromText(g_Settings.menuSpot, level, s) || SpotFrom(marks, s);
        if (found) g_SceneSpot = s;
    }
    if (Scene::kPlacing != g_MenuRoom.state) found = false;

    Input in;
    in.now = now;
    in.wanted = g_SceneWanted && g_Settings.menuRoom && !demo;
    in.atMenu = XR_SESSION_STATE_FOCUSED == g_State && AfxVrMath::kVrModeMenu == g_Mode.mode && g_CursorShowing;
    in.level = demo ? "" : level;
    in.views = views != viewsWas;
    in.spot = found;
    in.menuUp = g_CursorShowing;
    in.used = g_SceneUsed;
    g_SceneUsed = false;
    viewsWas = views;

    switch (g_MenuRoom.Step(in)) {
    case kAskLoad: {
        g_SceneWanted = false;
        std::string map = AfxVr_MenuRoom();
        if (!AfxVr_HaveMap(map)) map = MapFor("");
        if (!AfxVr_HaveMap(map)) {
            g_MenuRoom.failed = true;
            g_MenuRoom.Go(Scene::kOff, now);
            advancedfx::Message("AFXVR: the menu's room (%s) is not in this install. CS2's menu stays on its screen.\n", map.c_str());
            break;
        }
        MarkScene(true);
        advancedfx::Message("AFXVR: loading the room behind CS2's menu, %s.\n", map.c_str());
        QueueCommand("exec cs2vr/vr_scene");
        QueueCommand(("map " + map).c_str(), 2);
        break;
    }
    case kAskDress:
        g_SceneMap = level;
        if (!g_MenuRoom.spot) {
            // Nothing in the map says where: from the game's own camera, and the sticks do the rest.
            float base[3];
            AfxVr_GetBaseOrigin(g_SceneSpot.at);
            AfxVr_GetBaseAngles(base);
            g_SceneSpot.yaw = base[1];
        }
        advancedfx::Message("AFXVR: standing in CS2's menu, %s at %.0f %.0f %.0f facing %.0f (character %d, camera %d, spot %d).\n",
            level, g_SceneSpot.at[0], g_SceneSpot.at[1], g_SceneSpot.at[2], g_SceneSpot.yaw,
            marks.character ? 1 : 0, marks.camera ? 1 : 0, g_MenuRoom.spot ? 1 : 0);
        g_FreeLookBeforeScene = AfxVr_GetFreeLook();
        AfxVr_SetFreeLook(true);
        AfxVr_SetStand(true, g_SceneSpot.at, g_SceneSpot.yaw);
        AfxVr_ResetMove();
        AfxVr_AddYaw(AfxVrMath::NormalizeDegrees(g_SceneSpot.yaw - BodyForwardWorldDegrees()));
        AfxVr_ResetMove();
        g_RoomRefValid = false;
        g_SceneMovedAt = 0.0;
        QueueCommand("exec cs2vr/vr_scene_up");
        QueueCommand("gameui_activate", 5);
        DressMenu(true);
        break;
    case kAskMenuUp:
        QueueCommand("gameui_activate");
        break;
    case kAskGiveUp:
        QueueCommand("disconnect");
        advancedfx::Message("AFXVR: the room behind CS2's menu did not come up (map \"%s\"). CS2's menu stays on its screen.\n", level);
        break;
    case kAskUndress:
        SaveSceneSpot();
        DressMenu(false);
        AfxVr_SetStand(false, nullptr, 0.0f);
        AfxVr_ResetMove();
        AfxVr_SetFreeLook(g_FreeLookBeforeScene);
        g_RoomRefValid = false;
        break;
    default: break;
    }
    if (!g_MenuRoom.Busy()) MarkScene(false);
    if (g_SceneMovedAt > 0.0 && now - g_SceneMovedAt > 2.0) SaveSceneSpot();
    return g_MenuRoom.Ready();
}

// The sticks move the place to stand. The menu in front has the triggers, and the right
// stick up and down turns its pages, so only its sideways push is ours.
void SceneInput(float dt) {
    float x = 0.0f, y = 0.0f;
    if (GetVec2(g_MoveAction, x, y)) {
        const float r = ShapeStick(x), f = ShapeStick(y);
        if (r || f) { AfxVr_AddMove(r * 100.0f * dt, f * 100.0f * dt, 0.0f); g_SceneMovedAt = NowSeconds(); }
    }
    if (GetVec2(g_TurnAction, x, y)) {
        const float step = AfxVrMath::SnapTurn(g_SnapTurn, x, 0.0f < g_SnapTurnDegrees ? g_SnapTurnDegrees : 30.0f);
        if (step) {
            AfxVr_AddYaw(step);
            g_SceneSpot.yaw = AfxVrMath::NormalizeDegrees(g_SceneSpot.yaw + step);
            AfxVr_SetStand(true, g_SceneSpot.at, g_SceneSpot.yaw);
            g_SceneMovedAt = NowSeconds();
            // The menu comes along, or it would be behind one's back after two of these.
            g_MenuPlaced = false;
        }
    }
}
