// The room of the practice range, made from numbers like everything else here. Where its walls are
// and what stands in it is in MirvVrRange.h. Part of MirvVrGear.cpp, included inside its anonymous
// namespace.

// A flat sheet from `at` along `across` and `up`, its face where the two turn to. In pieces, so
// that the light can differ along it.
void Flat(const Pen & p, const V3 & at, const V3 & across, const V3 & up, int columns, int rows, float grain = 6.0f) {
    const float w = Length(across), h = Length(up);
    const auto corner = [&](int i, int j) {
        const float u = (float)i / (float)columns, v = (float)j / (float)rows;
        Corner c;
        c.at = at + across * u + up * v;
        c.uv = V2(u * w / grain, v * h / grain);
        c.wear = 0.0f;
        return c;
    };
    for (int j = 0; j < rows; j++) for (int i = 0; i < columns; i++) p.Quad(corner(i, j), corner(i + 1, j), corner(i + 1, j + 1), corner(i, j + 1));
}

// A number as signs have it: bars, `high` from top to bottom, its middle at nought.
void Digits(const Pen & p, int number, float high) {
    static const unsigned char bars[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const float h = 0.25f * high, w = 0.62f * h, thick = 0.085f * high, deep = 0.0040f;
    const int many = number > 9 ? 2 : 1;
    for (int d = 0; d < many; d++) {
        const unsigned char on = bars[0 == d ? number % 10 : number / 10];
        // A one is two bars at the right, so it goes to the middle of its place.
        const float x = 0.5f * 0.56f * high * (float)(many - 1) - 0.56f * high * (float)d - (1 == (0 == d ? number % 10 : number / 10) ? w : 0.0f);
        const auto bar = [&](float cx, float cy, bool flat) { p.Box(cx, cy, 0, flat ? w + 0.5f * thick : 0.5f * thick, flat ? 0.5f * thick : h + 0.5f * thick, deep, 0.0010f); };
        if (on & 0x01) bar(x, 2 * h, true);
        if (on & 0x02) bar(x + w, h, false);
        if (on & 0x04) bar(x + w, -h, false);
        if (on & 0x08) bar(x, -2 * h, true);
        if (on & 0x10) bar(x - w, -h, false);
        if (on & 0x20) bar(x - w, h, false);
        if (on & 0x40) bar(x, 0, true);
    }
}

void RangeRoom(const Pen & p) {
    using namespace AfxVrRange;
    const float w = kHalfWide, back = kBackWall, end = -kEnd, high = kHigh, deep = back - end;
    const Pen wall = p.With(kPaper, 0xb9bfc4), dark = p.With(kPaper, 0x4a5159), line = p.With(kPaper, 0xe0b640), steel = p.With(kPolymer, 0x565c63);

    // The floor: large tiles of dark rubber, two tones, and the lines of the lanes on it.
    const int columns = 9, rows = 28;
    const float tx = 2 * w / columns, tz = deep / rows;
    for (int j = 0; j < rows; j++) for (int i = 0; i < columns; i++)
        Flat(p.With(kPaper, (i + j) % 2 ? 0x5b636b : 0x545b63), V3(-w + tx * (float)i, 0, back - tz * (float)j), V3(tx, 0, 0), V3(0, 0, -tz), 2, 2);
    for (int s = -1; s <= 1; s += 2) Flat(line, V3((float)s * 1.5f - 0.025f, 0.004f, -0.95f), V3(0.05f, 0, 0), V3(0, 0, end + 1.6f), 1, 24);
    // Where the player's feet stay behind.
    Flat(p.With(kPaper, 0xc8402c), V3(-w, 0.004f, -0.80f), V3(2 * w, 0, 0), V3(0, 0, -0.10f), 18, 1);
    // The dark under each thing that stands there, softer further out.
    for (int i = 0; i < kCount; i++) {
        const float x = kTargets[i].x, z = DepthOf(i);
        const int rings = 18, sides = 32;
        for (int r = 0; r < rings; r++) {
            const float in = (float)r / rings, out = (float)(r + 1) / rings, mid = 0.5f * (in + out), shade = 0.74f + 0.26f * mid * mid * (3.0f - 2.0f * mid);
            const uint32_t t = ((uint32_t)(0x58 * shade) << 16) | ((uint32_t)(0x5f * shade) << 8) | (uint32_t)(0x67 * shade);
            const Pen spot = p.With(kPaper, t);
            for (int k = 0; k < sides; k++) {
                const auto at = [&](float f, int n) { const float a = 2 * kPi * (float)n / sides; Corner c; c.at = V3(x + 0.42f * f * cosf(a), 0.003f, z - 0.36f * f * sinf(a)); c.uv = V2(c.at.x / 6, c.at.z / 6); c.wear = 0; return c; };
                if (r) spot.Quad(at(in, k), at(out, k), at(out, k + 1), at(in, k + 1)); else spot.Tri(at(0, k), at(out, k), at(out, k + 1));
            }
        }
    }

    // The side walls: panels that swallow the sound below, plain above, a rail between the two.
    const int panels = 16;
    const float pz = deep / panels, split = 1.12f;
    for (int s = -1; s <= 1; s += 2) {
        const float x = (float)s * w;
        const V3 along(0, 0, (float)s * pz);
        for (int i = 0; i < panels; i++) {
            const float z = s > 0 ? end + pz * (float)i : back - pz * (float)i;
            Flat(wall, V3(x, split, z), along, V3(0, high - split, 0), 3, 4);
            Flat(dark, V3(x, 0, z), along, V3(0, split, 0), 3, 2);
            // Its padding, a little in front.
            const float mid = z + 0.5f * along.z;
            p.With(kCordura, i % 2 ? 0x8a939c : 0x7d868f).Box(x - (float)s * 0.030f, 0.5f * split, mid, 0.030f, 0.5f * split - 0.060f, 0.5f * pz - 0.030f, 0.014f, 2);
        }
        p.With(kPaper, 0x2f6fb8).Box(x - (float)s * 0.012f, split + 0.03f, 0.5f * (back + end), 0.012f, 0.028f, 0.5f * deep, 0.004f, 24);
        // How far it is, on both sides.
        for (int yards = 5; yards <= 25; yards += 5) {
            const float z = -(float)yards * kYard;
            const Pen sign = p.In(Shift(x - (float)s * 0.010f, 2.02f, z)).In(About(1, (float)s * -90.0f));
            sign.With(kPaper, 0x20262c).Box(0, 0, 0, 0.30f, 0.24f, 0.008f, 0.004f);
            Digits(sign.In(Shift(0, 0, 0.011f)).With(kPaper, 0xf2f4f6), yards, 0.30f);
            line.Box(x - (float)s * 0.006f, 0.5f * (split + high) + 0.12f - 0.30f, z, 0.004f, 0.5f * (high - split) - 0.32f, 0.018f, 0.001f, 4);
            Flat(line, V3(-w, 0.0035f, z + 0.02f), V3(2 * w, 0, 0), V3(0, 0, -0.04f), 18, 1);
        }
    }

    // Behind the player, the dark that a door is in front of; ahead, the trap that takes the bullets.
    Flat(wall, V3(w, 0, back), V3(-2 * w, 0, 0), V3(0, high, 0), 18, 7);
    Flat(p.With(kPaper, 0x0b0d10), V3(kDoorHinge + kDoorWide, 0, back - 0.004f), V3(-kDoorWide, 0, 0), V3(0, kDoorHigh, 0), 2, 4);
    Flat(p.With(kPaper, 0x4a4030), V3(-w, 0, end), V3(2 * w, 0, 0), V3(0, high, 0), 18, 7);
    for (int i = 0; i < 9; i++) for (int j = 0; j < 3; j++)
        p.With(kPaper, (i + j) % 2 ? 0x8f7c5c : 0x877453).Box(-w + 0.5f + (float)i, 0.5f * high / 3 + (float)j * high / 3, end + 0.030f, 0.485f, 0.5f * high / 3 - 0.015f, 0.030f, 0.012f, 2);

    // The ceiling, its beams, and the lamps between them.
    Flat(p.With(kPaper, 0x6d747b), V3(-w, high, end), V3(2 * w, 0, 0), V3(0, 0, deep), 18, 28);
    for (int i = 0; i < 7; i++) {
        const float z = back - 1.6f - 4.0f * (float)i;
        if (z < end + 0.4f) break;
        steel.Box(0, high - 0.09f, z, w, 0.09f, 0.045f, 0.006f, 12);
        for (int k = -1; k <= 1; k++) {
            const float x = 3.0f * (float)k, at = z - 1.9f;
            if (at < end + 0.4f) continue;
            steel.Box(x, high - 0.050f, at, 0.70f, 0.030f, 0.085f, 0.006f);
            Pen lamp = p.With(kPlastic, 0xfff6e6);
            lamp.glow = 1.0f;
            lamp.Box(x, high - 0.088f, at, 0.66f, 0.012f, 0.060f, 0.006f);
        }
    }

    // What the score hangs in: a frame, and two rods to the ceiling.
    const Pen sheet = p.In(Shift(0, kScoreUp, -kScoreAway)).In(About(0, kScoreLean));
    const float hw = 0.5f * kScoreWide, hh = 0.5f * kScoreHigh;
    sheet.With(kPolymer, 0x30363d).Box(0, 0, -0.030f, hw + 0.030f, hh + 0.030f, 0.022f, 0.008f);
    for (int s = -1; s <= 1; s += 2) {
        sheet.With(kPolymer, 0x565c63).Box((float)s * (hw + 0.018f), 0, 0, 0.018f, hh + 0.030f, 0.014f, 0.004f);
        sheet.With(kPolymer, 0x565c63).Box(0, (float)s * (hh + 0.018f), 0, hw + 0.030f, 0.018f, 0.014f, 0.004f);
        steel.Rod(V3((float)s * (hw - 0.25f), kScoreUp + hh - 0.05f, -kScoreAway - 0.03f), V3((float)s * (hw - 0.25f), high, -kScoreAway - 0.03f), 0.012f, 12);
    }
}

void RangeDoor(const Pen & p) {
    using namespace AfxVrRange;
    p.With(kPaint, 0x3d4a56).Box(0.5f * kDoorWide, 0.5f * kDoorHigh, 0, 0.5f * kDoorWide, 0.5f * kDoorHigh, 0.02f, 0.006f);
    for (int s = -1; s <= 1; s += 2) p.With(kBare).Rod(V3(kDoorWide - 0.15f, 1.02f, 0.05f * (float)s), V3(kDoorWide - 0.03f, 1.02f, 0.05f * (float)s), 0.010f, 12, 0.002f);
}

// Who lives behind it. A ball is a line on the lathe, longer one way if it is to be an egg.
void Egg(const Pen & p, float r, float half, float lean = 0.0f) {
    std::vector<V2> line;
    for (int i = 0; i <= 18; i++) {
        const float a = kPi * (float)i / 18.0f, y = -cosf(a);
        line.push_back(V2(0 == i || 18 == i ? 0.0f : r * sinf(a) * (1.0f + lean * y), half * y));
    }
    p.Lathe(line, 28);
}
// One with a size of its own each way.
void Blob(const Pen & p, float rx, float ry, float rz, int sides = 24, int rows = 14) {
    const Pen::Whole whole(p.out);
    std::vector<Corner> sheet;
    for (int j = 0; j <= rows; j++) for (int i = 0; i < sides; i++) {
        const float a = kPi * (float)j / (float)rows, b = 2 * kPi * (float)i / (float)sides, r = 0 == j || rows == j ? 0.0f : sinf(a);
        Corner c;
        c.at = V3(rx * r * cosf(b), ry * r * sinf(b), -rz * cosf(a));
        c.uv = V2(2 * rx * (float)i / (float)sides * kPi, 2 * rz * (float)j / (float)rows);
        c.wear = 0;
        sheet.push_back(c);
    }
    p.Sheet(sheet, sides, true);
}
void BirdBody(const Pen & p) {
    const float rx = 0.172f, ry = 0.166f, rz = 0.250f;
    // Carried high in front, with a full breast.
    const Pen body = p.In(Shift(0, 0.430f, 0.010f)).In(About(0, 24));
    Blob(body.With(kCloth, 0x54341f), rx, ry, rz, 36, 24);
    Blob(p.In(Shift(0, 0.480f, -0.125f)).With(kCloth, 0x40281a), 0.128f, 0.140f, 0.118f);
    // Feathers in rows, like tiles, from the shoulders to the tail and down the sides.
    for (int row = 0; row < 9; row++) {
        const float t = -0.62f + 0.165f * (float)row, thin = sqrtf(1.0f - t * t);
        const int many = 4 + (int)(5.0f * thin);
        for (int k = -many; k <= many; k++) {
            const float a = ((float)k + (row % 2 ? 0.5f : 0.0f)) * 1.65f / (float)many;
            const float lies = atanf(0.5f * (rx + ry) * t / (rz * thin)) * 180.0f / kPi - 7.0f;
            const Pen f = body.In(Shift(rx * thin * sinf(a), ry * thin * cosf(a), rz * t)).In(About(2, -a * 180.0f / kPi)).In(About(0, lies));
            const float wide = 0.62f * 1.65f * rx * thin / (float)many + 0.006f;
            Blob(f.In(Shift(0, 0, 0.012f)).With(kCloth, 0xc08f52), wide, 0.0050f, 0.0350f, 12, 6);
            Blob(f.In(Shift(0, 0.0016f, 0.005f)).With(kCloth, (row + k) & 1 ? 0x7a4d2a : 0x683f20), wide * 0.96f, 0.0055f, 0.0350f, 12, 6);
        }
    }
    // The wings, folded: a shoulder, and long barred feathers that lie over one another.
    for (int s = -1; s <= 1; s += 2) {
        const Pen wing = body.In(Shift((float)s * 0.158f, -0.010f, 0.010f)).In(About(2, (float)s * 6.0f)).In(About(1, (float)s * 5.0f));
        Blob(wing.In(Shift(0, 0.020f, -0.070f)).With(kCloth, 0x5e3a20), 0.030f, 0.080f, 0.100f);
        for (int i = 0; i < 5; i++) {
            const Pen f = wing.In(Shift((float)s * (0.012f - 0.0020f * (float)i), 0.050f - 0.027f * (float)i, 0.045f)).In(About(0, 9.0f - 5.0f * (float)i));
            Blob(f.With(kCloth, 0x3a2416), 0.0100f, 0.0230f, 0.1600f, 14, 16);
            for (int b = 0; b < 5; b++) {
                const float z = -0.030f + 0.034f * (float)b, thin = sqrtf(1.0f - z * z / 0.0256f);
                Blob(f.In(Shift(0, 0, z)).With(kCloth, 0xd8c4a0), 0.0100f * thin + 0.0008f, 0.0230f * thin + 0.0008f, 0.0055f, 14, 6);
            }
        }
    }
}
void BirdHead(const Pen & p) {
    const Pen skin = p.With(kSkin, 0xc4574a), blue = p.With(kSkin, 0x86a6c4), red = p.With(kSkin, 0xc8261c), dark = p.With(kCloth, 0x40281a);
    // The neck goes up in a bow, bare and knobbly.
    const V3 way[5] = { V3(0, -0.020f, 0.020f), V3(0, 0.050f, -0.020f), V3(0, 0.115f, -0.035f), V3(0, 0.175f, -0.030f), V3(0, 0.225f, -0.042f) };
    const float thick[5] = { 0.062f, 0.046f, 0.034f, 0.028f, 0.027f };
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) {
        const float t = (float)k / 4.0f, r = thick[i] + (thick[i + 1] - thick[i]) * t;
        const Pen & stuff = i < 1 ? dark : (i + k) % 2 ? skin : red;
        Egg(stuff.In(Shift(0, way[i].y + (way[i + 1].y - way[i].y) * t, way[i].z + (way[i + 1].z - way[i].z) * t)), r, r * 0.72f);
    }
    Egg(blue.In(Shift(0, 0.245f, -0.050f)).In(About(0, -78)), 0.0330f, 0.0440f);
    p.With(kPlastic, 0xe2b04a).In(Shift(0, 0.236f, -0.084f)).In(About(0, -100)).Lathe({ V2(0.0150f, 0), V2(0.0120f, 0.014f), V2(0.0050f, 0.034f), V2(0, 0.040f) }, 18);
    for (int s = -1; s <= 1; s += 2) {
        Egg(p.With(kPlastic, 0xf2ead8).In(Shift((float)s * 0.0265f, 0.254f, -0.062f)), 0.0085f, 0.0085f);
        Egg(p.With(kPlastic, 0x0c0a08).In(Shift((float)s * 0.0318f, 0.254f, -0.0645f)), 0.0050f, 0.0050f);
    }
    // What hangs over the beak, and what hangs under it.
    Egg(red.In(Shift(0.004f, 0.232f, -0.103f)).In(About(2, 8)), 0.0080f, 0.0300f, -0.25f);
    Egg(red.In(Shift(0, 0.195f, -0.072f)), 0.0170f, 0.0360f, -0.30f);
    Egg(red.In(Shift(0, 0.150f, -0.062f)), 0.0140f, 0.0220f);
}
void BirdFan(const Pen & p) {
    const int many = 15;
    for (int i = 0; i < many; i++) {
        const float a = -84.0f + 168.0f * (float)i / (float)(many - 1);
        const Pen f = p.In(About(2, a)).In(Shift(0, 0, 0.0022f * (float)(i % 2)));
        f.With(kCloth, 0x6b4327).Box(0, 0.150f, 0, 0.0230f, 0.130f, 0.0030f, 0.0028f, 1, 2);
        f.With(kCloth, 0x2a1a10).Box(0, 0.285f, 0, 0.0310f, 0.028f, 0.0032f, 0.0030f, 1, 2);
        f.With(kCloth, 0xb06a30).Box(0, 0.316f, 0, 0.0315f, 0.010f, 0.0034f, 0.0030f, 1, 2);
        f.With(kCloth, 0xf0e2c2).Box(0, 0.334f, 0, 0.0300f, 0.013f, 0.0032f, 0.0030f, 1, 2);
        f.With(kPlastic, 0xd9bf98).Rod(V3(0, 0.02f, 0), V3(0, 0.320f, 0), 0.0036f, 8);
    }
}
void BirdLeg(const Pen & p) {
    Egg(p.With(kCloth, 0x4d3120).In(Shift(0, -0.045f, 0)), 0.050f, 0.085f);
    const Pen bone = p.With(kSkin, 0xd08a6a);
    bone.Rod(V3(0, -0.10f, 0.004f), V3(0, -0.268f, 0.0f), 0.0105f, 12, 0.002f);
    for (int k = -1; k <= 1; k++) bone.Rod(V3(0, -0.268f, 0), V3(0.040f * (float)k, -0.268f, -0.075f), 0.0080f, 10, 0.003f);
    bone.Rod(V3(0, -0.268f, 0), V3(0, -0.268f, 0.040f), 0.0070f, 10, 0.003f);
}

// The picture itself is put on it as it is drawn.
void RangeScore(const Pen & p) {
    const float r = kRepeat[kPlastic];
    const auto at = [&](float x, float y) { Corner c; c.at = V3(x, y, 0); c.uv = V2((x + 0.5f) * r, (0.5f - y) * r); c.wear = 0; return c; };
    p.With(kPlastic, 0xffffff).Quad(at(-0.5f, -0.5f), at(0.5f, -0.5f), at(0.5f, 0.5f), at(-0.5f, 0.5f));
}
