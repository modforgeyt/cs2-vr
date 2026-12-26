// Tests for MirvVrModels.h: files that are not whole, and which way a model lies. The files are
// made here; none of Valve's is in this project.
#include <string.h>
#include <fstream>
#include <string>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrModels.h"

using namespace MirvVrModels;

static void Put(Bytes & b, uint32_t v, int n) { for (int i = 0; i < n; i++) b.push_back((uint8_t)(v >> (8 * i))); }
static void Put(Bytes & b, const std::string & s) { b.insert(b.end(), s.begin(), s.end()); b.push_back(0); }
static uint32_t Crc(const Bytes & b) { uint32_t c = 0xffffffffu; for (size_t i = 0; i < b.size(); i++) { c ^= b[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1))); } return ~c; }
static bool Save(const std::string & name, const Bytes & b) { std::ofstream f(name.c_str(), std::ios::binary); f.write((const char *)b.data(), (std::streamsize)b.size()); return (bool)f; }

// Two files in one package: the first in a file beside it, the second cut in two.
static Bytes MakePackage(const Bytes & one, const Bytes & two, size_t before) {
    Bytes tree;
    Put(tree, std::string("vmdl_c")); Put(tree, std::string("weapons/models/ak47")); Put(tree, std::string("weapon_rif_ak47"));
    Put(tree, Crc(one), 4); Put(tree, 0, 2); Put(tree, 3, 2); Put(tree, 5, 4); Put(tree, (uint32_t)one.size(), 4); Put(tree, 0xffff, 2);
    tree.push_back(0);
    Put(tree, std::string("sounds")); Put(tree, std::string("two"));
    Put(tree, Crc(two), 4); Put(tree, (uint32_t)before, 2); Put(tree, 0x7fff, 2); Put(tree, 0, 4); Put(tree, (uint32_t)(two.size() - before), 4); Put(tree, 0xffff, 2);
    tree.insert(tree.end(), two.begin(), two.begin() + (long)before);
    tree.push_back(0); tree.push_back(0); tree.push_back(0);
    Bytes file;
    Put(file, 0x55aa1234u, 4); Put(file, 2, 4); Put(file, (uint32_t)tree.size(), 4);
    for (int i = 0; i < 4; i++) Put(file, 0, 4);
    file.insert(file.end(), tree.begin(), tree.end());
    file.insert(file.end(), two.begin() + (long)before, two.end());
    return file;
}

static void TestPackage() {
    check::Case("a package: only what was asked for, whole and right");
    Bytes one, two, got;
    for (int i = 0; i < 300; i++) one.push_back((uint8_t)(i * 7));
    for (int i = 0; i < 50; i++) two.push_back((uint8_t)(i * 3));
    const Bytes file = MakePackage(one, two, 20);
    Bytes beside(5, 9);
    beside.insert(beside.end(), one.begin(), one.end());
    CHECK(Save("test-pak_dir.vpk", file) && Save("test-pak_003.vpk", beside));
    const std::string ak = "weapons/models/ak47/weapon_rif_ak47.vmdl_c";
    Package p;
    CHECK(p.Open("test-pak_dir.vpk", { "weapons/models/" }) && 1 == p.Count() && p.Has(ak) && 300 == p.SizeOf(ak));
    CHECK(p.Read(ak, got) && got == one && p.Read(ak, got, 10) && 10 == got.size() && got[9] == one[9]);
    CHECK(!p.Read("nothing", got));
    CHECK(p.Open("test-pak_dir.vpk", {}) && 2 == p.Count() && p.Read("sounds/two.vmdl_c", got) && got == two);
    beside[40] ^= 1;
    CHECK(Save("test-pak_003.vpk", beside) && !p.Read(ak, got));       // its checksum is wrong
    beside.resize(100);
    CHECK(Save("test-pak_003.vpk", beside) && !p.Read(ak, got));       // and here it ends too soon
    CHECK(!p.Open("test-nothing_dir.vpk", {}) && !p.Open("test-pak_003.vpk", {}));
    for (size_t n = 0; n + 1 < file.size() - 30; n += 7) {
        CHECK(Save("test-pak_dir.vpk", Bytes(file.begin(), file.begin() + (long)n)));
        p.Open("test-pak_dir.vpk", {});                                // may not fall over, whatever it says
        p.Read(ak, got);
    }
    for (size_t n = 12; n < file.size(); n++) for (int with = 0; with < 256; with += 255) {
        Bytes bad = file;
        bad[n] = (uint8_t)with;
        CHECK(Save("test-pak_dir.vpk", bad));
        p.Open("test-pak_dir.vpk", {});                                // and has to come to an end
    }
    remove("test-pak_dir.vpk");
    remove("test-pak_003.vpk");
}

