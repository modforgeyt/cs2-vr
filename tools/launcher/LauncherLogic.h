#pragma once

// Everything the launcher decides, with nothing in it that needs Windows, Steam or a
// headset - so it is tested on any machine in seconds, the way MirvVrMath.h is. main.cpp
// does the registry, the processes and the injection; it asks this file what to make of
// what it found.

#include <string>
#include <vector>
#include <string.h>
#include <stdlib.h>

#include "../../src/AfxHookSource2/MirvVrSettings.h"

namespace Cs2VrLauncher {

// ---------------------------------------------------------------------------------
// Valve's text formats
// ---------------------------------------------------------------------------------

// Every value stored under `key` in a VDF/ACF document, in order of appearance.
//
// libraryfolders.vdf and appmanifest_*.acf are the same format: quoted keys and quoted
// values separated by whitespace, nested in braces, backslashes escaped. Nothing here
// cares about the nesting - a key is matched wherever it appears - because the two
// questions asked of these files ("which paths?", "which installdir?") do not need it,
// and a parser that understands less has less to get wrong when Valve adds a field.
inline std::vector<std::string> VdfValues(const std::string & text, const char * key) {
    std::vector<std::string> found;

    // Tokenise into quoted strings; braces and anything unquoted are skipped.
    std::vector<std::string> tokens;
    std::vector<bool> startsLine; // whether a token is the first on its line
    bool lineHasToken = false;

    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if ('\n' == c) { lineHasToken = false; continue; }
        if ('/' == c && i + 1 < text.size() && '/' == text[i + 1]) {
            while (i < text.size() && '\n' != text[i]) i++;
            lineHasToken = false;
            continue;
        }
        if ('"' != c) continue;

        std::string token;
        for (i++; i < text.size() && '"' != text[i]; i++) {
            if ('\\' == text[i] && i + 1 < text.size()) {
                char next = text[i + 1];
                if ('\\' == next || '"' == next) { token += next; i++; continue; }
                if ('n' == next) { token += '\n'; i++; continue; }
                if ('t' == next) { token += '\t'; i++; continue; }
            }
            token += text[i];
        }
        tokens.push_back(token);
        startsLine.push_back(!lineHasToken);
        lineHasToken = true;
    }

    // A value is the token after a key ON THE SAME LINE. A key that opens a block has
    // nothing after it on its line, and the next line's first token is a key, not a value.
    for (size_t i = 0; i + 1 < tokens.size(); i++) {
        if (!startsLine[i]) continue;
        if (startsLine[i + 1]) continue;
#ifdef _WIN32
        bool same = 0 == _stricmp(tokens[i].c_str(), key);
#else
        bool same = 0 == strcasecmp(tokens[i].c_str(), key);
#endif
        if (same) found.push_back(tokens[i + 1]);
    }
    return found;
}

// The value of `key` in steam.inf, which is plain `Key=Value` lines. Empty if absent.
inline std::string InfValue(const std::string & text, const char * key) {
    size_t keyLength = strlen(key);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (std::string::npos == end) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;

        while (!line.empty() && ('\r' == line.back() || ' ' == line.back() || '\t' == line.back())) line.pop_back();
        if (line.size() > keyLength && '=' == line[keyLength] && 0 == line.compare(0, keyLength, key)) {
            return line.substr(keyLength + 1);
        }
    }
    return std::string();
}

// ---------------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------------

inline std::string JoinPath(const std::string & a, const std::string & b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a[a.size() - 1];
    bool hasSeparator = ('\\' == last || '/' == last);
    return hasSeparator ? a + b : a + "\\" + b;
}

// Where things live inside one Steam library, given the installdir from the manifest.
struct Cs2Paths {
    std::string root;        // ...\steamapps\common\<installdir>
    std::string exe;         // ...\game\bin\win64\cs2.exe
    std::string workingDir;  // ...\game\bin\win64
    std::string csgo;        // ...\game\csgo
    std::string steamInf;    // ...\game\csgo\steam.inf
    std::string cfgDir;      // ...\game\csgo\cfg\cs2vr   <- we write here, and into
                             //    ...\game\csgo\cs2vr_demos when a demo has to be staged.
                             //    Those two and nothing else in Valve's tree; the uninstall
                             //    note in the install skill has to keep naming both.
    std::string consoleLog;  // ...\game\csgo\console.log
};

