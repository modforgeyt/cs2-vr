// Tests for WindowLogic.h, and that window/starter.html offers what the mod has.
#include <fstream>
#include <sstream>
#include <map>
#include "check.h"
#include "../tools/launcher/WindowLogic.h"
#include "../tools/launcher/MapBadges.h"
#include "../src/AfxHookSource2/MirvVrVersion.h"

using namespace Cs2VrLauncher;

#ifndef STARTER_HTML
#define STARTER_HTML "../window/starter.html"
#endif

static void TestJson() {
    check::Case("one flat object, and nothing else");
    std::map<std::string, std::string> m;
    CHECK(ReadFlatJson("{}", m) && m.empty());
    CHECK(ReadFlatJson(" {\"a\" : \"b\\\"c\\\\\", \"n\":-12 ,\"t\":true,\"f\":false}\n", m) && 4 == m.size() && "b\"c\\" == m["a"] && "-12" == m["n"] && "1" == m["t"] && "0" == m["f"]);
    const char * const bad[] = { "", "{", "[]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{\"a\":1}x", "{\"a\":{}}", "{\"a\":[1]}", "{\"a\":null}", "{\"a\":1.5}", "{\"a\":\"b}", "{\"a\":\"\\u0041\"}", "{\"a\":\"\n\"}", "{\"a\":12345678901}", "{a:1}", "{\"a\":-}" };
    for (const char * b : bad) CHECK(!ReadFlatJson(b, m));
    CHECK("\"a\\\"b\\\\c\\nd e\"" == JsonText("a\"b\\c\nd\x01" "e"));
}

static void TestHttp() {
    check::Case("a request, whole or in pieces, and what is none");
    const std::string whole = "POST /api/state HTTP/1.1\r\nHost: 127.0.0.1:5000\r\nX-Key:  k \r\nContent-Length: 2\r\n\r\n{}";
    WebRequest r;
    for (size_t n = 0; n < whole.size(); n++) CHECK(0 == ReadRequest(whole.substr(0, n), r));
    CHECK(1 == ReadRequest(whole, r) && "POST" == r.method && "/api/state" == r.path && "k" == r.headers["x-key"] && "{}" == r.body);
    CHECK(-1 == ReadRequest("hello\r\n\r\n", r));
    CHECK(-1 == ReadRequest("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n", r));
    CHECK(-1 == ReadRequest("POST / HTTP/1.1\r\nContent-Length: 99999\r\n\r\n", r));
    CHECK(-1 == ReadRequest("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n", r));
    CHECK(-1 == ReadRequest("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", r));
    CHECK(-1 == ReadRequest(std::string(20000, 'a'), r));

    check::Case("only the page that was opened gets an answer");
    r = WebRequest();
    CHECK(!FromOurPage(r, 5000));
    r.headers["host"] = "127.0.0.1:5000"; CHECK(FromOurPage(r, 5000) && !FromOurPage(r, 5001));
    r.headers["origin"] = "http://127.0.0.1:5000"; CHECK(FromOurPage(r, 5000));
    r.headers["origin"] = "https://example.com"; CHECK(!FromOurPage(r, 5000));
    r.headers.erase("origin"); r.headers["host"] = "example.com:5000"; CHECK(!FromOurPage(r, 5000));      // a name that was pointed here
    CHECK(SameText("abc", "abc") && !SameText("abc", "abd") && !SameText("", "") && !SameText("a", "ab"));
    const std::string a = WebAnswer(200, "text/html", "hi", "n1");
    CHECK(0 == a.find("HTTP/1.0 200 OK\r\n") && std::string::npos != a.find("Content-Length: 2\r\n") && std::string::npos != a.find("script-src 'nonce-n1'") && a.size() - 2 == a.find("hi"));
    CHECK(std::string::npos == WebAnswer(200, "application/json", "{}", "").find("script-src"));
}

