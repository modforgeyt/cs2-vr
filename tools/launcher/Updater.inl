// The part of the updater that touches the machine: asking GitHub, writing, moving. What it
// makes of the answers is in UpdateLogic.h, where it is tested. Part of main.cpp, included
// inside its anonymous namespace.
//
// What it does, in this order, and stops at the first thing that is not right:
//
//   1. asks github.com, over https, for the releases of one repository
//   2. downloads the newest one's zip and checks its SHA-256 against GitHub's own
//   3. unpacks it in memory; it has to be this mod, in the version the release says, newer
//      than this one, with every file matching the list inside
//   4. writes the files to update\new, reads them back, and tries the new program there
//   5. moves the old files to update\old and the new ones to their place, with the plan
//      written down first, so that a stop halfway is undone at the next start
//
// Nothing is sent but the question itself: no name, no version, no number for this PC.
// settings\ is never touched.

using namespace Cs2VrUpdate;

const char * const kUpdateTag = "update    ";

// For the tests' own build of this program and no other: a pretend GitHub on this PC, and a
// stop or a failure at a chosen step.
#ifdef CS2VR_UPDATE_TEST
std::string TestValue(const char * name) { const char * v = getenv(name); return v ? v : ""; }
int g_TestStep = 0;
#endif

std::string UpdateRepository() {
#ifdef CS2VR_UPDATE_TEST
    if (!TestValue("CS2VR_TEST_REPO").empty()) return TestValue("CS2VR_TEST_REPO");
#endif
    return kRepository;
}

// Before each change to the disk. False: pretend that it failed.
bool TestStep() {
#ifdef CS2VR_UPDATE_TEST
    g_TestStep++;
    if (std::to_string(g_TestStep) == TestValue("CS2VR_TEST_STOP")) TerminateProcess(GetCurrentProcess(), 77);
    const std::string fail = TestValue("CS2VR_TEST_FAIL");
    if (!fail.empty() && g_TestStep >= atoi(fail.c_str()) && (g_TestStep == atoi(fail.c_str()) || !TestValue("CS2VR_TEST_FAIL_ON").empty())) return false;
#endif
    return true;
}

// --- asking -----------------------------------------------------------------------------

struct Internet {
    HINTERNET h = nullptr;
    explicit Internet(HINTERNET handle) : h(handle) {}
    ~Internet() { if (h) WinHttpCloseHandle(h); }
    Internet(const Internet &) = delete;
    Internet & operator=(const Internet &) = delete;
};

struct Answer { int status = 0; std::string body, why; bool cut = false; };

std::string InternetError(DWORD e) {
    switch (e) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: case ERROR_WINHTTP_CANNOT_CONNECT: return "there is no way to github.com right now";
    case ERROR_WINHTTP_TIMEOUT: return "it took too long";
    case ERROR_WINHTTP_CONNECTION_ERROR: return "the connection broke off";
    case ERROR_WINHTTP_SECURE_FAILURE: case ERROR_WINHTTP_SECURE_CHANNEL_ERROR: return "github.com could not prove that it is github.com (is this PC's date right?)";
    default: return "error " + std::to_string(e);
    }
}

