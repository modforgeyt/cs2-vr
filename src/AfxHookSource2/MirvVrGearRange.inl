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

    // Behind the player, a door that leads nowhere; ahead, the trap that takes the bullets.
    Flat(wall, V3(w, 0, back), V3(-2 * w, 0, 0), V3(0, high, 0), 18, 7);
    p.With(kPaint, 0x3d4a56).Box(-2.2f, 1.05f, back - 0.02f, 0.50f, 1.05f, 0.02f, 0.006f);
    p.With(kBare).Rod(V3(-1.85f, 1.02f, back - 0.07f), V3(-1.70f, 1.02f, back - 0.07f), 0.010f, 12, 0.002f);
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

// The picture itself is put on it as it is drawn.
void RangeScore(const Pen & p) {
    const float r = kRepeat[kPlastic];
    const auto at = [&](float x, float y) { Corner c; c.at = V3(x, y, 0); c.uv = V2((x + 0.5f) * r, (0.5f - y) * r); c.wear = 0; return c; };
    p.With(kPlastic, 0xffffff).Quad(at(-0.5f, -0.5f), at(0.5f, -0.5f), at(0.5f, 0.5f), at(-0.5f, 0.5f));
}
