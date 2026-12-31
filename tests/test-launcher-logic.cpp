// Tests for tools/launcher/LauncherLogic.h - the launcher's decisions, with no Windows,
// no Steam and no headset in them. Same harness and the same reason as test-mirv-vr-math:
// the part that can be checked at a desk should be, because the rest needs a Quest.

#include <string.h>

#include "check.h"
#include "../tools/launcher/LauncherLogic.h"
#include "../src/AfxHookSource2/MirvVrLink.h"

using namespace Cs2VrLauncher;

// The shape Steam writes, tabs and all, with a library that has CS2 and one that has not.
static const char * kLibraryFolders =
    "\"libraryfolders\"\n"
    "{\n"
    "\t\"0\"\n"
    "\t{\n"
    "\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n"
    "\t\t\"label\"\t\t\"\"\n"
    "\t\t\"contentid\"\t\t\"1234567890123456789\"\n"
    "\t\t\"apps\"\n"
    "\t\t{\n"
    "\t\t\t\"228980\"\t\t\"123456\"\n"
    "\t\t}\n"
    "\t}\n"
    "\t\"1\"\n"
    "\t{\n"
    "\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n"
    "\t\t\"label\"\t\t\"\"\n"
    "\t\t\"apps\"\n"
    "\t\t{\n"
    "\t\t\t\"730\"\t\t\"71589381210\"\n"
    "\t\t}\n"
    "\t}\n"
    "}\n";

static const char * kAppManifest =
    "\"AppState\"\n"
    "{\n"
    "\t\"appid\"\t\t\"730\"\n"
    "\t\"name\"\t\t\"Counter-Strike 2\"\n"
    "\t\"installdir\"\t\t\"Counter-Strike Global Offensive\"\n"
    "\t\"UserConfig\"\n"
    "\t{\n"
    "\t\t\"language\"\t\t\"english\"\n"
    "\t}\n"
    "}\n";

static void TestVdfValues() {
    check::Case("Steam's library list gives up its paths, unescaped");

    std::vector<std::string> paths = VdfValues(kLibraryFolders, "path");
    CHECK(2 == paths.size());
    if (2 == paths.size()) {
        CHECK_STR(paths[0].c_str(), "C:\\Program Files (x86)\\Steam");
        CHECK_STR(paths[1].c_str(), "D:\\SteamLibrary");
    }

    // The manifest's install directory is NOT the game's name, and that is the point of
    // reading it: CS2 still lives in a folder called Global Offensive.
    std::vector<std::string> dir = VdfValues(kAppManifest, "installdir");
    CHECK(1 == dir.size());
    if (1 == dir.size()) CHECK_STR(dir[0].c_str(), "Counter-Strike Global Offensive");

    // A key that opens a block has no value; the first key inside it is not its value.
    CHECK(VdfValues(kLibraryFolders, "apps").empty());
    CHECK(VdfValues(kAppManifest, "UserConfig").empty());
    CHECK(VdfValues(kLibraryFolders, "libraryfolders").empty());

    // An empty value is still a value.
    std::vector<std::string> labels = VdfValues(kLibraryFolders, "label");
    CHECK(2 == labels.size());
    if (2 == labels.size()) CHECK_STR(labels[0].c_str(), "");

    // Keys are matched whatever their case; Valve has not been consistent about it.
    CHECK(2 == VdfValues(kLibraryFolders, "PATH").size());

    // Comments, a quote inside a value, and a file that stops mid-string.
    CHECK_STR(VdfValues("// \"path\" \"nope\"\n\"path\" \"yes\"\n", "path")[0].c_str(), "yes");
    CHECK_STR(VdfValues("\"name\" \"say \\\"hi\\\"\"\n", "name")[0].c_str(), "say \"hi\"");
    CHECK(VdfValues("\"path\" \"C:\\\\unterminated", "path").size() <= 1);
    CHECK(VdfValues("", "path").empty());
}

