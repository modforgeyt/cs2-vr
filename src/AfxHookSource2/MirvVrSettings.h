#pragma once

// The settings a player can change from inside the headset, shared by the two programs that
// need them: the hook, whose menu edits them, and the launcher, which turns the ones CS2
// only reads at start into a window size and a video file. No Windows, no engine and no
// headset in here, so it is tested like MirvVrMath.h.
//
// A bad value must never be able to stop the game starting: everything read from the file
// goes through Clamp, unknown keys are ignored, and a missing or damaged file is the
// defaults.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

namespace AfxVrSettings {

enum Preset { kPresetPerformance = 0, kPresetBalanced = 1, kPresetQuality = 2, kPresetCustom = 3 };

// The size SteamVR recommends for one eye of a Valve Index at 100%.
const int kBaseEyeWidth = 2016;
const int kBaseEyeHeight = 2240;

struct Settings {
    // --- graphics ---
    int preset = kPresetBalanced;
    int resolution = 100;       // per cent of the Index's own pixels, per axis
    int msaa = 4;               // 0, 2, 4 or 8 samples
    int shadows = 1;            // 0 low .. 3 very high
    int textures = 1;           // 0 low .. 2 high
    int particles = 0;          // 0 low .. 3 very high
    int occlusion = 0;          // ambient occlusion: 0 off, 2 medium, 3 high
    int shaders = 0;            // 0 low, 1 high
    int refreshRate = 0;        // 0: leave it to the headset's program
    bool showFps = false;
    bool boost = false;         // draw next to nothing in the picture the monitor gets

    bool mirror = true;         // the monitor shows what the player sees; off: CS2's window as it is

    // --- the hands, and what is in them, against the controllers, in inches ---
    float gunForward = 0.0f;
    float gunRight = 0.0f;
    float gunUp = 0.0f;
    float aimTilt = 0.0f;       // degrees; positive points the gun higher

    // --- comfort ---
    int snapTurn = 30;          // degrees; 0 is smooth
    bool vibration = true;
    bool crosshair = true;
    bool gunShots = true;       // shots start at the barrel, where the server can do that; off: at the eyes, as in normal CS2
    bool realCrouch = true;     // going down in the room crouches in the game as well
    float hudSpread = 1.0f;

    bool vrHud = true;          // the display is the mod's own; off: CS2's, cut up
    bool onePull = false;       // the Dual Berettas: the right trigger fires them in turn, as in normal CS2; off: a trigger each
    bool wristMap = true;       // with the map on the left arm; off: at the top left
    int hudSize = 100;          // per cent
    bool vrGun = true;          // the gun is drawn in the hand; off: CS2's own is moved there, with its skin
    bool autoReload = false;    // an empty gun reloads by itself
    bool bots = true;           // a match started from here is filled with them

    // --- the player, measured once: see MirvVrMeasure.h ---
    bool measureAsked = false;  // offered by itself, the first time only
    int eyes = 0;               // centimetres from the floor to the eyes, standing; 0: not measured yet
    int reach = 0;              // and from one palm to the other, arms out
    bool seated = false;

    // --- the body ---
    bool belt = true;           // weapons are taken off the belt; off: stick and trackpad
    bool handReload = true;     // magazines go in by hand; off: the button does it all
    bool grenadeByHand = true;  // pins are pulled and the molotov is lit by hand
    bool bombByHand = true;     // the code is typed before a plant
    int sway = 2;               // how a gun wavers in one hand: 0 not at all, 3 a lot
    int knifeSwing = 2;         // 0 off; 1 only hard swings count, 2 ordinary ones, 3 light ones too
    bool boltEveryShot = false; // bolts and pumps are worked after each shot too
    bool autoUpdate = true;     // the starter looks for a new version at every start
    bool rackWaste = true;      // pulling the slide of a loaded gun again throws a round away
    int beltDown = 62;          // centimetres from the eyes to the belt
    bool hints = true;          // what to do next, over the gun
    bool vrTag = true;          // ask the server to show VR beside the name
    int gear = 1;               // how finely the belt and what is on it are drawn: 0 to 2
    bool gameModels = true;     // CS2's own weapon models on it, read from the installed game
    bool body = true;           // the player's own body is seen
    bool ownArms = true;        // with its own hands on the gun; off: the arms CS2 draws there
    bool bodyBehind = true;     // and what is in front of it hides it
    bool radio = true;          // a walkie-talkie on the chest, to talk with
    bool showHands = true;      // and, where its add-on can, the hands to the others

    // --- CS2's main menu ---
    bool menuRoom = true;       // stand in the room behind it; off: the menu on its screen alone
    std::string menuSpot;       // where in it, once the player has moved
    bool teamScenes = true;     // and in its scenes with characters: picking a side, the teams coming on