// A picture as CS2 keeps it: four bytes a point, the smallest first.
static Bytes MakePicture(int w, int h, int mips, int format) {
    Bytes b;
    Put(b, 0, 4); Put(b, 12, 2); Put(b, 1, 2); Put(b, 8, 4); Put(b, 1, 4);
    b.push_back('D'); b.push_back('A'); b.push_back('T'); b.push_back('A');
    Put(b, 8, 4); Put(b, 40, 4);
    Put(b, 1, 2); Put(b, 0, 2); for (int i = 0; i < 4; i++) Put(b, 0, 4);
    Put(b, (uint32_t)w, 2); Put(b, (uint32_t)h, 2); Put(b, 1, 2);
    b.push_back((uint8_t)format); b.push_back((uint8_t)mips);
    Put(b, 0, 4); Put(b, 8, 4); Put(b, 0, 4);
    for (int m = mips - 1; m >= 0; m--) b.insert(b.end(), (size_t)((w >> m ? w >> m : 1) * (h >> m ? h >> m : 1) * 4), (uint8_t)(m + 1));
    return b;
}

static void TestPicture() {
    check::Case("a picture, and no larger a part of it than was asked for");
    const Bytes file = MakePicture(64, 32, 6, 4);
    Picture p;
    CHECK(ReadPicture(file, 1024, p) && kRgba8 == p.format && 64 == p.width && 32 == p.height && 6 == p.mips.size() && 64 * 32 * 4 == (int)p.mips[0].size() && 1 == p.mips[0][5] && 6 == p.mips[5][0]);
    const size_t needs = PictureNeeds(file, 16);
    CHECK(needs > 0 && needs < file.size() / 4);
    CHECK(ReadPicture(Bytes(file.begin(), file.begin() + (long)needs), 16, p) && 16 == p.width && 8 == p.height && 4 == p.mips.size() && 3 == p.mips[0][0]);
    for (size_t n = 0; n < file.size(); n += n < 100 ? 1 : 97) CHECK(!ReadPicture(Bytes(file.begin(), file.begin() + (long)n), 1024, p));
    CHECK(!ReadPicture(MakePicture(64, 32, 6, 99), 1024, p));
}

static void TestRubbish() {
    check::Case("rubbish is refused and nothing falls over");
    uint32_t x = 12345;
    for (int round = 0; round < 3000; round++) {
        Bytes b;
        const int n = 8 + round % 200;
        for (int i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; b.push_back((uint8_t)(x >> 24)); }
        static const uint8_t kinds[] = { 1, 2, 3, 4, 5 };
        b[0] = kinds[round % 5]; b[1] = '3'; b[2] = 'V'; b[3] = 'K';
        Kv kv;
        ReadKv3(b.data(), b.size(), kv);
        Put(b, 0, 2);
        b[4] = 12; b[5] = 0;
        Picture p; Material m; Model model; std::string why;
        CHECK(!ReadPicture(b, 512, p) && !ReadMaterial(b, m));
        CHECK(!ReadModel([&b](const std::string &, Bytes & out, size_t) { out = b; return true; }, "x.vmdl", 0, model, why) && !why.empty());
    }
}

static void Box(Model & m, float x0, float y0, float z0, float x1, float y1, float z1) {
    const uint32_t from = (uint32_t)m.vertices.size();
    for (int i = 0; i < 8; i++) { Vertex v = {}; v.at[0] = i & 1 ? x1 : x0; v.at[1] = i & 2 ? y1 : y0; v.at[2] = i & 4 ? z1 : z0; v.out[2] = 1; v.along[0] = 1; m.vertices.push_back(v); }
    for (uint32_t i = 0; i < 8; i++) for (uint32_t k = 0; k < 3; k++) m.indices.push_back(from + (i + k) % 8);
    for (int k = 0; k < 3; k++) { m.lo[k] = 1e9f; m.hi[k] = -1e9f; }
    for (size_t i = 0; i < m.vertices.size(); i++) for (int k = 0; k < 3; k++) { const float a = m.vertices[i].at[k]; if (a < m.lo[k]) m.lo[k] = a; if (a > m.hi[k]) m.hi[k] = a; }
}