static void TestPresses() {
    check::Case("what is pressed becomes words that a person could have typed, and nothing else");
    std::map<std::string, std::string> m;
    CHECK(!WordsFor(m).why.empty());
    m["what"] = "play"; m["mode"] = "wingman"; m["map"] = "de_nuke"; m["bots"] = "0";
    CHECK((std::vector<std::string>{ "play", "de_nuke", "--mode", "wingman", "--no-bots" }) == WordsFor(m).words);
    m["bots"] = "1"; CHECK(4 == WordsFor(m).words.size());
    m["map"] = "de_nuke;quit"; CHECK(!WordsFor(m).why.empty() && WordsFor(m).words.empty());
    m["map"] = "de_nuke"; m["mode"] = "retakes"; CHECK(!WordsFor(m).why.empty());
    m.clear(); m["what"] = "join"; m["server"] = "192.168.1.20"; m["password"] = "abc_1";
    CHECK(2 == WordsFor(m).words.size() && "192.168.1.20:27015" == WordsFor(m).words[1] && "abc_1" == WordsFor(m).password);
    m["password"] = "a b"; CHECK(!WordsFor(m).why.empty() && WordsFor(m).password.empty());
    m["password"] = ""; m["server"] = "--game-args x"; CHECK(!WordsFor(m).why.empty());
    m.clear(); m["what"] = "menu"; CHECK(1 == WordsFor(m).words.size());

    check::Case("settings: the page's own are taken over, the rest stays");
    AfxVrSettings::Settings s;
    s.server = "10.0.0.5:27015"; s.beltDown = 70; s.eyes = 165;
    std::map<std::string, std::string> set = { { "preset", "3" }, { "resolution", "70" }, { "bots", "0" }, { "beltDown", "40" }, { "server", "1.2.3.4" }, { "msaa", "2\nserver=1.1.1.1" }, { "shadows", "99" } };
    const AfxVrSettings::Settings t = WithChoices(s, set);
    CHECK(70 == t.resolution && !t.bots && 70 == t.beltDown && 165 == t.eyes && s.server == t.server && 4 == t.msaa && 3 == t.shadows);
    const std::string all = "\n" + AfxVrSettings::Serialize(s);
    for (const std::string & key : PageSettings()) CHECK(std::string::npos != all.find("\n" + key + "="));
}

static std::string After(const std::string & text, const std::string & what, char end) {
    const size_t at = text.find(what);
    if (std::string::npos == at) return std::string();
    return text.substr(at + what.size(), text.find(end, at + what.size()) - at - what.size());
}

static void TestPage() {
    check::Case("the page offers the mod's own modes, maps, presets and settings");
    std::ifstream f(STARTER_HTML, std::ios::binary);
    std::ostringstream all; all << f.rdbuf();
    const std::string page = all.str();
    CHECK(page.size() > 5000);
    const std::string usual = After(page, "const USUAL='", '\'');
    size_t at = page.find("const MODES=");
    for (const GameMode & mode : GameModes()) {
        const size_t here = page.find(std::string("['") + mode.name + "','" + mode.title + "'", at);
        CHECK(std::string::npos != here);
        const std::string own = After(page.substr(page.find("const MAPS=")), std::string(mode.name) + ":", ',');
        CHECK(("USUAL" == own.substr(0, 5) ? usual : After(own, "'", '\'')) == mode.maps);
    }
    for (int p = 0; p < 3; p++) {
        AfxVrSettings::Settings s;
        AfxVrSettings::ApplyPreset(s, p);
        char row[200];
        snprintf(row, sizeof(row), "{resolution:%d,msaa:%d,shadows:%d,textures:%d,particles:%d,occlusion:%d,shaders:%d,gear:%d}", s.resolution, s.msaa, s.shadows, s.textures, s.particles, s.occlusion, s.shaders, s.gear);
        CHECK(std::string::npos != page.find(row));
    }
    for (const std::string & key : PageSettings()) CHECK(std::string::npos != page.find("['" + key + "'") || "preset" == key || "bots" == key);
    CHECK(std::string::npos == page.find("src=") && std::string::npos == page.find("http://") && std::string::npos == page.find("https://") && std::string::npos != page.find("/*FONTS*/") && std::string::npos == page.find("innerHTML"));
}