    // --- the private server last joined, never its password ---
    std::string server;
};

inline int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float ClampFloat(float v, float lo, float hi, float fallback) {
    if (!(v >= -1e6f && v <= 1e6f)) return fallback;   // also catches a NaN
    return v < lo ? lo : (v > hi ? hi : v);
}

inline void Clamp(Settings & s) {
    s.preset = ClampInt(s.preset, 0, 3);
    s.resolution = ClampInt(s.resolution, 50, 150);
    s.msaa = s.msaa >= 8 ? 8 : (s.msaa >= 4 ? 4 : (s.msaa >= 2 ? 2 : 0));
    s.shadows = ClampInt(s.shadows, 0, 3);
    s.textures = ClampInt(s.textures, 0, 2);
    s.particles = ClampInt(s.particles, 0, 3);
    s.occlusion = s.occlusion >= 3 ? 3 : (s.occlusion >= 1 ? 2 : 0);
    s.shaders = ClampInt(s.shaders, 0, 1);
    if (0 != s.refreshRate) s.refreshRate = ClampInt(s.refreshRate, 60, 240);
    s.gunForward = ClampFloat(s.gunForward, -20.0f, 20.0f, 0.0f);
    s.gunRight = ClampFloat(s.gunRight, -20.0f, 20.0f, 0.0f);
    s.gunUp = ClampFloat(s.gunUp, -20.0f, 20.0f, 0.0f);
    s.aimTilt = ClampFloat(s.aimTilt, -45.0f, 45.0f, 0.0f);
    s.snapTurn = ClampInt(s.snapTurn, 0, 90);
    if (0 != s.eyes) s.eyes = ClampInt(s.eyes, 90, 215);
    if (0 != s.reach) s.reach = ClampInt(s.reach, 90, 230);
    s.beltDown = ClampInt(s.beltDown, 40, 90);
    s.knifeSwing = ClampInt(s.knifeSwing, 0, 3);
    s.sway = ClampInt(s.sway, 0, 3);
    s.gear = ClampInt(s.gear, 0, 2);
    if (!s.vrTag) s.showHands = false;      // the tag is how the add-on answers
    s.hudSpread = ClampFloat(s.hudSpread, 0.5f, 1.5f, 1.0f);
    s.hudSize = ClampInt(s.hudSize, 60, 150);
}

// What each preset is. Resolution is what the graphics card feels most and the rest is what
// the processor and memory feel; the numbers are starting points for an RTX 4080 and an
// Index, chosen at a desk and not yet measured in one.
inline void ApplyPreset(Settings & s, int preset) {
    s.preset = ClampInt(preset, 0, 3);
    switch (s.preset) {
    case kPresetPerformance:
        s.gear = 0; s.resolution = 80;  s.msaa = 2; s.shadows = 0; s.textures = 0; s.particles = 0; s.occlusion = 0; s.shaders = 0;
        break;
    case kPresetBalanced:
        s.gear = 1; s.resolution = 100; s.msaa = 4; s.shadows = 1; s.textures = 1; s.particles = 0; s.occlusion = 0; s.shaders = 0;
        break;
    case kPresetQuality:
        s.gear = 2; s.resolution = 120; s.msaa = 4; s.shadows = 2; s.textures = 2; s.particles = 1; s.occlusion = 2; s.shaders = 1;
        break;
    default: break;   // custom: whatever the numbers already are
    }
}

inline const char * PresetName(int preset) {
    switch (preset) {
    case kPresetPerformance: return "Performance";
    case kPresetBalanced:    return "Balanced";
    case kPresetQuality:     return "Quality";
    default:                 return "Custom";
    }
}

// Pixels for one eye, which is also the size of the game's window. Multiples of eight: some
// of the engine's effects work in tiles.
inline void EyeSize(int resolutionPercent, int & width, int & height) {
    int percent = ClampInt(resolutionPercent, 50, 150);
    width = (kBaseEyeWidth * percent / 100 + 4) / 8 * 8;
    height = (kBaseEyeHeight * percent / 100 + 4) / 8 * 8;
}

inline std::string Serialize(const Settings & s) {
    char text[1024];
    snprintf(text, sizeof(text),
        "preset=%d\nresolution=%d\nmsaa=%d\nshadows=%d\ntextures=%d\nparticles=%d\n"
        "occlusion=%d\nshaders=%d\nrefreshRate=%d\nshowFps=%d\nboost=%d\n"
        "handForward=%.2f\nhandRight=%.2f\nhandUp=%.2f\nhandTilt=%.1f\n"
        "snapTurn=%d\nvibration=%d\ncrosshair=%d\nhudSpread=%.2f\n",
        s.preset, s.resolution, s.msaa, s.shadows, s.textures, s.particles,
        s.occlusion, s.shaders, s.refreshRate, s.showFps ? 1 : 0, s.boost ? 1 : 0,
        (double)s.gunForward, (double)s.gunRight, (double)s.gunUp, (double)s.aimTilt,
        s.snapTurn, s.vibration ? 1 : 0, s.crosshair ? 1 : 0, (double)s.hudSpread);
    std::string out = text;
    snprintf(text, sizeof(text), "belt=%d\nhandReload=%d\nboltEveryShot=%d\nbeltDown=%d\nhints=%d\nvrTag=%d\ngrenadeByHand=%d\nknifeSwing=%d\nbombByHand=%d\nshowHands=%d\nmenuRoom=%d\ngear=%d\ngameModels=%d\nbody=%d\nownArms=%d\nbodyBehind=%d\nradio=%d\nsway=%d\nrackWaste=%d\nautoUpdate=%d\n",
        s.belt ? 1 : 0, s.handReload ? 1 : 0, s.boltEveryShot ? 1 : 0, s.beltDown, s.hints ? 1 : 0, s.vrTag ? 1 : 0,
        s.grenadeByHand ? 1 : 0, s.knifeSwing, s.bombByHand ? 1 : 0, s.showHands ? 1 : 0, s.menuRoom ? 1 : 0, s.gear, s.gameModels ? 1 : 0, s.body ? 1 : 0, s.ownArms ? 1 : 0, s.bodyBehind ? 1 : 0, s.radio ? 1 : 0, s.sway, s.rackWaste ? 1 : 0, s.autoUpdate ? 1 : 0);
    out += text;
    snprintf(text, sizeof(text), "mirror=%d\nvrGun=%d\nautoReload=%d\nbots=%d\neyes=%d\nreach=%d\nseated=%d\nvrHud=%d\nhudSize=%d\nmeasureAsked=%d\nteamScenes=%d\nwristMap=%d\nonePull=%d\ngunShots=%d\nrealCrouch=%d\n",
        s.mirror ? 1 : 0, s.vrGun ? 1 : 0, s.autoReload ? 1 : 0, s.bots ? 1 : 0, s.eyes, s.reach, s.seated ? 1 : 0, s.vrHud ? 1 : 0, s.hudSize, s.measureAsked ? 1 : 0, s.teamScenes ? 1 : 0, s.wristMap ? 1 : 0, s.onePull ? 1 : 0, s.gunShots ? 1 : 0, s.realCrouch ? 1 : 0);
    out += text;
    if (!s.menuSpot.empty()) out += "menuSpot=" + s.menuSpot + "\n";
    if (!s.server.empty()) out += "server=" + s.server + "\n";
    return out;
}

inline Settings Parse(const std::string & text) {
    Settings s;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (std::string::npos == end) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && ('\r' == line[line.size() - 1] || ' ' == line[line.size() - 1])) line.erase(line.size() - 1);

