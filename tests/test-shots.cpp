// Catching CS2's function for a shot, against made-up ones in a real client.dll, with the real
// Detours and the real search. test-shots <folder of client.dll> <moved|left>

#include "stand-in/shots/stdafx.h"
#include "../src/AfxHookSource2/MirvVrShots.h"
#include "check.h"

#include <stdarg.h>
#include <string>

static std::string g_Log;
static void Print(const char * format, ...) { char t[1200]; va_list a; va_start(a, format); vsnprintf(t, sizeof(t), format, a); va_end(a); g_Log += t; printf("%s", t); }
#include "../shared/AfxConsole.h"
namespace advancedfx { Con_Printf_t Message = Print; }

using namespace AfxVrBarrel;
struct Three { float x, y, z; };
struct Told { Three at, way; float inaccuracy, spread; int seed, calls; double sum; };

int main(int count, char ** words) {
    if (count < 3) return 2;
    const std::string file = std::string(words[1]) + "\\client.dll";
    const bool moves = 0 == strcmp(words[2], "moved"), direction = count > 3;
    HMODULE dll = LoadLibraryA(file.c_str());
    CHECK(dll);
    if (!dll) return 1;
    typedef void (*Shoot_t)(float, float, float, float, float, float, int);
    Shoot_t shoot = (Shoot_t)GetProcAddress(dll, "Shoot");
    Told * told = (Told *)GetProcAddress(dll, "g_Told");
    CHECK(shoot && told);

    MirvVrShots::Now now;
    MirvVrShots::Tell(now);
    CHECK(MirvVrShots::kIdle == MirvVrShots::Get());          // nobody wants it: nothing is touched
    now.wanted = now.calm = true;
    for (int i = 0; i < 400 && MirvVrShots::Get() < MirvVrShots::kMissing; i++) { MirvVrShots::Tell(now); Sleep(5); }
    const auto fire = [&](float x, float y, float z, float pitch, float yaw, int seed) {
        now.eyes.x = x; now.eyes.y = y; now.eyes.z = z; now.pitch = pitch; now.yaw = yaw;
        MirvVrShots::Tell(now);
        told->calls = 0;
        const float r = 0.0174532925f;
        if (direction) shoot(x, y, z, cosf(pitch * r) * cosf(yaw * r), cosf(pitch * r) * sinf(yaw * r), -sinf(pitch * r), seed);
        else shoot(x, y, z, pitch, yaw, 0, seed);
        // Whatever is done to the place, everything else gets there as it was.
        CHECK(1 == told->calls && seed == told->seed && 0.25f == told->inaccuracy && 0.5f == told->spread);
        if (!direction) CHECK(fabsf(told->way.x - pitch) < 0.001f && fabsf(told->way.y - yaw) < 0.001f);
    };
    const auto off = [&](float x, float y, float z) { return fabsf(told->at.x - x) + fabsf(told->at.y - y) + fabsf(told->at.z - z); };

    now.along = true;
    now.barrel[0] = 20; now.barrel[1] = -7; now.barrel[2] = 11;
    // Learning: from four spots, to different sides, with somebody else's shots in between.
    for (int i = 0; i < 45 && MirvVrShots::Get() < MirvVrShots::kClear; i++) {
        const float x = 100.0f + 31.0f * (float)i, y = -450.0f + 3.0f * (float)i;
        fire(x, y, 70, 2.0f + (float)(i % 5), 20.0f + 17.0f * (float)i - (i > 9 ? 360.0f : 0.0f), 3 + i);
        CHECK(off(x, y, 70) < 0.001f || MirvVrShots::kClear == MirvVrShots::Get());
        now.eyes.x += 300; MirvVrShots::Tell(now); shoot(5, 5, 5, 1, 1, 0, 1);
        CHECK(fabsf(told->at.x - 5) < 0.001f);
    }
    CHECK((MirvVrShots::kClear == MirvVrShots::Get()) == moves);

    fire(1000, 2000, 64, 5, 90, 9);
    CHECK(moves ? off(1020, 1993, 75) < 0.001f : off(1000, 2000, 64) < 0.001f);
    CHECK((moves ? 1u : 0u) == MirvVrShots::Moved());
    // With a kick of twelve degrees on it, still the player's own.
    now.eyes.x = 1000; now.eyes.y = 2000; now.eyes.z = 64; now.pitch = 5; now.yaw = 90; MirvVrShots::Tell(now);
    if (!direction) { shoot(1003, 2001, 64, -7, 95, 0, 9); CHECK(moves ? off(1023, 1994, 75) < 0.001f : off(1003, 2001, 64) < 0.001f); }
    // Somebody else's, the aim not turned, and a gun further away than any arm.
    if (!direction) { shoot(1040, 2001, 64, 5, 90, 0, 9); CHECK(off(1040, 2001, 64) < 0.001f); }
    now.along = false; fire(1000, 2000, 64, 5, 90, 9); CHECK(off(1000, 2000, 64) < 0.001f);
    now.along = true; now.barrel[0] = 95; fire(1000, 2000, 64, 5, 90, 9); CHECK(off(1000, 2000, 64) < 0.001f);
    now.barrel[0] = 20; fire(1000, 2000, 64, 5, 90, 9); CHECK(moves ? off(1020, 1993, 75) < 0.001f : off(1000, 2000, 64) < 0.001f);
    // A hundred thousand of them: nothing is used up.
    if (moves) for (int i = 0; i < 100000; i++) shoot(1000, 2000, 64, direction ? 0.0f : 5.0f, direction ? 1.0f : 90.0f, 0, i);
    // Turned round while nobody told: that is not believed for long.
    if (moves && !direction) { for (int i = 0; i < 20; i++) shoot(1000, 2000, 64, 5, -90, 0, 1); CHECK(MirvVrShots::kUnclear == MirvVrShots::Get()); fire(1000, 2000, 64, 5, 90, 9); CHECK(off(1000, 2000, 64) < 0.001f); }
    CHECK(std::string::npos != g_Log.find("AFXVR: shots:"));
    printf("\n%d checks, %d failures\n", check::Checks(), check::Failures());
    return check::Failures() ? 1 : 0;
}
