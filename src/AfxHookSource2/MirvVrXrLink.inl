// The way the headset comes in: MirvVrLink.h joined to this PC. Part of MirvVrXr.cpp, included
// inside its anonymous namespace.
//
// cs2vr.exe hands over the list of what there is on the PC. Each one is asked by pointing the
// OpenXR loader at its file, for this program alone: the loader reads that anew
// for every connection and lets go of the last one with it. Nothing on the PC is changed, and no
// other program is started or closed. SteamVR starts itself when an Index is asked for its picture.
//
// On a Quest over Link, SteamVR is not another way in but a client of Meta's program: while it is up it
// is the one that is shown, and a second session underneath says it is running and then waits hundreds
// of milliseconds for each frame, until CS2 stops answering (docs/experiments/17). Hence SteamVR first.
//
// Without a list, as on Linux, there is one runtime, and all of this stays out of the way.

std::vector<std::string> g_Runtimes;
std::string g_GivenRuntime, g_ActiveRuntime;
AfxVrLink::Kind g_LinkKind = AfxVrLink::kSteamVr;   // the one that was asked last
std::string g_LinkSystem;                           // and what it calls the headset
bool g_SteamVrClosed = false;
double g_SteamVrEmptySince = -1.0;
AfxVrLink::Back g_Back;
AfxVrLink::Wrong g_Wrong;

std::string FromEnvironment(const wchar_t * name) {
    std::vector<wchar_t> wide(32768);
    const DWORD n = GetEnvironmentVariableW(name, wide.data(), (DWORD)wide.size());
    if (0 == n || n >= wide.size()) return std::string();
    std::string out(3 * (size_t)n + 1, '\0');
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)n, &out[0], (int)out.size(), nullptr, nullptr);
    out.resize(size > 0 ? (size_t)size : 0);
    return out;
}

void ReadRuntimesOnce() {
    static bool done = false;
    if (done) return;
    done = true;
    g_Runtimes = AfxVrLink::Split(FromEnvironment(L"AFXVR_RUNTIMES"));
    g_GivenRuntime = FromEnvironment(L"AFXVR_RUNTIME_GIVEN");
    g_ActiveRuntime = FromEnvironment(L"AFXVR_RUNTIME_ACTIVE");
}

// The number of SteamVR's own program, 0 when it is not running, and whether Meta's is there. In
// Proton SteamVR is a Linux program and is not in this list.
struct VrPrograms { DWORD steamVr = 0; bool meta = false; };
VrPrograms LookAtPrograms() {
    VrPrograms out;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (INVALID_HANDLE_VALUE == snapshot) return out;
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (0 == _wcsicmp(entry.szExeFile, L"vrserver.exe")) out.steamVr = entry.th32ProcessID;
            else if (0 == _wcsicmp(entry.szExeFile, L"OVRServer_x64.exe")) out.meta = true;
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    if (out.steamVr) g_SteamVrClosed = false;
    return out;
}

// The names of what is plugged into USB now. Windows keeps that list itself; no device is touched.
std::string UsbNames() {
    typedef DWORD (WINAPI * Size_t)(PULONG, PCWSTR, ULONG);
    typedef DWORD (WINAPI * List_t)(PCWSTR, PWCHAR, ULONG, ULONG);
    static const HMODULE dll = LoadLibraryExW(L"cfgmgr32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const Size_t size = dll ? (Size_t)GetProcAddress(dll, "CM_Get_Device_ID_List_SizeW") : nullptr;
    static const List_t list = dll ? (List_t)GetProcAddress(dll, "CM_Get_Device_ID_ListW") : nullptr;
    const ULONG kUsbThatIsThere = 0x1 | 0x100;       // CM_GETIDLIST_FILTER_ENUMERATOR | _PRESENT
    ULONG n = 0;
    if (!size || !list || 0 != size(&n, L"USB", kUsbThatIsThere) || 0 == n || n > 4000000) return std::string();
    std::vector<wchar_t> names(n + 2, L'\0');
    if (0 != list(L"USB", names.data(), n, kUsbThatIsThere)) return std::string();
    std::string text;
    for (ULONG i = 0; i < n; i++) text += names[i] ? (names[i] < 128 ? (char)names[i] : '?') : '\n';
    return text;
}

// What a try has to say, once and not at each of hundreds: until it is something else.
void SayOfLink(bool warning, const char * format, ...) {
    static std::string last[4];
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    text[sizeof(text) - 1] = 0;
    std::string & had = last[g_LinkKind];
    if (had == text) return;
    had = text;
    if (warning) advancedfx::Warning("%s", text); else advancedfx::Message("%s", text);
}

// Points the loader at a runtime's file. By its own call for that: the variable alone means nothing
// to it in a CS2 that was started "as administrator".
void PointTheLoaderAt(const std::string & file) {
    wchar_t wide[MAX_PATH * 2];
    if (MultiByteToWideChar(CP_UTF8, 0, file.c_str(), -1, wide, _countof(wide))) SetEnvironmentVariableW(L"XR_RUNTIME_JSON", wide);
    PFN_xrInitializeLoaderKHR initialize = nullptr;
    if (XR_FAILED(xrGetInstanceProcAddr_(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction *)&initialize)) || !initialize) return;
    XrLoaderInitPropertyValueEXT value = {};
    value.name = "XR_RUNTIME_JSON";
    value.value = file.c_str();
    XrLoaderInitInfoPropertiesEXT info = { XR_TYPE_LOADER_INIT_INFO_PROPERTIES_EXT };
    info.propertyValueCount = 1;
    info.propertyValues = &value;
    initialize((const XrLoaderInitInfoBaseHeaderKHR *)&info);
}

