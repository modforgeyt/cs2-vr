// cs2vr.exe - starts Counter-Strike 2 with the VR hook in it.
//
//   cs2vr                      opens a window to pick from; --text asks here instead
//   cs2vr play <map>           a match against bots, --mode casual|competitive|...
//   cs2vr join <address>       any server with VAC off
//   cs2vr menu                 stop at CS2's own menu, shown in the headset
//   cs2vr watch <demo>         start CS2 straight into a demo
//   cs2vr check                say what was found and what is wrong, and start nothing
//   cs2vr update               look for a new version now; "off" and "on" for every start
//
// Every decision it makes is in LauncherLogic.h, where it is tested; this file is the part
// that touches the machine: the registry, the process list, the file system, one question
// to a server, and putting one DLL into one process that this program itself has just
// created.
//
// The boundary, in code rather than in a README: there is no way to start the game from
// here without -insecure, which is what keeps it off every VAC-protected server.

#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <winhttp.h>
#include <winternl.h>
#include <bcrypt.h>

#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <mutex>
#include <thread>

#include "LauncherLogic.h"
#include "UpdateLogic.h"
#include "WindowLogic.h"
#include "MapBadges.h"
#include "../../src/AfxHookSource2/MirvVrSettings.h"

#ifndef CS2VR_VERSION
#define CS2VR_VERSION "0.0.0-dev"
#endif
#ifndef CS2VR_CS2_BUILD
#define CS2VR_CS2_BUILD "2000955"
#endif

static_assert(sizeof(void *) == 8, "cs2vr must be built for x64: it writes pointers into a 64-bit game.");

using namespace Cs2VrLauncher;