        size_t eq = line.find('=');
        if (std::string::npos == eq) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        const int n = atoi(value.c_str());
        const float f = (float)atof(value.c_str());

        if ("preset" == key) s.preset = n;
        else if ("resolution" == key) s.resolution = n;
        else if ("msaa" == key) s.msaa = n;
        else if ("shadows" == key) s.shadows = n;
        else if ("textures" == key) s.textures = n;
        else if ("particles" == key) s.particles = n;
        else if ("occlusion" == key) s.occlusion = n;
        else if ("shaders" == key) s.shaders = n;
        else if ("refreshRate" == key) s.refreshRate = n;
        else if ("showFps" == key) s.showFps = 0 != n;
        else if ("boost" == key) s.boost = 0 != n;
        // Under other names up to 1.1.0, when they made up for hands that were in the wrong place.
        else if ("handForward" == key) s.gunForward = f;
        else if ("handRight" == key) s.gunRight = f;
        else if ("handUp" == key) s.gunUp = f;
        else if ("handTilt" == key) s.aimTilt = f;
        else if ("vrHud" == key) s.vrHud = 0 != n;
        else if ("hudSize" == key) s.hudSize = n;
        else if ("mirror" == key) s.mirror = 0 != n;
        else if ("vrGun" == key) s.vrGun = 0 != n;
        else if ("autoReload" == key) s.autoReload = 0 != n;
        else if ("bots" == key) s.bots = 0 != n;
        else if ("eyes" == key) s.eyes = n;
        else if ("reach" == key) s.reach = n;
        else if ("seated" == key) s.seated = 0 != n;
        else if ("measureAsked" == key) s.measureAsked = 0 != n;
        else if ("snapTurn" == key) s.snapTurn = n;
        else if ("vibration" == key) s.vibration = 0 != n;
        else if ("crosshair" == key) s.crosshair = 0 != n;
        else if ("hudSpread" == key) s.hudSpread = f;
        else if ("belt" == key) s.belt = 0 != n;
        else if ("handReload" == key) s.handReload = 0 != n;
        else if ("grenadeByHand" == key) s.grenadeByHand = 0 != n;
        else if ("bombByHand" == key) s.bombByHand = 0 != n;
        else if ("showHands" == key) s.showHands = 0 != n;
        else if ("radio" == key) s.radio = 0 != n;
        else if ("knifeSwing" == key) s.knifeSwing = n;
        else if ("sway" == key) s.sway = n;
        else if ("boltEveryShot" == key) s.boltEveryShot = 0 != n;
        else if ("autoUpdate" == key) s.autoUpdate = 0 != n;
        else if ("rackWaste" == key) s.rackWaste = 0 != n;
        else if ("beltDown" == key) s.beltDown = n;
        else if ("hints" == key) s.hints = 0 != n;
        else if ("vrTag" == key) s.vrTag = 0 != n;
        else if ("gear" == key) s.gear = n;
        else if ("gameModels" == key) s.gameModels = 0 != n;
        else if ("body" == key) s.body = 0 != n;
        else if ("ownArms" == key) s.ownArms = 0 != n;
        else if ("bodyBehind" == key) s.bodyBehind = 0 != n;
        else if ("menuRoom" == key) s.menuRoom = 0 != n;
        else if ("teamScenes" == key) s.teamScenes = 0 != n;
        else if ("wristMap" == key) s.wristMap = 0 != n;
        else if ("onePull" == key) s.onePull = 0 != n;
        else if ("gunShots" == key) s.gunShots = 0 != n;
        else if ("realCrouch" == key) s.realCrouch = 0 != n;
        else if ("menuSpot" == key) s.menuSpot = value.substr(0, 120);
        else if ("server" == key) s.server = value.substr(0, 260);
    }
    Clamp(s);
    return s;
}

// Which of the graphics settings CS2 only takes at its next start.
inline bool NeedsRestart(const Settings & started, const Settings & now) {
    return now.resolution > started.resolution || now.msaa != started.msaa || now.shadows != started.shadows
        || now.textures != started.textures || now.particles != started.particles
        || now.occlusion != started.occlusion || now.shaders != started.shaders;
}