static void TestInfValue() {
    check::Case("steam.inf says which build the game is");

    const char * inf = "ClientVersion=2000908\r\nServerVersion=2000908\r\nPatchVersion=1.41.8.1\r\nappID=730\r\n";
    CHECK_STR(InfValue(inf, "ClientVersion").c_str(), "2000908");
    CHECK_STR(InfValue(inf, "PatchVersion").c_str(), "1.41.8.1");
    CHECK_STR(InfValue(inf, "appID").c_str(), "730");

    // A key that is only the beginning of another key is not that key.
    CHECK_STR(InfValue(inf, "Client").c_str(), "");
    CHECK_STR(InfValue(inf, "Missing").c_str(), "");
    CHECK_STR(InfValue("", "ClientVersion").c_str(), "");

    // No trailing newline on the last line.
    CHECK_STR(InfValue("A=1\nClientVersion=42", "ClientVersion").c_str(), "42");
}

static void TestPaths() {
    check::Case("everything inside a Steam library is found from two strings");

    Cs2Paths p = Cs2PathsIn("D:\\SteamLibrary", "Counter-Strike Global Offensive");
    CHECK_STR(p.exe.c_str(),
        "D:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\bin\\win64\\cs2.exe");
    CHECK_STR(p.steamInf.c_str(),
        "D:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo\\steam.inf");
    // The one directory this project writes to inside Valve's tree, and it is its own.
    CHECK_STR(p.cfgDir.c_str(),
        "D:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo\\cfg\\cs2vr");

    // A library path that already ends in a separator does not get a second one.
    CHECK_STR(Cs2PathsIn("E:\\", "X").root.c_str(), "E:\\steamapps\\common\\X");
    CHECK_STR(JoinPath("", "a").c_str(), "a");
    CHECK_STR(JoinPath("a", "").c_str(), "a");
}

static void TestCheckBuild() {
    check::Case("a game update is said in words, before anything is launched");

    BuildCheck same = CheckBuild("ClientVersion=2000908\n", "2000908");
    CHECK(kBuildMatches == same.verdict);

    BuildCheck other = CheckBuild("ClientVersion=2000915\n", "2000908");
    CHECK(kBuildDiffers == other.verdict);
    CHECK_STR(other.installed.c_str(), "2000915");
    // Both numbers are in the sentence: that is what somebody pastes into an issue.
    CHECK(std::string::npos != other.message.find("2000915"));
    CHECK(std::string::npos != other.message.find("2000908"));

    BuildCheck unknown = CheckBuild("", "2000908");
    CHECK(kBuildUnknown == unknown.verdict);
    CHECK(std::string::npos != unknown.message.find("2000908"));
}

static void TestRuntimes() {
    check::Case("the VR programs on the PC are all handed over, and one of them alone when asked by name");

    std::vector<std::string> both;
    both.push_back("D:\\SteamLibrary\\steamapps\\common\\SteamVR\\steamxr_win64.json");
    both.push_back("C:\\Program Files\\Meta Horizon\\Support\\oculus-runtime\\oculus_openxr_64.json");
    CHECK_STR(RuntimeByName(both, "steamvr").c_str(), both[0].c_str());
    CHECK_STR(RuntimeByName(both, "meta").c_str(), both[1].c_str());
    CHECK_STR(RuntimeByName(both, "oculus").c_str(), both[1].c_str());
    // Asked for something that is not installed, or for a file: not guessed.
    CHECK_STR(RuntimeByName(std::vector<std::string>(1, both[0]), "meta").c_str(), "");
    CHECK_STR(RuntimeByName(both, "C:\\oculus.json").c_str(), "");
    CHECK_STR(RuntimeByName(both, "").c_str(), "");
    // The hook reads the same ones back.
    both.push_back("");
    both.push_back("C:\\a|b.json");
    const std::vector<std::string> read = AfxVrLink::Split(RuntimeList(both));
    CHECK(2 == read.size() && read[0] == both[0] && read[1] == both[1]);
    CHECK_STR(RuntimeList(std::vector<std::string>()).c_str(), "");

    CHECK(IsSteamVrRuntime("E:\\games\\SteamVR\\SteamXR_win64.json"));
    // A Meta runtime inside a folder called Steam is still Meta's.
    CHECK(!IsSteamVrRuntime("D:\\Steam\\oculus_openxr_64.json"));
}