// One question and its answer, by way of a few redirects within GitHub.
Answer Get(const std::string & from, const wchar_t * accept, size_t most, int seconds) {
    Answer out;
    std::string address = from;
    const ULONGLONG until = GetTickCount64() + (ULONGLONG)seconds * 1000;

    Internet session(WinHttpOpen(L"cs2vr-updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.h) session.h = WinHttpOpen(L"cs2vr-updater", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) { out.why = InternetError(GetLastError()); return out; }
    WinHttpSetTimeouts(session.h, 4000, 4000, 4000, 8000);

    for (int hop = 0; hop < 5; hop++) {
        const Url url = ParseUrl(address);
        if (!url.ok || !IsGitHubHost(url.host)) { out.why = "GitHub pointed to a place that is not GitHub"; return out; }
        std::wstring host = Widen(url.host);
        INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
        DWORD secure = WINHTTP_FLAG_SECURE;
        std::wstring headers = std::wstring(L"Accept: ") + accept + L"\r\n";
#ifdef CS2VR_UPDATE_TEST
        const std::string pretend = TestValue("CS2VR_TEST_GITHUB");
        if (!pretend.empty()) {
            headers += L"X-Host: " + host + L"\r\n";
            host = Widen(pretend.substr(0, pretend.find(':')));
            port = (INTERNET_PORT)atoi(pretend.substr(pretend.find(':') + 1).c_str());
            if (TestValue("CS2VR_TEST_TLS").empty()) secure = 0;
        }
#endif
        Internet connection(WinHttpConnect(session.h, host.c_str(), port, 0));
        Internet request(connection.h ? WinHttpOpenRequest(connection.h, L"GET", Widen(url.path).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure | WINHTTP_FLAG_ESCAPE_DISABLE) : nullptr);
        if (!request.h) { out.why = InternetError(GetLastError()); return out; }
        DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_REDIRECTS;
        WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
        if (!WinHttpSendRequest(request.h, headers.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr)) {
            out.why = InternetError(GetLastError());
            return out;
        }
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) {
            out.why = InternetError(GetLastError());
            return out;
        }
        out.status = (int)status;
        if (301 == status || 302 == status || 303 == status || 307 == status || 308 == status) {
            std::vector<wchar_t> to(8200);
            size = (DWORD)((to.size() - 1) * sizeof(wchar_t));
            if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, to.data(), &size, WINHTTP_NO_HEADER_INDEX)) { out.why = "GitHub's answer made no sense"; return out; }
            address = Narrow(to.data());
            continue;
        }
        std::vector<char> part(64 * 1024);
        for (;;) {
            DWORD got = 0;
            if (!WinHttpReadData(request.h, part.data(), (DWORD)part.size(), &got)) { out.why = InternetError(GetLastError()); out.cut = true; return out; }
            if (0 == got) return out;
            if (out.body.size() + got > most) { out.why = "GitHub's answer was too long"; out.cut = true; return out; }
            out.body.append(part.data(), got);
            if (GetTickCount64() > until) { out.why = "it took too long"; out.cut = true; return out; }
        }
    }
    out.why = "GitHub pointed on and on";
    return out;
}

// --- the disk -----------------------------------------------------------------------------

// A file of ours, by its name with forward slashes.
std::wstring At(const std::string & folder, const std::string & name) {
    std::string path = JoinPath(folder, name);
    for (size_t i = 0; i < path.size(); i++) if ('/' == path[i]) path[i] = '\\';
    return Widen(path);
}

bool Exists(const std::wstring & path) { return INVALID_FILE_ATTRIBUTES != GetFileAttributesW(path.c_str()); }

void MakeFoldersFor(const std::string & folder, const std::string & name) {
    CreateDirectoryW(Widen(folder).c_str(), nullptr);
    for (size_t p = name.find('/'); std::string::npos != p; p = name.find('/', p + 1)) CreateDirectoryW(At(folder, name.substr(0, p)).c_str(), nullptr);
}

// A virus scanner or a backup program may have a file open for a moment.
bool MoveOne(const std::wstring & from, const std::wstring & to, std::string & why) {
    if (!TestStep()) { why = "a pretend failure"; return false; }
    for (int tries = 0;; tries++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
        const DWORD e = GetLastError();
        if (tries >= 12 || (ERROR_SHARING_VIOLATION != e && ERROR_ACCESS_DENIED != e && ERROR_LOCK_VIOLATION != e)) { why = Narrow(from) + ": " + LastErrorText(e); return false; }
        Sleep(150);
    }
}

