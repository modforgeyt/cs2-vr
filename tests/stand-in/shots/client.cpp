// A client.dll with one made-up function for a shot in it, for test-shots.cpp. It has the texts
// that CS2's own has, and says where it was told to start. Where it gets that from is SHOT_KIND:
// 1 the second and third value, 2 values on the stack, 3 one block for the whole shot, 4 the place
// twice, 5 no texts, 6 the direction as three numbers of length one.
#include <windows.h>
#include <stdio.h>
#include <string.h>

struct Three { float x, y, z; };
struct Told { Three at, way; float inaccuracy, spread; int seed, calls; double sum; };
extern "C" __declspec(dllexport) Told g_Told = {};
extern "C" __declspec(dllexport) volatile int g_Wrong = 0;

#if defined(_MSC_VER)
#define APART __declspec(noinline)
#else
#define APART __attribute__((noipa))
#endif

static APART void Say(const char * text, const char * more) { if (g_Wrong > 100) printf(text, more); }
static APART void Keep(const Three & at, const Three & way, float inaccuracy, float spread, int seed) {
    g_Told.at = at; g_Told.way = way; g_Told.inaccuracy = inaccuracy; g_Told.spread = spread; g_Told.seed = seed; g_Told.calls++;
    // Enough work of its own that nothing is left out, and that registers are really used.
    double sum = 0;
    for (int i = 0; i < 40; i++) sum += (double)(at.x + way.y) * i / (1 + seed);
    g_Told.sum = sum;
}

#if SHOT_KIND == 5
#define T1 "a"
#define T2 "b"
#define T3 "c"
#else
#define T1 "FX_FireBullets: GetCSWeaponDataFromItem failed for weapon %s\n"
#define T2 "FX_FireBullets: GetItemDefinition failed\n"
#define T3 "FX_FireBullets: GetWeaponEconDataFromItem failed for weapon %s\n"
#endif
#define WORDS if (1 == g_Wrong) Say(T1, "x"); if (2 == g_Wrong) Say(T2, "x"); if (3 == g_Wrong) Say(T3, "x")

struct Block { int player; Three at, way; float inaccuracy, spread; int seed; };

#if SHOT_KIND == 2
static APART void Fire(int player, void * gun, float inaccuracy, float spread, int seed, const Three & at, int mode, const Three & way) {
    WORDS; if (player < 0 || mode < 0 || !gun) return;
    Keep(at, way, inaccuracy, spread, seed);
}
#elif SHOT_KIND == 3
static APART void Fire(const Block & all, int mode) { WORDS; if (mode < 0) return; Keep(all.at, all.way, all.inaccuracy, all.spread, all.seed); }
#elif SHOT_KIND == 4
static APART void Fire(const Three & at, const Three & way, const Three & again, int seed, float inaccuracy, float spread) { WORDS; Three m = { at.x, at.y, again.z }; Keep(m, way, inaccuracy, spread, seed); }
#else
static APART void Fire(int player, const Three & at, const Three & way, int weapon, int mode, int seed, float inaccuracy, float spread, void * gun) {
    WORDS; if (player < 0 || weapon < 0 || mode < 0 || !gun) return;
    Keep(at, way, inaccuracy, spread, seed);
}
#endif

// By way of a pointer that could change, so that no compiler makes the call a special one.
static decltype(&Fire) volatile g_Fire = Fire;

extern "C" __declspec(dllexport) void Shoot(float x, float y, float z, float wx, float wy, float wz, int seed) {
    // Not next to each other, as the caller's own would not be either.
    static struct { Three at; char between[600]; Three way; char after[600]; Three again; } here;
    here.at = { x, y, z }; here.way = { wx, wy, wz }; here.again = here.at;
    int gun = 7;
#if SHOT_KIND == 2
    g_Fire(1, &gun, 0.25f, 0.5f, seed, here.at, 1, here.way);
#elif SHOT_KIND == 3
    Block all = { 1, here.at, here.way, 0.25f, 0.5f, seed };
    g_Fire(all, 1);
#elif SHOT_KIND == 4
    g_Fire(here.at, here.way, here.again, seed, 0.25f, 0.5f);
#else
    g_Fire(1, here.at, here.way, 7, 1, seed, 0.25f, 0.5f, &gun);
#endif
    if (memcmp(&here.at, &here.again, sizeof(Three))) g_Told.calls = -1000;       // the caller's own has been changed
}