static void TestStraighten() {
    check::Case("a gun lies with its front along -z, however it was made");
    for (int way = 0; way < 4; way++) for (int muzzle = 0; muzzle < 2; muzzle++) {
        const float s = way & 1 ? -1.0f : 1.0f;
        Model m;
        // Thirty inches long: a thick butt behind, and a thin barrel in front.
        if (way < 2) { Box(m, -10 * s, -1, -4, 5 * s, 1, 2); Box(m, 5 * s, -0.4f, 0, 20 * s, 0.4f, 1); }
        else { Box(m, -1, -10 * s, -4, 1, 5 * s, 2); Box(m, -0.4f, 5 * s, 0, 0.4f, 20 * s, 1); }
        if (muzzle) { m.hasMuzzle = true; m.muzzle[0] = way < 2 ? 20 * s : 0; m.muzzle[1] = way < 2 ? 0 : 20 * s; m.muzzle[2] = 0.5f; }
        float f[3];
        CHECK(Straighten(m, 0.76f, kAlong, nullptr, f));
        CHECK_NEAR(f[way < 2 ? 0 : 1], s, 1e-5f);
        float front = 1e9f, back = -1e9f, up = 0;
        for (size_t i = 0; i < m.vertices.size(); i++) { const float * a = m.vertices[i].at; if (a[2] < front) front = a[2]; if (a[2] > back) { back = a[2]; } if (i < 8 && a[1] < up) up = a[1]; }
        CHECK_NEAR(front, -0.381f, 1e-3f); CHECK_NEAR(back, 0.381f, 1e-3f); CHECK_NEAR(up, -0.0762f, 1e-3f);
        CHECK(m.vertices[8].at[2] < 0.01f && m.vertices[15].at[2] < 0.01f);        // the barrel is in front
        CHECK_NEAR(m.vertices[0].out[1], 1.0f, 1e-5f);
    }
    check::Case("a grenade stands, the bomb shows its face, and the wrong size is refused");
    Model g; float f[3];
    Box(g, -1, -1, 0, 1, 1, 5);
    CHECK(Straighten(g, 0.13f, kStanding, nullptr, f)); CHECK_NEAR(g.hi[1], 2.5f * 0.0254f, 1e-4f);
    Model b;
    Box(b, -3, -5, 0, 3, 5, 2);
    CHECK(Straighten(b, 0.24f, kFlat, nullptr, f)); CHECK_NEAR(b.hi[0], 5 * 0.0254f, 1e-4f); CHECK_NEAR(b.hi[1], 3 * 0.0254f, 1e-4f); CHECK_NEAR(b.hi[2], 0.0254f, 1e-4f);
    Model big;
    Box(big, -300, -5, 0, 300, 5, 2);
    CHECK(!Straighten(big, 0.8f, kAlong, nullptr, f));
}

// A character of ours, told the way CS2 tells its own: x ahead, z up, in inches.
static Model MakeCharacter() {
    using namespace MirvVrFigure;
    const Build b = Ordinary();
    Model m;
    const auto bone = [&](const std::string & name, int parent, const V3 & at) {
        const float k = 64.0f / b.eyes.y;
        const MirvVrModels::Bone o = { name, parent, { -at.z * k, -at.x * k, at.y * k } };
        m.bones.push_back(o);
        return (int)m.bones.size() - 1;
    };
    int up = bone("root_motion", -1, Vec(0, 0, 0));
    const char * const middle[6] = { "pelvis", "spine_1", "spine_2", "spine_3", "neck_0", "head_0" };
    int spine[6];
    for (int i = 0; i < 6; i++) up = spine[i] = bone(middle[i], up, b.joint[i]);
    bone("eyeball_l", up, b.eyes); bone("eyeball_r", up, b.eyes);
    bone("holster", spine[0], b.joint[kPelvis]);
    for (int s = 0; s < 2; s++) {
        const std::string side = s ? "_R" : "_L";
        const auto j = [&](int k) { return b.joint[Of(s, k)]; };
        int a = bone("clavicle" + side, spine[3], j(kClavicle));
        a = bone("arm_upper" + side, a, j(kUpperArm));
        a = bone("arm_lower" + side, a, j(kForearm));
        bone("arm_lower" + side + "_TWIST", a, Mix(j(kForearm), j(kHand), 0.2f));
        bone("arm_lower" + side + "_TWIST1", a, Mix(j(kForearm), j(kHand), 0.8f));
        a = bone("hand" + side, a, j(kHand));
        const char * const fingers[5] = { "finger_thumb_", "finger_index_", "finger_middle_", "finger_ring_", "finger_pinky_" };
        for (int f = 0; f < 5; f++) { int last = a; for (int k = 0; k < 3; k++) last = bone(fingers[f] + std::string(1, (char)('0' + k)) + side, last, b.joint[Finger(s, f, k)]); }
        a = bone("leg_upper" + side, spine[0], j(kThigh));
        a = bone("leg_lower" + side, a, j(kShin));
        a = bone("ankle" + side, a, j(kFoot));
        bone("ball" + side, a, j(kToes));
    }
    // A triangle on every bone.
    for (size_t i = 0; i < m.bones.size(); i++) for (int k = 0; k < 3; k++) {
        MirvVrModels::Vertex v = {};
        for (int c = 0; c < 3; c++) v.at[c] = m.bones[i].at[c] + (c == k ? 0.5f : 0.0f);
        v.out[0] = 1; v.along[2] = 1;
        m.indices.push_back((uint32_t)m.vertices.size());
        m.vertices.push_back(v);
        Weight w = {};
        w.bone[0] = (int)i; w.share[0] = 1;
        m.weights.push_back(w);
    }
    const Piece all = { 0, 0, (uint32_t)m.indices.size() };
    m.pieces.push_back(all);
    m.materials.resize(1);
    return m;
}