static void TestHeadsetWords() {
    check::Case("what the hook says of the headset, in the window's words");
    Headset h;
    CHECK(HeadsetWords("  AFXVR: headset: none yet. Connect it, and the picture comes by itself.", h));
    CHECK_STR(h.title.c_str(), "Waiting for a headset");
    CHECK(HeadsetWords("AFXVR: headset: found over Quest Link.\r", h));
    CHECK_STR(h.title.c_str(), "Headset found");
    CHECK_STR(h.text.c_str(), "Connected over Quest Link. Put it on.");
    CHECK(HeadsetWords("AFXVR: headset: on, through SteamVR.", h));
    CHECK_STR(h.title.c_str(), "You're in VR");
    CHECK_STR(h.text.c_str(), "Connected through SteamVR.");
    CHECK(HeadsetWords("AFXVR: headset: gone. The picture comes back by itself.", h));
    CHECK_STR(h.title.c_str(), "The headset is gone");
    CHECK(HeadsetWords("AFXVR: headset: held up by Quest Link.", h));
    CHECK_STR(h.title.c_str(), "Waiting for Quest Link");
    CHECK(HeadsetWords("AFXVR: headset: closed.", h));
    CHECK(!HeadsetWords("AFXVR: headset: something new.", h) && !HeadsetWords("AFXVR: submitting frames to the headset.", h) && !HeadsetWords("", h));
}

static void TestServer() {
    check::Case("a server address is an address and nothing else");

    ServerAddress a;
    CHECK(ParseServerAddress("192.168.1.20", a) && 27015 == a.port);
    CHECK_STR(a.Text().c_str(), "192.168.1.20:27015");
    CHECK(ParseServerAddress("my-pc.example.net:27016", a));
    CHECK_STR(a.Text().c_str(), "my-pc.example.net:27016");

    const char * bad[] = {
        "", ":27015", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:65536", "1.2.3.4:99999999999", "1.2.3.4:27015;quit",
        "1.2.3.4 +exec x", "1.2.3.4;quit", "1.2.3.4\"", "-insecure", "a..b", ".a", "a.", "1.2.3.4:27015:1",
        "[::1]:27015", "=[A:1:2:3]", "a\nquit", "+connect", "...", "1.2.3.4:27 15", "1.2.3.4:-1",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) CHECK(!ParseServerAddress(bad[i], a));

    CHECK(IsPlainPassword("") && IsPlainPassword("Gr3g_vr-night.1"));
    CHECK(!IsPlainPassword("two words") && !IsPlainPassword("x;quit") && !IsPlainPassword("x\"y"));
    CHECK(!IsPlainPassword("-secure") && !IsPlainPassword(std::string(65, 'a')));

    LaunchOptions o;
    o.server = "192.168.1.20:27016"; o.password = "hunter2";
    std::string line = BuildGameArgs(o);
    CHECK(0 == line.find("-insecure"));
    CHECK(std::string::npos != line.find("+password hunter2 +connect 192.168.1.20:27016"));
    CHECK(std::string::npos == line.find("+map"));
    CHECK(std::string::npos == WithoutPassword(line, o.password).find("hunter2"));
    o.server = "1.2.3.4;quit";
    CHECK(std::string::npos == BuildGameArgs(o).find("connect"));
    CHECK(std::string::npos == BuildGameArgs(o).find("quit"));
    o.server = "1.2.3.4"; o.password = "x +exec y";
    CHECK(std::string::npos == BuildGameArgs(o).find("exec y"));
}