inline Cs2Paths Cs2PathsIn(const std::string & library, const std::string & installDir) {
    Cs2Paths p;
    p.root = JoinPath(JoinPath(JoinPath(library, "steamapps"), "common"), installDir);
    p.workingDir = JoinPath(JoinPath(JoinPath(p.root, "game"), "bin"), "win64");
    p.exe = JoinPath(p.workingDir, "cs2.exe");
    p.csgo = JoinPath(JoinPath(p.root, "game"), "csgo");
    p.steamInf = JoinPath(p.csgo, "steam.inf");
    p.cfgDir = JoinPath(JoinPath(p.csgo, "cfg"), "cs2vr");
    p.consoleLog = JoinPath(p.csgo, "console.log");
    return p;
}

// ---------------------------------------------------------------------------------
// The CS2 build
// ---------------------------------------------------------------------------------

enum BuildVerdict { kBuildMatches, kBuildDiffers, kBuildUnknown };

struct BuildCheck {
    BuildVerdict verdict;
    std::string installed;   // ClientVersion from steam.inf, empty if unreadable
    std::string message;     // one sentence for a person
};

// The hook writes into CS2's memory at offsets measured on one build. On another build it
// refuses to write and the headset shows a camera that ignores the head - which looks
// broken rather than out of date. So the difference is said in words, before launching.
inline BuildCheck CheckBuild(const std::string & steamInfText, const std::string & madeFor) {
    BuildCheck c;
    c.installed = InfValue(steamInfText, "ClientVersion");
    if (c.installed.empty()) {
        c.verdict = kBuildUnknown;
        c.message = "Could not read CS2's build number (steam.inf). This release was made for build "
                    + madeFor + ".";
    } else if (c.installed == madeFor) {
        c.verdict = kBuildMatches;
        c.message = "CS2 build " + c.installed + ", the one this release was made for.";
    } else {
        c.verdict = kBuildDiffers;
        c.message = "CS2 is build " + c.installed + " but this release was made for build " + madeFor
                    + ". The game has probably updated. The hook will refuse to move the camera if the"
                      " game's memory layout changed; look for a newer release.";
    }
    return c;
}

// The same for the window, where only the one answer matters to somebody who wants to play.
inline std::string NewerCs2(const std::string & installed, const std::string & madeFor) {
    if (installed.empty() || installed == madeFor) return std::string();
    return atoi(installed.c_str()) > atoi(madeFor.c_str())
        ? "CS2 was updated after this version of the mod was made. If VR does not work now, wait for the mod's next version."
        : "This CS2 is older than the one the mod was made for. Let Steam update CS2 first.";
}

// Whether a program that has ended was stopped by a fault of its own, by the number it left.
inline bool WasCrash(unsigned long code) {
    code &= 0xfffffffful;
    return 0xc000013aul != code && ((code >= 0xc0000000ul && code < 0xd0000000ul) || 0x80000003ul == code || 0xe06d7363ul == code);
}

// After a crash while shots started at the barrel: said once, and the next start has it off.
const char * const kShotsOff = "CS2 crashed while your shots started at the barrel, so that is off now. You can turn it on again in the settings.";

// Which graphics card a video file of CS2's was made on, or "" if it does not say. A folder
// that was carried to another PC brings the old PC's file with it, and CS2 throws away the
// video settings of a card that is not there.
inline std::string CardOf(const std::string & videoFile) {
    const std::vector<std::string> vendor = VdfValues(videoFile, "VendorID"), device = VdfValues(videoFile, "DeviceID");
    return vendor.empty() || device.empty() ? std::string() : vendor[0] + ":" + device[0];
}

// ---------------------------------------------------------------------------------
// The OpenXR runtime
// ---------------------------------------------------------------------------------

