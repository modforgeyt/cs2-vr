// The window that cs2vr.exe opens when it is double-clicked: window\starter.html in Edge or
// Chrome as a window of its own, or else in the usual browser. Part of main.cpp, included inside
// its namespace.
//
// What is pressed there is done by this same program, started once more with the words that a
// person would have typed. So the window can do nothing that the command line cannot.
//
// It listens on 127.0.0.1 only, on a port that Windows picks, and answers to nobody but the one
// page that it opened: see WindowLogic.h.

struct StarterWindow {
    std::string here;                       // the folder of the mod
    std::string key, ticket;
    int port = 0;
    SOCKET listening = INVALID_SOCKET;
    ULONGLONG contact = 0;                  // when the page was last heard
    bool met = false, leaving = false;

    std::string state = "idle", problem, title, last;
    std::string note, speed;                // about the CS2 that is installed, and how fast the last game was
    std::vector<std::string> log;
    HANDLE child = nullptr;
    std::thread reader;
    std::mutex mutex;                       // for the seven above, which the reader changes
};

// Thirty-two letters and digits that nobody can guess.
std::string RandomKey() {
    unsigned char raw[16] = {};
    if (0 != BCryptGenRandom(nullptr, raw, sizeof(raw), BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return std::string();
    std::string text;
    for (unsigned char c : raw) { text += "0123456789abcdef"[c >> 4]; text += "0123456789abcdef"[c & 15]; }
    return text;
}

AfxVrSettings::Settings SettingsNow(const std::string & here) {
    std::string text;
    ReadTextFile(JoinPath(JoinPath(here, "settings"), "cs2vr.ini"), text);
    return AfxVrSettings::Parse(text);
}

// Which Windows this is, by the number that Microsoft counts it with.
std::string WindowsName() {
    const auto text = [](const wchar_t * name) { std::string s; RegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", name, s); return s; };
    const std::string build = text(L"CurrentBuildNumber");
    return build.empty() ? "Windows." : (atoi(build.c_str()) >= 22000 ? "Windows 11, build " : "Windows 10, build ") + build + ".";
}

std::string StateFor(StarterWindow & w) {
    const AfxVrSettings::Settings s = SettingsNow(w.here);
    std::string out = "{\"system\":\"windows\",\"version\":" + JsonText(CS2VR_VERSION) + ",\"server\":" + JsonText(s.server);
    std::lock_guard<std::mutex> lock(w.mutex);
    out += ",\"note\":" + JsonText(w.note) + ",\"speed\":" + JsonText(w.speed);
    out += ",\"state\":" + JsonText(w.state) + ",\"problem\":" + JsonText(w.problem) + ",\"title\":" + JsonText(w.title) + ",\"last\":" + JsonText(w.last) + ",\"log\":[";
    for (size_t i = 0; i < w.log.size(); i++) out += (i ? "," : "") + JsonText(w.log[i]);
    out += "],\"settings\":{";
    // Out of the file as it is written, so that no name is spelled twice.
    const std::string text = "\n" + AfxVrSettings::Serialize(s);
    bool first = true;
    for (const std::string & name : PageSettings()) {
        const size_t at = text.find("\n" + name + "=");
        if (std::string::npos == at) continue;
        out += (first ? "\"" : ",\"") + name + "\":" + std::to_string(atoi(text.c_str() + at + name.size() + 2));
        first = false;
    }
    return out + "}}";
}

// What the installed CS2 is, and what the last game left in its console.log.
struct Cs2Now { bool found = false; std::string build, log; };
Cs2Now LookAtCs2() {
    Cs2Now now;
    Cs2Paths cs2;
    std::string how, inf;
    if (!FindCs2("", cs2, how)) return now;
    now.found = true;
    ReadTextFile(cs2.steamInf, inf);
    now.build = InfValue(inf, "ClientVersion");
    ReadTextFile(cs2.consoleLog, now.log);
    return now;
}
void TellOfCs2(StarterWindow & w) {
    const Cs2Now now = LookAtCs2();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.note = NewerCs2(now.build, CS2VR_CS2_BUILD);
    w.speed = LastSpeed(now.log);
}

// Everything the started one says, line by line, until it has ended.
void ReadTheChild(StarterWindow * w, HANDLE pipe) {
    std::string rest;
    char buffer[4096];
    DWORD n = 0;
    std::vector<std::string> stops;
    while (ReadFile(pipe, buffer, sizeof(buffer), &n, nullptr) && n > 0) {
        rest.append(buffer, n);
        size_t end;
        while (std::string::npos != (end = rest.find('\n'))) {
            std::string line = PlainLine(rest.substr(0, end));
            rest.erase(0, end + 1);
            while (!line.empty() && ' ' == line.back()) line.pop_back();
            if (line.empty()) continue;
            std::lock_guard<std::mutex> lock(w->mutex);
            w->log.push_back(line);
            if (w->log.size() > 300) w->log.erase(w->log.begin());
            if (0 == line.compare(0, 4, "STOP")) stops.push_back(line.substr(line.find_first_not_of(' ', 4)));
            Headset headset;
            if (HeadsetWords(line, headset)) { w->title = headset.title; w->last = headset.text; }
            else if (std::string::npos != line.find("The headset has a picture")) { w->state = "running"; if ("You're in VR" != w->title) { w->title = "You're in VR"; w->last = "The headset has a picture."; } }
            else if (std::string::npos != line.find("CS2 is starting with the hook")) { w->state = "running"; w->title = "CS2 is loading"; w->last = "The picture in the headset comes in a moment."; }
            else if (std::string::npos != line.find("Still nothing from the hook")) { w->title = "Nothing in the headset yet"; w->last = "The messages below say why."; }
        }
        if (rest.size() > 65536) rest.clear();
    }
    CloseHandle(pipe);
    WaitForSingleObject(w->child, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(w->child, &code);
    TellOfCs2(*w);
    std::lock_guard<std::mutex> lock(w->mutex);
    w->problem.clear();
    for (const std::string & s : stops) w->problem += (w->problem.empty() ? "" : "\n") + s;
    if (w->problem.empty() && 0 != code) w->problem = "It did not start. The messages at the bottom say more.";
    w->state = "idle";
    w->title.clear();
    w->last.clear();
}

// This program once more, without a window, with the words for what was pressed.
bool StartTheChild(StarterWindow & w, const Press & press) {
    if (w.reader.joinable()) w.reader.join();
    if (w.child) { CloseHandle(w.child); w.child = nullptr; }
    SECURITY_ATTRIBUTES shared = { sizeof(shared), nullptr, TRUE };
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &shared, 0)) return false;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    HANDLE nothing = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &shared, OPEN_EXISTING, 0, nullptr);

    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    std::string line = QuoteArg(Narrow(self));
    for (const std::string & word : press.words) line += " " + QuoteArg(word);
    line += " --no-update";                       // that has just been looked for
    std::wstring wide = Widen(line);
    std::vector<wchar_t> command(wide.begin(), wide.end());
    command.push_back(0);
    // Not on the command line, where every program on this PC could read it.
    std::map<std::wstring, std::wstring, CaseInsensitiveLess> env;
    env[L"CS2VR_PASSWORD"] = Widen(press.password);
    env[L"CS2VR_FROM_WINDOW"] = L"1";
    std::vector<wchar_t> environment = BuildEnvironment(env, L"");

    // Only these handles go along: CS2 must not hold on to the socket of this window.
    HANDLE along[2] = { write, nothing };
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> room(size);
    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = write;
    startup.StartupInfo.hStdInput = nothing;
    startup.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)room.data();
    PROCESS_INFORMATION child = {};
    const bool listed = INVALID_HANDLE_VALUE != nothing && InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size);
    bool ok = listed && UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, along, sizeof(along), nullptr, nullptr)
        && CreateProcessW(self, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                          environment.data(), Widen(w.here).c_str(), &startup.StartupInfo, &child);
    if (listed) DeleteProcThreadAttributeList(startup.lpAttributeList);
    CloseHandle(write);
    if (INVALID_HANDLE_VALUE != nothing) CloseHandle(nothing);
    if (!ok) { CloseHandle(read); return false; }
    CloseHandle(child.hThread);
    w.child = child.hProcess;
    w.reader = std::thread(ReadTheChild, &w, read);
    return true;
}