static void TestServerInfo() {
    check::Case("what a server says about itself is read without trusting it");

    std::string reply("\xFF\xFF\xFF\xFF" "I" "\x11", 6);
    reply += std::string("Greg's server") + '\0' + "de_dust2" + '\0' + "csgo" + '\0' + "Counter-Strike 2" + '\0';
    std::string tail("\xDA\x02" "\x03\x0A\x06" "dw" "\x01\x00", 9);
    ServerInfo i = ParseServerInfo(reply + tail);
    CHECK(i.valid && i.password && !i.vac);
    CHECK_STR(i.name.c_str(), "Greg's server");
    CHECK_STR(i.map.c_str(), "de_dust2");
    CHECK(3 == i.players && 10 == i.maxPlayers && 6 == i.bots);

    tail[8] = 1;
    CHECK(ParseServerInfo(reply + tail).vac);

    // Cut off anywhere, it is not an answer; and nothing is read past the end.
    std::string whole = reply + tail;
    for (size_t n = 0; n < whole.size(); n++) CHECK(!ParseServerInfo(whole.substr(0, n)).valid);

    std::string challenge;
    CHECK(IsServerChallenge(std::string("\xFF\xFF\xFF\xFF" "A" "\x01\x02\x03\x04", 9), challenge) && 4 == challenge.size());
    CHECK(!IsServerChallenge(std::string("\xFF\xFF\xFF\xFF" "A" "\x01", 6), challenge));
    CHECK(25 == ServerInfoRequest("").size() && 29 == ServerInfoRequest("abcd").size());

    std::string rude = std::string("\xFF\xFF\xFF\xFF" "I" "\x11", 6) + "a\x1b[2Jb" + '\0' + "m" + '\0' + "c" + '\0' + "g" + '\0' + tail;
    CHECK(std::string::npos == ParseServerInfo(rude).name.find('\x1b'));
}

static void TestMatchConfig() {
    check::Case("a match with bots: no cheats, no random spread, the mode that was asked for");
    const auto has = [](const std::string & c, const char * line) { return std::string::npos != c.find(line); };

    CHECK(nullptr != FindGameMode("Competitive") && nullptr == FindGameMode("competitive;quit"));
    for (size_t i = 0; i < GameModes().size(); i++) {
        std::string c = MatchConfig(GameModes()[i], GameModes()[i].players);
        // Off first in every one of them, and on only in the two that are for practice alone.
        const bool alone = std::string("range") == GameModes()[i].name || std::string("stillbots") == GameModes()[i].name;
        CHECK(c.find("sv_cheats ") == c.find("sv_cheats 0\n") && alone == (c.rfind("sv_cheats ") == c.rfind("sv_cheats 1\n")));
        CHECK(alone == has(c, "sv_infinite_ammo 2\n") && alone == has(c, "mp_ignore_round_win_conditions 1\n") && alone == !has(c, "mp_teammates_are_enemies 0\n"));
        CHECK((std::string("stillbots") == GameModes()[i].name) == (has(c, "bot_stop 1\n") && has(c, "bot_dont_shoot 1\n") && has(c, "mp_teammates_are_enemies 1\n")));
        CHECK(alone == (GameModes()[i].bots >= 0));
        // The two modes that never run out are told to.
        const bool endless = std::string("deathmatch") == GameModes()[i].name || std::string("armsrace") == GameModes()[i].name;
        CHECK(endless == (std::string::npos != c.find("sv_cheats 1\nsv_infinite_ammo 0\nsv_cheats 0\n")));
        CHECK(std::string::npos != c.find("weapon_accuracy_nospread 1\n"));
        std::vector<std::string> maps = MapsOf(GameModes()[i]);
        CHECK(maps.size() >= 4 || (1 == maps.size() && std::string("range") == GameModes()[i].name));
        for (size_t m = 0; m < maps.size(); m++) CHECK(IsPlainMapName(maps[m]) && '_' == maps[m][2]);
        LaunchOptions o; o.map = maps[0]; o.mode = GameModes()[i].name;
        CHECK(std::string::npos != BuildGameArgs(o).find("+game_type " + std::to_string(GameModes()[i].type)
            + " +game_mode " + std::to_string(GameModes()[i].mode) + " "));
    }
    CHECK(std::string::npos != MatchConfig(GameModes()[0], 500).find("bot_quota 20\n"));
    CHECK(std::string::npos != MatchConfig(GameModes()[0], -5).find("bot_quota 0\n"));
}