inline std::string LowerAscii(const std::string & text) {
    std::string lower;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        lower += (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    return lower;
}

inline bool IsSteamVrRuntime(const std::string & manifest) {
    return std::string::npos != LowerAscii(manifest).find("steamxr");
}

// What the hook says of the headset ("AFXVR: headset: ...", from MirvVrXrLink.inl), for the
// player: a few words for the top and a sentence below. window/starter.py has the same ones.
struct Headset { std::string title, text; };
inline bool HeadsetWords(const std::string & line, Headset & out) {
    const std::string mark = "AFXVR: headset: ";
    const size_t at = line.find(mark);
    if (std::string::npos == at) return false;
    std::string said = line.substr(at + mark.size());
    while (!said.empty() && (' ' == said.back() || '\r' == said.back() || '.' == said.back())) said.pop_back();
    const auto is = [&](const char * start) { return 0 == said.compare(0, strlen(start), start); };
    if (is("none yet")) out = { "Waiting for a headset", "Connect it, and the picture comes by itself." };
    else if (is("found ")) out = { "Headset found", "Connected " + said.substr(6) + ". Put it on." };
    else if (is("on, ")) out = { "You're in VR", "Connected " + said.substr(4) + "." };
    else if (is("gone")) out = { "The headset is gone", "Connect it again, and the picture comes back by itself." };
    else if (is("held up")) out = { "Waiting for Quest Link", "Open it in the headset. Stuck on the Meta logo? Restart the Quest and the PC, or use Steam Link." };
    else if (is("closed")) out = { "The picture is closed", "The button brings it back, and so does connecting the headset again." };
    else return false;
    return true;
}

// Proton's own OpenXR, which hands everything on to SteamVR on the Linux side.
const char * const kProtonRuntime = "C:\\openxr\\wineopenxr64.json";

// Proton shows the whole Linux disk as drive Z.
inline std::string FromLinuxPath(const std::string & path) {
    if (path.empty() || '/' != path[0]) return path;
    std::string out = "Z:" + path;
    for (size_t i = 0; i < out.size(); i++) if ('/' == out[i]) out[i] = '\\';
    return out;
}

inline bool IsMetaRuntime(const std::string & manifest) {
    return std::string::npos != LowerAscii(manifest).find("oculus");
}

// The runtime that was asked for by name (--runtime), out of the ones on the machine; "" when it is
// not there. Without that nothing is chosen here: the hook gets them all, and takes the one that has
// a headset in it at that moment. See MirvVrLink.h.
inline std::string RuntimeByName(const std::vector<std::string> & available, const std::string & wanted) {
    const bool meta = "meta" == wanted || "oculus" == wanted;
    if (!meta && "steamvr" != wanted) return std::string();
    for (const std::string & one : available) if (meta ? IsMetaRuntime(one) : IsSteamVrRuntime(one)) return one;
    return std::string();
}

// What the hook is handed: with '|' between them, which no path can hold.
inline std::string RuntimeList(const std::vector<std::string> & available) {
    std::string out;
    for (const std::string & one : available) if (!one.empty() && std::string::npos == one.find('|')) out += (out.empty() ? "" : "|") + one;
    return out;
}

// ---------------------------------------------------------------------------------
// A private server
// ---------------------------------------------------------------------------------

// The address and the password are checked by the same lines the hook uses.
using AfxVrSettings::ServerAddress;
using AfxVrSettings::ParseServerAddress;
using AfxVrSettings::IsPlainPassword;

// What a server says about itself when asked (Valve's A2S_INFO, the question every server
// browser asks).
struct ServerInfo {
    bool valid = false;
    std::string name, map;
    int players = 0, maxPlayers = 0, bots = 0;
    bool password = false;
    bool vac = false;
};

inline std::string ServerInfoRequest(const std::string & challenge) {
    std::string r("\xFF\xFF\xFF\xFF", 4);
    r += "TSource Engine Query";
    r += '\0';
    return r + challenge;
}

// A server may answer the first question with four bytes to repeat back.
inline bool IsServerChallenge(const std::string & reply, std::string & challenge) {
    if (reply.size() < 9 || 0 != reply.compare(0, 5, std::string("\xFF\xFF\xFF\xFF" "A", 5))) return false;
    challenge = reply.substr(5, 4);
    return true;
}

// Every read is checked against the end: this is a packet from somebody else's machine.
inline ServerInfo ParseServerInfo(const std::string & reply) {
    ServerInfo info;
    if (reply.size() < 6 || 0 != reply.compare(0, 5, std::string("\xFF\xFF\xFF\xFF" "I", 5))) return info;
    size_t at = 6;   // header, then one byte of protocol version

    std::string text[4];   // name, map, folder, game
    for (int i = 0; i < 4; i++) {
        size_t end = reply.find('\0', at);
        if (std::string::npos == end) return info;
        for (size_t c = at; c < end && text[i].size() < 64; c++) {
            // It is printed to a console: no control characters.
            unsigned char ch = (unsigned char)reply[c];
            text[i] += (ch < 32 || ch == 127) ? ' ' : (char)ch;
        }
        at = end + 1;
    }
    // appid (2), players, max, bots, type, system, visibility, vac
    if (reply.size() < at + 9) return info;
    info.name = text[0];
    info.map = text[1];
    info.players    = (unsigned char)reply[at + 2];
    info.maxPlayers = (unsigned char)reply[at + 3];
    info.bots       = (unsigned char)reply[at + 4];
    info.password   = 0 != reply[at + 7];
    info.vac        = 0 != reply[at + 8];
    info.valid = true;
    return info;
}

// ---------------------------------------------------------------------------------
// A match with bots
// ---------------------------------------------------------------------------------

struct GameMode {
    const char * name;      // what is typed
    const char * title;     // what is read
    int type, mode;         // CS2's own game_type and game_mode, out of its gamemodes.txt
    int players;            // bots fill the match up to this many, the player included
    const char * maps;      // the maps in the game that suit it, the usual one first
    int bots;               // 0 never, 1 always, -1 as the player has it
};

inline bool BotsIn(const GameMode & mode, bool wanted) { return mode.bots < 0 ? wanted : 0 != mode.bots; }

// Modes, numbers and maps as they are in CS2 build 2000955. "practice" is the game's empty
// custom mode with a long clock and plenty of money. "range" is the same with nobody in it, and the
// mod draws a room of its own over the map; in "stillbots" the bots only stand there.
#define CS2VR_USUAL_MAPS "de_dust2 de_mirage de_inferno de_nuke de_ancient de_anubis de_train de_overpass " \
                         "de_vertigo de_cache de_cbble de_ancient_night cs_office cs_italy"
inline const std::vector<GameMode> & GameModes() {
    static const std::vector<GameMode> modes = {
        { "casual",      "Casual",      0, 0, 10, CS2VR_USUAL_MAPS, -1 },
        { "competitive", "Competitive", 0, 1, 10, CS2VR_USUAL_MAPS, -1 },
        { "wingman",     "Wingman",     0, 2, 4,  "de_inferno de_nuke de_overpass de_vertigo de_cbble de_debris de_eldorado de_poseidon", -1 },
        { "deathmatch",  "Deathmatch",  1, 2, 10, CS2VR_USUAL_MAPS, -1 },
        { "armsrace",    "Arms Race",   1, 0, 10, "ar_baggage ar_shoots ar_pool_day ar_shoots_night", -1 },
        { "practice",    "Practice",    3, 0, 6,  CS2VR_USUAL_MAPS, -1 },
        { "range",       "Practice range", 3, 0, 1, "de_dust2", 0 },
        { "stillbots",   "Still bots",  3, 0, 10, CS2VR_USUAL_MAPS, 1 },
    };
    return modes;
}
#undef CS2VR_USUAL_MAPS

inline std::vector<std::string> MapsOf(const GameMode & mode) {
    std::vector<std::string> maps;
    std::string all = mode.maps;
    for (size_t at = 0; at < all.size(); ) {
        size_t end = all.find(' ', at);
        if (std::string::npos == end) end = all.size();
        maps.push_back(all.substr(at, end - at));
        at = end + 1;
    }
    return maps;
}

inline const GameMode * FindGameMode(const std::string & name) {
    const std::vector<GameMode> & modes = GameModes();
    std::string wanted = LowerAscii(name);
    for (size_t i = 0; i < modes.size(); i++) if (wanted == modes[i].name) return &modes[i];
    return nullptr;
}

// The settings of one bot match, written to cfg\cs2vr\match.cfg. The hook runs it again once
// the map is up, because the game's own mode file runs at map start and has its own opinion
// about bots and money.
inline std::string MatchConfig(const GameMode & mode, int players, bool bots = true) {
    if (players < 0) players = 0;
    if (players > 20) players = 20;
    bots = BotsIn(mode, bots);
    std::string c = "// Written by cs2vr.exe for this match.\n"
                    "sv_cheats 0\n"
                    "// Random spread off, for every player in the match: a shot goes where the gun\n"
                    "// points. The gun still climbs; CS2 has no setting for that.\n"
                    "weapon_accuracy_nospread 1\n"
                    "";
    if (bots) {
        c += "bot_quota_mode fill\nbot_quota " + std::to_string(players) + "\n";
    } else {
        // Nobody else at all, in any mode. Without these a match that waits for players would stay
        // in its warmup, and whoever is alone would be moved about to even the teams.
        c += "bot_quota_mode normal\nbot_quota 0\nbot_kick all\n"
             "mp_autoteambalance 0\nmp_limitteams 0\n"
             "mp_warmup_online_enabled 0\nmp_warmup_pausetimer 0\nmp_warmup_end\n";
    }
    // The game's own file ends a deathmatch after two minutes.
    if (std::string("deathmatch") == mode.name) c += "mp_timelimit 10\n";
    // Deathmatch and Arms Race come with magazines that never run out. CS2 keeps that setting
    // behind its cheat switch, which is on for as long as it takes to turn it off.
    if (std::string("deathmatch") == mode.name || std::string("armsrace") == mode.name)
        c += "sv_cheats 1\nsv_infinite_ammo 0\nsv_cheats 0\n";
    const bool range = std::string("range") == mode.name, still = std::string("stillbots") == mode.name;
    if (std::string("practice") == mode.name || range || still) {
        c += "bot_difficulty 0\n"
             "mp_autoteambalance 0\n"
             "mp_limitteams 0\n"
             "mp_freezetime 0\n"
             "mp_roundtime 60\n"
             "mp_roundtime_defuse 60\n"
             "mp_buytime 3600\n"
             "mp_buy_anywhere 1\n"
             "mp_startmoney 16000\n"
             "mp_maxmoney 16000\n"
             "mp_respawn_on_death_ct 1\n"
             "mp_respawn_on_death_t 1\n"
             "mp_warmup_end\n";
    }
    if (range || still) {
        // Practice that goes on for as long as somebody wants it: no round is won, nobody is sent
        // away for standing still, and spare ammo never ends, though a gun still has to be reloaded.
        // CS2 keeps that last one, and bots that only stand there, behind its cheat switch. It is on
        // in this match alone, which is the player's own and has nobody else in it: every other one
        // that is started here turns it off first.
        c += "mp_ignore_round_win_conditions 1\n"
             "mp_autokick 0\n"
             "mp_give_player_c4 0\n"
             "sv_cheats 1\n"
             "sv_infinite_ammo 2\n";
        // Every bot is somebody to shoot at, whichever side one is on.
        if (still) c += "bot_stop 1\nbot_dont_shoot 1\nmp_teammates_are_enemies 1\n";
    } else c += "mp_ignore_round_win_conditions 0\nmp_teammates_are_enemies 0\n";
    return c;
}

// ---------------------------------------------------------------------------------
// The command line
// ---------------------------------------------------------------------------------

struct LaunchOptions {
    int width = 2016;            // per eye: submission copies the back buffer, so the
    int height = 2240;           // window size IS the eye size. This is an Index at 100%.
    int fpsMax = 200;
    std::string demo;            // empty: stop at CS2's own menu
    std::string map;             // an offline game with bots on this map, instead of a demo
    std::string mode = "casual";
    int bots = -1;               // 0 or 1; -1: as the setting says
    int players = -1;            // bots fill up to this; -1: what suits the mode
    std::string server;          // or join this private server
    std::string password;
    std::string extra;           // appended verbatim, for whoever is developing
};

// A map name is typed by a person and ends up on a command line that the game splits on
// spaces and semicolons. Letters, digits, underscore, dash and slash (workshop maps) are
// all a map name needs; anything else is refused rather than quoted.
inline bool IsPlainMapName(const std::string & name) {
    if (name.empty() || name.size() > 96) return false;
    for (size_t i = 0; i < name.size(); i++) {
        char c = name[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
               || '_' == c || '-' == c || '/' == c;
        if (!ok) return false;
    }
    return true;
}

// Text for CS2's command line from --game-args. Development only, and it may not touch the
// one thing that is not a setting.
inline bool ExtraArgsAllowed(const std::string & extra) {
    return std::string::npos == LowerAscii(extra).find("secure");
}

// The command line as it may be shown or logged: everything but the password.
inline std::string WithoutPassword(const std::string & commandLine, const std::string & password) {
    if (password.empty()) return commandLine;
    std::string shown = commandLine;
    const std::string needle = " +password " + password;
    size_t at = shown.find(needle);
    if (std::string::npos != at) shown.replace(at, needle.size(), " +password ******");
    return shown;
}

// Quote one argument the way CommandLineToArgvW will undo.
inline std::string QuoteArg(const std::string & arg) {
    if (!arg.empty() && std::string::npos == arg.find_first_of(" \t\"")) return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (size_t i = 0; i < arg.size(); i++) {
        char c = arg[i];
        if ('\\' == c) { backslashes++; continue; }
        if ('"' == c) { out.append(backslashes * 2 + 1, '\\'); out += '"'; backslashes = 0; continue; }
        out.append(backslashes, '\\');
        backslashes = 0;
        out += c;
    }
    out.append(backslashes * 2, '\\');
    out += '"';
    return out;
}

// The arguments CS2 is started with. Not a set of defaults: each one is here because
// leaving it out cost a session.
//
//   -insecure          this injects a DLL. It is never optional and there is no way to
//                      build a command line without it.
//   -windowed -noborder -w -h   stated every time: CS2 remembers the last size in its own
//                      video settings, and a launch that says nothing inherits it.
//   +fps_max           an uncapped game and a VR compositor fight over the GPU until both
//                      stall ("QueuePresentAndWait looped ... without a present event"). It
//                      is a backstop and not the pacing: the headset's own rate does that.
//   -afxDisableSteamStorage   no Steam Cloud in this launch, so nothing changed in VR can
//                      follow the player back to their normal game. The other half is the
//                      settings folder of our own the launcher points the game at.
//   -condebug          console.log is the only console a worn launch has.
//   +exec cs2vr/vr     our configs live in cfg\cs2vr\ and nowhere else.
inline std::string BuildGameArgs(const LaunchOptions & o) {
    std::string a = "-insecure -novid -condebug -allow_third_party_software +con_enable 1"
                    " -afxDisableSteamStorage -windowed -noborder";
    a += " -w " + std::to_string(o.width > 0 ? o.width : 2016);
    a += " -h " + std::to_string(o.height > 0 ? o.height : 2240);
    a += " +fps_max " + std::to_string(o.fpsMax > 0 ? o.fpsMax : 200);
    a += " +exec cs2vr/vr";
    if (!o.demo.empty()) {
        a += " +playdemo " + QuoteArg(o.demo);
    } else if (!o.server.empty()) {
        ServerAddress address;
        if (ParseServerAddress(o.server, address) && IsPlainPassword(o.password)) {
            if (!o.password.empty()) a += " +password " + o.password;
            a += " +connect " + address.Text();
        }
    } else if (IsPlainMapName(o.map)) {
        // An offline match against bots. sv_lan keeps it off the internet; there is no
        // console in a worn launch to type these into, which is why they are here.
        const GameMode * mode = FindGameMode(o.mode);
        if (!mode) mode = FindGameMode("casual");
        a += " +game_type " + std::to_string(mode->type) + " +game_mode " + std::to_string(mode->mode);
        a += " +sv_lan 1 +exec cs2vr/match";
        a += " +map " + o.map;
    }
    if (!o.extra.empty()) a += " " + o.extra;
    return a;
}

// ---------------------------------------------------------------------------------
// May we start?
// ---------------------------------------------------------------------------------

// A line of the game's log as it may be shown: what another player typed can be in there, and
// a console obeys some characters instead of printing them.
inline std::string PlainLine(const std::string & line) {
    std::string out;
    for (size_t i = 0; i < line.size() && out.size() < 400; i++) {
        const unsigned char c = (unsigned char)line[i];
        out += (c < 32 || 127 == c) ? ' ' : (char)c;
    }
    return out;
}

struct Machine {
    bool onLinux = false;         // in Proton; Steam and SteamVR run outside, on the Linux side
    bool cs2Running = false;
    bool steamVrRunning = false;
    bool metaServiceRunning = false;
    bool hookPresent = false;
    bool cs2Found = false;
    bool steamRunning = false;
};

struct Problem {
    bool blocking;
    std::string text;
};

// Whether one of the words on a command line is this one.
inline bool HasWord(const std::string & line, const std::string & word) {
    const std::string in = " " + LowerAscii(line) + " ";
    return std::string::npos != in.find(" " + word + " ") || std::string::npos != in.find("\"" + word + "\"");
}

// What is wrong with starting now, each with the reason it matters - the reasons are the
// support channel. Blocking problems stop the launch; the rest are said and passed.
//
// `runtimeManifest` is the runtime the game is about to be given; `forced`: by name, with --runtime.
inline std::vector<Problem> Preflight(const Machine & m, const std::string & runtimeManifest, bool forced, bool keepSteamVr) {
    std::vector<Problem> p;
    if (!m.hookPresent) {
        p.push_back({ true, "hook\\x64\\AfxHookSource2.dll is not next to this program. Unpack the whole"
                            " zip and keep its folders as they are. If it was there and has gone,"
                            " your antivirus took it." });
    }
    if (!m.cs2Found && m.onLinux) {
        p.push_back({ true, "The Windows CS2 is not there. On Linux start cs2vr-linux.sh and not this program:"
                            " it finds CS2 and says what Steam needs. See LINUX.md." });
    } else if (!m.cs2Found) {
        p.push_back({ true, "Counter-Strike 2 was not found in any Steam library. Pass --cs2 <folder> if"
                            " it is somewhere Steam does not know about." });
    }
    if (!m.steamRunning) {
        p.push_back({ true, "Steam is not running. Start Steam and sign in first: CS2 will not start"
                            " without it." });
    }
    if (m.cs2Running) {
        p.push_back({ true, "CS2 is already running. Close it first: the VR part has to be there from the"
                            " start, and this launch must be the one with -insecure." });
    }
    if (m.onLinux) {
        // Proton asks SteamVR what it needs before CS2 starts, and only then.
        if (!m.steamVrRunning) p.push_back({ true, "SteamVR is not running. Start it, wait for the headset and the controllers, then start this again." });
        if (runtimeManifest.empty()) p.push_back({ true, "This Proton has no OpenXR in it. Pick Proton 11.0 for CS2 in Steam. See LINUX.md." });
        return p;
    }
    const bool steamVrRuntime = IsSteamVrRuntime(runtimeManifest);
    if (forced && m.steamVrRunning && !runtimeManifest.empty() && !steamVrRuntime) {
        p.push_back({ !keepSteamVr, "SteamVR is running but the game would be given another VR runtime, and"
                                    " two of them fight over the headset until the game freezes. Close"
                                    " SteamVR, or leave --runtime out." });
    }
    if (runtimeManifest.empty()) {
        p.push_back({ false, "No VR program was found. Install SteamVR from Steam, or the Meta Horizon Link app"
                             " for a Quest. Without one the game starts normally and the headset stays dark." });
    }
    return p;
}

} // namespace Cs2VrLauncher
