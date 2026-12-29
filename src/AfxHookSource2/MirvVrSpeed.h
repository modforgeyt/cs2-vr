#pragma once

// How fast it runs, in words: for the log, the window and the VR menu.
//
// Nothing here touches the game or the headset. Tested in tests/test-speed.cpp.

namespace AfxVrSpeed {

// What holds it back, and what helps. `rate` is the headset's pictures a second, or 0 while that
// is not known; the two times are the game's own work and the graphics card's for both eyes.
inline const char * Advice(float fps, float rate, float gameMs, float cardMs) {
    if (!(rate > 20.0f) || !(fps > 1.0f)) return "";
    if (fps >= 0.95f * rate) return "Fast enough.";
    const float room = 1000.0f / rate;
    if (cardMs >= 0.85f * room && cardMs >= gameMs) return "The graphics card is the limit: lower the resolution.";
    if (gameMs >= 0.85f * room) return "The processor is the limit: fewer bots or a lower refresh rate.";
    if (fps > 0.45f * rate && fps < 0.55f * rate) return "Held at half: turn off Motion Smoothing in SteamVR.";
    return "";
}

// A minute of playing at a time, out of the two seconds that are counted together.
class Minute {
public:
    float fps = 0, lowest = 0, gameMs = 0, cardMs = 0;      // of the minute that has just ended

    // True when a minute is full. What comes right after a pause does not count: a map that has
    // just loaded is slow for a moment, and says nothing.
    bool Add(float nowFps, float nowGame, float nowCard) {
        if (settle > 0) { settle--; return false; }
        if (0 == count || nowFps < low) low = nowFps;
        sum[0] += nowFps; sum[1] += nowGame; sum[2] += nowCard;
        if (++count < kPieces) return false;
        fps = sum[0] / kPieces; gameMs = sum[1] / kPieces; cardMs = sum[2] / kPieces; lowest = low;
        Empty();
        return true;
    }
    void Pause() { Empty(); settle = 3; }
private:
    static const int kPieces = 30;
    int count = 0, settle = 3;
    float sum[3] = { 0, 0, 0 }, low = 0;
    void Empty() { count = 0; sum[0] = sum[1] = sum[2] = 0; low = 0; }
};

} // namespace AfxVrSpeed