static void TestCharacter() {
    using namespace MirvVrFigure;
    check::Case("one of CS2's characters as the player's body");
    const Build ours = Ordinary();
    Model m = MakeCharacter();
    const std::vector<MirvVrModels::Bone> bones = m.bones;
    Build b;
    std::vector<Skin> skin;
    std::string why;
    CHECK(Embody(m, b, skin, why) && skin.size() == m.vertices.size());
    CHECK(fabsf(b.eyes.y - 1.626f) < 0.001f);
    for (int i = 0; i < kBones; i++) if (i < kSide || ((i - kSide) % kPerSide != kForearmA && (i - kSide) % kPerSide != kForearmB)) CHECK(Long(b.joint[i] - ours.joint[i] * (1.626f / ours.eyes.y)) < 0.002f);
    // Its head is gone and nothing else, and what the figure has no joint for goes with its neighbour.
    CHECK(m.indices.size() == 3 * (bones.size() - 3) && 1 == m.pieces.size() && m.pieces[0].count == m.indices.size());
    for (size_t i = 0; i < bones.size(); i++) {
        const int on = skin[i * 3].bone[0];
        CHECK(on < kBones && fabsf(skin[i * 3].share[0] - 1.0f) < 1e-5f);
        if ("holster" == bones[i].name) CHECK(kPelvis == on);
        if ("arm_lower_R_TWIST" == bones[i].name) CHECK(Of(1, kForearmA) == on);
        if ("arm_lower_L_TWIST1" == bones[i].name) CHECK(Of(0, kForearmB) == on);
        if ("ball_L" == bones[i].name) CHECK(Of(0, kToes) == on);
    }
    // It can be moved like the mod's own.
    Body body;
    Pose pose;
    Input in;
    in.eyes[1] = 1.626f;
    for (int i = 0; i < 20; i++) body.Solve(b, in, pose);
    CHECK(pose.valid);

    // Not one: a name is missing, it lies down, it is as small as a toy, or its skin is not whole.
    for (size_t i = 0; i < bones.size(); i++) {
        const std::string & n = bones[i].name;
        if ("root_motion" == n || "holster" == n || 0 == n.compare(0, 7, "eyeball") || std::string::npos != n.find("TWIST")) continue;
        Model bad = MakeCharacter();
        bad.bones[i].name = "x";
        why.clear();
        CHECK(!Embody(bad, b, skin, why) && !why.empty());
    }
    Model flat = MakeCharacter(), toy = MakeCharacter(), bare = MakeCharacter(), lost = MakeCharacter();
    for (size_t i = 0; i < flat.bones.size(); i++) { std::swap(flat.bones[i].at[0], flat.bones[i].at[2]); for (int k = 0; k < 3; k++) toy.bones[i].at[k] *= 0.1f; }
    bare.weights.pop_back();
    CHECK(!Embody(flat, b, skin, why)); CHECK(!Embody(toy, b, skin, why)); CHECK(!Embody(bare, b, skin, why));
    for (size_t i = 0; i < lost.weights.size(); i++) lost.weights[i].bone[0] = 99999;
    CHECK(Embody(lost, b, skin, why) && skin[0].bone[0] < kBones);
    Model empty;
    CHECK(!Embody(empty, b, skin, why));
}

static void RunTests() {
    TestCharacter();
    TestPackage();
    TestPicture();
    TestRubbish();
    TestStraighten();
}
CHECK_MAIN()