// A small pak01 as CS2's are: the list with one file in it, the others in pak01_000.vpk.
static void TestBadges() {
    check::Case("the badges of the maps out of the installed game, and nothing out of a broken one");
    const auto number = [](uint32_t v, int bytes) { std::string s; for (int i = 0; i < bytes; i++) s += (char)(v >> (8 * i)); return s; };
    const std::string svg1 = "<svg viewBox=\"0 0 8 8\"><path d=\"M0 0h8v8z\"/></svg>", svg2 = "<svg>two</svg>", body = std::string("\1\0junk", 6) + svg1 + std::string("\0\0", 2);
    std::string data = "other" + body + svg2;
    const auto file = [&](const std::string & name, const std::string & early, int archive, uint32_t at, uint32_t size) {
        return name + '\0' + number(0, 4) + number((uint32_t)early.size(), 2) + number((uint32_t)archive, 2) + number(at, 4) + number(size, 4) + number(0xffff, 2) + early;
    };
    const std::string z(1, '\0');
    const std::string tree = "txt" + z + " " + z + file("readme", "hi", 0x7fff, 0, 0) + z + z
        + "vsvg_c" + z + "panorama/images/hud" + z + file("map_icon_no", "", 0, 5, 9) + z
        + "panorama/images/map_icons" + z + file("map_icon_de_dust2", "", 0, 5, (uint32_t)body.size()) + file("map_icon_cs_office", svg2.substr(0, 4), 0, 5 + (uint32_t)body.size() + 4, (uint32_t)svg2.size() - 4)
        + file("map_icon_de_gone", "", 7, 0, 9) + file("map_icon_de_far", "", 0, 9999999, 9) + file("map_icon_de_huge", "", 0, 0, 0x7fffffff) + file("de_nuke", "", 0, 5, 40) + z + z + z;
    const auto put = [](const char * name, const std::string & s) { std::ofstream(name, std::ios::binary).write(s.data(), (std::streamsize)s.size()); };
    const auto open = [](const std::string & path) { return std::ifstream(path.c_str(), std::ios::binary); };
    const std::string whole = number(0x55aa1234, 4) + number(2, 4) + number((uint32_t)tree.size(), 4) + std::string(16, '\0') + tree;
    put("pak01_000.vpk", data); put("pak01_dir.vpk", whole);
    const auto found = MapBadges(".", open);
    CHECK(2 == found.size() && found.count("de_dust2") && svg1 == found.at("de_dust2") && found.count("cs_office") && svg2 == found.at("cs_office"));
    // Cut off anywhere, or with one byte wrong, it is still read without a fall.
    for (size_t n = 0; n < whole.size(); n += 3) { put("pak01_dir.vpk", whole.substr(0, n)); CHECK(MapBadges(".", open).size() <= 2); }
    srand(3);
    for (int n = 0; n < 400; n++) { std::string bad = whole; bad[12 + (size_t)rand() % (bad.size() - 12)] = (char)rand(); put("pak01_dir.vpk", bad); CHECK(MapBadges(".", open).size() <= 5); }
    remove("pak01_dir.vpk"); remove("pak01_000.vpk");
    CHECK(MapBadges(".", open).empty());
}