// A lower resolution than the one the game was started with can be had at once, by drawing
// into a part of the picture that is already there. A higher one waits for the next start.
inline float LiveViewportScale(const Settings & started, const Settings & now) {
    if (now.resolution >= started.resolution || started.resolution <= 0) return 1.0f;
    return (float)now.resolution / (float)started.resolution;
}

// Replace the value of one key in CS2's cs2_video.txt, which is quoted keys and quoted
// values, one pair to a line. A key that is not there is left out: the file belongs to the
// game and only things it already knows about are changed. Returns whether it was found.
inline bool SetVideoValue(std::string & text, const std::string & key, const std::string & value) {
    const std::string quoted = "\"" + key + "\"";
    size_t at = 0;
    while (std::string::npos != (at = text.find(quoted, at))) {
        size_t open = at + quoted.size();
        while (open < text.size() && (' ' == text[open] || '\t' == text[open])) open++;
        if (open < text.size() && '"' == text[open]) {
            size_t close = open + 1;
            while (close < text.size() && '"' != text[close] && '\n' != text[close]) close++;
            if (close < text.size() && '"' == text[close]) {
                text.replace(open + 1, close - open - 1, value);
                return true;
            }
        }
        at += quoted.size();
    }
    return false;
}

// CS2's own video file, with this player's VR settings in it. `text` is a copy of theirs.
inline void ApplyToVideoFile(std::string & text, const Settings & s) {
    int width = 0, height = 0;
    EyeSize(s.resolution, width, height);
    SetVideoValue(text, "setting.defaultres", std::to_string(width));
    SetVideoValue(text, "setting.defaultresheight", std::to_string(height));
    SetVideoValue(text, "setting.fullscreen", "0");
    SetVideoValue(text, "setting.coop_fullscreen", "0");
    SetVideoValue(text, "setting.nowindowborder", "1");
    // The headset paces the game; a second pacer in front of it can only make it wait.
    SetVideoValue(text, "setting.mat_vsync", "0");
    SetVideoValue(text, "setting.r_low_latency", "0");
    // FSR draws fewer pixels than the window has, and the window here IS the eye.
    SetVideoValue(text, "setting.videocfg_fsr_detail", "0");
    SetVideoValue(text, "setting.msaa_samples", std::to_string(s.msaa));
    SetVideoValue(text, "setting.r_csgo_cmaa_enable", 0 == s.msaa ? "1" : "0");
    SetVideoValue(text, "setting.videocfg_shadow_quality", std::to_string(s.shadows));
    SetVideoValue(text, "setting.videocfg_texture_detail", std::to_string(s.textures));
    SetVideoValue(text, "setting.videocfg_particle_detail", std::to_string(s.particles));
    SetVideoValue(text, "setting.videocfg_ao_detail", std::to_string(s.occlusion));
    SetVideoValue(text, "setting.shaderquality", std::to_string(s.shaders));
}

// ---------------------------------------------------------------------------------
// A private server's address
// ---------------------------------------------------------------------------------

struct ServerAddress {
    std::string host;
    int port = 27015;
    std::string Text() const { return host + ":" + std::to_string(port); }
};

// host or host:port, and nothing else. This ends up on a command line and in a console
// command that the game splits on spaces and semicolons, so it is a list of characters that
// are allowed and not a list of ones that are not. IPv6 and Steam's own server ids are
// refused: a private server on a home network or with a forwarded port has neither.
inline bool ParseServerAddress(const std::string & text, ServerAddress & out) {
    size_t colon = text.find(':');
    std::string host = text.substr(0, colon);
    int port = 27015;
    if (std::string::npos != colon) {
        std::string digits = text.substr(colon + 1);
        if (digits.empty() || digits.size() > 5) return false;
        for (size_t i = 0; i < digits.size(); i++) if (digits[i] < '0' || digits[i] > '9') return false;
        port = atoi(digits.c_str());
        if (port < 1 || port > 65535) return false;
    }
    if (host.empty() || host.size() > 253) return false;
    bool alnum = false;
    for (size_t i = 0; i < host.size(); i++) {
        char c = host[i];
        bool letterOrDigit = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (letterOrDigit) { alnum = true; continue; }
        if ('.' != c && '-' != c) return false;
        if (0 == i || i + 1 == host.size()) return false;
        if ('.' == c && '.' == host[i - 1]) return false;
    }
    if (!alnum) return false;
    out.host = host;
    out.port = port;
    return true;
}

