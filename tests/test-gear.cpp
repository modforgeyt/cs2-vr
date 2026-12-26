// Tests for MirvVrGear.h: that every thing on the belt comes out whole, and hangs where the hand
// reaches for it.
#include <string.h>
#include <string>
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
    TestAmmo();
    TestStuffs();
}
CHECK_MAIN()
