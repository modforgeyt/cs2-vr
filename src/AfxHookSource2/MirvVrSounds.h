#pragma once

// The small sounds of the menus, and the click of an empty gun: CS2's own, played by CS2 itself with its "play" command. The mod
// only looks which of them the installed game has, by name; it carries none and copies none. A game
// that has none of these names is silent, and nothing else changes.
//
// No Windows and no game in here. Tested in tests/test-speed.cpp.

#include <string.h>
#include <string>
#include <vector>

namespace AfxVrSounds {

enum Sound { kOver, kPress, kOpen, kClose, kDry, kSteel, kBird, kSoundCount };

const char * const kFolder = "sounds/ui", * const kGuns = "sounds/weapons", * const kMetal = "sounds/physics/metal", * const kCreatures = "sounds/ambient/creatures";

// The best of `names`, which are like "sounds/ui/buttonclick.vsnd_c", or an empty one. First the
// ones that are known, then anything whose name says that it is for a button.
inline std::string Best(Sound sound, const std::vector<std::string> & names) {
    if (kDry == sound) {
        for (const char * word : { "clipempty_pistol", "clipempty", "dryfire" }) for (const std::string & name : names)
            if (0 == name.compare(0, strlen(kGuns), kGuns) && std::string::npos != name.find(word)) return name;
        return std::string();
    }
    if (kSteel == sound) {
        // A round on a steel plate, for the practice range.
        for (const char * word : { "metal_solid_impact_bullet", "metal_sheet_impact_bullet", "impact_bullet", "metal_solid_impact_hard" }) for (const std::string & name : names)
            if (0 == name.compare(0, strlen(kMetal), kMetal) && std::string::npos != name.find(word)) return name;
        return std::string();
    }
    if (kBird == sound) {
        for (const char * word : { "chicken_idle", "chicken" }) for (const std::string & name : names)
            if (0 == name.compare(0, strlen(kCreatures), kCreatures) && std::string::npos != name.find(word)) return name;
        return std::string();
    }
    static const char * const known[kSoundCount][7] = {
        { "panorama/generic_button_rollover_01", "csgo_ui_button_rollover_large", "buttonrollover", "menu_focus", nullptr },
        { "panorama/generic_button_press_01", "csgo_ui_button_click", "buttonclick", "menu_accept", "buttonclickrelease", nullptr },
        { "panorama/submenu_slidein_01", "panorama/sidemenu_slidein_01", "menu_accept", "buttonclickrelease", nullptr },
        { "panorama/submenu_slideout_01", "panorama/sidemenu_slideout_01", "menu_back", "buttonclickrelease", nullptr },
        { nullptr },
        { nullptr },
        { nullptr },
    };
    const std::string before = std::string(kFolder) + "/", after = ".vsnd_c";
    for (int k = 0; known[sound][k]; k++) for (const std::string & name : names) if (name == before + known[sound][k] + after) return name;
    static const char * const words[2][2] = { { "button", "rollover" }, { "button", "press" } };
    if (sound > kPress) return std::string();
    for (const std::string & name : names) if (std::string::npos != name.find(words[sound][0]) && std::string::npos != name.find(words[sound][1])) return name;
    return std::string();
}

// What to type for it: play \sounds\ui\buttonclick. Only names of plain letters, whatever is in the
// list, because it goes to the console.
inline std::string Command(const std::string & name) {
    const std::string after = ".vsnd_c";
    if (name.size() <= after.size() || name.size() > 120 || 0 != name.compare(name.size() - after.size(), after.size(), after)) return std::string();
    std::string out = "play \\";
    for (size_t i = 0; i + after.size() < name.size(); i++) {
        const char c = name[i];
        if ('/' == c) out += '\\';
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || '_' == c || '-' == c) out += c;
        else return std::string();
    }
    return out;
}

} // namespace AfxVrSounds