bool WriteWhole(const std::wstring & path, const std::string & data, std::string & why) {
    if (!TestStep()) { why = "a pretend failure"; return false; }
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (INVALID_HANDLE_VALUE == f) { why = Narrow(path) + ": " + LastErrorText(GetLastError()); return false; }
    bool ok = true;
    for (size_t p = 0; ok && p < data.size();) {
        DWORD put = 0;
        ok = 0 != WriteFile(f, data.data() + p, (DWORD)std::min<size_t>(data.size() - p, 1u << 20), &put, nullptr) && put > 0;
        p += put;
    }
    ok = ok && FlushFileBuffers(f);
    const DWORD e = ok ? 0 : GetLastError();
    CloseHandle(f);
    if (!ok) why = Narrow(path) + ": " + LastErrorText(e);
    return ok;
}

// Only ever called for folders inside update\. A link to somewhere else is taken away and
// not followed.
void RemoveTree(const std::wstring & folder) {
    const DWORD is = GetFileAttributesW(folder.c_str());
    if (INVALID_FILE_ATTRIBUTES == is) return;
    if (0 != (is & FILE_ATTRIBUTE_REPARSE_POINT)) { if (0 != (is & FILE_ATTRIBUTE_DIRECTORY)) RemoveDirectoryW(folder.c_str()); else DeleteFileW(folder.c_str()); return; }
    WIN32_FIND_DATAW found;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (INVALID_HANDLE_VALUE != h) {
        do {
            const std::wstring name = found.cFileName, path = folder + L"\\" + name;
            if (L"." == name || L".." == name) continue;
            if (0 != (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) RemoveTree(path);
            else { if (0 != (found.dwFileAttributes & FILE_ATTRIBUTE_READONLY)) SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(path.c_str()); }
        } while (FindNextFileW(h, &found));
        FindClose(h);
    }
    RemoveDirectoryW(folder.c_str());
}

// One updater at a time. Gone with the program, however that ends.
struct UpdateLock {
    HANDLE h = INVALID_HANDLE_VALUE;
    bool busy = false;
    void Take(const std::string & updateDir) {
        CreateDirectoryW(Widen(updateDir).c_str(), nullptr);
        h = CreateFileW(Widen(JoinPath(updateDir, "lock")).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        busy = INVALID_HANDLE_VALUE == h && ERROR_SHARING_VIOLATION == GetLastError();
    }
    void Free() { if (INVALID_HANDLE_VALUE != h) CloseHandle(h); h = INVALID_HANDLE_VALUE; }
    ~UpdateLock() { Free(); }
};

// --- moving, and moving back ----------------------------------------------------------------

struct Places {
    std::string root, update, fresh, old, plan;
    explicit Places(const std::string & here) : root(here), update(JoinPath(here, "update")), fresh(JoinPath(update, "new")), old(JoinPath(update, "old")), plan(JoinPath(update, "plan.txt")) {}
};

bool Swap(const Places & p, const Plan & plan, std::string & why) {
    for (size_t i = 0; i < plan.moves.size(); i++) {
        const Move & m = plan.moves[i];
        if (m.had) { MakeFoldersFor(p.old, m.name); if (!MoveOne(At(p.root, m.name), At(p.old, m.name), why)) return false; }
        if (m.gets) { MakeFoldersFor(p.root, m.name); if (!MoveOne(At(p.fresh, m.name), At(p.root, m.name), why)) return false; }
    }
    return true;
}

bool AllMoved(const Places & p, const Plan & plan) {
    for (size_t i = 0; i < plan.moves.size(); i++) {
        const Move & m = plan.moves[i];
        if (m.gets != Exists(At(p.root, m.name)) || (m.gets && Exists(At(p.fresh, m.name)))) return false;
    }
    return true;
}

// Whatever has been moved so far goes back. May itself be stopped, and done again.
bool PutBack(const Places & p, const Plan & plan, std::string & why) {
    bool ok = true;
    for (size_t i = plan.moves.size(); i-- > 0;) {
        const Move & m = plan.moves[i];
        const std::wstring here = At(p.root, m.name), old = At(p.old, m.name), fresh = At(p.fresh, m.name);
        const bool moved = m.gets && Exists(here) && !Exists(fresh) && (!m.had || Exists(old));
        if (moved) { MakeFoldersFor(p.fresh, m.name); if (!MoveOne(here, fresh, why)) { ok = false; continue; } }
        if (m.had && Exists(old) && !Exists(here)) { MakeFoldersFor(p.root, m.name); if (!MoveOne(old, here, why)) ok = false; }
    }
    return ok;
}

// At every start, before anything else is looked at. False: the files are not all in place and
// nothing should be started.
bool FinishLastUpdate(const Places & p) {
    std::string text, why;
    Plan plan;
    if (ReadTextFile(p.plan, text) && ParsePlan(text, plan)) {
        if (AllMoved(p, plan)) {
            Say(kUpdateTag, "Version " + plan.to + " is in place.");
        } else if (PutBack(p, plan, why)) {
            Say(kUpdateTag, "The last update was cut off. Version " + plan.from + " is back as it was.");
        } else {
            Say("STOP  ", "The last update was cut off and could not be undone: " + why + "."
                          " Close CS2 and start this again. If it stays, unpack the mod's zip over this folder; settings\\ can stay.");
            return false;
        }
    }
    DeleteFileW(Widen(p.plan).c_str());
    RemoveTree(Widen(p.fresh));
    RemoveTree(Widen(p.old));
    return true;
}

// Started from update\old or update\new, which nobody does unless cs2vr.exe is gone: the PC went
// off in the instant between two moves.
bool RescueFrom(const std::string & here, int & code) {
    const std::string low = Lower(here);
    const bool old = low.size() > 11 && 0 == low.compare(low.size() - 11, 11, "\\update\\old"), fresh = low.size() > 11 && 0 == low.compare(low.size() - 11, 11, "\\update\\new");
    if (!old && !fresh) return false;
    const Places p(here.substr(0, here.size() - 11));
    UpdateLock lock;
    std::string text, why;
    Plan plan;
    code = 1;
    lock.Take(p.update);
    if (lock.busy) { Say("STOP  ", "The mod is being updated in another window."); return true; }
    if (ReadTextFile(p.plan, text) && ParsePlan(text, plan) && !AllMoved(p, plan)) {
        if (PutBack(p, plan, why)) { DeleteFileW(Widen(p.plan).c_str()); Say(kUpdateTag, "Version " + plan.from + " is back as it was."); code = 0; }
        else Say("STOP  ", "The last update could not be undone: " + why);
    }
    Say("", "Start cs2vr.exe in " + p.root + " and not this one.");
    return true;
}

// --- the update -----------------------------------------------------------------------------

bool RunsAtAll(const std::wstring & exe) {
    std::vector<wchar_t> line;
    const std::wstring command = L"\"" + exe + L"\" --version";
    line.assign(command.begin(), command.end());
    line.push_back(L'\0');
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION child = {};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child)) return false;
    DWORD code = 1;
    if (WAIT_OBJECT_0 == WaitForSingleObject(child.hProcess, 20000)) GetExitCodeProcess(child.hProcess, &code);
    else { TerminateProcess(child.hProcess, 1); WaitForSingleObject(child.hProcess, 5000); }
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return 0 == code;
}

