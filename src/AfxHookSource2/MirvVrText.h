#pragma once

// Pictures with words on them for the headset, drawn by Windows' own text drawing into
// plain memory. Nothing here knows about Direct3D or OpenXR.

#include <vector>
#include <string>

#include "MirvVrSettings.h"
#include "MirvVrBomb.h"

namespace MirvVrText {

struct Picture {
    int width = 0, height = 0;
    std::vector<unsigned char> rgba;     // premultiplied, top row first
};

struct MenuState {
    int page = 0;
    AfxVrSettings::MenuHit hover;
    AfxVrSettings::Settings settings;
    int currentRate = 0;
    bool needsRestart = false;
    std::string status;                  // one line at the bottom
};

// Both return false when Windows would not draw, and leave the picture alone.
bool DrawMenu(const MenuState & state, Picture & out);
// The bomb's keypad, and the sticky note on it that says what to type.
bool DrawKeypad(const AfxVrBomb::Keypad & pad, bool wrong, Picture & out);
const int kNoteWidth = 448, kNoteHeight = 300;
// Makes what takes long ahead of time, on a thread of its own.
void Prepare();
bool DrawNote(Picture & out);
bool DrawLine(const std::string & text, int width, int height, Picture & out);

} // namespace MirvVrText