// The same rule for the password, for the same reason. Empty is allowed: no password.
inline bool IsPlainPassword(const std::string & password) {
    if (password.size() > 64) return false;
    for (size_t i = 0; i < password.size(); i++) {
        char c = password[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
               || '_' == c || '-' == c || '.' == c;
        if (!ok) return false;
        if (0 == i && '-' == c) return false;   // would read as a launch option
    }
    return true;
}

// A name with VR in front, safe to put between quotes on a console line. Empty when there is
// nothing to do: no name yet, or it says so already.
inline std::string TaggedName(const char * name) {
    if (!name || !name[0] || 0 == strncmp(name, "[VR]", 4)) return std::string();
    std::string out = "[VR] ";
    for (const char * c = name; *c && out.size() < 60; c++) {
        const unsigned char u = (unsigned char)*c;
        if (u < 32 || 127 == u || '"' == u || ';' == u || '\\' == u || '%' == u) continue;
        out += *c;
    }
    // Not half a letter at the end: UTF-8's later bytes are 10xxxxxx.
    size_t last = out.size();
    while (last > 0 && 0x80 == ((unsigned char)out[last - 1] & 0xc0)) last--;
    if (last > 0 && ((unsigned char)out[last - 1] & 0x80)) {
        const unsigned char lead = (unsigned char)out[last - 1];
        const size_t need = lead >= 0xf0 ? 4 : (lead >= 0xe0 ? 3 : 2);
        if (out.size() - (last - 1) < need) out.resize(last - 1);
    }
    return out.size() > 5 ? out : std::string();
}

// ---------------------------------------------------------------------------------
// The menu, as data
// ---------------------------------------------------------------------------------

enum Item {
    kItemPreset, kItemResolution, kItemMsaa, kItemShadows, kItemTextures, kItemParticles,
    kItemOcclusion, kItemShaders, kItemRefresh, kItemShowFps, kItemBoost, kItemCs2Settings,
    kItemGunForward, kItemGunRight, kItemGunUp, kItemAimTilt, kItemCrosshair,
    kItemSnapTurn, kItemVibration, kItemHudSpread, kItemRecenter,
    kItemJoin, kItemLeave, kItemReset,
    kItemBelt, kItemHandReload, kItemBolts, kItemBeltDown, kItemHints, kItemVrTag,
    kItemGrenades, kItemKnife, kItemBomb, kItemShowHands, kItemMenuRoom,
    kItemGear, kItemGameModels,
    kItemBody, kItemOwnArms, kItemBodyBehind, kItemRadio, kItemSway, kItemWaste,
    kItemMirror, kItemVrGun, kItemAutoReload, kItemBots, kItemMeasure, kItemSeated, kItemTeamScenes, kItemHud, kItemHudSize, kItemWristMap, kItemOnePull, kItemGunShots, kItemRealCrouch, kItemClose, kItemCount
};

enum Page { kPageGraphics, kPageGun, kPageBelt, kPageBody, kPagePlay, kPageDisplay, kPageButtons, kPageCount };

struct MenuRow {
    int item;
    int page;
    const char * label;
    bool adjustable;     // has a value with - and +; otherwise it is one button
};

inline const std::vector<MenuRow> & MenuRows() {
    static const std::vector<MenuRow> rows = {
        { kItemPreset,      kPageGraphics, "Preset",            true },
        { kItemResolution,  kPageGraphics, "Resolution",        true },
        { kItemMsaa,        kPageGraphics, "Anti-aliasing",     true },
        { kItemShadows,     kPageGraphics, "Shadows",           true },
        { kItemTextures,    kPageGraphics, "Textures",          true },
        { kItemParticles,   kPageGraphics, "Particles",         true },
        { kItemOcclusion,   kPageGraphics, "Ambient occlusion", true },
        { kItemShaders,     kPageGraphics, "Shader detail",     true },
        { kItemGear,        kPageGraphics, "Gun and belt detail", true },
        { kItemRefresh,     kPageGraphics, "Refresh rate",      true },
        { kItemShowFps,     kPageGraphics, "FPS counter",       true },
        { kItemBoost,       kPageGraphics, "Speed boost (test)", true },

        { kItemVrGun,       kPageGun, "Gun in my hand",         true },
        { kItemGunShots,    kPageGun, "Shots start at",         true },
        { kItemGunForward,  kPageGun, "Hands nearer / farther", true },
        { kItemGunRight,    kPageGun, "Hands closer / wider",   true },
        { kItemGunUp,       kPageGun, "Hands lower / higher",   true },
        { kItemAimTilt,     kPageGun, "Aim lower / higher",     true },
        { kItemSway,        kPageGun, "Gun in one hand",        true },
        { kItemOnePull,     kPageGun, "Dual Berettas",          true },
        { kItemCrosshair,   kPageGun, "Crosshair",              true },
        { kItemVibration,   kPageGun, "Vibration",              true },

        { kItemAutoReload,  kPageBelt, "Auto reload",           true },
        { kItemHandReload,  kPageBelt, "Reload",                true },
        { kItemBolts,       kPageBelt, "Bolt and pump",         true },
        { kItemWaste,       kPageBelt, "Slide pulled again",    true },
        { kItemGrenades,    kPageBelt, "Grenades",              true },
        { kItemBomb,        kPageBelt, "Bomb",                  true },
        { kItemKnife,       kPageBelt, "Swing the knife",       true },
        { kItemBelt,        kPageBelt, "Take weapons from",     true },
        { kItemBeltDown,    kPageBelt, "Belt lower / higher",   true },
        { kItemHints,       kPageBelt, "Reload hints",          true },

        { kItemMeasure,     kPageBody, "Calibrate my body",       false },
        { kItemSeated,      kPageBody, "I play",                true },
        { kItemRealCrouch,  kPageBody, "Crouch when I really do", true },
        { kItemBody,        kPageBody, "My body",               true },
        { kItemOwnArms,     kPageBody, "Arms on the gun",       true },
        { kItemBodyBehind,  kPageBody, "Walls and guns hide it", true },
        { kItemGameModels,  kPageBody, "Body and weapon models", true },

        { kItemBots,        kPagePlay, "Bots in my match",      true },
        { kItemSnapTurn,    kPagePlay, "Turning",               true },
        { kItemRadio,       kPagePlay, "Walkie-talkie",         true },
        { kItemVrTag,       kPagePlay, "VR by my name",         true },
        { kItemShowHands,   kPagePlay, "Show my hands to others", true },
        { kItemRecenter,    kPagePlay, "Recenter",              false },
        { kItemCs2Settings, kPagePlay, "CS2's own menu",        false },
        { kItemJoin,        kPagePlay, "Join my server",        false },
        { kItemLeave,       kPagePlay, "Leave this match",      false },
        { kItemReset,       kPagePlay, "Reset all VR settings", false },

        { kItemHud,         kPageDisplay, "Display in a match", true },
        { kItemHudSize,     kPageDisplay, "Display smaller / bigger", true },
        { kItemHudSpread,   kPageDisplay, "Display in / out",   true },
        { kItemWristMap,    kPageDisplay, "Minimap",            true },
        { kItemMirror,      kPageDisplay, "PC screen shows",    true },
        { kItemMenuRoom,    kPageDisplay, "Main menu",          true },
        { kItemTeamScenes,  kPageDisplay, "Picking a side, side switch", true },
    };
    return rows;
}

inline const char * PageName(int page) {
    switch (page) {
    case kPageGraphics: return "Graphics";
    case kPageGun:      return "Gun";
    case kPageBelt:     return "Reload";
    case kPageBody:     return "Body";
    case kPageDisplay:  return "Display";
    case kPageButtons:  return "Buttons";
    default:            return "Play";
    }
}

// A row that is only on or off has a box with a tick, and is pressed anywhere.
inline bool IsSwitch(int item) {
    switch (item) {
    case kItemShowFps: case kItemBoost: case kItemCrosshair: case kItemVibration: case kItemAutoReload: case kItemHints:
    case kItemBodyBehind: case kItemBody: case kItemBots: case kItemVrTag: case kItemShowHands: case kItemRealCrouch: return true;
    default: return false;
    }
}
inline bool IsOn(const Settings & s, int item) {
    switch (item) {
    case kItemShowFps:    return s.showFps;
    case kItemBoost:      return s.boost;
    case kItemCrosshair:  return s.crosshair;
    case kItemVibration:  return s.vibration;
    case kItemAutoReload: return s.autoReload;
    case kItemHints:      return s.hints;
    case kItemBodyBehind: return s.bodyBehind;
    case kItemBody:       return s.body;
    case kItemBots:       return s.bots;
    case kItemVrTag:      return s.vrTag;
    case kItemShowHands:  return s.showHands;
    case kItemRealCrouch: return s.realCrouch;
    default:              return false;
    }
}
// How far along a number is between its least and its most, for the bar under it; less than 0 for
// what is no such number.
inline float Along(const Settings & s, int item) {
    switch (item) {
    case kItemResolution: return (float)(s.resolution - 50) / 100.0f;
    case kItemHudSize:    return (float)(s.hudSize - 60) / 90.0f;
    case kItemHudSpread:  return s.hudSpread - 0.5f;
    case kItemBeltDown:   return (float)(90 - s.beltDown) / 50.0f;
    default:              return -1.0f;
    }
}

// The next refresh rate the headset offers in that direction, or the same one at the end.
inline int StepRate(const std::vector<int> & rates, int current, int direction) {
    if (rates.empty()) return current;
    size_t at = 0;
    for (size_t i = 0; i < rates.size(); i++) if (rates[i] <= current) at = i;
    if (direction > 0 && at + 1 < rates.size()) at++;
    else if (direction < 0 && at > 0) at--;
    return rates[at];
}

// One press of - or + on a row. `rates` are the refresh rates the headset offers, lowest
// first; `currentRate` is the one it runs at.
inline void Adjust(Settings & s, int item, int direction, const std::vector<int> & rates, int currentRate) {
    const int d = direction < 0 ? -1 : 1;
    bool graphics = true;
    switch (item) {
    case kItemPreset:     ApplyPreset(s, ClampInt(s.preset + d, 0, 2)); return;
    case kItemResolution: s.resolution += 10 * d; break;
    case kItemMsaa:
        s.msaa = d > 0 ? (0 == s.msaa ? 2 : s.msaa * 2) : (s.msaa <= 2 ? 0 : s.msaa / 2);
        break;
    case kItemShadows:    s.shadows += d; break;
    case kItemTextures:   s.textures += d; break;
    case kItemParticles:  s.particles += d; break;
    case kItemOcclusion:  s.occlusion = d > 0 ? (0 == s.occlusion ? 2 : 3) : (3 == s.occlusion ? 2 : 0); break;
    case kItemShaders:    s.shaders += d; break;
    case kItemGear:       s.gear += d; break;
    case kItemRefresh:
        if (!rates.empty()) s.refreshRate = StepRate(rates, s.refreshRate ? s.refreshRate : currentRate, d);
        graphics = false;
        break;
    default: graphics = false; break;
    }
    if (graphics) s.preset = kPresetCustom;

    switch (item) {
    case kItemShowFps:    s.showFps = !s.showFps; break;
    case kItemHud:        s.vrHud = !s.vrHud; break;
    case kItemHudSize:    s.hudSize += 5 * d; break;
    case kItemMirror:     s.mirror = !s.mirror; break;
    case kItemVrGun:      s.vrGun = !s.vrGun; break;
    case kItemAutoReload: s.autoReload = !s.autoReload; break;
    case kItemBots:       s.bots = !s.bots; break;
    case kItemSeated:     s.seated = !s.seated; break;
    case kItemBoost:      s.boost = !s.boost; break;
    case kItemGunForward: s.gunForward += 0.5f * (float)d; break;
    case kItemGunRight:   s.gunRight += 0.5f * (float)d; break;
    case kItemGunUp:      s.gunUp += 0.5f * (float)d; break;
    case kItemAimTilt:    s.aimTilt += 1.0f * (float)d; break;
    case kItemCrosshair:  s.crosshair = !s.crosshair; break;
    case kItemSnapTurn: {
        static const int steps[] = { 0, 15, 30, 45, 60, 90 };
        int at = 0;
        for (int i = 0; i < 6; i++) if (steps[i] <= s.snapTurn) at = i;
        s.snapTurn = steps[ClampInt(at + d, 0, 5)];
        break;
    }
    case kItemVibration:  s.vibration = !s.vibration; break;
    case kItemHudSpread:  s.hudSpread += 0.05f * (float)d; break;
    case kItemBelt:       s.belt = !s.belt; break;
    case kItemHandReload: s.handReload = !s.handReload; break;
    case kItemGrenades:   s.grenadeByHand = !s.grenadeByHand; break;
    case kItemBomb:       s.bombByHand = !s.bombByHand; break;
    case kItemShowHands:  s.showHands = !s.showHands; if (s.showHands) s.vrTag = true; break;
    case kItemKnife:      s.knifeSwing += d; break;
    case kItemSway:       s.sway += d; break;
    case kItemBolts:      s.boltEveryShot = !s.boltEveryShot; break;
    case kItemWaste:      s.rackWaste = !s.rackWaste; break;
    case kItemBeltDown:   s.beltDown -= 2 * d; break;
    case kItemGameModels: s.gameModels = !s.gameModels; break;
    case kItemBody:       s.body = !s.body; break;
    case kItemOwnArms:    s.ownArms = !s.ownArms; break;
    case kItemBodyBehind: s.bodyBehind = !s.bodyBehind; break;
    case kItemHints:      s.hints = !s.hints; break;
    case kItemRadio:      s.radio = !s.radio; break;
    case kItemVrTag:      s.vrTag = !s.vrTag; break;
    case kItemMenuRoom:   s.menuRoom = !s.menuRoom; break;
    case kItemTeamScenes: s.teamScenes = !s.teamScenes; break;
    case kItemWristMap:   s.wristMap = !s.wristMap; break;
    case kItemOnePull:    s.onePull = !s.onePull; break;
    case kItemGunShots:
        s.gunShots = !s.gunShots;
        if (s.gunShots) s.vrTag = s.showHands = true;       // the server hears of the gun together with the hands
        break;
    case kItemRealCrouch: s.realCrouch = !s.realCrouch; break;
    default: break;
    }
    Clamp(s);
}

inline std::string ValueText(const Settings & s, int item, int currentRate) {
    static const char * const levels[] = { "Low", "Medium", "High", "Very high" };
    char t[48] = "";
    switch (item) {
    case kItemPreset:     return PresetName(s.preset);
    case kItemResolution: snprintf(t, sizeof(t), "%d%%", s.resolution); return t;
    case kItemMsaa:       if (0 == s.msaa) return "CMAA"; snprintf(t, sizeof(t), "%dx MSAA", s.msaa); return t;
    case kItemShadows:    return levels[ClampInt(s.shadows, 0, 3)];
    case kItemTextures:   return levels[ClampInt(s.textures, 0, 2)];
    case kItemParticles:  return levels[ClampInt(s.particles, 0, 3)];
    case kItemOcclusion:  return 0 == s.occlusion ? "Off" : (2 == s.occlusion ? "Medium" : "High");
    case kItemGear:       return levels[ClampInt(s.gear, 0, 2)];
    case kItemGameModels: return s.gameModels ? "From CS2" : "The mod's";
    case kItemBody:       return s.body ? "Shown" : "Hidden";
    case kItemOwnArms:    return s.ownArms ? "My body's" : "CS2's";
    case kItemBodyBehind: return s.bodyBehind ? "On" : "Off";
    case kItemShaders:    return s.shaders ? "High" : "Low";
    case kItemRefresh:
        if (currentRate <= 0 && 0 == s.refreshRate) return "Headset";
        snprintf(t, sizeof(t), "%d Hz", s.refreshRate ? s.refreshRate : currentRate); return t;
    case kItemShowFps:    return s.showFps ? "On" : "Off";
    case kItemHud:        return s.vrHud ? "VR" : "CS2's";
    case kItemHudSize:    snprintf(t, sizeof(t), "%d%%", s.hudSize); return t;
    case kItemMirror:     return s.mirror ? "What I see" : "CS2's window";
    case kItemVrGun:      return s.vrGun ? "VR gun" : "CS2's, skins";
    case kItemAutoReload: return s.autoReload ? "On" : "Off";
    case kItemBots:       return s.bots ? "On" : "Off";
    case kItemSeated:     return s.seated ? "Sitting" : "Standing";
    case kItemBoost:      return s.boost ? "On" : "Off";
    case kItemGunForward: snprintf(t, sizeof(t), "%+.1f", (double)s.gunForward); return t;
    case kItemGunRight:   snprintf(t, sizeof(t), "%+.1f", (double)s.gunRight); return t;
    case kItemGunUp:      snprintf(t, sizeof(t), "%+.1f", (double)s.gunUp); return t;
    case kItemAimTilt:    snprintf(t, sizeof(t), "%+.0f deg", (double)s.aimTilt); return t;
    case kItemCrosshair:  return s.crosshair ? "On" : "Off";
    case kItemSnapTurn:   if (0 == s.snapTurn) return "Smooth"; snprintf(t, sizeof(t), "%d deg", s.snapTurn); return t;
    case kItemVibration:  return s.vibration ? "On" : "Off";
    case kItemHudSpread:  snprintf(t, sizeof(t), "%.0f%%", (double)s.hudSpread * 100.0); return t;
    case kItemBelt:       return s.belt ? "Belt" : "Buttons";
    case kItemHandReload: return s.handReload ? "By hand" : "Button";
    case kItemGrenades:   return s.grenadeByHand ? "By hand" : "Button";
    case kItemBomb:       return s.bombByHand ? "Type code" : "Button";
    case kItemShowHands:  return s.showHands ? "On" : "Off";
    case kItemKnife: {
        static const char * const swings[] = { "Off", "Hard only", "Normal", "Light too" };
        return swings[ClampInt(s.knifeSwing, 0, 3)];
    }
    case kItemBolts:      return s.boltEveryShot ? "Every shot" : "Reloads";
    case kItemWaste:      return s.rackWaste ? "Wastes one" : "Does nothing";
    case kItemBeltDown:   snprintf(t, sizeof(t), "%d in", (int)((float)s.beltDown / 2.54f + 0.5f)); return t;
    case kItemHints:      return s.hints ? "On" : "Off";
    case kItemSway: {
        static const char * const sways[] = { "Steady", "A little shaky", "Shaky", "Very shaky" };
        return sways[ClampInt(s.sway, 0, 3)];
    }
    case kItemRadio:      return s.radio ? "On my chest" : "Off";
    case kItemVrTag:      return s.vrTag ? "On" : "Off";
    case kItemMenuRoom:   return s.menuRoom ? "Stand in it" : "Screen";
    case kItemTeamScenes: return s.teamScenes ? "Stand in it" : "Screen";
    case kItemWristMap:   return s.wristMap ? "On my wrist" : "In a corner";
    case kItemGunShots:   return s.gunShots ? "The barrel" : "My eyes";
    case kItemRealCrouch: return s.realCrouch ? "On" : "Off";
    case kItemOnePull:    return s.onePull ? "One trigger" : "Two triggers";
    default: return std::string();
    }
}

// Where things are on the menu's picture, in pixels, so that what is drawn and what a ray
// presses are one description.
const int kMenuWidth = 1024;
const int kMenuHeight = 1024;
const int kMenuBar = 84;          // the bar at the top, with the name and the X
const int kMenuTabTop = 84, kMenuTabHeight = 68;
const int kMenuRowTop = 170, kMenuRowsEnd = 914;
const int kMenuFoot = 934;        // the bar at the bottom begins here
const int kMenuButton = 96;       // width of a - or + button
const int kMenuMargin = 40;

const int kMenuClose = 72;        // the button in the corner that puts the menu away

// The tabs are as wide as their words.
struct Tab { int x, w; };
inline Tab TabAt(int page) {
    static const int wide[kPageCount] = { 170, 98, 144, 114, 108, 150, 160 };
    Tab t = { kMenuMargin, 0 };
    for (int p = 0; p <= page && p < kPageCount; p++) { t.x += t.w; t.w = wide[p]; }
    return t;
}

// A page with few rows has tall ones.
inline int RowHeight(int page) {
    int count = 0;
    const std::vector<MenuRow> & rows = MenuRows();
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].page == page) count++;
    return ClampInt((kMenuRowsEnd - kMenuRowTop) / (count > 0 ? count : 1), 40, 74);
}