static void TestBuildGameArgs() {
    check::Case("there is no command line without -insecure, a size and a frame cap");

    LaunchOptions menu;
    std::string a = BuildGameArgs(menu);
    CHECK(std::string::npos != a.find("-insecure"));
    CHECK(std::string::npos != a.find("-w 2016"));
    CHECK(std::string::npos != a.find("-h 2240"));
    CHECK(std::string::npos != a.find("+fps_max 200"));
    CHECK(std::string::npos != a.find("-condebug"));
    CHECK(std::string::npos != a.find("+exec cs2vr/vr"));
    CHECK(std::string::npos == a.find("+playdemo"));

    // Nonsense sizes and caps do not reach the game; an uncapped or unsized launch is how
    // two separate evenings were lost.
    LaunchOptions bad; bad.width = 0; bad.height = -5; bad.fpsMax = 0;
    std::string b = BuildGameArgs(bad);
    CHECK(std::string::npos != b.find("-w 2016"));
    CHECK(std::string::npos != b.find("-h 2240"));
    CHECK(std::string::npos != b.find("+fps_max 200"));

    LaunchOptions demo; demo.demo = "my demos\\final map.dem"; demo.width = 2064; demo.height = 2208;
    std::string d = BuildGameArgs(demo);
    CHECK(std::string::npos != d.find("+playdemo \"my demos\\final map.dem\""));
    CHECK(std::string::npos != d.find("-w 2064"));

    // An offline game with bots: there is no console in a worn launch to type this into.
    LaunchOptions play; play.map = "de_inferno";
    std::string p = BuildGameArgs(play);
    CHECK(std::string::npos != p.find("+sv_lan 1"));
    CHECK(std::string::npos != p.find("+exec cs2vr/match"));
    CHECK(std::string::npos != p.find("+map de_inferno"));
    CHECK(std::string::npos == p.find("+playdemo"));
    // +map has to come last of these: the settings before it are what the map loads with.
    CHECK(p.find("+sv_lan 1") < p.find("+map de_inferno"));

    // A demo wins over a map if somebody manages to give both.
    LaunchOptions both; both.map = "de_inferno"; both.demo = "x.dem";
    CHECK(std::string::npos == BuildGameArgs(both).find("+map"));

    // A "map name" with a semicolon or a space in it is a second command, not a map.
    CHECK(IsPlainMapName("de_inferno"));
    CHECK(IsPlainMapName("workshop/123456789/aim_map-v2"));
    CHECK(!IsPlainMapName(""));
    CHECK(!IsPlainMapName("de_inferno;quit"));
    CHECK(!IsPlainMapName("de_inferno +connect 1.2.3.4"));
    CHECK(!IsPlainMapName("\"de_inferno\""));
    LaunchOptions sly; sly.map = "de_dust2;connect 1.2.3.4";
    CHECK(std::string::npos == BuildGameArgs(sly).find("connect"));
    CHECK(std::string::npos == BuildGameArgs(sly).find("+map"));

    // Whatever a developer appends, -insecure is still there and still first.
    LaunchOptions extra; extra.extra = "-vulkan";
    std::string e = BuildGameArgs(extra);
    CHECK(0 == e.find("-insecure"));
    CHECK(std::string::npos != e.find(" -vulkan"));
    CHECK(ExtraArgsAllowed("-vulkan +cl_showfps 1") && !ExtraArgsAllowed("-Secure") && !ExtraArgsAllowed("-noinsecure"));
}

static void TestQuoteArg() {
    check::Case("an argument survives the trip through a Windows command line");

    CHECK_STR(QuoteArg("plain.dem").c_str(), "plain.dem");
    CHECK_STR(QuoteArg("two words.dem").c_str(), "\"two words.dem\"");
    CHECK_STR(QuoteArg("").c_str(), "\"\"");
    // A trailing backslash inside quotes has to be doubled or it eats the closing quote.
    CHECK_STR(QuoteArg("C:\\my demos\\").c_str(), "\"C:\\my demos\\\\\"");
    CHECK_STR(QuoteArg("say \"hi\"").c_str(), "\"say \\\"hi\\\"\"");
}