std::string AnswerTo(StarterWindow & w, const WebRequest & r) {
    if ("GET" == r.method) {
        std::string page;
        if (!FromOurPage(r, w.port) || "/" != r.path || !ReadTextFile(JoinPath(JoinPath(w.here, "window"), "starter.html"), page)) return WebAnswer(404, "text/plain", "", "");
        std::string fonts;
        const size_t place = page.find("/*FONTS*/");       // without the file it is this PC's own letters
        if (std::string::npos != place && ReadTextFile(JoinPath(JoinPath(w.here, "window"), "fonts.css"), fonts)) page.replace(place, 9, fonts);
        const std::string nonce = RandomKey();
        for (size_t at = 0; std::string::npos != (at = page.find("NONCE", at)); at += nonce.size()) page.replace(at, 5, nonce);
        return WebAnswer(200, "text/html", page, nonce);
    }
    std::map<std::string, std::string> asked;
    const auto kind = r.headers.find("content-type");
    if ("POST" != r.method || !FromOurPage(r, w.port) || r.headers.end() == kind || "application/json" != kind->second || !ReadFlatJson(r.body, asked)) return WebAnswer(403, "text/plain", "", "");
    if ("/api/open" == r.path) {
        if (!SameText(asked["ticket"], w.ticket)) return WebAnswer(403, "text/plain", "", "");
        w.ticket.clear();                         // it works once
        w.met = true;
        w.leaving = false;
        w.contact = GetTickCount64();
        return WebAnswer(200, "application/json", "{\"key\":" + JsonText(w.key) + "}", "");
    }
    const auto key = r.headers.find("x-key");
    if (r.headers.end() == key || !SameText(key->second, w.key)) return WebAnswer(403, "text/plain", "", "");
    w.contact = GetTickCount64();
    w.leaving = "/api/bye" == r.path;
    std::string state;
    { std::lock_guard<std::mutex> lock(w.mutex); state = w.state; }
    if ("/api/save" == r.path && "idle" == state) {
        const std::string dir = JoinPath(w.here, "settings");
        CreateDirectoryW(Widen(dir).c_str(), nullptr);
        if (!WriteTextFile(JoinPath(dir, "cs2vr.ini"), AfxVrSettings::Serialize(WithChoices(SettingsNow(w.here), asked)))) {
            std::lock_guard<std::mutex> lock(w.mutex);
            w.problem = "The settings could not be saved. Unpack the zip somewhere you can write, like a folder on your desktop.";
        }
    } else if ("/api/start" == r.path && "idle" == state) {
        const Press press = WordsFor(asked);
        { std::lock_guard<std::mutex> lock(w.mutex); w.problem = press.why; if (press.why.empty()) { w.state = "starting"; w.log.clear(); w.title.clear(); w.last.clear(); } }
        if (press.why.empty() && !StartTheChild(w, press)) {
            std::lock_guard<std::mutex> lock(w.mutex);
            w.state = "idle";
            w.problem = "The mod could not start its second half: " + LastErrorText(GetLastError());
        }
    } else if ("/api/again" == r.path && "running" == state) {
        std::string why;
        const bool sent = SendToSession("mirv_vr_xr start", why);
        std::lock_guard<std::mutex> lock(w.mutex);
        w.last = sent ? "Asked the headset for its picture again." : "That did not reach the game: " + why;
    } else if ("/api/report" == r.path) {
        std::vector<std::string> said;
        { std::lock_guard<std::mutex> lock(w.mutex); said = w.log; }
        const Cs2Now now = LookAtCs2();
        return WebAnswer(200, "application/json", "{\"text\":" + JsonText(ReportText(CS2VR_VERSION, CS2VR_CS2_BUILD, now.build, WindowsName(), AfxVrSettings::Serialize(SettingsNow(w.here)), said, now.log)) + "}", "");
    } else if ("/api/badges" == r.path) {
        Cs2Paths cs2;
        std::string how, out = "{";
        if (FindCs2("", cs2, how)) for (const auto & badge : MapBadges(cs2.csgo, [](const std::string & path) { return std::ifstream(Widen(path).c_str(), std::ios::binary); })) out += (out.size() > 1 ? "," : "") + JsonText(badge.first) + ":" + JsonText(badge.second);
        return WebAnswer(200, "application/json", out + "}", "");
    } else if ("/api/state" != r.path && "/api/bye" != r.path && "/api/look" != r.path && "/api/save" != r.path && "/api/start" != r.path && "/api/again" != r.path) {
        return WebAnswer(404, "text/plain", "", "");
    }
    return WebAnswer(200, "application/json", StateFor(w), "");
}