// A file that was downloaded whole and is not the mod is not downloaded again at every start.
bool WasRefused(const Places & p, const std::string & sha256, std::string & why) {
    std::string text;
    if (sha256.empty() || !ReadTextFile(JoinPath(p.update, "refused.txt"), text)) return false;
    const size_t at = text.find(sha256 + " ");
    if (std::string::npos == at) return false;
    why = text.substr(at + 65, text.find('\n', at) - at - 65);
    return true;
}

void Refuse(const Places & p, const std::string & sha256, const std::string & why) {
    std::string text;
    const std::string file = JoinPath(p.update, "refused.txt");
    if (ReadTextFile(file, text) && text.size() > 4000) text.clear();
    WriteTextFile(file, text + sha256 + " " + why + "\n");
}

// Puts a checked package in place. On a "no" everything is as it was before.
bool Install(const Places & p, const Unpacked & fresh, std::string & why) {
    uint64_t need = 32u * 1024 * 1024;
    for (size_t i = 0; i < fresh.files.size(); i++) need += fresh.files[i].second.size();
    ULARGE_INTEGER room = {};
    if (GetDiskFreeSpaceExW(Widen(p.root).c_str(), &room, nullptr, nullptr) && room.QuadPart < need) {
        why = "the disk is full: it takes " + std::to_string(need / (1024 * 1024)) + " MB";
        return false;
    }

    RemoveTree(Widen(p.fresh));
    RemoveTree(Widen(p.old));
    CreateDirectoryW(Widen(p.fresh).c_str(), nullptr);
    for (size_t i = 0; i <= fresh.files.size(); i++) {
        const std::string name = i < fresh.files.size() ? fresh.files[i].first : kListName;
        const std::string & data = i < fresh.files.size() ? fresh.files[i].second : fresh.list;
        MakeFoldersFor(p.fresh, name);
        if (!WriteWhole(At(p.fresh, name), data, why)) return false;
    }
    if (!RunsAtAll(At(p.fresh, "cs2vr.exe"))) { why = "the new cs2vr.exe does not start here; a virus scanner may have stopped it"; return false; }
    // After that, since a virus scanner has had its look at them now.
    for (size_t i = 0; i < fresh.files.size(); i++) {
        std::string back;
        if (!ReadTextFile(Narrow(At(p.fresh, fresh.files[i].first)), back) || back != fresh.files[i].second) { why = fresh.files[i].first + " is not there any more as it was written; a virus scanner may have taken it"; return false; }
    }
    if (AnyProcessNamed({ L"cs2.exe" })) { why = "CS2 is running"; return false; }

    // What the version before had and this one has not goes away as well. The program itself is
    // the last to be moved: until then the old one is there to put everything back.
    Plan plan;
    plan.from = CS2VR_VERSION;
    plan.to = fresh.package.version.Text();
    std::string text;
    Package before;
    if (ReadTextFile(JoinPath(p.root, kListName), text)) ParsePackage(text, before);
    std::vector<std::string> names;
    for (size_t i = 0; i < fresh.package.files.size(); i++) names.push_back(fresh.package.files[i].first);
    names.push_back(kListName);
    const size_t gets = names.size();
    for (size_t i = 0; i < before.files.size(); i++) if (!fresh.package.Has(before.files[i].first)) names.push_back(before.files[i].first);
    Move self;
    for (size_t i = 0; i < names.size(); i++) {
        Move m;
        m.name = names[i];
        m.gets = i < gets;
        m.had = Exists(At(p.root, m.name));
        if ("cs2vr.exe" == Lower(m.name)) self = m;
        else if (m.had || m.gets) plan.moves.push_back(m);
    }
    plan.moves.push_back(self);

    const std::wstring draft = Widen(JoinPath(p.update, "plan.tmp"));
    if (!WriteWhole(draft, PlanText(plan), why)) return false;
    DeleteFileW(Widen(p.plan).c_str());
    if (!MoveOne(draft, Widen(p.plan), why)) return false;
    if (Swap(p, plan, why)) return true;

    std::string worse;
    if (PutBack(p, plan, worse)) DeleteFileW(Widen(p.plan).c_str());
    else why += "; and putting the old files back did not work yet (" + worse + "). It is tried again at the next start";
    return false;
}