static void TestLinux() {
    check::Case("Linux paths, as Proton shows them");
    CHECK_STR(FromLinuxPath("/home/g/My Games/cs2vr").c_str(), "Z:\\home\\g\\My Games\\cs2vr");
    CHECK_STR(FromLinuxPath("/").c_str(), "Z:\\");
    CHECK_STR(FromLinuxPath("").c_str(), "");
    CHECK_STR(FromLinuxPath("D:\\Steam").c_str(), "D:\\Steam");

    check::Case("may it start on Linux");
    Machine m;
    m.onLinux = m.steamRunning = m.hookPresent = m.cs2Found = m.steamVrRunning = true;
    CHECK(Preflight(m, kProtonRuntime, false, false).empty());
    m.steamVrRunning = false;                              // Proton asks SteamVR before CS2 starts
    CHECK(1 == Preflight(m, kProtonRuntime, false, false).size() && Preflight(m, kProtonRuntime, false, true)[0].blocking);
    m.steamVrRunning = true;
    CHECK(1 == Preflight(m, "", false, false).size() && Preflight(m, "", false, false)[0].blocking);
    m.cs2Found = false;                                    // started by hand and not by the script
    CHECK(1 == Preflight(m, kProtonRuntime, false, false).size() && std::string::npos != Preflight(m, kProtonRuntime, false, false)[0].text.find("cs2vr-linux.sh"));
    CHECK(!IsSteamVrRuntime(kProtonRuntime) && !IsMetaRuntime(kProtonRuntime));

    check::Case("the graphics card a video file is from");
    CHECK_STR(CardOf("\"video.cfg\"\n{\n\t\"Version\"\t\t\"15\"\n\t\"VendorID\"\t\t\"4318\"\n\t\"DeviceID\"\t\t\"9988\"\n}").c_str(), "4318:9988");
    CHECK_STR(CardOf("\"video.cfg\"\n{\n\t\"VendorID\"\t\t\"4318\"\n}").c_str(), "");
    CHECK_STR(CardOf("").c_str(), "");
}

static void TestPreflight() {
    check::Case("each reason not to start is said, with why it matters");

    const std::string steam = "C:\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json";
    const std::string meta = "C:\\Meta\\oculus_openxr_64.json";
    Machine ready;
    ready.hookPresent = true; ready.cs2Found = true; ready.steamVrRunning = true; ready.steamRunning = true;
    CHECK(Preflight(ready, steam, false, false).empty());

    // Whatever else is running, and whether or not a headset is there: the hook finds it.
    Machine early = ready; early.steamVrRunning = false;
    CHECK(Preflight(ready, meta, false, false).empty() && Preflight(early, steam, false, false).empty() && Preflight(early, meta, false, false).empty());

    // Asked for by name, two runtimes fight over one headset. That stops the launch, unless somebody insists.
    std::vector<Problem> p = Preflight(ready, meta, true, false);
    CHECK(1 == p.size() && p[0].blocking);
    p = Preflight(ready, meta, true, true);
    CHECK(1 == p.size() && !p[0].blocking);
    CHECK(Preflight(ready, steam, true, false).empty() && Preflight(early, meta, true, false).empty());

    Machine running = ready; running.cs2Running = true;
    p = Preflight(running, steam, false, false);
    CHECK(1 == p.size() && p[0].blocking);

    Machine noHook = ready; noHook.hookPresent = false;
    p = Preflight(noHook, steam, false, false);
    CHECK(1 == p.size() && p[0].blocking);

    Machine noGame = ready; noGame.cs2Found = false;
    p = Preflight(noGame, steam, false, false);
    CHECK(1 == p.size() && p[0].blocking);

    Machine noSteam = ready; noSteam.steamRunning = false;
    p = Preflight(noSteam, steam, false, false);
    CHECK(1 == p.size() && p[0].blocking);

    // No runtime at all is a warning, not a refusal.
    p = Preflight(early, "", false, false);
    CHECK(1 == p.size() && !p[0].blocking);
}

static void TestPlainLine() {
    check::Case("a line of the log is shown and never obeyed");
    CHECK("AFXVR: a [2Jb" == PlainLine("AFXVR: a\x1b[2Jb"));
    CHECK("a b c" == PlainLine("a\tb\x7f" "c"));
    CHECK(400 == PlainLine(std::string(9000, 'x')).size());
}

static void RunTests() {
    TestPlainLine();
    TestVdfValues();
    TestInfValue();
    TestPaths();
    TestCheckBuild();
    TestRuntimes();
    TestHeadsetWords();
    TestServer();
    TestServerInfo();
    TestMatchConfig();
    TestBuildGameArgs();
    TestQuoteArg();
    TestPreflight();
    TestLinux();
}

CHECK_MAIN()