struct MenuHit {
    int tab = -1;         // a page to switch to
    int item = -1;        // a row
    int direction = 0;    // -1 or +1 on an adjustable row, 0 for a plain button
};

inline MenuHit HitMenu(int page, float u, float v) {
    MenuHit hit;
    if (!(u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)) return hit;
    const int x = (int)(u * (float)kMenuWidth);
    const int y = (int)(v * (float)kMenuHeight);

    if (y < kMenuTabTop) {
        if (x >= kMenuWidth - kMenuMargin - kMenuClose && x < kMenuWidth - kMenuMargin && y >= 8) hit.item = kItemClose;
        return hit;
    }
    if (y >= kMenuTabTop && y < kMenuTabTop + kMenuTabHeight) {
        for (int p = 0; p < kPageCount; p++) if (x >= TabAt(p).x && x < TabAt(p).x + TabAt(p).w) hit.tab = p;
        return hit;
    }
    if (y < kMenuRowTop) return hit;
    const int index = (y - kMenuRowTop) / RowHeight(page);
    int seen = 0;
    const std::vector<MenuRow> & rows = MenuRows();
    for (size_t i = 0; i < rows.size(); i++) {
        if (rows[i].page != page) continue;
        if (seen++ != index) continue;
        const int right = kMenuWidth - kMenuMargin;
        if (!rows[i].adjustable) {
            if (x >= kMenuMargin && x < right) hit.item = rows[i].item;
        } else if (IsSwitch(rows[i].item)) {
            if (x >= kMenuMargin && x < right) { hit.item = rows[i].item; hit.direction = 1; }
        } else if (x >= right - kMenuButton && x < right) {
            hit.item = rows[i].item; hit.direction = 1;
        } else if (x >= right - 4 * kMenuButton && x < right - 3 * kMenuButton) {
            hit.item = rows[i].item; hit.direction = -1;
        }
        return hit;
    }
    return hit;
}

} // namespace AfxVrSettings