bool ConnectTo();

// Every runtime that could have a headset, until one has.
bool ConnectToAny() {
    const VrPrograms programs = LookAtPrograms();
    const double now = NowSeconds();
    AfxVrLink::Pc pc;
    pc.steamVr = 0 != programs.steamVr;
    pc.metaService = programs.meta;
    pc.steamVrClosed = g_SteamVrClosed;
    pc.baseStationHeadset = !pc.steamVr && AfxVrLink::IsBaseStationHeadset(UsbNames());
    if (!pc.steamVr) g_SteamVrEmptySince = -1.0;
    else if (g_SteamVrEmptySince >= 0.0) pc.steamVrEmpty = now - g_SteamVrEmptySince;
    for (int i : AfxVrLink::Order(g_Runtimes, g_GivenRuntime, g_ActiveRuntime, pc)) {
        PointTheLoaderAt(g_Runtimes[i]);
        g_LinkKind = AfxVrLink::KindOf(g_Runtimes[i]);
        if (ConnectTo()) {
            if (AfxVrLink::kSteamVr == g_LinkKind) g_SteamVrEmptySince = -1.0;
            return true;
        }
        if (AfxVrLink::kSteamVr == g_LinkKind && pc.steamVr && g_SteamVrEmptySince < 0.0) g_SteamVrEmptySince = now;
    }
    return false;
}

// Once in a run, right before the first picture: if CS2 falls over at that, the launcher finds this
// at the next start and doubts the graphics settings. PictureHasReachedTheHeadset takes it away.
void MarkTheFirstPicture() {
    static bool done = false;
    if (done) return;
    done = true;
    wchar_t path[MAX_PATH * 2];
    FILE * f = nullptr;
    if (SettingsPath(L"starting", path, _countof(path)) && 0 == _wfopen_s(&f, path, L"wb") && f) fclose(f);
}

// Where the headset stands, one line each time that changes. cs2vr.exe reads these for its window:
// see HeadsetWords in LauncherLogic.h.
bool g_LinkLooked = false;      // asked at least once, and nothing was there

// Meta's program does not get its link up, or keeps this game waiting behind its logo.
bool OnlyTheLogo(bool picture) {
    static AfxVrLink::LogoOnly logo;
    static double next = 0.0;
    static bool only = false;
    const double now = NowSeconds();
    if (g_Runtimes.empty()) return false;
    // Taken off for a while is not held up.
    static bool shown = false;
    shown = XR_NULL_HANDLE != g_Session && (shown || picture);
    if (picture) next = 0.0;
    else if (now < next) return only;
    else next = now + 3.0;
    bool quest = false;
    if (!picture) {
        if (XR_NULL_HANDLE != g_Session) quest = !shown && AfxVrLink::kMeta == g_LinkKind;
        else if (!g_Back.Waiting()) {
            const VrPrograms programs = LookAtPrograms();
            quest = programs.meta && !programs.steamVr && AfxVrLink::IsQuest(UsbNames());
        }
    }
    return only = logo.Step(quest, picture, now);
}