// Looks for a newer version and puts it in place. `asked`: the player wants to hear every answer.
// True if there is a new cs2vr.exe now.
bool LookForUpdate(const Places & p, bool asked) {
    const Version mine = ParseVersion(CS2VR_VERSION);
    if (!mine.known) { if (asked) Say(kUpdateTag, "This is a developer's build. It is not updated."); return false; }
    const std::string going = ". Going on with " + mine.Text() + ".";

    const Answer list = Get("https://api.github.com/repos/" + UpdateRepository() + "/releases?per_page=10", L"application/vnd.github+json", kMostList, 10);
    if (!list.why.empty()) { Say(kUpdateTag, "Could not look for a new version: " + list.why + going); return false; }
    if (403 == list.status || 429 == list.status) { Say(kUpdateTag, "GitHub wants a break before it answers again" + going); return false; }
    if (404 == list.status) { Say(kUpdateTag, "The mod's page on GitHub cannot be seen from here; it may be private" + going); return false; }
    std::vector<Release> releases;
    if (200 != list.status || !ReadReleases(list.body, releases, UpdateRepository())) { Say(kUpdateTag, "GitHub's answer made no sense (" + std::to_string(list.status) + ")" + going); return false; }

    const Choice choice = Choose(releases, mine);
    if (!choice.note.empty()) Say(kUpdateTag, choice.note);
    if (!choice.found) { if (choice.note.empty()) Say(kUpdateTag, "This is the newest version."); return false; }

    std::string why, to = choice.release.version.Text();
    for (size_t i = 0; i < choice.release.assets.size(); i++) {
        const Asset & a = choice.release.assets[i];
        to = (a.version.known ? a.version : choice.release.version).Text();
        if (a.sha256.empty()) { why = "GitHub gives no SHA-256 for " + a.name + ", so it cannot be checked"; continue; }
        if (WasRefused(p, a.sha256, why)) { why = a.name + " was looked at before: " + why; continue; }
        Say(kUpdateTag, "Version " + to + " is out. Downloading " + a.name + " (" + std::to_string((a.size + 512 * 1024) / (1024 * 1024)) + " MB) ...");
        const Answer zip = Get(a.url, L"application/octet-stream", (size_t)a.size, 600);
        if (!zip.why.empty()) { why = zip.why; continue; }
        if (200 != zip.status) { why = "GitHub answered " + std::to_string(zip.status); continue; }
        if (zip.body.size() != a.size) { why = "the download was cut off"; continue; }
        if (Sha256Of(zip.body) != a.sha256) { why = "the SHA-256 is wrong, so the download was thrown away"; continue; }
        Say(kUpdateTag, "The SHA-256 is right: " + a.sha256);
        Unpacked fresh;
        if (!OpenPackage(zip.body, choice.release.version, mine, fresh, why, a.version)) { Refuse(p, a.sha256, why); why = a.name + ": " + why; continue; }
        if (!Install(p, fresh, why)) break;
        Say(kUpdateTag, "Updated from " + mine.Text() + " to " + fresh.package.version.Text() + ". Your settings are as they were.");
        return true;
    }
    Say(kUpdateTag, "Version " + to + " was not put in: " + why + going);
    Say(kUpdateTag, "It can be downloaded by hand from " + choice.release.page);
    return false;
}

