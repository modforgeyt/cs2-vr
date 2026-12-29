#pragma once

// Pictures with words on them for the headset, drawn by Windows' own text drawing into
// plain memory. Nothing here knows about Direct3D or OpenXR.

#include <vector>
#include <string>

#include "MirvVrSettings.h"
#include "MirvVrMeasure.h"
#include "MirvVrBomb.h"
#include "MirvVrControls.h"
#include "MirvVrHud.h"
#include "MirvVrGear.h"
#include "MirvVrStage.h"
#include "MirvVrRange.h"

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
    bool index = false;                  // a Valve Index, whose buttons have other names
    bool menuButton = true;
    std::string status;                  // one line at the bottom
    bool measuring = false;              // the body calibration instead of the pages
    AfxVrMeasure::Measure measure;
};

// Both return false when Windows would not draw, and leave the picture alone.
bool DrawMenu(const MenuState & state, Picture & out);
// The bomb's keypad, and the sticky note on it that says what to type.
bool DrawKeypad(const AfxVrBomb::Keypad & pad, bool wrong, Picture & out);
const int kNoteWidth = 448, kNoteHeight = 300;
// Makes what takes long ahead of time, on a thread of its own.
void Prepare();
bool DrawNote(Picture & out);
// The sign in front of the two sides to pick from.
struct SignState {
    enum Says { kHow, kAsked, kRefused };
    AfxVrStage::Choice over = AfxVrStage::kNone;
    bool ctOnTheLeft = false;            // as the two stand there
    int count[2] = { 0, 0 };             // who is on T and on CT already
    Says says = kHow;
    bool operator==(const SignState & o) const { return over == o.over && ctOnTheLeft == o.ctOnTheLeft && count[0] == o.count[0] && count[1] == o.count[1] && says == o.says; }
};
bool DrawSign(const SignState & state, Picture & out);
// The score on the wall of the practice range. Always from the same thread.
bool DrawRange(const AfxVrRange::Score & score, Picture & out);
// One panel of the display in a match. Always from the same thread.
bool DrawHud(int panel, const AfxVrHud::State & state, Picture & out);
// How much of it is CS2's own, in words, for the log. From the same thread.
std::string HudIcons();
bool DrawLine(const std::string & text, int width, int height, Picture & out);

} // namespace MirvVrText