static void TestReport() {
    check::Case("a report says what went wrong, and not who or where");
    CHECK("AFXVR: C:\\Users\\...\\Desktop\\cs2vr\\hook" == CleanLine("AFXVR: C:\\Users\\Some One\\Desktop\\cs2vr\\hook\r"));
    CHECK("Z:\\home\\...\\x and /home/.../y" == CleanLine("Z:\\home\\ann\\x and /home/ann/y"));
    CHECK("to (address), no" == CleanLine("to 192.168.1.20:27015, no") && "(address)" == CleanLine("10.0.0.5") && "from (address)." == CleanLine("from 1.2.3.4."));
    CHECK("HLAE 2.194.0, 1.5 m, 88.5/3.25" == CleanLine("HLAE 2.194.0, 1.5 m, 88.5/3.25") && "1.2.3.4.5" == CleanLine("1.2.3.4.5"));
    CHECK("cs2.exe +connect (address) -w 1" == CleanLine("cs2.exe +connect my.server.org:27015 -w 1") && "+connect (address)" == CleanLine("+connect a"));
    std::string log = "noise\n12/28 AFXVR: one\r\nSomebody connected\n";
    CHECK((std::vector<std::string>{ "AFXVR: one" }) == ModLines(log) && ModLines("").empty() && LastSpeed(log).empty());
    log += "AFXVR: speed: 71 of 90 frames a second. | game 3\nAFXVR: speed: 88 of 90 frames a second (lowest 80). | game 5.1 ms\nAFXVR: two";
    CHECK("88 of 90 frames a second (lowest 80)." == LastSpeed(log));
    for (int i = 0; i < 1000; i++) log += "\nAFXVR: line " + std::to_string(i);
    const std::vector<std::string> lines = ModLines(log);
    CHECK(401 == lines.size() && "AFXVR: one" == lines[0] && "AFXVR: line 999" == lines[400] && "... 604 more ..." == lines[150]);
    AfxVrSettings::Settings s; s.server = "10.0.0.5:27015"; s.menuSpot = "secret";
    const std::string text = ReportText("1.4.0", "2000955", "", "Windows 11, build 26100.", AfxVrSettings::Serialize(s), { "CS2  C:\\Users\\ann\\cs2.exe", "server    Ann's, on de_dust2", "  AFXVR: twice", "STOP  no" }, log);
    CHECK(0 == text.find("CS2 in VR 1.4.0, made for CS2 build 2000955. This CS2 is build unknown. Windows 11, build 26100.\n") && std::string::npos != text.find("resolution=100") && std::string::npos != text.find("STOP  no"));
    for (const char * no : { "10.0.0.5", "secret", "ann", "Ann", "twice", "Somebody" }) CHECK(std::string::npos == text.find(no));

    check::Case("a CS2 that is newer than the mod, and one that has crashed");
    CHECK(NewerCs2("", "2000955").empty() && NewerCs2("2000955", "2000955").empty() && std::string::npos != NewerCs2("2000999", "2000955").find("updated after") && std::string::npos != NewerCs2("2000900", "2000955").find("older"));
    CHECK(WasCrash(0xc0000005ul) && WasCrash(0xe06d7363ul) && !WasCrash(0) && !WasCrash(1) && !WasCrash(0xc000013aul) && !WasCrash(0xfffffffful));
    std::ifstream f(std::string(STARTER_HTML).substr(0, std::string(STARTER_HTML).size() - 4) + "py", std::ios::binary);
    std::ostringstream all; all << f.rdbuf();
    CHECK(std::string::npos != all.str().find("MADE_FOR = '" AFXVR_TESTED_CLIENT_VERSION "'"));
}

static void TestNoBots() {
    check::Case("no bots, in every mode");
    for (const GameMode & mode : GameModes()) {
        const std::string with = MatchConfig(mode, mode.players, true), without = MatchConfig(mode, mode.players, false);
        if (mode.bots >= 0) {
            // Nobody on the range and somebody to shoot at in the other, whatever the window says.
            CHECK(with == without && (0 != mode.bots) == (std::string::npos != with.find("bot_quota_mode fill\nbot_quota 10\n")) && (0 == mode.bots) == (std::string::npos != with.find("bot_kick all\n")));
            continue;
        }
        CHECK(std::string::npos != with.find("bot_quota_mode fill\nbot_quota " + std::to_string(mode.players) + "\n") && std::string::npos == with.find("bot_kick"));
        CHECK(std::string::npos != without.find("bot_quota 0\nbot_kick all\n") && std::string::npos == without.find("fill") && std::string::npos != without.find("mp_warmup_end"));
        CHECK(std::string::npos != without.find("mp_autoteambalance 0"));
    }
    check::Case("a server is no game that runs");
    CHECK(HasWord("\"C:\\cs2.exe\" -dedicated -port 27015", "-dedicated") && HasWord("cs2.exe \"-Dedicated\"", "-dedicated"));
    CHECK(!HasWord("cs2.exe -insecure +map de_dust2", "-dedicated") && !HasWord("cs2.exe -dedicatedx", "-dedicated"));
}

static void RunTests() { TestJson(); TestHttp(); TestPresses(); TestPage(); TestBadges(); TestReport(); TestNoBots(); }
CHECK_MAIN()