// One visitor after the other: there is only the one page.
void ServeOne(StarterWindow & w, SOCKET s) {
    DWORD wait = 2000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&wait, sizeof(wait));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&wait, sizeof(wait));
    std::string data;
    WebRequest r;
    int have = 0;
    const ULONGLONG until = GetTickCount64() + 3000;
    while (0 == have && GetTickCount64() < until) {
        char buffer[4096];
        const int n = recv(s, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        data.append(buffer, (size_t)n);
        have = ReadRequest(data, r);
    }
    if (1 == have) {
        const std::string answer = AnswerTo(w, r);
        for (size_t at = 0; at < answer.size(); ) {
            const int n = send(s, answer.data() + at, (int)(answer.size() - at), 0);
            if (n <= 0) break;
            at += (size_t)n;
        }
        shutdown(s, SD_SEND);
        char rest[256];
        while (recv(s, rest, sizeof(rest), 0) > 0) {}      // so that nothing of the answer is thrown away
    }
    closesocket(s);
}

// Edge or Chrome can show a page as a window of its own, without tabs or an address.
std::string BrowserForAWindow() {
    const wchar_t * const names[] = { L"msedge.exe", L"chrome.exe" };
    for (const wchar_t * name : names) for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER }) {
        std::string path;
        const std::wstring key = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + name;
        if (RegString(root, key.c_str(), nullptr, path)) {
            while (!path.empty() && '"' == path.front()) path.erase(0, 1);
            while (!path.empty() && '"' == path.back()) path.pop_back();
            if (IsAbsolutePath(path) && FileExists(path)) return path;
        }
    }
    return std::string();
}