void TellOfTheHeadset() {
    enum { kQuiet, kLooking, kFound, kOn, kGone, kClosed, kLogo };
    static int told = kQuiet;
    int now = kQuiet;
    if (g_GoneAt) return;
    if (XR_NULL_HANDLE != g_Session) {
        now = g_SessionRunning && (XR_SESSION_STATE_FOCUSED == g_State || XR_SESSION_STATE_VISIBLE == g_State) ? kOn : kFound;
        // It hangs between two for a moment at every start of a session.
        if (kFound == now && kOn == told && g_SessionRunning) return;
    } else if (g_Back.Waiting()) now = g_Back.Meant() ? kClosed : kGone;
    else if (g_LinkLooked && 1 == g_AutoStart && !g_AutoStartDone) now = kGone == told ? kGone : kLooking;
    const bool only = OnlyTheLogo(kOn == now || kQuiet == now || kClosed == now);
    if (only && (kLooking == now || kFound == now || kGone == now)) now = kLogo;
    if (kQuiet == now || now == told) return;
    told = now;
    const char * by = AfxVrLink::Words(g_LinkKind, g_LinkSystem);
    switch (now) {
    case kLooking: advancedfx::Message("AFXVR: headset: none yet. Connect it, and the picture comes by itself.\n"); break;
    case kFound:   advancedfx::Message("AFXVR: headset: found %s.\n", by); break;
    case kOn:      advancedfx::Message("AFXVR: headset: on, %s.\n", by); break;
    case kGone:    advancedfx::Message("AFXVR: headset: gone. The picture comes back by itself.\n"); break;
    case kLogo:    advancedfx::Message("AFXVR: headset: held up by Quest Link.\n"); break;
    case kClosed:  advancedfx::Message("AFXVR: headset: closed.\n"); break;
    }
}

void LookForTheHeadsetAgain() {
    g_Back.Stop();
    g_AutoStart = 1;
    g_AutoStartDone = false;
    g_AutoStartAttempts = 0;
    g_AutoStartLastAttempt = 0;
}

// The picture went away. When it is asked for again is Back's to say.
void EngineThread_ComeBack() {
    static double next = 0.0;
    if (!g_Back.Waiting() || g_GoneAt) return;
    if (XR_NULL_HANDLE != g_Session) { g_Back.Stop(); return; }
    const double now = NowSeconds();
    if (now < next) return;
    const VrPrograms programs = LookAtPrograms();
    int headset = -1;
    if (g_Back.WantsToKnow()) {
        // The same one again, only for whether there is a headset, and at once let go of.
        headset = (AfxVrLink::kMeta != g_LinkKind || programs.meta) && ConnectTo() ? 1 : 0;
        if (headset) MirvVrXr_Stop();
    }
    next = now + AfxVrLink::NextIn(headset < 0 ? 0 : AfxVrLink::kQuickTries, NowSeconds() - now);
    if (!g_Back.Step(programs.steamVr, headset, now)) return;
    if (AfxVrLink::kSteamVr == g_LinkKind) g_SteamVrClosed = 0 == programs.steamVr;
    LookForTheHeadsetAgain();
}

// SteamVR came up while this game's picture is with another program and nobody sees it there.
void EngineThread_WrongLink() {
    static double next = 0.0;
    static DWORD steamVr = 0, tried = 0;
    if (g_Runtimes.size() < 2 || g_GoneAt) return;
    const bool session = XR_NULL_HANDLE != g_Session, inFront = XR_SESSION_STATE_FOCUSED == g_State;
    const double now = NowSeconds();
    if (session && !inFront && AfxVrLink::kSteamVr != g_LinkKind && now >= next) {
        next = now + 2.0;
        steamVr = LookAtPrograms().steamVr;
    }
    // Once for each SteamVR: one that has no headset would take the picture away again and again.
    if (!g_Wrong.Step(0 != steamVr && steamVr != tried, session, g_LinkKind, inFront, now)) return;
    tried = steamVr;
    HeadsetIsGone("SteamVR is running now, so the picture goes there", AfxVrLink::kLost);
    LookForTheHeadsetAgain();
}

// The headset shows this game, and nothing arrives in it.
void EngineThread_NoPicture() {
    static AfxVrLink::NoPicture none;
    static unsigned seen = 0;
    const unsigned pictures = g_PicturesThatArrived.load();
    const bool arrived = pictures != seen, inFront = g_SessionRunning && (XR_SESSION_STATE_FOCUSED == g_State || XR_SESSION_STATE_VISIBLE == g_State);
    seen = pictures;
    if (!none.Step(inFront && !g_GoneAt && !g_Runtimes.empty(), arrived, NowSeconds())) return;
    HeadsetIsGone("no picture gets through to it", AfxVrLink::kLost);
    LookForTheHeadsetAgain();
}