// The new program, in this window, with what this one was told to do. If it cannot be started
// the old files come back.
bool StartTheNewOne(const Places & p, UpdateLock & lock, int & code) {
    const std::wstring exe = Widen(JoinPath(p.root, "cs2vr.exe"));
    const std::wstring command = GetCommandLineW();
    std::vector<wchar_t> line(command.begin(), command.end());
    line.push_back(L'\0');
    SetEnvironmentVariableW(L"CS2VR_JUST_UPDATED", L"1");
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION child = {};
    if (!TestStep() || !CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &startup, &child)) {
        const std::string started = LastErrorText(GetLastError());
        SetEnvironmentVariableW(L"CS2VR_JUST_UPDATED", nullptr);
        std::string text, why;
        Plan plan;
        const bool back = ReadTextFile(p.plan, text) && ParsePlan(text, plan) && PutBack(p, plan, why);
        if (back) DeleteFileW(Widen(p.plan).c_str());
        Say(kUpdateTag, "The new version did not start: " + started + (back ? ". The old one is back." : ". Start this program again."));
        code = back ? -1 : 1;
        return !back;
    }
    DeleteFileW(Widen(p.plan).c_str());
    lock.Free();
    ResumeThread(child.hThread);
    WaitForSingleObject(child.hProcess, INFINITE);
    DWORD result = 1;
    GetExitCodeProcess(child.hProcess, &result);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    code = (int)result;
    return true;
}
