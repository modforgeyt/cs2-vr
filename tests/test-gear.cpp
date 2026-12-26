// Tests for MirvVrGear.h: that every thing on the belt comes out whole, and hangs where the hand
// reaches for it.
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrBody.h"
#include "../src/AfxHookSource2/MirvVrGear.h"

using namespace MirvVrGear;

static void Half(const Mesh & m, float out[3]) {
    out[0] = out[1] = out[2] = 0;
    for (size_t i = 0; i < m.vertices.size(); i++) for (int k = 0; k < 3; k++) if (fabsf(m.vertices[i].at[k]) > out[k]) out[k] = fabsf(m.vertices[i].at[k]);
}

static int Items(int * out) {
    int n = 0;
    for (int i = 0; i < 70; i++) if (WeaponLength(i) > 0) out[n++] = i;
    return n;
}

static void TestMeshes() {
    check::Case("every thing is made, whole, the right way out and the right size");
    std::vector<int> things;
    for (int i = kNothing + 1; i <= kGlowBall; i++) things.push_back(i);
    int items[80];
    const int n = Items(items);
    CHECK(n >= 42);
    for (int i = 0; i < n; i++) { things.push_back(kWeapon + items[i]); if (AfxVrBody::GunByIndex(items[i]) && AfxVrBody::kFeedMagazine == AfxVrBody::GunByIndex(items[i])->feed) things.push_back(kMagazine + items[i]); }
    size_t most = 0;
    for (size_t i = 0; i < things.size(); i++) {
        Mesh m;
        const bool made = Build(things[i], m);
        CHECK(made && m.vertices.size() > 8 && m.indices.size() % 3 == 0);
        if (!made) { printf("  thing %i\n", things[i]); continue; }
        most = m.indices.size() / 3 > most ? m.indices.size() / 3 : most;
        double inside = 0;
        int bad = 0;
        for (size_t k = 0; k + 2 < m.indices.size(); k += 3) {
            if (m.indices[k] >= m.vertices.size() || m.indices[k + 1] >= m.vertices.size() || m.indices[k + 2] >= m.vertices.size()) { bad++; break; }
            const float * a = m.vertices[m.indices[k]].at, * b = m.vertices[m.indices[k + 1]].at, * c = m.vertices[m.indices[k + 2]].at;
            inside += a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
        }
        for (size_t k = 0; k < m.vertices.size(); k++) {
            const Vertex & v = m.vertices[k];
            const float l = v.out[0] * v.out[0] + v.out[1] * v.out[1] + v.out[2] * v.out[2], t = v.along[0] * v.along[0] + v.along[1] * v.along[1] + v.along[2] * v.along[2];
            if (!(fabsf(l - 1) < 0.01f && fabsf(t - 1) < 0.01f) || (v.kind & 255) >= (unsigned)kStuffCount) bad++;
        }
        CHECK(0 == bad && inside > 0);
        if (bad || !(inside > 0)) printf("  thing %i: %i bad, %g\n", things[i], bad, inside);
        if (things[i] >= kWeapon) {
            float h[3];
            Half(m, h);
            const float longest = 2 * (h[0] > h[1] ? (h[0] > h[2] ? h[0] : h[2]) : (h[1] > h[2] ? h[1] : h[2])), should = things[i] >= kMagazine ? MagazineLength(things[i] - kMagazine) : WeaponLength(things[i] - kWeapon);
            CHECK(longest > should * 0.6f && longest < should * 1.5f);
            if (!(longest > should * 0.6f && longest < should * 1.5f)) printf("  thing %i is %.3f and should be %.3f\n", things[i], (double)longest, (double)should);
        }
    }
    CHECK(most < 80000);
    Mesh none;
    CHECK(!Build(0, none) && !Build(-5, none) && !Build(kWeapon + 77, none) && !Build(kMagazine + 42, none) && !Build(99999, none));
}

static void Turn(const float q[4], const float v[3], float out[3], bool back) {
    const float x = back ? -q[0] : q[0], y = back ? -q[1] : q[1], z = back ? -q[2] : q[2], w = q[3];
    const float t[3] = { 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0]) };
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

static bool HalfOf(int thing, float out[3]) {
    static std::map<int, std::vector<float>> known;
    std::vector<float> & half = known[thing];
    if (half.empty()) { Mesh m; half.assign(3, 0.0f); if (Build(thing, m)) Half(m, &half[0]); }
    for (int k = 0; k < 3; k++) out[k] = half[(size_t)k];
    return half[0] > 0.0f;
}