bool OpenThePage(const std::string & address, bool own) {
    const std::string browser = own ? BrowserForAWindow() : std::string();
    if (own && browser.empty()) return false;
    if (!own) return (INT_PTR)ShellExecuteW(nullptr, L"open", Widen(address).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
    std::wstring line = Widen(QuoteArg(browser) + " --app=" + address + " --window-size=1120,900");
    std::vector<wchar_t> command(line.begin(), line.end());
    command.push_back(0);
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION child = {};
    if (!CreateProcessW(Widen(browser).c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child)) return false;
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return true;
}

bool OpenTheDoor(StarterWindow & w) {
    WSADATA wsa;
    if (0 != WSAStartup(MAKEWORD(2, 2), &wsa)) return false;
    w.listening = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (INVALID_SOCKET == w.listening) return false;
    BOOL alone = TRUE;
    setsockopt(w.listening, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&alone, sizeof(alone));
    sockaddr_in at = {};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int size = sizeof(at);
    if (0 != bind(w.listening, (sockaddr *)&at, sizeof(at)) || 0 != listen(w.listening, 16) || 0 != getsockname(w.listening, (sockaddr *)&at, &size)) return false;
    w.port = ntohs(at.sin_port);
    return true;
}

// Only whether the real browser gets as far as asking for its key.
bool BrowserIsTested() {
#ifdef CS2VR_UPDATE_TEST
    return 0 != GetEnvironmentVariableW(L"CS2VR_TEST_BROWSER", nullptr, 0);
#else
    return false;
#endif
}

// In the tests' own builds they are the browser. A release has none of this.
bool WindowIsTested() {
#ifdef CS2VR_UPDATE_TEST
    return 0 != GetEnvironmentVariableW(L"CS2VR_TEST_WINDOW", nullptr, 0) || BrowserIsTested();
#else
    return false;
#endif
}

// True when the window has done its work and nothing more is wanted here; false when there is
// none to be had, and the questions in the console take over.
bool RunWindow(const std::string & here, bool say) {
    if (!FileExists(JoinPath(JoinPath(here, "window"), "starter.html"))) return false;
    StarterWindow w;
    w.here = here;
    w.key = RandomKey();
    w.ticket = RandomKey();
    if (w.key.empty() || w.ticket.empty() || !OpenTheDoor(w)) { if (INVALID_SOCKET != w.listening) closesocket(w.listening); return false; }
    TellOfCs2(w);
    const std::string address = "http://127.0.0.1:" + std::to_string(w.port) + "/#" + w.ticket;
    if (say) Say("", "Opening the window. This one closes when it is there.");
    int way = 2;
    if (WindowIsTested() && !BrowserIsTested()) Say("window ", address);
    else way = OpenThePage(address, true) ? 1 : OpenThePage(address, false) ? 2 : 0;
    const ULONGLONG opened = GetTickCount64();
    ULONGLONG since = opened;
    bool hidden = false;
    for (;;) {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(w.listening, &ready);
        timeval wait = { 0, 250000 };
        if (select(0, &ready, nullptr, nullptr, &wait) > 0) {
            const SOCKET s = accept(w.listening, nullptr, nullptr);
            if (INVALID_SOCKET != s) ServeOne(w, s);
        }
        const ULONGLONG now = GetTickCount64();
        if (!w.met) {
            if (1 == way && now - since > 12000) { way = OpenThePage(address, false) ? 2 : 0; since = now; }
            if (0 == way || (2 == way && now - since > 25000)) break;
            continue;
        }
        if (BrowserIsTested()) { Say("", "the page is there"); break; }
        if (!hidden && say) {
            hidden = true;
            if (OwnsConsoleWindow()) FreeConsole();
        }
        bool idle;
        { std::lock_guard<std::mutex> lock(w.mutex); idle = "idle" == w.state; }
        // The page has gone. A game that runs is not disturbed; this waits for its end, and puts
        // the player's own settings back if that is needed.
        if (idle && ((w.leaving && now - w.contact > 6000) || now - w.contact > 150000)) break;
    }
    closesocket(w.listening);
    if (w.reader.joinable()) w.reader.join();
    if (w.child) CloseHandle(w.child);
    return w.met;
}
