#pragma once

// The badges that CS2 has of its maps, read out of the installed game while the window is open and
// shown on the map tiles. Nothing of it is kept or copied anywhere, and without them the tiles have
// only their names.
//
// CS2 keeps its files in pak01_dir.vpk, a list, and pak01_000.vpk and so on, what is in the list.
// Only what is asked for is read, and anything that does not add up is left out. No Windows in here,
// so tests/test-window-logic.cpp can try it.

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace Cs2VrLauncher {

const char * const kBadges = "panorama/images/map_icons";
const uint32_t kMostBadge = 400000, kMostVpkList = 64u << 20;

template <class Open> bool ReadPart(Open & open, const std::string & path, uint64_t at, size_t size, std::string & out) {
    std::ifstream f = open(path);
    out.assign(size, '\0');
    return f && f.seekg((std::streamoff)at) && (0 == size || f.read(&out[0], (std::streamsize)size));
}

// By map, "de_dust2", the picture as SVG text. `folder` is ...\game\csgo, and
// `open` gives a std::ifstream for a path.
template <class Open> std::map<std::string, std::string> MapBadges(const std::string & folder, Open open) {
    std::map<std::string, std::string> out;
    const std::string stem = folder + "/pak01";
    std::string head, list;
    uint32_t h[3] = {};
    if (!ReadPart(open, stem + "_dir.vpk", 0, 12, head)) return out;
    memcpy(h, head.data(), 12);
    if (0x55aa1234u != h[0] || (1 != h[1] && 2 != h[1]) || h[2] > kMostVpkList) return out;
    const uint32_t start = 2 == h[1] ? 28 : 12;
    if (!ReadPart(open, stem + "_dir.vpk", start, h[2], list)) return out;

    size_t p = 0;
    // The words end with a nought, and an empty one ends a list of them.
    const auto word = [&](std::string & to) {
        const size_t end = list.find('\0', p);
        if (std::string::npos == end) { p = list.size(); to.clear(); return false; }
        to.assign(list, p, end - p);
        p = end + 1;
        return !to.empty();
    };
    std::string kind, path, name;
    while (word(kind)) while (word(path)) {
        const bool ours = "vsvg_c" == kind && kBadges == path;
        while (word(name)) {
            uint16_t before = 0, archive = 0;
            uint32_t at = 0, size = 0;
            if (list.size() - p < 18) return out;
            memcpy(&before, list.data() + p + 4, 2);
            memcpy(&archive, list.data() + p + 6, 2);
            memcpy(&at, list.data() + p + 8, 4);
            memcpy(&size, list.data() + p + 12, 4);
            p += 18;
            if (list.size() - p < before) return out;
            const size_t early = p;
            p += before;
            if (!ours || 0 != name.compare(0, 9, "map_icon_") || size > kMostBadge || out.size() >= 80) continue;
            char number[16];
            snprintf(number, sizeof(number), "_%03u.vpk", (unsigned)archive);
            std::string body;
            if (!ReadPart(open, 0x7fff == archive ? stem + "_dir.vpk" : stem + number, 0x7fff == archive ? (uint64_t)start + h[2] + at : at, size, body)) continue;
            body.insert(0, list, early, before);
            // The words of the picture stand in the file as they are.
            const size_t from = body.find("<svg"), to = body.rfind("</svg>");
            if (std::string::npos == from || std::string::npos == to || to < from || body.find('\0', from) < to) continue;
            out[name.substr(9)] = body.substr(from, to + 6 - from);
        }
    }
    return out;
}

} // namespace Cs2VrLauncher