static void TestRadio() {
    check::Case("the walkie-talkie hangs where the hand reaches for it, and clear of the grenades");
    const int grenades[] = { 43, 44, 45, 46, 47, 48 };
    for (int body = 0; body < 2; body++) for (int team = 0; team < 2; team++) {
        float clear = 1;
        for (int g : grenades) {
            const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(g);
            Worn w;
            w.team = team; w.body = 1 == body; w.radio = w.radioClip = true; w.item[gun->slot] = g;
            // How far round the mod's own two are.
            if (body) { w.girth.half = kCt == team ? 0.175f : 0.181f; w.girth.ahead = kCt == team ? 0.146f : 0.160f; w.girth.behind = kCt == team ? 0.140f : 0.144f; w.girth.chest = kCt == team ? 0.154f : 0.149f; }
            Placed p[kMostPlaced];
            const int count = Dress(w, HalfOf, p);
            const Placed * clip = nullptr, * radio = nullptr;
            for (int k = 0; k < count; k++) { if (kRadioClipCt == p[k].thing || kRadioClipT == p[k].thing) clip = p + k; if (kRadio == p[k].thing) radio = p + k; }
            CHECK(clip && radio);
            if (!clip || !radio) continue;
            const AfxVrBody::Place at = AfxVrBody::RadioPlace(0.62f, 1 == body);
            const float d[3] = { radio->at[0] - at.right, radio->at[1] - 0.62f - at.up, -radio->at[2] - kBehind - at.forward };
            const float away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            CHECK(away < 0.02f || 44 != g);
            if (!(away < 0.02f) && 44 == g) printf("  body %d: %.3f %.3f %.3f away\n", body, (double)d[0], (double)d[1], (double)d[2]);
            for (int k = 0; k < count; k++) {
                if (p[k].slot != gun->slot) continue;                  // the grenade, and what it hangs in
                Mesh m;
                CHECK(Build(p[k].thing, m));
                for (size_t i = 0; i < m.vertices.size(); i++) {
                    const float v[3] = { m.vertices[i].at[0] * p[k].size[0], m.vertices[i].at[1] * p[k].size[1], m.vertices[i].at[2] * p[k].size[2] };
                    float o[3], in[3];
                    Turn(p[k].turn, v, o, false);
                    for (int c = 0; c < 3; c++) o[c] += p[k].at[c] - clip->at[c];
                    Turn(clip->turn, o, in, true);
                    const float out[3] = { fabsf(in[0]) - 0.033f, fabsf(in[1]) - 0.055f, fabsf(in[2]) - 0.020f };
                    const float most = fmaxf(out[0], fmaxf(out[1], out[2]));
                    if (most < clear) clear = most;
                }
            }
        }
        CHECK(clear > 0.004f);
        printf("  %s, %s: the nearest grenade is %.1f mm from the radio's holder\n", body ? "body" : "belt alone", kCt == team ? "CT" : "T", (double)clear * 1000);
    }
}

static void TestDress() {
    check::Case("what hangs on the belt is where the hand reaches for it");
    int items[80];
    const int n = Items(items);
    for (int team = 0; team < 2; team++) for (int down = 45; down <= 80; down += 5) for (int i = 0; i < n; i++) {
        const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(items[i]);
        CHECK(gun && gun->slot >= 0 && gun->slot < kSlots);
        if (!gun) continue;
        Worn w;
        w.team = team;
        w.height = (float)down / 62.0f;
        w.item[gun->slot] = items[i];
        Placed p[kMostPlaced];
        const int count = Dress(w, nullptr, p);
        int found = 0;
        for (int k = 0; k < count; k++) {
            CHECK_NEAR(p[k].turn[0] * p[k].turn[0] + p[k].turn[1] * p[k].turn[1] + p[k].turn[2] * p[k].turn[2] + p[k].turn[3] * p[k].turn[3], 1.0f, 1e-3f);
            CHECK(p[k].thing == (team == kCt ? kBeltCt : kBeltT) || p[k].thing == (team == kCt ? kRigCt : kRigT) || p[k].slot == gun->slot);
            if (p[k].thing != kWeapon + items[i]) continue;
            found++;
            const AfxVrBody::Place at = AfxVrBody::SlotPlace(gun->slot, (float)down * 0.01f);
            const float d[3] = { p[k].at[0] - at.right, p[k].at[1] - (float)down * 0.01f - at.up, -p[k].at[2] - kBehind - at.forward };
            const float away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            CHECK(away < 0.16f);                                    // the reach of a hand is 0.17
            if (!(away < 0.16f)) printf("  item %i, belt %i: %.3f away\n", items[i], down, (double)away);
        }
        CHECK(1 == found);
    }
}

static void TestAmmo() {
    check::Case("as many magazines as are left, in as many pouches as the gun has");
    for (int feed = kShortMagazines; feed <= kLoaders; feed++) for (int places = 1; places <= 5; places++) for (int left = 0; left <= 14; left++) {
        Worn w;
        w.feed = feed; w.gun = kShells == feed ? 35 : kLoaders == feed ? 64 : kBoxes == feed ? 14 : kShortMagazines == feed ? 4 : 7; w.places = places; w.left = left;
        Placed p[kMostPlaced];
        const int count = Dress(w, nullptr, p), thing = kShells == feed ? (int)kShell : kLoaders == feed ? (int)kLoader : kBoxes == feed ? (int)kBox : kMagazine + w.gun;
        int rounds = 0, pouches = 0;
        for (int i = 0; i < count; i++) { if (p[i].thing == thing) rounds++; else if (kAtPouch == p[i].slot) pouches++; }
        const int most = kShells == feed ? 12 : 5;
        CHECK(rounds == (left < most ? left : most));
        CHECK(pouches == (kShells == feed ? 1 : (places > left ? places : left) > 5 ? 5 : (places > left ? places : left)));
    }
    Worn full;
    for (int i = 0; i < kSlots; i++) full.item[i] = 7;
    full.feed = kShells; full.gun = 35; full.left = 99; full.lighter = true;
    Placed p[kMostPlaced];
    CHECK(Dress(full, nullptr, p) < kMostPlaced);
}

static void TestStuffs() {
    check::Case("each stuff is painted, and not all one colour");
    std::vector<uint8_t> colour, surface;
    for (int i = 0; i < kStuffCount; i++) {
        PaintStuff(i, colour, surface);
        const size_t size = (size_t)kPaintSize * kPaintSize * 4;
        CHECK(colour.size() == size && surface.size() == size);
        int differ = 0;
        for (size_t k = 4; k < colour.size(); k += 4) if (colour[k] != colour[k - 4] || surface[k + 3] != surface[k - 1]) differ++;
        CHECK(differ > 1000 || kGlass == i);
    }
}

static void RunTests() {
    TestMeshes();
    TestDress();
    TestRadio();
    TestAmmo();
    TestStuffs();
}
CHECK_MAIN()