namespace {

// --- strings ---------------------------------------------------------------------------

std::wstring Widen(const std::string & s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::string Narrow(const std::wstring & w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

void Say(const char * prefix, const std::string & text) {
    printf("%s%s\n", prefix, text.c_str());
    fflush(stdout);
}

std::string LastErrorText(DWORD code) {
    wchar_t * buffer = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, code, 0, (LPWSTR)&buffer, 0, nullptr);
    std::string text = buffer ? Narrow(buffer) : std::string();
    if (buffer) LocalFree(buffer);
    while (!text.empty() && ('\n' == text.back() || '\r' == text.back() || ' ' == text.back())) text.pop_back();
    return "error " + std::to_string(code) + (text.empty() ? "" : " (" + text + ")");
}

// --- the file system -------------------------------------------------------------------

bool FileExists(const std::string & path) {
    DWORD a = GetFileAttributesW(Widen(path).c_str());
    return INVALID_FILE_ATTRIBUTES != a && 0 == (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirectoryExists(const std::string & path) {
    DWORD a = GetFileAttributesW(Widen(path).c_str());
    return INVALID_FILE_ATTRIBUTES != a && 0 != (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool ReadTextFile(const std::string & path, std::string & out) {
    std::ifstream f(Widen(path).c_str(), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool WriteTextFile(const std::string & path, const std::string & text) {
    std::ofstream f(Widen(path).c_str(), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(text.data(), (std::streamsize)text.size());
    f.close();
    return !f.fail();
}

std::string ExeDirectory() {
    wchar_t buffer[32768];
    DWORD n = GetModuleFileNameW(nullptr, buffer, 32768);
    std::wstring path(buffer, n);
    size_t slash = path.find_last_of(L"\\/");
    return Narrow(std::wstring::npos == slash ? L"." : path.substr(0, slash));
}

std::string FileNameOf(const std::string & path) {
    size_t slash = path.find_last_of("\\/");
    return std::string::npos == slash ? path : path.substr(slash + 1);
}

bool IsAbsolutePath(const std::string & path) {
    return (path.size() >= 3 && ':' == path[1] && ('\\' == path[2] || '/' == path[2]))
        || (path.size() >= 2 && '\\' == path[0] && '\\' == path[1]);
}

// --- Linux -------------------------------------------------------------------------------

// There this program runs in Proton, Valve's Wine, started by cs2vr-linux.sh. Wine says so in a
// function that Windows does not have.
bool OnLinux() {
    static const bool wine = [] {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        return ntdll && nullptr != GetProcAddress(ntdll, "wine_get_version");
    }();
    return wine;
}

// Read once, and not handed on to the game: most of it is what cs2vr-linux.sh knows and Proton does
// not show.
std::string TakeFromEnvironment(const wchar_t * name) {
    wchar_t text[4096];
    const DWORD n = GetEnvironmentVariableW(name, text, 4096);
    SetEnvironmentVariableW(name, nullptr);
    return n && n < 4096 ? Narrow(std::wstring(text, n)) : std::string();
}

// --- the registry ----------------------------------------------------------------------

bool RegString(HKEY root, const wchar_t * key, const wchar_t * value, std::string & out) {
    wchar_t buffer[4096];
    DWORD bytes = sizeof(buffer);
    LSTATUS r = RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buffer, &bytes);
    if (ERROR_SUCCESS != r) return false;
    out = Narrow(buffer);
    return true;
}

std::vector<std::string> RegValueNames(HKEY root, const wchar_t * key) {
    std::vector<std::string> names;
    HKEY h = nullptr;
    if (ERROR_SUCCESS != RegOpenKeyExW(root, key, 0, KEY_READ, &h)) return names;
    for (DWORD i = 0;; i++) {
        wchar_t name[4096];
        DWORD length = 4096;
        DWORD type = 0, off = 0, bytes = sizeof(off);
        const LSTATUS r = RegEnumValueW(h, i, name, &length, nullptr, &type, (BYTE *)&off, &bytes);
        if (ERROR_SUCCESS != r && ERROR_MORE_DATA != r) break;
        if (ERROR_SUCCESS == r && REG_DWORD == type && 0 != off) continue;      // OpenXR: anything but 0 is switched off
        names.push_back(Narrow(std::wstring(name, length)));
    }
    RegCloseKey(h);
    return names;
}

// --- processes -------------------------------------------------------------------------

bool AnyProcessNamed(const std::vector<std::wstring> & names) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (INVALID_HANDLE_VALUE == snap) return false;
    PROCESSENTRY32W entry = { sizeof(entry) };
    bool found = false;
    if (Process32FirstW(snap, &entry)) {
        do {
            for (size_t i = 0; i < names.size() && !found; i++) {
                if (0 == _wcsicmp(entry.szExeFile, names[i].c_str())) found = true;
            }
        } while (!found && Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return found;
}

// Whether a CS2 runs that is played, and not one that is only a server: `cs2.exe -dedicated`, as
// the private server kit starts it. The two get along on one PC.
bool IsDedicated(DWORD id) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process) return false;
    typedef NTSTATUS (NTAPI * Query_t)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static const Query_t query = (Query_t)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
    bool dedicated = false;
    ULONG size = 0;
    if (query) query(process, 60 /* ProcessCommandLineInformation */, nullptr, 0, &size);
    if (size >= sizeof(UNICODE_STRING) && size < 100000) {
        std::vector<ULONGLONG> room(size / 8 + 2);
        if (query(process, 60, room.data(), size, &size) >= 0) {
            const UNICODE_STRING * text = (const UNICODE_STRING *)room.data();
            if (text->Buffer) dedicated = HasWord(Narrow(std::wstring(text->Buffer, text->Length / sizeof(wchar_t))), "-dedicated");
        }
    }
    CloseHandle(process);
    return dedicated;
}

bool GameRuns() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (INVALID_HANDLE_VALUE == snap) return false;
    PROCESSENTRY32W entry = { sizeof(entry) };
    bool found = false;
    if (Process32FirstW(snap, &entry)) {
        do { found = 0 == _wcsicmp(entry.szExeFile, L"cs2.exe") && !IsDedicated(entry.th32ProcessID); } while (!found && Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return found;
}

// --- finding the game ------------------------------------------------------------------

std::string g_LinuxSteam;             // the real Steam folder; the one in Proton is a stand-in

std::string SteamFolder() {
    if (!g_LinuxSteam.empty()) return g_LinuxSteam;
    std::string steam;
    if (!RegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", steam)
        && !RegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", steam)) {
        return std::string();
    }
    for (size_t i = 0; i < steam.size(); i++) if ('/' == steam[i]) steam[i] = '\\';
    return steam;
}

// Every Steam library on every drive, the main one first.
std::vector<std::string> SteamLibraries() {
    std::string steam = SteamFolder();
    if (steam.empty()) return std::vector<std::string>();
    std::vector<std::string> libraries(1, steam);
    std::string vdf;
    if (ReadTextFile(JoinPath(JoinPath(steam, "steamapps"), "libraryfolders.vdf"), vdf)
        || ReadTextFile(JoinPath(JoinPath(steam, "config"), "libraryfolders.vdf"), vdf)) {
        std::vector<std::string> listed = VdfValues(vdf, "path");
        for (size_t i = 0; i < listed.size(); i++) libraries.push_back(FromLinuxPath(listed[i]));
    }
    return libraries;
}

bool FindCs2(const std::string & overrideRoot, Cs2Paths & out, std::string & how) {
    if (!overrideRoot.empty()) {
        // --cs2 names the game's own folder (the one that contains "game").
        Cs2Paths p = Cs2PathsIn("", "");
        p.root = overrideRoot;
        p.workingDir = JoinPath(JoinPath(JoinPath(p.root, "game"), "bin"), "win64");
        p.exe = JoinPath(p.workingDir, "cs2.exe");
        p.csgo = JoinPath(JoinPath(p.root, "game"), "csgo");
        p.steamInf = JoinPath(p.csgo, "steam.inf");
        p.cfgDir = JoinPath(JoinPath(p.csgo, "cfg"), "cs2vr");
        p.consoleLog = JoinPath(p.csgo, "console.log");
        if (FileExists(p.exe)) { out = p; how = "--cs2"; return true; }
        return false;
    }

    std::vector<std::string> libraries = SteamLibraries();
    for (size_t i = 0; i < libraries.size(); i++) {
        std::string manifest;
        if (!ReadTextFile(JoinPath(JoinPath(libraries[i], "steamapps"), "appmanifest_730.acf"), manifest)) continue;
        std::vector<std::string> dir = VdfValues(manifest, "installdir");
        if (dir.empty()) continue;
        Cs2Paths p = Cs2PathsIn(libraries[i], dir[0]);
        if (FileExists(p.exe)) { out = p; how = "Steam library " + libraries[i]; return true; }
    }
    return false;
}

// --- configs ---------------------------------------------------------------------------

// Our configs go into cfg\cs2vr\ and nowhere else, on every launch, so the game always
// runs the ones that came with this release and nothing of ours lies loose in Valve's tree.
int DeployConfigs(const std::string & from, const std::string & to) {
    CreateDirectoryW(Widen(to).c_str(), nullptr);
    if (!DirectoryExists(to)) return -1;

    int copied = 0;
    WIN32_FIND_DATAW found;
    HANDLE h = FindFirstFileW(Widen(JoinPath(from, "*.cfg")).c_str(), &found);
    if (INVALID_HANDLE_VALUE == h) return 0;
    do {
        std::string name = Narrow(found.cFileName);
        if (CopyFileW(Widen(JoinPath(from, name)).c_str(), Widen(JoinPath(to, name)).c_str(), FALSE)) copied++;
    } while (FindNextFileW(h, &found));
    FindClose(h);
    return copied;
}

// --- the player's own settings ------------------------------------------------------------

// VR runs on a settings folder of its own, settings\\ beside this program, and with Steam
// Cloud off. The player's normal CS2 settings are read once, to start from, and never
// written: a window two thousand pixels tall must not be waiting for them the next time they
// start the game normally.
//
// Watched as well as avoided. The files are remembered before the start and compared after
// the game has gone, and if anything did change them they are put back.
struct WatchedFile { std::string path, text; bool existed; };

const char * const kPlayerFiles[] = {
    "cs2_video.txt", "cs2_machine_convars.vcfg", "cs2_user_convars_0_slot0.vcfg", "cs2_user_keys_0_slot0.vcfg",
};

// ...\\Steam\\userdata\\<account>\\730\\local\\cfg of every account that has played on this PC.
std::vector<std::string> PlayerCfgFolders() {
    std::vector<std::string> folders;
    std::string root = JoinPath(SteamFolder(), "userdata");
    WIN32_FIND_DATAW found;
    HANDLE h = FindFirstFileW(Widen(JoinPath(root, "*")).c_str(), &found);
    if (INVALID_HANDLE_VALUE == h) return folders;
    do {
        if (0 == (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || L'.' == found.cFileName[0]) continue;
        std::string cfg = JoinPath(JoinPath(root, Narrow(found.cFileName)), "730\\local\\cfg");
        if (DirectoryExists(cfg)) folders.push_back(cfg);
    } while (FindNextFileW(h, &found));
    FindClose(h);
    return folders;
}

std::vector<WatchedFile> RememberPlayerFiles(const std::vector<std::string> & folders) {
    std::vector<WatchedFile> files;
    for (size_t i = 0; i < folders.size(); i++) {
        for (size_t k = 0; k < sizeof(kPlayerFiles) / sizeof(kPlayerFiles[0]); k++) {
            WatchedFile f;
            f.path = JoinPath(folders[i], kPlayerFiles[k]);
            f.existed = ReadTextFile(f.path, f.text);
            files.push_back(f);
        }
    }
    return files;
}

void PutPlayerFilesBack(const std::vector<WatchedFile> & files) {
    for (size_t i = 0; i < files.size(); i++) {
        std::string now;
        if (!files[i].existed || (ReadTextFile(files[i].path, now) && now == files[i].text)) continue;
        Say(WriteTextFile(files[i].path, files[i].text) ? "" : "note  ",
            "Your normal CS2 settings had changed; put back " + files[i].path);
    }
}

FILETIME WriteTime(const std::string & path) {
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    GetFileAttributesExW(Widen(path).c_str(), GetFileExInfoStandard, &data);
    return data.ftLastWriteTime;
}

// The video file VR starts with. The first time it is a copy of the player's own, because
// the game knows that one: it carries this PC's graphics card and driver in it. The first
// time on another PC as well: then the player's own file names another card than it did.
bool PrepareVideoFile(const std::string & vrCfg, const std::vector<std::string> & folders,
                      const AfxVrSettings::Settings & settings) {
    const std::string ours = JoinPath(vrCfg, "cs2_video.txt"), cardFile = JoinPath(vrCfg, "card.txt");
    std::string newest, theirs;
    FILETIME best = {};
    for (size_t i = 0; i < folders.size(); i++) {
        std::string file = JoinPath(folders[i], "cs2_video.txt");
        if (!FileExists(file)) continue;
        FILETIME t = WriteTime(file);
        if (newest.empty() || CompareFileTime(&t, &best) > 0) { newest = file; best = t; }
    }
    if (!newest.empty()) ReadTextFile(newest, theirs);

    std::string text, before;
    const std::string card = CardOf(theirs);
    const bool have = ReadTextFile(ours, text) && !text.empty();
    const bool moved = !card.empty() && ReadTextFile(cardFile, before) && before != card;
    if (moved) Say("note  ", "Another graphics card than last time. The VR video settings start again from this PC's own.");
    if (!have || moved) {
        if (theirs.empty()) return false;
        text = theirs;
    }
    if (!card.empty()) WriteTextFile(cardFile, card);
    AfxVrSettings::ApplyToVideoFile(text, settings);
    return WriteTextFile(ours, text);
}

// --- asking a server about itself ---------------------------------------------------------

// The one packet this program ever sends, to the address the player typed: Valve's own
// "what are you", which every server browser asks. It is how a VAC-protected server is
// refused here in words instead of by an error inside a headset.
bool AskServer(const ServerAddress & address, ServerInfo & info, std::string & why) {
    WSADATA wsa;
    if (0 != WSAStartup(MAKEWORD(2, 2), &wsa)) { why = "Windows' network functions did not start"; return false; }

    addrinfo hints = {}, * found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    if (0 != getaddrinfo(address.host.c_str(), std::to_string(address.port).c_str(), &hints, &found) || !found) {
        WSACleanup();
        why = "that name could not be looked up";
        return false;
    }

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (INVALID_SOCKET != s && 0 == connect(s, found->ai_addr, (int)found->ai_addrlen)) {
        DWORD timeout = 1200;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
        std::string challenge;
        for (int attempt = 0; attempt < 4 && !info.valid; attempt++) {
            std::string request = ServerInfoRequest(challenge);
            if (SOCKET_ERROR == send(s, request.data(), (int)request.size(), 0)) break;
            char buffer[1500];
            int n = recv(s, buffer, sizeof(buffer), 0);
            if (n <= 0) continue;
            std::string reply(buffer, (size_t)n);
            if (!IsServerChallenge(reply, challenge)) info = ParseServerInfo(reply);
        }
        if (!info.valid) why = "it did not answer";
    } else {
        why = "it could not be reached";
    }
    if (INVALID_SOCKET != s) closesocket(s);
    freeaddrinfo(found);
    WSACleanup();
    return info.valid;
}

// A demo somewhere else on the disk is made reachable from the game's own directory,
// because that is the only place `playdemo` is known to look. A hard link when it can be
// one (same volume, no copy of a few hundred megabytes), a copy otherwise.
bool StageDemo(const std::string & demo, const Cs2Paths & cs2, std::string & playName, std::string & note) {
    if (!IsAbsolutePath(demo)) { playName = demo; return true; }
    if (!FileExists(demo)) { note = "Demo not found: " + demo; return false; }

    std::string stagingDir = JoinPath(cs2.csgo, "cs2vr_demos");
    CreateDirectoryW(Widen(stagingDir).c_str(), nullptr);
    std::string name = FileNameOf(demo);
    std::string target = JoinPath(stagingDir, name);

    DeleteFileW(Widen(target).c_str());
    if (CreateHardLinkW(Widen(target).c_str(), Widen(demo).c_str(), nullptr)) {
        note = "linked into game\\csgo\\cs2vr_demos";
    } else if (CopyFileW(Widen(demo).c_str(), Widen(target).c_str(), FALSE)) {
        note = "copied into game\\csgo\\cs2vr_demos";
    } else {
        note = "Could not make the demo reachable from the game's folder: " + LastErrorText(GetLastError());
        return false;
    }
    playName = "cs2vr_demos/" + name;
    return true;
}

// --- the child's environment -----------------------------------------------------------

struct CaseInsensitiveLess {
    bool operator()(const std::wstring & a, const std::wstring & b) const { return _wcsicmp(a.c_str(), b.c_str()) < 0; }
};

std::vector<wchar_t> BuildEnvironment(const std::map<std::wstring, std::wstring, CaseInsensitiveLess> & changes,
                                      const std::wstring & prependPath) {
    std::map<std::wstring, std::wstring, CaseInsensitiveLess> env;

    wchar_t * block = GetEnvironmentStringsW();
    for (wchar_t * p = block; p && *p; p += wcslen(p) + 1) {
        std::wstring entry(p);
        size_t eq = entry.find(L'=', 1); // entries like "=C:=C:\" start with '='
        if (std::wstring::npos == eq) continue;
        env[entry.substr(0, eq)] = entry.substr(eq + 1);
    }
    if (block) FreeEnvironmentStringsW(block);

    for (auto it = changes.begin(); it != changes.end(); ++it) env[it->first] = it->second;
    if (!prependPath.empty()) env[L"PATH"] = prependPath + L";" + env[L"PATH"];

    std::vector<wchar_t> out;
    for (auto it = env.begin(); it != env.end(); ++it) {
        std::wstring entry = it->first + L"=" + it->second;
        out.insert(out.end(), entry.begin(), entry.end());
        out.push_back(L'\0');
    }
    out.push_back(L'\0');
    return out;
}

// --- putting the hook into the game ----------------------------------------------------

// Run one kernel32 function, taking one wide string, inside the (still suspended) game.
//
// kernel32 is mapped at the same address in every process of a boot, so the address of
// LoadLibraryW here is its address there. The string has to live in the game's memory, so
// it is written there first. This is the oldest and plainest way to load a DLL into a
// process one has just created, and it is all this program does to the game.
bool RemoteCall(HANDLE process, const char * function, const std::wstring & argument, DWORD & result, std::string & why) {
    FARPROC address = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), function);
    if (!address) { why = std::string("kernel32 has no ") + function; return false; }

    SIZE_T bytes = (argument.size() + 1) * sizeof(wchar_t);
    void * remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) { why = "VirtualAllocEx: " + LastErrorText(GetLastError()); return false; }

    bool ok = false;
    if (!WriteProcessMemory(process, remote, argument.c_str(), bytes, nullptr)) {
        why = "WriteProcessMemory: " + LastErrorText(GetLastError());
    } else {
        HANDLE thread = CreateRemoteThread(process, nullptr, 0, (LPTHREAD_START_ROUTINE)address, remote, 0, nullptr);
        if (!thread) {
            why = "CreateRemoteThread: " + LastErrorText(GetLastError());
        } else {
            if (WAIT_OBJECT_0 != WaitForSingleObject(thread, 60000)) {
                why = std::string(function) + " did not return within a minute";
            } else {
                GetExitCodeThread(thread, &result);
                ok = true;
            }
            CloseHandle(thread);
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return ok;
}

// --- reading the game's log back -------------------------------------------------------

const char * const kNothingFromTheHook = "Still nothing from the hook. The lines above, and game\\csgo\\console.log, say why.";

// What a file has from there on: a long game writes many megabytes, and this looks every second.
const size_t kMostAtOnce = 1u << 20;
std::string ReadFrom(const std::string & path, std::streamoff from) {
    std::ifstream f(Widen(path).c_str(), std::ios::binary);
    if (!f || !f.seekg(from)) return std::string();
    std::string out(kMostAtOnce, '\0');
    f.read(&out[0], (std::streamsize)out.size());
    out.resize((size_t)f.gcount());
    return out;
}

// The hook talks through console.log and nothing else. Print its lines as they appear so
// the person launching sees the same thing a bug report needs, and stop when the session
// is up, the game is gone, or it has plainly taken too long.
//
// `stay`: until the game is gone. After the first picture only where the headset stands, which is
// what the mod's window shows.
void FollowLog(const std::string & path, HANDLE process, int seconds, bool stay) {
    std::streamoff seen = 0;
    bool pictured = false, waiting = false;
    for (int i = 0; stay || i < seconds; i++) {
        if (WAIT_OBJECT_0 == WaitForSingleObject(process, 1000)) { if (!stay) Say("", "CS2 has exited."); return; }
        if (i == seconds && !pictured && !waiting) Say("", kNothingFromTheHook);

        std::string fresh = ReadFrom(path, seen);
        size_t lastNewline = fresh.rfind('\n');
        if (std::string::npos == lastNewline) { if (fresh.size() >= kMostAtOnce) seen += (std::streamoff)fresh.size(); continue; }
        fresh.resize(lastNewline + 1);
        seen += (std::streamoff)fresh.size();

        std::istringstream lines(fresh);
        std::string line;
        bool done = false;
        while (std::getline(lines, line)) {
            size_t at = line.find("AFXVR:");
            if (std::string::npos == at) continue;
            while (!line.empty() && '\r' == line.back()) line.pop_back();
            line = PlainLine(line.substr(at));
            Headset headset;
            if (HeadsetWords(line, headset)) waiting = true;
            else if (pictured) continue;
            Say("  ", line);
            if (std::string::npos != line.find("submitting frames to the headset")) done = true;
            if (std::string::npos != line.find("showing the menu")) done = true;
        }
        if (done && !pictured) {
            pictured = true;
            Say("", "The headset has a picture. Put it on.");
            if (!stay) return;
        }
    }
    if (waiting) Say("", "No headset yet. Connect it, and the picture comes by itself.");
    else Say("", kNothingFromTheHook);
}

// --- talking to a session that is already running ----------------------------------------

// The hook opens \\.\pipe\cs2vr and runs whatever line arrives on the engine thread. It is
// the only way to reach a worn session: the game window is taller than the display, Windows
// clamps it, and Panorama puts the console's input line off the bottom of the screen.
//
// One line, one command, no reply - the answer appears in console.log.
bool SendToSession(const std::string & line, std::string & why) {
    HANDLE pipe = CreateFileW(L"\\\\.\\pipe\\cs2vr", GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS, nullptr);
    if (INVALID_HANDLE_VALUE == pipe) {
        DWORD e = GetLastError();
        why = (ERROR_FILE_NOT_FOUND == e)
            ? "no session is listening. Is CS2 running, started by this program?"
            : LastErrorText(e);
        return false;
    }
    std::string payload = line + "\n";
    DWORD written = 0;
    bool ok = 0 != WriteFile(pipe, payload.c_str(), (DWORD)payload.size(), &written, nullptr);
    if (!ok) why = LastErrorText(GetLastError());
    CloseHandle(pipe);
    return ok;
}

// Whether there is a person at a keyboard. Piped or redirected, there is not, and asking a
// question nobody can answer would hang a script instead of failing it.
bool HaveConsoleInput() {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (INVALID_HANDLE_VALUE == in || nullptr == in) return false;
    DWORD mode = 0;
    return 0 != GetConsoleMode(in, &mode);
}

// Double-clicked, the window belongs to this program alone and closes with it - taking the
// reason it stopped along. Started from a console somebody was already in, it does not.
bool OwnsConsoleWindow() {
    DWORD list[2];
    return 1 == GetConsoleProcessList(list, 2);
}

struct PauseAtEnd {
    bool on = false;
    ~PauseAtEnd() {
        if (!on) return;
        printf("\n  Press Enter to close this window.");
        fflush(stdout);
        getchar();
    }
};

bool ReadLine(std::string & out) {
    wchar_t line[512] = L"";
    DWORD n = 0;
    if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), line, 511, &n, nullptr) || 0 == n) return false;
    out = Narrow(std::wstring(line, n));
    size_t start = 0;
    while (!out.empty() && ('\n' == out.back() || '\r' == out.back() || ' ' == out.back() || '\t' == out.back())) out.pop_back();
    while (start < out.size() && (' ' == out[start] || '\t' == out[start])) start++;
    out.erase(0, start);
    return true;
}

std::string Ask(const std::string & question) {
    printf("%s", question.c_str());
    fflush(stdout);
    std::string answer;
    ReadLine(answer);
    return answer;
}

// Typed without being shown: there is often somebody else looking at that screen.
std::string AskHidden(const std::string & question) {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(in, &mode);
    SetConsoleMode(in, mode & ~(DWORD)ENABLE_ECHO_INPUT);
    std::string answer = Ask(question);
    SetConsoleMode(in, mode);
    printf("\n");
    return answer;
}

// Choosing the match before the game starts, where there is a keyboard and a screen and no
// headset on anybody's face yet.
std::string AskForMode() {
    const std::vector<GameMode> & modes = GameModes();
    printf("\n  Which game mode?\n\n");
    for (size_t i = 0; i < modes.size(); i++) printf("    %u  %s\n", (unsigned)(i + 1), modes[i].title);
    std::string answer = Ask("\n  A number (Enter for Casual): ");
    int pick = atoi(answer.c_str());
    if (pick >= 1 && pick <= (int)modes.size()) return modes[(size_t)pick - 1].name;
    return FindGameMode(answer) ? LowerAscii(answer) : "casual";
}

std::string AskForMap(const std::string & mode) {
    const std::vector<std::string> maps = MapsOf(*FindGameMode(mode));
    if (1 == maps.size()) return maps[0];
    printf("\n  Which map?\n\n");
    for (size_t i = 0; i < maps.size(); i++) printf("    %2u  %s\n", (unsigned)(i + 1), maps[i].c_str());
    std::string answer = Ask("\n  A number or a map name (Enter for " + maps[0] + "): ");
    if (answer.empty()) return maps[0];
    int pick = atoi(answer.c_str());
    if (pick >= 1 && pick <= (int)maps.size()) return maps[(size_t)pick - 1];
    return answer;
}

#include "Updater.inl"

#include "Window.inl"

// --- orders from the Linux window ----------------------------------------------------------

// One command to a line, until the game has gone.
void FollowOrders(const std::string & path, HANDLE process) {
    DeleteFileW(Widen(path).c_str());        // from an earlier game
    while (WAIT_OBJECT_0 != WaitForSingleObject(process, 500)) {
        std::string text;
        if (!ReadTextFile(path, text) || text.empty()) continue;
        DeleteFileW(Widen(path).c_str());
        std::istringstream lines(text);
        std::string line;
        while (std::getline(lines, line)) {
            line = PlainLine(line);
            if (line.empty() || line.size() > 400) continue;
            std::string refused;
            if (SendToSession(line, refused)) Say("  sent  ", line + "   (the answer is in console.log)");
            else Say("  no    ", refused);
        }
    }
    Say("", "CS2 has exited.");
}

// --- the command line ------------------------------------------------------------------

struct Arguments {
    std::string command = "menu";
    std::string demo;
    std::string cs2Root;
    std::string runtime;
    LaunchOptions options;
    bool chosen = false;          // a command was given; otherwise the player is asked
    bool sizeGiven = false;
    bool keepSteamVr = false;
    bool autostart = true;
    bool follow = true;
    bool help = false, version = false;
    bool noUpdate = false;
    bool text = false;            // no window
    std::string update;           // "", "on" or "off", after `cs2vr update`
};

bool ParseArguments(int argc, wchar_t ** argv, Arguments & a, std::string & error) {
    int positional = 0;
    for (int i = 1; i < argc; i++) {
        std::string arg = Narrow(argv[i]);
        auto value = [&](std::string & into) {
            if (i + 1 >= argc) { error = arg + " needs a value."; return false; }
            into = Narrow(argv[++i]);
            return true;
        };
        std::string text;
        if ("--help" == arg || "-h" == arg || "/?" == arg) a.help = true;
        else if ("--version" == arg) a.version = true;
        else if ("--no-update" == arg) a.noUpdate = true;
        else if ("--text" == arg) a.text = true;
        else if ("--no-bots" == arg) a.options.bots = 0;
        else if ("--bots" == arg) a.options.bots = 1;
        else if ("--width" == arg)  { if (!value(text)) return false; a.options.width = atoi(text.c_str()); a.sizeGiven = true; }
        else if ("--height" == arg) { if (!value(text)) return false; a.options.height = atoi(text.c_str()); a.sizeGiven = true; }
        else if ("--fps" == arg)    { if (!value(text)) return false; a.options.fpsMax = atoi(text.c_str()); }
        else if ("--cs2" == arg)    { if (!value(a.cs2Root)) return false; }
        else if ("--runtime" == arg){ if (!value(a.runtime)) return false; }
        else if ("--game-args" == arg) { if (!value(a.options.extra)) return false; }
        else if ("--keep-steamvr" == arg) a.keepSteamVr = true;
        else if ("--no-autostart" == arg) a.autostart = false;
        else if ("--no-follow" == arg) a.follow = false;
        else if ("--mode" == arg)   { if (!value(a.options.mode)) return false; }
        else if ("--players" == arg)   { if (!value(text)) return false; a.options.players = atoi(text.c_str()); }
        else if (!arg.empty() && '-' == arg[0]) { error = "Unknown option " + arg + "."; return false; }
        else if (0 == positional) { a.command = arg; a.chosen = true; positional++; }
        else if (1 == positional && "watch" == a.command) { a.demo = arg; positional++; }
        else if (1 == positional && "play" == a.command) { a.options.map = arg; positional++; }
        else if (1 == positional && "join" == a.command) { a.options.server = arg; positional++; }
        else if (1 == positional && "update" == a.command && ("on" == arg || "off" == arg)) { a.update = arg; positional++; }
        else { error = "Unexpected argument " + arg + "."; return false; }
    }
    if ("watch" == a.command && a.demo.empty()) { error = "watch needs a demo: cs2vr watch <file.dem>"; return false; }
    if ("play" == a.command && !IsPlainMapName(a.options.map)) {
        error = a.options.map.empty() ? "play needs a map: cs2vr play de_inferno"
                                      : "That does not look like a map name: " + a.options.map;
        return false;
    }
    if ("join" == a.command) {
        ServerAddress address;
        if (!ParseServerAddress(a.options.server, address)) {
            error = "join needs an address: cs2vr join 192.168.1.20 or cs2vr join 192.168.1.20:27015";
            return false;
        }
    }
    if (!FindGameMode(a.options.mode)) {
        error = "Unknown mode " + a.options.mode + ". There is casual, competitive, wingman, deathmatch, armsrace, practice, range and stillbots.";
        return false;
    }
    if (!ExtraArgsAllowed(a.options.extra)) { error = "--game-args may not touch the game's security mode."; return false; }
    if ("menu" != a.command && "join" != a.command && "watch" != a.command && "play" != a.command && "check" != a.command
        && "selftest" != a.command && "update" != a.command) {
        error = "Unknown command " + a.command + ".";
        return false;
    }
    return true;
}

// The one step of a launch that cannot be tried by looking: loading a DLL into a process
// that has been created and not yet run. Done here against Windows' own cmd.exe and a
// Windows DLL, so that "does this machine let it happen at all" - antivirus is the usual
// answer when it does not - has an answer that does not involve starting the game.
//
// Two questions, because there are two ways it goes wrong. Can a DLL be put into a fresh
// process at all? And when that DLL needs OTHER DLLs lying beside it, are they found? The
// second is the subtle one: Windows looks for a DLL's dependencies next to the PROGRAM, not
// next to the DLL, so the hook's OpenEXR and C++ runtime libraries are invisible from
// inside cs2.exe unless the launcher says where they are. HLAE's own injector comments
// that SetDllDirectoryW alone was not enough for it; here the hook's folder also goes on
// the child's PATH. This tries exactly that arrangement with one of the hook's own
// libraries that has dependencies of its own - and none of the hook's code, which has no
// business running inside cmd.exe.

// Create cmd.exe suspended, optionally with the hook's folder made findable, load one DLL
// into it, end it. Returns whether the DLL loaded; `why` is set when the attempt itself
// could not be made.
bool TryLoadInFreshProcess(const std::wstring & dll, const std::wstring & searchDir, bool & loaded, std::string & why) {
    wchar_t system[MAX_PATH];
    GetSystemDirectoryW(system, MAX_PATH);
    std::wstring target = std::wstring(system) + L"\\cmd.exe";
    std::wstring commandLine = L"\"" + target + L"\" /c exit";
    std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back(L'\0');

    std::map<std::wstring, std::wstring, CaseInsensitiveLess> noChanges;
    std::vector<wchar_t> environment = BuildEnvironment(noChanges, searchDir);

    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION child = {};
    if (!CreateProcessW(target.c_str(), mutableCommandLine.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                        environment.data(), nullptr, &startup, &child)) {
        why = "could not create the test process: " + LastErrorText(GetLastError());
        return false;
    }

    DWORD result = 0;
    bool ran = true;
    if (!searchDir.empty()) ran = RemoteCall(child.hProcess, "SetDllDirectoryW", searchDir, result, why);
    if (ran) ran = RemoteCall(child.hProcess, "LoadLibraryW", dll, result, why);
    loaded = ran && 0 != result;

    TerminateProcess(child.hProcess, 0);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return ran;
}

int SelfTest(const std::string & hookDir) {
    std::string why;
    bool loaded = false;

    // 1. Can anything be loaded into a fresh process on this machine?
    if (!TryLoadInFreshProcess(L"version.dll", L"", loaded, why)) { Say("FAIL  ", "The DLL-loading step did not run: " + why); return 1; }
    if (!loaded) { Say("FAIL  ", "The step ran, but a fresh process would not load even a Windows DLL."); return 1; }
    Say("ok    ", "A DLL can be loaded into a process that has been created and not yet run.");

    // 2. Are a DLL's own dependencies found when they lie beside it and not beside the program?
    const std::string probe = JoinPath(hookDir, "OpenEXR-3_3.dll");
    if (!FileExists(probe)) {
        Say("note  ", "hook\\x64 is not next to this program, so the dependency search could not be tried.");
        return 0;
    }

    bool bare = false, arranged = false;
    if (!TryLoadInFreshProcess(Widen(probe), L"", bare, why)
        || !TryLoadInFreshProcess(Widen(probe), Widen(hookDir), arranged, why)) {
        Say("FAIL  ", "The dependency test did not run: " + why);
        return 1;
    }

    Say(bare ? "note  " : "ok    ", bare
        ? "One of the hook's libraries loaded even WITHOUT being told where its dependencies are -"
          " something on this machine already has them on PATH, so this test proves less than it should."
        : "Left alone, Windows does not find a library's dependencies beside it (as expected).");
    if (!arranged) {
        Say("FAIL  ", "Even with hook\\x64 on the search path, " + probe + " would not load. A file is missing"
                      " from hook\\x64, or something is keeping these DLLs from loading (antivirus).");
        return 1;
    }
    Say("ok    ", "With the launcher's arrangement they are found. The same step puts the hook into CS2.");
    return 0;
}

void PrintHelp() {
    printf(
        "cs2vr %s - Counter-Strike 2 in a VR headset (made for CS2 build %s)\n"
        "\n"
        "  cs2vr                  open a window to pick from (--text: ask here instead)\n"
        "  cs2vr play <map>       a match against bots, e.g. cs2vr play de_dust2 --mode competitive\n"
        "  cs2vr join <address>   any server with VAC off, e.g. cs2vr join 192.168.1.20:27015\n"
        "  cs2vr menu             stop at CS2's own menu, shown in the headset\n"
        "  cs2vr watch <demo>     start CS2 straight into a demo\n"
        "  cs2vr check            say what was found and what is wrong; start nothing\n"
        "  cs2vr update           look for a new version now; update off / update on for every start\n"
        "  cs2vr selftest         try the DLL-loading step on a harmless process, not the game\n"
        "\n"
        "  --mode <mode>          casual, competitive, wingman, deathmatch, armsrace, practice,\n"
        "                         range (a room with targets), stillbots (they don't move or shoot)\n"
        "  --players N            bots fill the match up to this many (default: what suits the mode)\n"
        "  --no-bots  --bots      an empty match, or one with bots, whatever the setting says\n"
        "  --width N --height N   pixels per eye, instead of the resolution in the VR menu\n"
        "  --fps N                frame cap, never off (default 200)\n"
        "  --runtime steamvr|meta only this VR runtime (default: whichever has the headset)\n"
        "  --cs2 <folder>         the game's folder, if Steam does not know where it is\n"
        "  --keep-steamvr         start even though SteamVR runs and another runtime was chosen\n"
        "  --no-autostart         do not start the VR session by itself (F9 in the game does)\n"
        "  --no-follow            do not print the hook's log lines after starting\n"
        "  --no-update            do not look for a new version this time\n"
        "  --version              only say which version this is\n"
        "  --game-args \"...\"      appended to CS2's command line\n"
        "\n"
        "The game is always started with -insecure: this loads a DLL into it. Bots, demos and\n"
        "servers with VAC off only - never matchmaking.\n",
        CS2VR_VERSION, CS2VR_CS2_BUILD);
}

} // namespace

int wmain(int argc, wchar_t ** argv) {
    Arguments args;
    std::string error;
    if (!ParseArguments(argc, argv, args, error)) { Say("", error); Say("", "cs2vr --help lists the options."); return 2; }
    if (args.help) { PrintHelp(); return 0; }
    if (args.version) { printf("cs2vr %s\n", CS2VR_VERSION); return 0; }

    PauseAtEnd pause;
    pause.on = HaveConsoleInput() && OwnsConsoleWindow();

    printf("cs2vr %s (made for CS2 build %s)\n\n", CS2VR_VERSION, CS2VR_CS2_BUILD);

    // --- what is on this machine ---
    const std::string here = ExeDirectory();
    const std::string hookDir = JoinPath(JoinPath(here, "hook"), "x64");

    if ("selftest" == args.command) return SelfTest(hookDir);

    // --- a new version, or one that was cut off ---
    {
        int code = 0;
        if (RescueFrom(here, code)) return code;
        const Places places(here);
        const bool asked = "update" == args.command;
        const bool pending = FileExists(places.plan);
        const bool again = 0 != GetEnvironmentVariableW(L"CS2VR_JUST_UPDATED", nullptr, 0);
        SetEnvironmentVariableW(L"CS2VR_JUST_UPDATED", nullptr);

        const std::string file = JoinPath(JoinPath(here, "settings"), "cs2vr.ini");
        std::string text;
        ReadTextFile(file, text);
        AfxVrSettings::Settings settings = AfxVrSettings::Parse(text);
        if (!args.update.empty()) {
            settings.autoUpdate = "on" == args.update;
            CreateDirectoryW(Widen(JoinPath(here, "settings")).c_str(), nullptr);
            if (!WriteTextFile(file, AfxVrSettings::Serialize(settings))) { Say("STOP  ", "Could not write to " + file + "."); return 1; }
            Say(kUpdateTag, settings.autoUpdate ? "The mod looks for a new version at every start." : "The mod stays as it is. \"cs2vr update\" looks for a new version.");
            return 0;
        }

        UpdateLock lock;
        lock.Take(places.update);
        if (lock.busy) { Say("STOP  ", "The mod is being updated in another window. Start this again when that is done."); return 1; }
        const bool writable = INVALID_HANDLE_VALUE != lock.h;
        if (pending && GameRuns()) { Say("STOP  ", "The last update was cut off. Close CS2 so that it can be put right."); return 1; }
        if (writable && !FinishLastUpdate(places)) return 1;

        const bool wanted = asked || (settings.autoUpdate && !args.noUpdate && !again && "check" != args.command);
        if (wanted && !writable) Say(kUpdateTag, "This folder cannot be written to, so the mod cannot be updated here.");
        else if (wanted && GameRuns()) { if (asked) Say(kUpdateTag, "CS2 is running. Close it first."); }
        else if (wanted && LookForUpdate(places, asked)) {
            if (asked) { DeleteFileW(Widen(places.plan).c_str()); return 0; }
            printf("\n");
            if (StartTheNewOne(places, lock, code)) return code;
        }
        if (asked) return 0;
    }

    // --- the window, for whoever just double-clicked this ---
    if (!args.chosen && !args.text && ((!OnLinux() && HaveConsoleInput()) || WindowIsTested()) && RunWindow(here, true)) { pause.on = false; return 0; }

    // After the update, because a new version that was started there needs them as well.
    const std::string linuxSteamVr = OnLinux() ? TakeFromEnvironment(L"CS2VR_STEAMVR") : std::string();
    // From cs2vr-linux.sh, or from the window: never on a command line, which other programs can read.
    const std::string linuxPassword = TakeFromEnvironment(L"CS2VR_PASSWORD");
    const bool fromWindow = !TakeFromEnvironment(L"CS2VR_FROM_WINDOW").empty();
    if (OnLinux()) g_LinuxSteam = FromLinuxPath(TakeFromEnvironment(L"CS2VR_STEAM"));

    const std::string hookDll = JoinPath(hookDir, "AfxHookSource2.dll");
    const std::string cfgSource = JoinPath(here, "cfg");

    Cs2Paths cs2;
    std::string foundHow;
    Machine machine;
    machine.cs2Found = FindCs2(args.cs2Root, cs2, foundHow);
    machine.hookPresent = FileExists(hookDll);
    machine.cs2Running = GameRuns();
    machine.steamVrRunning = AnyProcessNamed({ L"vrserver.exe", L"vrmonitor.exe", L"vrcompositor.exe" });
    machine.onLinux = OnLinux();
    if (machine.onLinux) machine.steamVrRunning = "1" == linuxSteamVr;
    machine.metaServiceRunning = AnyProcessNamed({ L"OVRServer_x64.exe" });
    machine.steamRunning = AnyProcessNamed({ L"steam.exe" });

    Say("hook      ", machine.hookPresent ? hookDll : "NOT FOUND at " + hookDll);
    Say("CS2       ", machine.cs2Found ? cs2.exe + "  (" + foundHow + ")" : "NOT FOUND");

    if (machine.cs2Found) {
        std::string inf;
        ReadTextFile(cs2.steamInf, inf);
        BuildCheck build = CheckBuild(inf, CS2VR_CS2_BUILD);
        Say(kBuildMatches == build.verdict ? "build     " : "build  !  ", build.message);
    }

    std::vector<std::string> runtimes = machine.onLinux ? std::vector<std::string>() : RegValueNames(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1\\AvailableRuntimes");
    std::string activeRuntime;
    if (!machine.onLinux) RegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime", activeRuntime);
    else if (FileExists(kProtonRuntime)) runtimes.push_back(activeRuntime = kProtonRuntime);
    // SteamVR that has never been made the machine's runtime is not in that list. It is
    // still there on the disk, in one of the libraries that were just read.
    bool steamListed = machine.onLinux;
    for (size_t i = 0; i < runtimes.size(); i++) steamListed = steamListed || IsSteamVrRuntime(runtimes[i]);
    if (!steamListed) {
        std::vector<std::string> libraries = SteamLibraries();
        for (size_t i = 0; i < libraries.size() && !steamListed; i++) {
            std::string manifest = JoinPath(libraries[i], "steamapps\\common\\SteamVR\\steamxr_win64.json");
            if (FileExists(manifest)) { runtimes.push_back(manifest); steamListed = true; }
        }
    }
    // A program that starts this one may have named a runtime for it: Virtual Desktop does.
    const std::string givenRuntime = machine.onLinux ? std::string() : TakeFromEnvironment(L"XR_RUNTIME_JSON");
    for (const std::string & one : { givenRuntime, activeRuntime })
        if (!one.empty() && FileExists(one) && std::none_of(runtimes.begin(), runtimes.end(), [&](const std::string & had) { return LowerAscii(had) == LowerAscii(one); })) runtimes.push_back(one);
    const bool forced = !args.runtime.empty();
    if (forced) {
        std::string one = RuntimeByName(runtimes, args.runtime);
        if (one.empty() && FileExists(args.runtime)) one = args.runtime;    // a manifest, named outright
        if (one.empty()) { Say("STOP  ", "There is no VR runtime " + args.runtime + " on this PC."); return 1; }
        runtimes.assign(1, one);
    }
    if (runtimes.empty()) Say("OpenXR    ", "no runtime registered on this machine");
    for (size_t i = 0; i < runtimes.size(); i++) Say(i ? "" : "OpenXR    ", (i ? "          " : "") + runtimes[i] + (LowerAscii(runtimes[i]) == LowerAscii(activeRuntime) ? "  (chosen in Windows)" : ""));
    Say("SteamVR   ", machine.steamVrRunning ? "RUNNING" : "not running");
    if (!machine.onLinux) Say("Quest Link  ", machine.metaServiceRunning ? "Meta's program is running" : "Meta's program is not running");
    printf("\n");

    std::vector<Problem> problems = Preflight(machine, runtimes.empty() ? std::string() : runtimes[0], forced, args.keepSteamVr);
    bool blocked = false;
    for (size_t i = 0; i < problems.size(); i++) {
        Say(problems[i].blocking ? "STOP  " : "note  ", problems[i].text);
        blocked = blocked || problems[i].blocking;
    }
    if ("check" == args.command) return blocked ? 1 : 0;
    if (blocked) return 1;

    // --- the player's VR settings, in a folder of their own ---
    const std::string settingsDir = JoinPath(here, "settings");
    const std::string settingsCfg = JoinPath(settingsDir, "cfg");
    const std::string settingsFile = JoinPath(settingsDir, "cs2vr.ini");
    const std::string startMark = JoinPath(settingsDir, "starting");
    CreateDirectoryW(Widen(settingsDir).c_str(), nullptr);
    CreateDirectoryW(Widen(settingsCfg).c_str(), nullptr);

    std::string settingsText;
    ReadTextFile(settingsFile, settingsText);
    AfxVrSettings::Settings settings = AfxVrSettings::Parse(settingsText);

    // The hook takes this mark away once the headset has a picture. Still there, the last
    // start never got that far, and the graphics settings are the first thing to doubt.
    if (FileExists(startMark)) {
        AfxVrSettings::ApplyPreset(settings, AfxVrSettings::kPresetPerformance);
        settings.refreshRate = 0;
        Say("note  ", "The last start never reached the headset, so this one uses the Performance preset.");
    }

    // The hook leaves this one while the player's shots start at the barrel, and takes it away again
    // once that has gone well for a while. Still there, nobody saw how the last game ended.
    const std::string shotsMark = JoinPath(settingsDir, "shots"), shotsOff = JoinPath(settingsDir, "shots-off");
    if (FileExists(shotsMark)) {
        DeleteFileW(Widen(shotsMark).c_str());
        if (settings.gunShots) WriteTextFile(shotsOff, "");
        settings.gunShots = false;
        Say("note  ", kShotsOff);
    }

    // --- what to start ---
    if (!args.chosen && HaveConsoleInput()) {
        printf("  What would you like to start?\n\n"
               "    1  A match with bots\n"
               "    2  Join a server with VAC off\n"
               "    3  CS2's own menu\n\n");
        std::string pick = Ask("  A number (Enter for 1): ");
        if (pick.empty() || "1" == pick) {
            args.command = "play";
            args.options.mode = AskForMode();
            args.options.map = AskForMap(args.options.mode);
            const bool asks = FindGameMode(args.options.mode)->bots < 0;
            const std::string bots = asks ? Ask(std::string("\n  Bots? y or n (Enter for ") + (settings.bots ? "yes" : "no") + "): ") : std::string();
            if (!bots.empty()) args.options.bots = 'n' == bots[0] || 'N' == bots[0] ? 0 : 1;
            if (!IsPlainMapName(args.options.map)) { Say("STOP  ", "That does not look like a map name."); return 1; }
        } else if ("2" == pick) {
            args.command = "join";
            std::string question = "\n  The server's address, like 192.168.1.20 or 192.168.1.20:27015";
            if (!settings.server.empty()) question += "\n  (Enter for " + settings.server + ")";
            args.options.server = Ask(question + ": ");
            if (args.options.server.empty()) args.options.server = settings.server;
        } else if ("3" != pick) {
            Say("STOP  ", "That was none of the three.");
            return 1;
        }
    }

    if ("join" == args.command) {
        ServerAddress address;
        if (!ParseServerAddress(args.options.server, address)) {
            Say("STOP  ", "That does not look like a server address.");
            return 1;
        }
        ServerInfo info;
        std::string why;
        if (AskServer(address, info, why)) {
            Say("server    ", info.name + ", on " + info.map + ", " + std::to_string(info.players) + " of "
                + std::to_string(info.maxPlayers) + " players" + (info.password ? ", with a password" : ""));
            if (info.vac) {
                Say("STOP  ", "That server has VAC on. The mod stays out of those, because VAC bans accounts for a changed CS2. Any server with VAC off works.");
                return 1;
            }
        } else {
            Say("note  ", address.Text() + ": " + why + ". Trying anyway; if CS2 cannot connect either,"
                          " check the address and that the server is running.");
        }
        if (HaveConsoleInput() && (info.password || !info.valid)) {
            args.options.password = AskHidden("  Password (Enter for none): ");
        } else if (!linuxPassword.empty()) {
            args.options.password = linuxPassword;       // cs2vr-linux.sh asked for it
        }
        if (!IsPlainPassword(args.options.password)) {
            Say("STOP  ", "The password can only have letters, digits, dots, dashes and underscores,"
                          " and cannot start with a dash.");
            return 1;
        }
        settings.server = address.Text();
    }

    // Of the modes that have their own answer to that, nothing is kept.
    if (args.options.bots >= 0 && FindGameMode(args.options.mode)->bots < 0) settings.bots = 0 != args.options.bots;
    if (!WriteTextFile(settingsFile, AfxVrSettings::Serialize(settings))) {
        Say("STOP  ", "Could not write to " + settingsDir + ". Unpack the zip somewhere you can write,"
                      " like a folder on your desktop, and not into Program Files.");
        return 1;
    }

    std::vector<std::string> playerFolders = PlayerCfgFolders();
    std::vector<WatchedFile> playerFiles = RememberPlayerFiles(playerFolders);
    if (!PrepareVideoFile(settingsCfg, playerFolders, settings)) {
        Say("note  ", "No CS2 video settings were found to start from; CS2 will pick its own."
                      " Start CS2 normally once if the picture looks wrong.");
    }
    if (!args.sizeGiven) AfxVrSettings::EyeSize(settings.resolution, args.options.width, args.options.height);
    Say("graphics  ", std::string(AfxVrSettings::PresetName(settings.preset)) + ", " + std::to_string(args.options.width)
        + " x " + std::to_string(args.options.height) + " per eye. Your normal CS2 settings are left alone.");

    // --- prepare ---
    int deployed = DeployConfigs(cfgSource, cs2.cfgDir);
    if (deployed <= 0) {
        Say("STOP  ", "Could not put the configs into " + cs2.cfgDir + " (from " + cfgSource + "). Without them"
                      " the game starts with no VR settings and no key layout.");
        return 1;
    }
    Say("", std::to_string(deployed) + " configs -> " + cs2.cfgDir);

    if ("watch" == args.command) {
        std::string note;
        if (!StageDemo(args.demo, cs2, args.options.demo, note)) { Say("STOP  ", note); return 1; }
        Say("", "demo: " + args.options.demo + (note.empty() ? "" : "  (" + note + ")"));
    }

    const bool match = "play" == args.command;
    if (match) {
        const GameMode & mode = *FindGameMode(args.options.mode);
        int players = args.options.players < 0 ? mode.players : args.options.players;
        if (!WriteTextFile(JoinPath(cs2.cfgDir, "match.cfg"), MatchConfig(mode, players, settings.bots))) {
            Say("STOP  ", "Could not write the match settings into " + cs2.cfgDir + ".");
            return 1;
        }
        if (std::string("range") == mode.name) Say("", "Practice range, in a room of its own");
        else Say("", std::string(mode.title) + " on " + args.options.map + (BotsIn(mode, settings.bots) ? ", filled up to " + std::to_string(players) + " players with bots" : std::string(", no bots")));
    }
    // The hook writes it anew right before the first picture: a start without a headset says nothing
    // about the graphics settings.
    DeleteFileW(Widen(startMark).c_str());

    // A fresh log, so what is read back afterwards belongs to this launch.
    DeleteFileW(Widen(cs2.consoleLog).c_str());

    std::map<std::wstring, std::wstring, CaseInsensitiveLess> env;
    if (machine.onLinux) { if (!runtimes.empty()) env[L"XR_RUNTIME_JSON"] = Widen(runtimes[0]); }
    else {
        env[L"AFXVR_RUNTIMES"] = Widen(RuntimeList(runtimes));
        env[L"AFXVR_RUNTIME_ACTIVE"] = Widen(activeRuntime);
        env[L"AFXVR_RUNTIME_GIVEN"] = Widen(givenRuntime);
    }
    env[L"AFXVR_AUTOSTART"] = args.autostart ? L"1" : L"0";
    env[L"USRLOCALCSGO"] = Widen(settingsDir);
    env[L"AFXVR_SETTINGS"] = Widen(settingsDir);
    env[L"AFXVR_MATCH"] = match ? L"1" : L"0";
    if (match) env[L"AFXVR_MATCH_PLAYERS"] = std::to_wstring(args.options.players < 0 ? FindGameMode(args.options.mode)->players : args.options.players);
    // The practice range's room, and that the bots of this match are not for the menu to change.
    env[L"AFXVR_RANGE"] = match && "range" == LowerAscii(args.options.mode) ? L"1" : match && FindGameMode(args.options.mode)->bots >= 0 ? L"2" : L"0";
    // Not for a match, a server or a demo: those have a map of their own on the way.
    env[L"AFXVR_MENU_ROOM"] = "menu" == args.command ? L"1" : L"0";
    // For the menu's own "Join my server", so nobody types a password with a headset on.
    env[L"AFXVR_SERVER_PASSWORD"] = Widen(args.options.password);
    // The hook's own DLLs (OpenEXR, the C++ runtime, the OpenXR loader) sit beside it, and
    // the game's folder is not where Windows looks for them.
    std::vector<wchar_t> environment = BuildEnvironment(env, Widen(hookDir));

    std::string gameArgs = BuildGameArgs(args.options);
    std::wstring commandLine = Widen(QuoteArg(cs2.exe) + " " + gameArgs);
    Say("", "cs2.exe " + WithoutPassword(gameArgs, args.options.password));
    printf("\n");

    // --- start, suspended; put the hook in; let it run ---
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION child = {};
    std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back(L'\0');

    // Its own process group and no share in this console: otherwise Ctrl+C pressed here, to
    // stop following the log, goes to the game as well and takes it down mid-session.
    if (!CreateProcessW(Widen(cs2.exe).c_str(), mutableCommandLine.data(), nullptr, nullptr, TRUE,
                        CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | CREATE_NEW_PROCESS_GROUP | DETACHED_PROCESS,
                        environment.data(), Widen(cs2.workingDir).c_str(), &startup, &child)) {
        Say("STOP  ", "Could not start cs2.exe: " + LastErrorText(GetLastError()));
        return 1;
    }

    std::string why;
    DWORD result = 0;
    bool injected = RemoteCall(child.hProcess, "SetDllDirectoryW", Widen(hookDir), result, why)
                 && RemoteCall(child.hProcess, "LoadLibraryW", Widen(hookDll), result, why);
    if (injected && 0 == result) {
        injected = false;
        why = "the game could not load the hook (LoadLibraryW returned nothing). A missing DLL beside it,"
              " or antivirus holding it back, are the usual reasons.";
    }
    if (!injected) {
        // It has not run a single instruction of its own; ending it costs nothing.
        TerminateProcess(child.hProcess, 1);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        Say("STOP  ", "The hook did not go in: " + why);
        return 1;
    }

    ResumeThread(child.hThread);
    Say("", "CS2 is starting with the hook in it.");
    // The window and Linux stay until the game is gone, and go on telling where the headset is.
    std::thread follower;
    if (args.follow && (fromWindow || OnLinux())) follower = std::thread(FollowLog, cs2.consoleLog, child.hProcess, 240, true);
    else if (args.follow) FollowLog(cs2.consoleLog, child.hProcess, 240, false);

    // Stay, and be the one thing the person in the headset can be helped with.
    //
    // A headset session can end without the game ending, and not every end is one that the hook
    // comes back from by itself. Without this the only way back is a keypress into a window whose
    // console cannot be reached, or somebody writing to the named pipe by hand - which is
    // exactly what had to be done, twice, on the day this was first worn. Nobody who
    // downloaded a zip could have done either.
    //
    // So the program does not exit. Whoever is helping - and there usually is somebody,
    // because a headset makes you dependent on the room - has a key for it.
    if (HaveConsoleInput()) {
        printf("\n  The game is running. This window is now the remote control:\n\n"
               "    r  put the picture back in the headset  (mirv_vr_xr start)\n"
               "    s  stop the headset session, leave the game running\n"
               "    c  type a console command straight into the game\n"
               "    q  leave the game running and close this window\n\n");
        for (;;) {
            if (WAIT_OBJECT_0 == WaitForSingleObject(child.hProcess, 0)) {
                Say("", "CS2 has exited.");
                break;
            }
            printf("  > ");
            fflush(stdout);

            char line[512] = "";
            if (!fgets(line, sizeof(line), stdin)) break;
            std::string answer(line);
            while (!answer.empty() && ('\n' == answer.back() || '\r' == answer.back())) answer.pop_back();

            std::string command;
            if ("r" == answer || "R" == answer)      command = "mirv_vr_xr start";
            else if ("s" == answer || "S" == answer) command = "mirv_vr_xr stop";
            else if ("q" == answer || "Q" == answer) break;
            else if ("c" == answer || "C" == answer) {
                printf("  command: ");
                fflush(stdout);
                char typed[512] = "";
                if (!fgets(typed, sizeof(typed), stdin)) break;
                command = typed;
                while (!command.empty() && ('\n' == command.back() || '\r' == command.back())) command.pop_back();
            } else if (!answer.empty()) {
                command = answer;   // anything else is a console command; no reason to refuse it
            }

            if (command.empty()) continue;
            std::string refused;
            if (SendToSession(command, refused)) {
                Say("  sent  ", command + "   (the answer is in console.log)");
            } else {
                Say("  no    ", refused);
            }
        }
    }

    // Steam takes the game for closed when this program ends, and nobody can type into it. The
    // window that cs2vr-linux.sh runs in leaves what was typed there in a file.
    if (OnLinux()) FollowOrders(JoinPath(JoinPath(settingsDir, "linux"), "orders.txt"), child.hProcess);

    // In a console not waited for: closing it early leaves the game running, and the settings it
    // uses are not the player's own anyway. The mod's window shows how the game is, so for that
    // this one stays until the end.
    const bool ended = WAIT_OBJECT_0 == WaitForSingleObject(child.hProcess, fromWindow ? INFINITE : 0);
    if (follower.joinable()) follower.join();
    if (ended) {
        PutPlayerFilesBack(playerFiles);
        DWORD how = 0;
        bool shots = false;
        const bool crashed = GetExitCodeProcess(child.hProcess, &how) && WasCrash(how);
        if (FileExists(shotsMark)) {
            DeleteFileW(Widen(shotsMark).c_str());
            if (crashed) {
                std::string text;
                ReadTextFile(settingsFile, text);
                AfxVrSettings::Settings after = AfxVrSettings::Parse(text);
                after.gunShots = false;
                WriteTextFile(settingsFile, AfxVrSettings::Serialize(after));
                WriteTextFile(shotsOff, "");
                shots = true;
            }
        }
        if (crashed) {
            char number[16];
            snprintf(number, sizeof(number), "0x%08lx", (unsigned long)how);
            Say("STOP  ", std::string("CS2 crashed (") + number + (shots
                ? ") while your shots started at the barrel, so that is off now. Copy a report in the mod's window and send it."
                : "). If it does that again, copy a report in the mod's window and send it."));
        }
    }

    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return 0;
}
