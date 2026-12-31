// The shapes themselves. Part of MirvVrGear.cpp, included inside its anonymous namespace.
// Sizes are from the real things, as anybody could measure them; no maker's marks.

const uint32_t kTan = 0xcdb37c, kGrey = 0x6a6a70;            // thread

// The outline of a row of points on the ring round the body, for straps that follow it.
std::vector<Step> Around(float from, float to, float radius, float y, int cuts) {
    std::vector<Step> p;
    for (int i = 0; i <= cuts; i++) {
        const Frame f = OnRing(from + (to - from) * (float)i / (float)cuts, radius, y);
        const Step s = { V3(f.at[0], f.at[1], f.at[2]), V3(0, 1, 0), V3(-f.back[0], 0, -f.back[2]) };
        p.push_back(s);
    }
    return p;
}

std::vector<V3> Circle(const V3 & at, const V3 & a, const V3 & b, float r, int cuts = 20) {
    std::vector<V3> p;
    for (int i = 0; i < cuts; i++) { const float t = 2 * kPi * (float)i / (float)cuts; p.push_back(at + a * (cosf(t) * r) + b * (sinf(t) * r)); }
    return p;
}

// Facing the way of a thing's front (-z), for studs and the like that are made facing up.
Place Outward(float x, float y, float z) { return Shift(x, y, z).Then(About(0, -90)); }
Place Sideways(float x, float y, float z, float side) { return Shift(x, y, z).Then(About(2, side > 0 ? -90.0f : 90.0f)); }

// ------------------------------------------------------------------------------------------
// The belts
// ------------------------------------------------------------------------------------------

// Walls up to a rolled lip, down inside, and a floor: anything open at the top. `line` is the
// outside from the bottom up.
void Bag(const Pen & p, std::vector<Loop> line, float wall, float deep, float lip) {
    const Loop top = line.back();
    line.push_back(Pen::At(top.y + lip * 0.7f, top.hx - lip * 0.3f, top.hz - lip * 0.3f, top.r, top.cx, top.cz, 0.8f));
    line.push_back(Pen::At(top.y + lip, top.hx - wall * 0.5f, top.hz - wall * 0.5f, top.r, top.cx, top.cz, 1.0f));
    line.push_back(Pen::At(top.y + lip * 0.6f, top.hx - wall, top.hz - wall, std::max(0.001f, top.r - wall), top.cx, top.cz, 0.5f));
    line.push_back(Pen::At(top.y - deep, top.hx - wall * 1.5f, top.hz - wall * 1.5f, std::max(0.001f, top.r - wall), top.cx, top.cz, 0));
    line.push_back(Pen::At(top.y - deep - 0.001f, 0.002f, 0.002f, 0.001f, top.cx, top.cz, 0));
    p.Loft(line, true, false);
}

// The holster for a pistol, a Zeus or a knife. The middle of what goes in it is at nought and
// its muzzle points down; the body is at +z.
void HolsterCt(const Pen & p, float hx, float hz, float low, float high) {
    const Pen shell = p.With(kPolymer, 0xc8c8cc);
    Bag(shell, { Pen::At(-low, hx * 0.62f, hz * 0.72f, 0.008f, 0, 0, 0.6f), Pen::At(-low + 0.006f, hx * 0.72f, hz * 0.84f, 0.010f, 0, 0, 0.3f), Pen::At(-low * 0.35f, hx * 0.92f, hz, 0.010f), Pen::At(high, hx, hz, 0.010f) }, 0.003f, low + high - 0.012f, 0.003f);
    // The seam its two halves are riveted at.
    for (int s = -1; s <= 1; s += 2) {
        shell.Box((float)s * hx * 0.96f, -low * 0.30f, 0, 0.0055f, low * 0.62f, 0.0028f, 0.002f);
        for (int i = 0; i < 3; i++) p.With(kSteel, 0xffffff).In(Outward((float)s * (hx * 0.96f + 0.001f), -low * 0.75f + low * 0.45f * (float)i, -0.0026f)).Stud(0.0032f);
    }
    // Ribs moulded over the front, and the plate behind.
    for (int i = 0; i < 4; i++) shell.Box(0, -low * 0.55f + 0.012f * (float)i, -hz * 0.985f, hx * 0.52f, 0.0022f, 0.0022f, 0.0018f);
    shell.Box(0, high * 0.2f - 0.005f, hz + 0.004f, hx * 0.9f, 0.030f, 0.004f, 0.003f);
    for (int s = -1; s <= 1; s += 2) for (int k = -1; k <= 1; k += 2) p.With(kSteel).In(Outward((float)s * hx * 0.62f, high * 0.2f - 0.005f + 0.020f * (float)k, hz + 0.001f)).Stud(0.004f);
}

void HolsterT(const Pen & p, float hx, float hz, float low, float high, uint32_t tint) {
    const Pen hide = p.With(kLeather, tint);
    Bag(hide, { Pen::At(-low, hx * 0.72f, hz * 0.70f, 0.010f, 0, 0, 0.9f), Pen::At(-low + 0.007f, hx * 0.88f, hz * 0.92f, 0.012f, 0, 0, 0.4f), Pen::At(-low * 0.4f, hx * 0.95f, hz * 1.02f, 0.013f), Pen::At(high * 0.5f, hx * 1.02f, hz * 1.03f, 0.013f), Pen::At(high, hx * 1.04f, hz, 0.012f, 0, 0, 0.3f) }, 0.0035f, low + high - 0.014f, 0.0025f);
    // Two pieces sewn along one side, with a welt.
    const float x = hx + 0.006f;
    std::vector<Step> seam;
    for (int i = 0; i <= 10; i++) { const float t = (float)i / 10, w = 0.78f + 0.22f * std::min(1.0f, t * 2.2f); const Step s = { V3(x * w, -low + (low + high) * t, 0), V3(0, 0, 1), V3(1, 0, 0) }; seam.push_back(s); }
    hide.Strap(seam, 0.0036f, 0.0085f, false);
    std::vector<Step> front = seam;
    for (size_t i = 0; i < front.size(); i++) { front[i].at = front[i].at + V3(0.0035f, 0, -0.0037f); front[i].wide = V3(1, 0, 0); front[i].out = V3(0, 0, -1); }
    p.With(kPaper, kTan).Stitches(front, 0, 0, 0.0042f, 0.0020f, 0.0007f);
    // The strap over the top, with its stud.
    std::vector<Step> over;
    for (int i = 0; i <= 14; i++) {
        const float t = (float)i / 14, a = kPi * t;
        const V3 at(-hx * 0.15f, high + 0.004f + 0.020f * sinf(a), hz * 1.12f * cosf(a));
        const Step s = { at, V3(1, 0, 0), Unit(V3(0, sinf(a) + 0.25f, cosf(a))) };
        over.push_back(s);
    }
    const Step end = { V3(-hx * 0.15f, high - 0.022f, -hz * 1.09f), V3(1, 0, 0), V3(0, 0, -1) };
    over.push_back(end);
    hide.Strap(over, 0.0075f, 0.0014f, false);
    p.With(kBrass).In(Outward(-hx * 0.15f, high - 0.014f, -hz * 1.09f - 0.0014f)).Stud(0.0052f);
}

// Where on the body the places are, as MirvVrBody.h has them: the angle and how far out.
struct Hung { float degrees, radius, y; };
const Hung kPistolAt = { 88, 0.226f, -0.045f }, kZeusAt = { 127, 0.222f, -0.030f }, kKnifeAt = { -42, 0.214f, -0.030f };

// The front of the strap across the chest, from the belt's middle, and the cups on it.
const float kChestHalf = 0.255f;
V3 Chest(float x, bool body = false) {
    // On a body it lies against the chest, which is rounder and further back.
    if (body) { const float t = std::min(0.985f, fabsf(x) / 0.200f); return V3(x, kChest, 0.010f - 0.156f * powf(1 - powf(t, 2.9f), 1 / 2.9f)); }
    const float t = x / kChestHalf;
    return V3(x, kChest, -(0.142f + kBehind) + 0.075f * t * t * t * t + 0.03f * t * t);
}
Place CupAt(int i, bool body = false) {
    static const float at[2][5] = { { -0.11f, 0.0f, 0.11f, -0.22f, 0.22f }, { -0.090f, 0.0f, 0.090f, -0.170f, 0.170f } };
    const float x = at[body ? 1 : 0][i];
    const V3 c = Chest(x, body), d = Unit(Chest(x + 0.01f, body) - Chest(x - 0.01f, body));
    V3 out = Unit(Cross(d, V3(0, 1, 0)));
    if (out.z > 0) out = out * -1.0f;
    Place q;
    q.at = c + out * 0.0285f + V3(0, -0.006f, 0);
    q.right = d.x > 0 ? d : d * -1.0f; q.up = V3(0, 1, 0); q.back = out * -1.0f;
    return q;
}

// The walkie-talkie's half sizes, without what sticks out.
const float kRadioX = 0.0275f, kRadioY = 0.0490f, kRadioZ = 0.0150f;

void RadioSet(const Pen & p) {
    const Pen shell = p.With(kPolymer, 0xe8e8ec), rubber = p.With(kRubber, 0xb8b8bc), dark = p.With(kPolymer, 0x505054);
    shell.Box(0, 0, 0, kRadioX, kRadioY, kRadioZ, 0.0055f, 1, 4);
    // Bumpers at both ends, and a heel for the battery with its seam.
    rubber.Box(0, kRadioY - 0.0050f, 0, kRadioX + 0.0012f, 0.0055f, kRadioZ + 0.0012f, 0.0042f, 1, 3);
    rubber.Box(0, -kRadioY + 0.0060f, 0, kRadioX + 0.0012f, 0.0065f, kRadioZ + 0.0012f, 0.0042f, 1, 3);
    dark.Box(0, -0.0240f, 0.0010f, kRadioX + 0.0003f, 0.0006f, kRadioZ + 0.0002f, 0.0004f);
    // The front: a display in its frame, the speaker's slots, four screws.
    const float f = -kRadioZ;
    p.With(kSteel).Box(0, 0.0240f, f - 0.0003f, 0.0205f, 0.0112f, 0.0013f, 0.0012f);
    dark.Box(0, -0.0235f, f, 0.0200f, 0.0155f, 0.0007f, 0.0006f);
    for (int i = 0; i < 6; i++) shell.Box(0, -0.0365f + 0.0052f * (float)i, f - 0.0006f, 0.0185f, 0.0014f, 0.0010f, 0.0007f);
    for (int sx = -1; sx <= 1; sx += 2) for (int sy = 0; sy < 2; sy++)
        p.With(kSteel).In(Outward(0.0225f * (float)sx, sy ? 0.0085f : -0.0400f, f + 0.0002f)).Lathe({ V2(0, 0.0006f), V2(0.0010f, 0.0007f), V2(0.0018f, 0.0005f), V2(0.0019f, 0) }, 12, 0.3f);
    // Two small buttons beside the coloured one.
    for (int s = -1; s <= 1; s += 2) rubber.Box(0.0130f * (float)s, 0.0035f, f - 0.0006f, 0.0048f, 0.0030f, 0.0012f, 0.0010f);
    // On top: the antenna on its foot, and the knob with a line on it.
    p.With(kSteel).In(Shift(0.0165f, kRadioY, 0)).Lathe({ V2(0.0068f, -0.001f), V2(0.0068f, 0.0050f), V2(0.0056f, 0.0066f), V2(0, 0.0066f) }, 20, 0.3f);
    p.With(kRubber, 0xd0d0d4).In(Shift(0.0165f, kRadioY + 0.006f, 0)).Lathe({ V2(0.0050f, 0), V2(0.0054f, 0.004f), V2(0.0050f, 0.014f), V2(0.0043f, 0.040f), V2(0.0038f, 0.064f), V2(0.0043f, 0.066f), V2(0.0043f, 0.071f), V2(0.0030f, 0.0735f), V2(0, 0.0740f) }, 18, 0.2f);
    for (int i = 0; i < 5; i++) rubber.In(Shift(0.0165f, kRadioY + 0.013f + 0.0045f * (float)i, 0)).Lathe({ V2(0.0048f, -0.0012f), V2(0.0058f, -0.0006f), V2(0.0058f, 0.0006f), V2(0.0048f, 0.0012f) }, 18);
    rubber.In(Shift(-0.0145f, kRadioY, 0)).Lathe({ V2(0.0082f, -0.001f), V2(0.0082f, 0.0090f), V2(0.0070f, 0.0105f), V2(0, 0.0105f) }, 24, 0.3f);
    for (int i = 0; i < 12; i++) { const float a = 2 * kPi * (float)i / 12; rubber.In(Shift(-0.0145f, kRadioY + 0.0045f, 0)).Box(cosf(a) * 0.0082f, 0, sinf(a) * 0.0082f, 0.0010f, 0.0042f, 0.0010f, 0.0006f, 1, 1); }
    p.With(kPaper, 0xf0f0f0).Box(-0.0145f, kRadioY + 0.0105f, -0.0040f, 0.0006f, 0.0003f, 0.0026f, 0.0002f, 1, 1);
    // The bar to talk with, in its frame at the side, and the clip at the back.
    dark.Box(kRadioX, 0.0110f, 0, 0.0012f, 0.0205f, 0.0088f, 0.0010f);
    p.With(kSteel).Box(0, 0.0060f, kRadioZ + 0.0036f, 0.0095f, 0.0290f, 0.0008f, 0.0007f);
    p.With(kSteel).Box(0, 0.0310f, kRadioZ + 0.0018f, 0.0095f, 0.0040f, 0.0026f, 0.0010f);
}

void RadioLights(const Pen & p) {
    const float f = -kRadioZ;
    Pen glass = p.With(kGlass);
    glass.glow = 0.55f;
    glass.Box(0, 0.0240f, f - 0.0013f, 0.0180f, 0.0088f, 0.0008f, 0.0006f);
    Pen soft = p.With(kPlastic);
    soft.glow = 0.30f;
    // Round the whole of it, to be seen from any side.
    soft.Box(0, 0.0395f, 0, kRadioX + 0.0007f, 0.0024f, kRadioZ + 0.0007f, 0.0040f, 1, 3);
    soft.Box(kRadioX + 0.0016f, 0.0110f, 0, 0.0016f, 0.0180f, 0.0068f, 0.0014f, 1, 3);
    soft.In(Outward(0, 0.0035f, f)).Lathe({ V2(0, 0.0022f), V2(0.0040f, 0.0022f), V2(0.0052f, 0.0014f), V2(0.0054f, -0.0004f) }, 24);
    Pen lamp = p.With(kPlastic);
    lamp.glow = 0.85f;
    lamp.In(Shift(0.0015f, kRadioY, -0.004f)).Lathe({ V2(0.0030f, -0.001f), V2(0.0030f, 0.0020f), V2(0.0022f, 0.0036f), V2(0, 0.0043f) }, 16);
}

// The map's case, round, as wide as the ring of MirvVrHud.h: a bezel, a dark glass in it that the
// map is laid over, a crown on the side of the hand and four bumpers.
void Watch(const Pen & p) {
    const Pen shell = p.With(kPolymer, 0xd8d8dc), rubber = p.With(kRubber, 0xb0b0b4);
    shell.Lathe({ V2(0, 0), V2(0.0340f, 0), V2(0.0440f, 0.0022f), V2(0.0462f, 0.0045f), V2(0.0462f, 0.0098f), V2(0.0452f, 0.0112f) }, 56, 0.2f);
    p.With(kSteel, 0xd0d0d4).Lathe({ V2(0.0454f, 0.0100f), V2(0.0466f, 0.0104f), V2(0.0466f, 0.0118f), V2(0.0448f, 0.0136f), V2(0.0412f, 0.0140f), V2(0.0404f, 0.0132f), V2(0.0402f, 0.0116f) }, 56, 0.35f);
    p.With(kGlass, 0x2a3036).Lathe({ V2(0.0406f, 0.0112f), V2(0.0403f, 0.0122f), V2(0.0200f, 0.0126f), V2(0, 0.0127f) }, 56);
    for (int i = 0; i < 4; i++) {
        const Pen at = rubber.In(About(1, 45.0f + 90.0f * (float)i));
        at.Box(0.0462f, 0.0064f, 0, 0.0030f, 0.0050f, 0.0125f, 0.0022f, 1, 3);
        for (int k = -1; k <= 1; k++) at.Box(0.0488f, 0.0064f, 0.0060f * (float)k, 0.0010f, 0.0036f, 0.0014f, 0.0008f);
    }
    p.With(kSteel).Rod(V3(0.0455f, 0.0064f, 0), V3(0.0520f, 0.0064f, 0), 0.0042f, 20, 0.0008f);
    for (int s = -1; s <= 1; s += 2) shell.Box(0, 0.0036f, 0.0440f * (float)s, 0.0165f, 0.0036f, 0.0050f, 0.0020f, 1, 3);
}
// Its strap, closed round the arm.
void WatchStrap(const Pen & p, bool ct) {
    std::vector<Step> round;
    for (int i = 0; i < 48; i++) { const float a = 2 * kPi * (float)i / 48; const V3 out(0, cosf(a), sinf(a)); const Step s = { out * (kArm + 0.0015f), V3(1, 0, 0), out }; round.push_back(s); }
    const Pen band = ct ? p.With(kWebbing, 0x6a6e76) : p.With(kLeather, 0xb08a60);
    band.Strap(round, 0.0150f, 0.0015f, true);
    std::vector<Step> under;
    for (int i = 15; i <= 33; i++) { Step s = round[(size_t)i]; s.at = s.out * (kArm + 0.0042f); under.push_back(s); }
    band.Strap(under, 0.0125f, 0.0012f, false);
    if (!ct) for (int s = -1; s <= 1; s += 2) p.With(kPaper, kTan).Stitches(under, 0.0100f * (float)s, 0.0013f, 0.0036f, 0.0018f, 0.0005f);
    // The buckle on the inside, and the loop for what is left over.
    const float y = -(kArm + 0.0065f);
    for (int s = -1; s <= 1; s += 2) p.With(kSteel).Box(0.0150f * (float)s, y, 0.004f, 0.0016f, 0.0016f, 0.0095f, 0.0012f);
    for (int s = -1; s <= 1; s += 2) p.With(kSteel).Box(0, y, 0.004f + 0.0090f * (float)s, 0.0150f, 0.0016f, 0.0014f, 0.0012f);
    band.Box(0, y + 0.0006f, 0.0230f, 0.0145f, 0.0024f, 0.0032f, 0.0014f);
}

// The strap over a shoulder, `a` along its curve: see Rig.
V3 OverShoulder(float x, float a, bool body) {
    const V3 from = Chest(x, body);
    return V3(x, from.y + 0.020f + (body ? 0.160f * powf(sinf(a) + 0.0001f, 0.72f) : 0.108f * sinf(a)), from.z - 0.006f + (body ? 0.158f : 0.165f) * (1 - cosf(a)));
}
Place RadioAt(bool body) {
    const float a = body ? 0.40f : 0.72f, lean = body ? 0.42f : 0.50f;
    Place q;
    const V3 out(0, sinf(lean), -cosf(lean));
    q.at = OverShoulder(-0.097f, a, body) + out * (kRadioZ + 0.0085f);
    q.right = V3(1, 0, 0); q.up = V3(0, cosf(lean), sinf(lean)); q.back = out * -1.0f;
    return q;
}

// What it hangs in: a short pouch for its lower half, and a strap round its middle.
void RadioClip(const Pen & p, bool ct) {
    const Pen cloth = ct ? p.With(kCordura, 0xb4b6bc) : p.With(kLeather, 0xc8b09c), band = ct ? p.With(kWebbing, 0xd0d0d4) : p.With(kLeather, 0xe0c8b0), thread = p.With(kPaper, ct ? kGrey : kTan);
    const float x = kRadioX + 0.0022f, z = kRadioZ + 0.0022f, y = -kRadioY - 0.0030f;
    Bag(cloth, { Pen::At(y, x, z, 0.006f, 0, 0, 0.8f), Pen::At(y + 0.004f, x + 0.0010f, z + 0.0010f, 0.007f, 0, 0, 0.4f), Pen::At(-0.0100f, x + 0.0010f, z + 0.0010f, 0.007f) }, 0.0016f, 0.038f, 0.0018f);
    std::vector<Step> hoop;
    const float hx = x + 0.0024f, hz = z + 0.0024f, r = 0.007f;
    for (int c = 0; c < 4; c++) for (int k = 0; k <= 4; k++) {
        const float a = kPi / 2 * ((float)c + (float)k / 4), sx = 0 == c || 3 == c ? 1.0f : -1.0f, sz = c < 2 ? 1.0f : -1.0f;
        const V3 o(cosf(a), 0, sinf(a));
        const Step s = { V3(sx * (hx - r), -0.0200f, sz * (hz - r)) + o * r, V3(0, 1, 0), o };
        hoop.push_back(s);
    }
    band.Strap(hoop, 0.0065f, 0.0011f, true);
    for (int k = -1; k <= 1; k += 2) thread.Stitches(hoop, 0.0048f * (float)k, 0.0011f, 0.0026f, 0.0014f, 0.0005f);
    p.With(ct ? kSteel : kBrass).In(Outward(0, -0.0200f, -hz - 0.0011f)).Stud(0.0044f);
}

void Rig(const Pen & p, bool ct, bool body) {
    // The strap across the chest: its front is where the grenades hang.
    const float half = body ? 0.188f : kChestHalf;
    std::vector<Step> across;
    const auto chest = [body](float x) { return Chest(x, body); };
    for (int i = 0; i <= 28; i++) {
        const float x = half * (2 * (float)i / 28 - 1);
        const V3 d = Unit(chest(x + 0.01f) - chest(x - 0.01f));
        const Step s = { chest(x), V3(0, 1, 0), Unit(Cross(d, V3(0, 1, 0))) };
        across.push_back(s);
    }
    for (size_t i = 0; i < across.size(); i++) if (across[i].out.z > 0) across[i].out = across[i].out * -1.0f;
    const Pen cloth = ct ? p.With(kCordura, 0xb4b6bc) : p.With(kCanvas, 0xffffff);
    const Pen band = ct ? p.With(kWebbing, 0xd0d0d4) : p.With(kLeather, 0xd8c4b0);
    const Pen thread = ct ? p.With(kPaper, kGrey) : p.With(kPaper, kTan);
    cloth.Strap(across, 0.034f, 0.0035f, false);
    if (ct) {
        // Rows of webbing, sewn down every inch and a half.
        for (int row = -1; row <= 1; row += 2) {
            std::vector<Step> r = across;
            for (size_t i = 0; i < r.size(); i++) r[i].at = r[i].at + V3(0, 0.016f * (float)row, 0) + r[i].out * 0.0045f;
            band.Strap(r, 0.0115f, 0.0011f, false);
            for (float x = body ? -0.152f : -0.228f; x < (body ? 0.16f : 0.23f); x += 0.038f) {
                const V3 c = chest(x), d = Unit(chest(x + 0.01f) - chest(x - 0.01f));
                V3 out = Unit(Cross(d, V3(0, 1, 0)));
                if (out.z > 0) out = out * -1.0f;
                const V3 at = c + V3(0, 0.016f * (float)row, 0) + out * 0.0057f;
                for (int k = -1; k <= 1; k += 2) { const std::vector<Step> s = { { at + V3(0, -0.0105f, 0) + d * (0.0012f * (float)k), d, out }, { at + V3(0, 0.0105f, 0) + d * (0.0012f * (float)k), d, out } }; thread.Stitches(s, 0, 0, 0.0022f, 0.0010f, 0.00045f); }
            }
        }
    }
    for (int k = -1; k <= 1; k += 2) thread.Stitches(across, 0.0305f * (float)k, 0.0036f);

    // Over the shoulders and down to the belt.
    for (int s = -1; s <= 1; s += 2) {
        std::vector<Step> up, down;
        const float x = 0.092f * (float)s;
        const V3 from = chest(x);
        for (int i = 0; i <= 24; i++) {
            const float t = (float)i / 24, a = t * 3.05f;
            const V3 at(x + 0.022f * (float)s * std::min(1.0f, 1.5f * t), from.y + 0.020f + (body ? 0.160f * powf(sinf(a) + 0.0001f, 0.72f) : 0.108f * sinf(a)) + 0.05f * std::max(0.0f, t - 0.5f), from.z - 0.006f + (body ? 0.158f : 0.165f) * (1 - cosf(a)));
            const Step q = { at, V3(1, 0, 0), Unit(V3(0, sinf(a) + 0.02f, -cosf(a))) };
            up.push_back(q);
        }
        for (size_t i = 0; i < up.size(); i++) {
            const V3 d = Unit(up[std::min(i + 1, up.size() - 1)].at - up[i ? i - 1 : 0].at);
            V3 o = Unit(Cross(V3(1, 0, 0), d));
            if (Dot(o, up[i].out) < 0) o = o * -1.0f;
            up[i].out = o;
        }
        for (int i = 0; i <= 12; i++) {
            const float t = (float)i / 12, bx = x * (1 - 0.12f * t);
            const float ring = (body ? -0.86f : -1.0f) * sqrtf(std::max(0.0f, (kRing + 0.004f) * (kRing + 0.004f) - bx * bx));
            const V3 at(bx, from.y - 0.026f - (from.y - 0.026f - 0.022f) * t, from.z + (ring - from.z) * (0.35f * t + 0.65f * t * t) + 0.004f * (1 - t));
            const Step q = { at, V3(1, 0, 0), V3(0, 0, -1) };
            down.push_back(q);
        }
        for (size_t i = 0; i < down.size(); i++) {
            const V3 d = Unit(down[std::min(i + 1, down.size() - 1)].at - down[i ? i - 1 : 0].at);
            V3 o = Unit(Cross(V3(1, 0, 0), d));
            if (o.z > 0) o = o * -1.0f;
            down[i].out = o;
        }
        const float wide = ct ? 0.0200f : 0.0165f;
        band.Strap(up, wide, 0.0016f, false);
        band.Strap(down, ct ? 0.0125f : 0.0130f, 0.0013f, false);
        for (int k = -1; k <= 1; k += 2) { thread.Stitches(up, (wide - 0.0025f) * (float)k, 0.0016f); if (!ct) thread.Stitches(down, 0.0105f * (float)k, 0.0013f); }
        // The buckle it is let out with.
        const V3 b = down[4].at + down[4].out * 0.0025f;
        const V3 o = down[4].out, u = Unit(down[3].at - down[5].at);
        Place at;
        at.at = b; at.right = V3(1, 0, 0); at.up = u; at.back = o * -1.0f;
        if (ct) {
            const Pen q = p.With(kPolymer, 0xd8d8dc).In(at);
            q.Box(0, 0.011f, -0.002f, 0.0175f, 0.0028f, 0.0032f, 0.0018f);
            q.Box(0, -0.011f, -0.002f, 0.0175f, 0.0028f, 0.0032f, 0.0018f);
            q.Box(-0.0160f, 0, -0.002f, 0.0024f, 0.012f, 0.0032f, 0.0018f);
            q.Box(0.0160f, 0, -0.002f, 0.0024f, 0.012f, 0.0032f, 0.0018f);
            q.Box(0, 0, -0.0012f, 0.015f, 0.0024f, 0.0026f, 0.0016f);
        } else {
            const Pen q = p.With(kBrass, 0xe8dcc8).In(at);
            q.Wire({ V3(-0.016f, -0.010f, -0.002f), V3(-0.016f, 0.010f, -0.002f), V3(-0.014f, 0.012f, -0.002f), V3(0.014f, 0.012f, -0.002f), V3(0.016f, 0.010f, -0.002f), V3(0.016f, -0.010f, -0.002f), V3(0.014f, -0.012f, -0.002f), V3(-0.014f, -0.012f, -0.002f) }, 0.0017f, true);
            q.Rod(V3(0, -0.012f, -0.0035f), V3(0, 0.0135f, -0.0045f), 0.0013f, 8);
        }
    }

    // A holder for each grenade: a cup, and an elastic round its neck.
    for (int i = 0; i < 5; i++) {
        const Place q = CupAt(i, body);
        const Pen cup = cloth.In(q);
        const float r = 0.0315f;
        Bag(cup, { Pen::At(-0.056f, r * 0.55f, r * 0.55f, r * 0.55f, 0, 0, 0.8f), Pen::At(-0.053f, r * 0.86f, r * 0.80f, r * 0.80f, 0, 0, 0.4f), Pen::At(-0.044f, r, r * 0.90f, r * 0.88f), Pen::At(-0.010f, r * 1.02f, r * 0.90f, r * 0.88f) }, 0.0022f, 0.040f, 0.0022f);
        std::vector<Step> hoop;
        for (int k = 0; k < 28; k++) { const float a = 2 * kPi * (float)k / 28, e = 1.0f / std::max(0.90f, 1.0f); const Step s = { V3(cosf(a) * r * 1.03f * e, -0.0165f, sinf(a) * r * 0.915f), V3(0, 1, 0), Unit(V3(cosf(a), 0, sinf(a))) }; hoop.push_back(s); }
        band.In(q).Strap(hoop, 0.0062f, 0.0011f, true);
        std::vector<Step> front(hoop.begin() + 14, hoop.end());
        for (int k = -1; k <= 1; k += 2) thread.In(q).Stitches(front, 0.0048f * (float)k, 0.0011f, 0.0026f, 0.0014f, 0.0005f);
        // The tab down its front, with a stud.
        const Pen tab = band.In(q);
        tab.Box(0, -0.033f, -r * 0.915f, 0.0085f, 0.016f, 0.0014f, 0.0012f);
        p.With(ct ? kSteel : kBrass).In(q).In(Outward(0, -0.0405f, -r * 0.915f - 0.0013f)).Stud(0.0046f);
    }
}

void Belt(const Pen & p, bool ct) {
    const std::vector<Step> ring = [&] { std::vector<Step> r = Around(-180, 180, kRing, 0, 96); r.pop_back(); return r; }();
    const std::vector<Step> open = Around(-179, 179, kRing, 0, 120);
    if (ct) {
        p.With(kCordura, 0xa8aaae).Strap(ring, 0.0275f, 0.0032f, true);
        // Two rows of webbing over it, and the edge bound with tape.
        for (int row = -1; row <= 1; row += 2) {
            std::vector<Step> r = Around(-180, 180, kRing + 0.0042f, 0.0125f * (float)row, 96);
            r.pop_back();
            p.With(kWebbing, 0xd4d4d8).Strap(r, 0.0098f, 0.0011f, true);
            for (float a = -174; a < 180; a += 11.4f) {
                if (fabsf(a) < 16) continue;
                for (int k = -1; k <= 1; k += 2) {
                    const Frame f = OnRing(a + 0.35f * (float)k, kRing + 0.0053f, 0.0125f * (float)row);
                    const V3 at(f.at[0], f.at[1], f.at[2]), wide(f.right[0], f.right[1], f.right[2]), out(-f.back[0], 0, -f.back[2]);
                    p.With(kPaper, kGrey).Stitches({ { at + V3(0, -0.0088f, 0), wide, out }, { at + V3(0, 0.0088f, 0), wide, out } }, 0, 0, 0.0022f, 0.0010f, 0.00045f);
                }
            }
        }
        for (int k = -1; k <= 1; k += 2) p.With(kPaper, kGrey).Stitches(open, 0.0250f * (float)k, 0.0033f);
        // The buckle: two halves that click, with a catch on each side.
        const Pen b = p.In(Of(OnRing(0, kRing + 0.0085f, 0)));
        const Pen metal = b.With(kSteel, 0xffffff), dark = b.With(kPolymer, 0xc0c0c4);
        metal.Box(-0.021f, 0, 0, 0.0200f, 0.0215f, 0.0052f, 0.0030f, 1, 3);
        metal.Box(0.022f, 0, 0, 0.0190f, 0.0215f, 0.0052f, 0.0030f, 1, 3);
        metal.Box(0, 0, -0.0012f, 0.0120f, 0.0125f, 0.0056f, 0.0028f, 1, 3);
        for (int k = -1; k <= 1; k += 2) {
            b.With(kBare, 0xf0f0f4).Box(0.0f, 0.0175f * (float)k, -0.0008f, 0.0088f, 0.0055f, 0.0050f, 0.0022f, 1, 3);
            for (int i = -2; i <= 2; i++) dark.Box(0.0030f * (float)i, 0.0215f * (float)k, -0.0008f, 0.0006f, 0.0018f, 0.0046f, 0.0005f, 1, 1);
            metal.In(Outward(0.0330f * (float)k, 0.0140f, -0.0052f)).Stud(0.0030f);
            metal.In(Outward(0.0330f * (float)k, -0.0140f, -0.0052f)).Stud(0.0030f);
            // Where the webbing goes through.
            dark.Box(0.0395f * (float)k, 0, -0.0010f, 0.0022f, 0.0180f, 0.0052f, 0.0012f);
        }
        // Keepers.
        for (int i = 0; i < 4; i++) {
            static const float a[4] = { 20, -22, 150, 172 };
            const Pen k = p.In(Of(OnRing(a[i], kRing + 0.0062f, 0)));
            k.With(kWebbing, 0xc4c4c8).Box(0, 0, 0, 0.0095f, 0.0300f, 0.0016f, 0.0014f);
            k.With(kSteel).In(Outward(0, 0.0150f, -0.0016f)).Stud(0.0046f);
            k.With(kSteel).In(Outward(0, -0.0150f, -0.0016f)).Stud(0.0046f);
        }
        HolsterCt(p.In(Of(OnRing(kPistolAt.degrees, kPistolAt.radius, kPistolAt.y))), 0.0340f, 0.0195f, 0.105f, 0.030f);
    } else {
        const Pen hide = p.With(kLeather, 0xffffff);
        hide.Strap(ring, 0.0225f, 0.0024f, true, 0.0012f);
        for (int k = -1; k <= 1; k += 2) p.With(kPaper, kTan).Stitches(open, 0.0185f * (float)k, 0.0026f, 0.0046f, 0.0022f, 0.0008f);
        // The loose end, laid over the belt and through two loops.
        std::vector<Step> tail = Around(4, 47, kRing + 0.0062f, 0, 20);
        for (size_t i = 0; i < tail.size(); i++) { const float t = (float)i / 20; tail[i].at = tail[i].at + tail[i].out * (0.0035f * sinf(t * kPi) + (t > 0.85f ? (t - 0.85f) * 0.03f : 0)) + V3(0, -0.004f * t * t, 0); }
        hide.Strap(tail, 0.0215f, 0.0021f, false, 0.0010f);
        for (int k = -1; k <= 1; k += 2) p.With(kPaper, kTan).Stitches(tail, 0.0178f * (float)k, 0.0023f, 0.0046f, 0.0022f, 0.0008f);
        for (int i = 0; i < 5; i++) {
            const Pen hole = p.In(Of(OnRing(16 + 6.5f * (float)i, kRing + 0.0112f, -0.0006f * (float)i)));
            hole.With(kBrass, 0xd8ccb8).Wire(Circle(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), 0.0034f, 14), 0.0011f, true, 6);
            hole.With(kPolymer, 0x404040).In(Outward(0, 0, 0.0008f)).Lathe({ V2(0, 0), V2(0.0030f, 0), V2(0.0030f, 0.0004f), V2(0, 0.0004f) }, 14);
        }
        for (int i = 0; i < 2; i++) {
            const Pen k = p.In(Of(OnRing(12.0f + 27.0f * (float)i, kRing + 0.0135f, -0.001f)));
            k.With(kLeather, 0xe4d8cc).Box(0, 0, 0, 0.0070f, 0.0265f, 0.0018f, 0.0016f);
            k.With(kLeather, 0xe4d8cc).Box(0, 0.0255f, 0.0065f, 0.0070f, 0.0018f, 0.0070f, 0.0016f);
            k.With(kLeather, 0xe4d8cc).Box(0, -0.0255f, 0.0065f, 0.0070f, 0.0018f, 0.0070f, 0.0016f);
        }
        // The buckle: a brass frame with a roller, and its prong.
        const Pen b = p.With(kBrass).In(Of(OnRing(-2, kRing + 0.0085f, 0)));
        std::vector<V3> frame;
        for (int q = 0; q < 4; q++) for (int i = 0; i <= 5; i++) {
            const float a = kPi / 2 * ((float)q + (float)i / 5), sx = 0 == q || 3 == q ? 1.0f : -1.0f, sy = q < 2 ? 1.0f : -1.0f;
            frame.push_back(V3(sx * 0.0190f + cosf(a) * 0.0070f, sy * 0.0215f + sinf(a) * 0.0070f, 0.0020f * cosf(a) * 0.0f));
        }
        b.Wire(frame, 0.0029f, true, 12);
        b.Rod(V3(0.0260f, -0.0215f, 0), V3(0.0260f, 0.0215f, 0), 0.0042f, 16, 0.0008f);
        b.Rod(V3(-0.0050f, -0.0285f, 0), V3(-0.0050f, 0.0285f, 0), 0.0024f, 12);
        b.Wire({ V3(-0.0050f, 0, -0.0030f), V3(0.004f, 0, -0.0048f), V3(0.018f, 0, -0.0058f), V3(0.0295f, 0, -0.0048f) }, 0.0022f, false, 10);
        HolsterT(p.In(Of(OnRing(kPistolAt.degrees, kPistolAt.radius, kPistolAt.y))), 0.0330f, 0.0190f, 0.105f, 0.026f, 0xe8dcd0);
    }

    // The Zeus: a holster of the same kind, smaller.
    const Pen zeus = p.In(Of(OnRing(kZeusAt.degrees, kZeusAt.radius, kZeusAt.y)));
    if (ct) HolsterCt(zeus, 0.0310f, 0.0215f, 0.062f, 0.016f); else HolsterT(zeus, 0.0310f, 0.0215f, 0.060f, 0.016f, 0xc8a88c);

    // The knife's sheath, handle up.
    const Pen knife = p.In(Of(OnRing(kKnifeAt.degrees, kKnifeAt.radius, kKnifeAt.y)));
    const Pen sheath = knife.With(ct ? kPolymer : kLeather, ct ? 0xc8c8cc : 0xd8c8b8);
    const float blade = 0.150f;
    Bag(sheath, { Pen::At(-blade, 0.005f, 0.0040f, 0.004f, 0.004f, 0, 1), Pen::At(-blade + 0.016f, 0.0168f, 0.0062f, 0.005f, 0.001f, 0, 0.5f), Pen::At(-0.05f, 0.0195f, 0.0072f, 0.006f), Pen::At(0.0f, 0.0195f, 0.0085f, 0.006f) }, 0.0026f, 0.13f, 0.0025f);
    for (int s = -1; s <= 1; s += 2) {
        std::vector<Step> edge;
        for (int i = 0; i <= 10; i++) { const float t = (float)i / 10, w = 0.0145f + 0.0030f * t; const Step q = { V3((float)s * w * (0.86f + 0.14f * std::min(1.0f, t * 1.6f)), -blade + 0.020f + (blade - 0.028f) * t, -0.0074f), V3(1, 0, 0), V3(0, 0, -1) }; edge.push_back(q); }
        if (!ct) knife.With(kPaper, kTan).Stitches(edge, 0, 0.0004f, 0.0040f, 0.0020f, 0.0007f);
        else for (int i = 0; i < 4; i++) knife.With(kSteel).In(Outward(edge[(size_t)(1 + 3 * i)].at.x, edge[(size_t)(1 + 3 * i)].at.y, -0.0070f)).Stud(0.0028f);
    }
    // A strap round the handle.
    std::vector<Step> hold;
    for (int k = 0; k < 24; k++) { const float a = 2 * kPi * (float)k / 24; const Step s = { V3(cosf(a) * 0.0205f, 0.018f, sinf(a) * 0.0125f), V3(0, 1, 0), Unit(V3(cosf(a) * 0.6f, 0, sinf(a))) }; hold.push_back(s); }
    knife.With(ct ? kWebbing : kLeather, ct ? 0xd0d0d4 : 0xe4d4c4).Strap(hold, 0.0065f, 0.0011f, true);
    knife.With(ct ? kSteel : kBrass).In(Outward(0.0060f, 0.018f, -0.0136f)).Stud(0.0045f);
    knife.With(ct ? kWebbing : kLeather, ct ? 0xc4c4c8 : 0xd8c8b8).Box(0, 0.022f, 0.0150f, 0.0150f, 0.036f, 0.0020f, 0.0016f);

    // What each of them hangs from: a loop over the belt.
    const Hung hung[3] = { kPistolAt, kZeusAt, kKnifeAt };
    for (int i = 0; i < 3; i++) {
        const float wide = 2 == i ? 0.0135f : 0.0215f, tall = ct ? 0.0310f : 0.0265f, off = 0.5f * (hung[i].radius - 0.0195f - kRing);
        const Pen loop = p.In(Of(OnRing(hung[i].degrees, 0, 0))).With(ct ? kPolymer : kLeather, ct ? 0xc8c8cc : 0xe0d0c0);
        loop.Box(0, 0, -(kRing + 0.0065f + off * 0.5f), wide, tall, 0.0020f + off * 0.5f, 0.0018f);
        for (int s = -1; s <= 1; s += 2) loop.Box(0, (tall - 0.0010f) * (float)s, -(kRing + 0.0005f), wide, 0.0022f, 0.0080f, 0.0018f);
        loop.Box(0, hung[i].y * 0.5f, -(hung[i].radius - 0.0195f), wide * 0.9f, 0.026f + 0.3f * fabsf(hung[i].y), 0.0030f, 0.0020f);
    }

    // The ring the long gun's sling clips to.
    const Pen clip = p.With(ct ? kSteel : kBare, 0xffffff).In(Of(OnRing(38, kRing + 0.013f, -0.004f)));
    p.With(ct ? kWebbing : kLeather, 0xc8c8c8).In(Of(OnRing(38, kRing + 0.0065f, 0.0f))).Box(0, 0.004f, 0, 0.011f, 0.032f, 0.0018f, 0.0016f);
    std::vector<V3> hook;
    for (int i = 0; i < 24; i++) { const float a = 2 * kPi * (float)i / 24; hook.push_back(V3(cosf(a) * 0.0105f, -0.030f + sinf(a) * 0.021f, -0.002f)); }
    clip.Wire(hook, 0.0021f, true, 10);
    clip.Rod(V3(0.0100f, -0.040f, -0.002f), V3(0.0100f, -0.020f, -0.002f), 0.0030f, 12, 0.0006f);
}

// ------------------------------------------------------------------------------------------
// Pouches. Their rim is at y = 0, the body at +z, and the way in is from above.
// ------------------------------------------------------------------------------------------

void Pouch(const Pen & p, bool ct, float hx, float hz, float low, bool small) {
    const Pen cloth = ct ? p.With(kCordura, 0xb8babf) : p.With(kCanvas, 0xffffff);
    const Pen band = ct ? p.With(kWebbing, 0xd4d4d8) : p.With(kLeather, 0xe0ccb8);
    const Pen thread = ct ? p.With(kPaper, kGrey) : p.With(kPaper, kTan);
    const float bulge = ct ? 1.03f : 1.07f;
    Bag(cloth, { Pen::At(-low, hx * 0.90f, hz * 0.72f, 0.006f, 0, 0, 0.9f), Pen::At(-low + 0.004f, hx * 0.98f, hz * 0.92f, 0.008f, 0, 0, 0.5f), Pen::At(-low * 0.62f, hx * bulge, hz * bulge, 0.010f), Pen::At(-low * 0.30f, hx * bulge, hz * bulge, 0.010f), Pen::At(-0.003f, hx, hz, 0.009f) }, 0.0022f, low * 0.92f, 0.003f);
    const auto front = [&](float y, float x0, float x1, float off) { const std::vector<Step> s = { { V3(x0, y, -hz * bulge - off), V3(0, 1, 0), V3(0, 0, -1) }, { V3(x1, y, -hz * bulge - off), V3(0, 1, 0), V3(0, 0, -1) } }; return s; };
    if (ct) {
        // Webbing round it, and a tab of elastic to pull.
        const int rows = small ? 1 : 2;
        for (int i = 0; i < rows; i++) {
            const float y = -low * (small ? 0.50f : 0.34f + 0.34f * (float)i);
            band.Box(0, y, -hz * bulge, hx * 0.93f, 0.0105f, 0.0014f, 0.0012f);
            for (int k = -1; k <= 1; k += 2) thread.Stitches(front(y + 0.0088f * (float)k, -hx * 0.88f, hx * 0.88f, 0.0014f), 0, 0, 0.0028f, 0.0014f, 0.0005f);
            if (!small) for (int k = -1; k <= 1; k++) for (int q = -1; q <= 1; q += 2) { const float x = hx * 0.62f * (float)k + 0.0012f * (float)q; const std::vector<Step> s = { { V3(x, y - 0.0085f, -hz * bulge - 0.0014f), V3(1, 0, 0), V3(0, 0, -1) }, { V3(x, y + 0.0085f, -hz * bulge - 0.0014f), V3(1, 0, 0), V3(0, 0, -1) } }; thread.Stitches(s, 0, 0, 0.0022f, 0.0010f, 0.00045f); }
        }
        std::vector<Step> rim;
        for (int k = 0; k < 40; k++) { const float a = 2 * kPi * (float)k / 40, c = cosf(a), s = sinf(a), n = 1 / powf(powf(fabsf(c), 6.0f) + powf(fabsf(s), 6.0f), 1.0f / 6); const Step q = { V3(c * n * (hx + 0.0008f), -0.0065f, s * n * (hz + 0.0008f)), V3(0, 1, 0), Unit(V3(powf(fabsf(c), 5.0f) * (c < 0 ? -1 : 1), 0, powf(fabsf(s), 5.0f) * (s < 0 ? -1 : 1))) }; rim.push_back(q); }
        band.Strap(rim, 0.0050f, 0.0009f, true);
        p.With(kRubber, 0xd0d0d0).Box(0, 0.004f, -hz - 0.0035f, 0.0075f, 0.0135f, 0.0016f, 0.0014f);
        for (int k = -1; k <= 1; k += 2) thread.Stitches(front(-low + 0.010f, -hx * 0.8f, hx * 0.8f, -hz * bulge + hz * 0.99f), 0, 0.0006f * (float)k);
    } else {
        // Its lid, folded back behind out of the way, and the strap that would hold it shut.
        const Pen lid = cloth;
        std::vector<Step> fold;
        for (int i = 0; i <= 10; i++) { const float a = kPi * (float)i / 10; const Step s = { V3(0, 0.001f + 0.0095f * sinf(a), hz - 0.001f + 0.0075f * (1 - cosf(a)) * 0.5f), V3(1, 0, 0), Unit(V3(0, sinf(a), -cosf(a))) }; fold.push_back(s); }
        for (int i = 1; i <= 4; i++) { const Step s = { V3(0, -0.010f * (float)i, hz + 0.0070f + 0.0010f * (float)i), V3(1, 0, 0), V3(0, 0, 1) }; fold.push_back(s); }
        lid.Strap(fold, hx * 0.96f, 0.0013f, false);
        band.Box(0, -low * 0.42f, -hz * bulge - 0.0004f, 0.0085f, low * 0.36f, 0.0016f, 0.0014f);
        for (int k = -1; k <= 1; k += 2) { const std::vector<Step> s = { { V3(0.0065f * (float)k, -low * 0.76f, -hz * bulge - 0.0020f), V3(1, 0, 0), V3(0, 0, -1) }, { V3(0.0065f * (float)k, -low * 0.08f, -hz * bulge - 0.0020f), V3(1, 0, 0), V3(0, 0, -1) } }; p.With(kPaper, kTan).Stitches(s, 0, 0, 0.0036f, 0.0018f, 0.0006f); }
        p.With(kBrass).In(Outward(0, -low * 0.26f, -hz * bulge - 0.0020f)).Stud(0.0050f);
        // A hem, with its row of thread.
        std::vector<Step> hem = front(-0.0110f, 0.0105f - hx, hx - 0.0105f, -hz * 0.045f);
        thread.Stitches(hem, 0, 0, 0.0036f, 0.0018f, 0.0006f);
        for (int k = -1; k <= 1; k += 2) { const std::vector<Step> s = { { V3((hx - 0.0105f) * (float)k, -low + 0.010f, -hz * bulge + 0.0004f), V3(1, 0, 0), V3(0, 0, -1) }, { V3((hx - 0.0105f) * (float)k, -0.014f, -hz * bulge + 0.0006f), V3(1, 0, 0), V3(0, 0, -1) } }; thread.Stitches(s, 0, 0, 0.0036f, 0.0018f, 0.0006f); }
    }
    // What holds it to the belt.
    for (int k = -1; k <= 1; k += 2) { if (small && k > 0) break; band.Box(small ? 0 : hx * 0.55f * (float)k, -low * 0.32f, hz + 0.0045f, 0.0095f, low * 0.40f, 0.0018f, 0.0015f); }
}

// Loops for twelve shells, following the belt; from the belt's middle.
void ShellCard(const Pen & p, bool ct) {
    const Pen back = ct ? p.With(kCordura, 0xb0b2b8) : p.With(kLeather, 0xe8dccf);
    back.Strap(Around(-88 - 24, -88 + 24, kRing + 0.0075f, -0.022f, 16), 0.052f, 0.0020f, false);
    const std::vector<Step> edge = Around(-88 - 23.4f, -88 + 23.4f, kRing + 0.0095f, -0.022f, 16);
    for (int k = -1; k <= 1; k += 2) p.With(kPaper, ct ? kGrey : kTan).Stitches(edge, 0.0490f * (float)k, 0);
    for (int row = 0; row < 2; row++) for (int i = 0; i < 6; i++) {
        const Pen loop = p.In(Of(OnRing(-88 + 7.2f * ((float)i - 2.5f), kRing + 0.0210f, -0.002f - 0.047f * (float)row)));
        std::vector<Step> hoop;
        for (int k = 0; k <= 16; k++) { const float a = kPi * (-0.15f + 1.30f * (float)k / 16); const Step s = { V3(cosf(a) * 0.0118f, 0, -sinf(a) * 0.0118f), V3(0, 1, 0), V3(cosf(a), 0, -sinf(a)) }; hoop.push_back(s); }
        loop.With(ct ? kWebbing : kLeather, ct ? 0xd4d4d8 : 0xf0e0d0).Strap(hoop, 0.0095f, 0.0010f, false);
    }
}

void BombStraps(const Pen & p, bool ct) {
    // Round the bomb, whose middle is at nought, with its face to -z.
    const Pen band = ct ? p.With(kWebbing, 0xd4d4d8) : p.With(kLeather, 0xd8c4b0);
    for (int s = -1; s <= 1; s += 2) {
        std::vector<Step> hoop;
        const float hy = 0.056f, hz = 0.036f;
        for (int k = 0; k < 40; k++) { const float a = 2 * kPi * (float)k / 40, c = cosf(a), q = sinf(a), n = 1 / powf(powf(fabsf(c), 7.0f) + powf(fabsf(q), 7.0f), 1.0f / 7); const Step t = { V3(0.078f * (float)s, c * n * hy, q * n * hz), V3(1, 0, 0), Unit(V3(0, powf(fabsf(c), 6.0f) * (c < 0 ? -1 : 1), powf(fabsf(q), 6.0f) * (q < 0 ? -1 : 1))) }; hoop.push_back(t); }
        band.Strap(hoop, 0.0095f, 0.0012f, true);
        const Pen metal = p.With(ct ? kPolymer : kBrass, 0xe0e0e0);
        metal.Box(0.078f * (float)s, 0.020f, -0.0385f, 0.0130f, 0.0085f, 0.0030f, 0.0018f);
        metal.Box(0.078f * (float)s, 0.020f, -0.0410f, 0.0050f, 0.0050f, 0.0022f, 0.0014f);
    }
}

// The sling of the gun at the hip: from the chest strap down to the ring on the belt. From the
// belt's middle.
void Sling(const Pen & p, bool ct) {
    std::vector<Step> path;
    const V3 a(0.118f, 0.262f, -0.198f), b(0.132f, 0.180f, -0.206f), c(0.140f, 0.060f, -0.196f), d(0.124f, -0.012f, -0.162f);
    for (int i = 0; i <= 22; i++) { const float t = (float)i / 22, w = 1 - t; const V3 at = a * (w * w * w) + b * (3 * w * w * t) + c * (3 * w * t * t) + d * (t * t * t); const Step s = { at, V3(0, 1, 0), V3(1, 0, 0) }; path.push_back(s); }
    for (size_t i = 0; i < path.size(); i++) {
        const V3 dir = Unit(path[std::min(i + 1, path.size() - 1)].at - path[i ? i - 1 : 0].at), out = Unit(V3(path[i].at.x, 0, path[i].at.z));
        path[i].wide = Unit(Cross(dir, out));
        path[i].out = Unit(Cross(path[i].wide, dir));
        if (Dot(path[i].out, out) < 0) path[i].out = path[i].out * -1.0f;
    }
    (ct ? p.With(kWebbing, 0xd0d0d4) : p.With(kCanvas, 0xe8dcc0)).Strap(path, 0.0125f, 0.0012f, false);
}

// ------------------------------------------------------------------------------------------
// Ammunition
// ------------------------------------------------------------------------------------------

void Round(const Pen & p, const V3 & at, float r, float length) {
    // Lying forward: a case with a neck, and a bullet.
    const Pen q = p.In(Shift(at.x, at.y, at.z)).In(About(0, -90));
    q.With(kBrass).Lathe({ V2(0, -length * 0.5f), V2(r, -length * 0.5f), V2(r, length * 0.12f), V2(r * 0.62f, length * 0.20f), V2(r * 0.62f, length * 0.27f) }, 12);
    q.With(kBrass, 0xd89870).Lathe({ V2(r * 0.58f, length * 0.26f), V2(r * 0.54f, length * 0.36f), V2(r * 0.34f, length * 0.45f), V2(r * 0.10f, length * 0.50f), V2(0, length * 0.505f) }, 12);
}

void Shell(const Pen & p, float length) {
    // Upright, brass at the top as they sit in a loop.
    p.With(kPlastic, 0xc2382c).Lathe({ V2(0, -length * 0.5f + 0.003f), V2(0.0050f, -length * 0.5f + 0.0015f), V2(0.0088f, -length * 0.5f), V2(0.0100f, -length * 0.5f + 0.0016f), V2(0.0101f, length * 0.27f) }, 22);
    for (int i = 0; i < 22; i++) { const float a = 2 * kPi * (float)i / 22; p.With(kPlastic, 0xb43026).Rod(V3(cosf(a) * 0.0100f, -length * 0.5f + 0.004f, sinf(a) * 0.0100f), V3(cosf(a) * 0.0100f, length * 0.27f, sinf(a) * 0.0100f), 0.0007f, 5); }
    p.With(kBrass).Lathe({ V2(0.0104f, length * 0.26f), V2(0.0105f, length * 0.455f), V2(0.0113f, length * 0.460f), V2(0.0113f, length * 0.492f), V2(0.0108f, length * 0.5f), V2(0.0034f, length * 0.5f), V2(0.0034f, length * 0.492f), V2(0.0026f, length * 0.490f), V2(0.0014f, length * 0.483f), V2(0, length * 0.482f) }, 24, 0.3f);
}

// kinds: 0 a pistol's, 1 straight, 2 curved like an AK's, 3 slightly curved, 4 long and thin,
// 5 a tube, 6 the flat clear one of a P90, 7 short and wide
struct MagazineOf { int item, kind; float high, deep, thick; int stuff; uint32_t tint; float caliber; };
const MagazineOf kMagazines[] = {
    { 1, 0, 0.125f, 0.044f, 0.0220f, kBare, 0xc0c0c4, 0.0062f }, { 2, 0, 0.115f, 0.034f, 0.0210f, kSteel, 0xffffff, 0.0048f }, { 3, 0, 0.122f, 0.040f, 0.0200f, kPolymer, 0xffffff, 0.0030f },
    { 4, 0, 0.118f, 0.033f, 0.0220f, kPolymer, 0xffffff, 0.0048f }, { 7, 2, 0.225f, 0.062f, 0.0260f, kSteel, 0xffffff, 0.0055f }, { 8, 3, 0.190f, 0.062f, 0.0240f, kGlass, 0xb0a088, 0.0046f },
    { 9, 1, 0.095f, 0.086f, 0.0240f, kSteel, 0xffffff, 0.0070f }, { 10, 1, 0.175f, 0.062f, 0.0230f, kSteel, 0xffffff, 0.0046f }, { 11, 3, 0.170f, 0.076f, 0.0250f, kSteel, 0xffffff, 0.0058f },
    { 13, 2, 0.215f, 0.062f, 0.0250f, kSteel, 0xffffff, 0.0046f }, { 16, 3, 0.185f, 0.062f, 0.0230f, kSteel, 0xe0e0e4, 0.0046f }, { 17, 1, 0.200f, 0.036f, 0.0220f, kSteel, 0xffffff, 0.0055f },
    { 19, 6, 0.255f, 0.028f, 0.0360f, kGlass, 0, 0.0028f }, { 23, 3, 0.200f, 0.036f, 0.0210f, kSteel, 0xffffff, 0.0048f }, { 24, 1, 0.200f, 0.038f, 0.0240f, kPolymer, 0xffffff, 0.0055f },
    { 26, 5, 0.250f, 0.050f, 0.0560f, kSteel, 0xd8d8d8, 0.0040f }, { 27, 7, 0.130f, 0.064f, 0.0270f, kSteel, 0xffffff, 0.0090f }, { 30, 1, 0.170f, 0.036f, 0.0230f, kPolymer, 0xffffff, 0.0048f },
    { 32, 0, 0.115f, 0.033f, 0.0220f, kSteel, 0xffffff, 0.0048f }, { 33, 1, 0.165f, 0.034f, 0.0210f, kPolymer, 0xffffff, 0.0030f }, { 34, 1, 0.190f, 0.036f, 0.0220f, kGlass, 0xa09888, 0.0048f },
    { 36, 0, 0.112f, 0.033f, 0.0220f, kSteel, 0xffffff, 0.0048f }, { 38, 3, 0.170f, 0.076f, 0.0250f, kPaint, 0xe8d8b0, 0.0058f }, { 39, 2, 0.200f, 0.062f, 0.0240f, kGlass, 0xa89c88, 0.0046f },
    { 40, 1, 0.090f, 0.078f, 0.0230f, kPolymer, 0xffffff, 0.0058f }, { 60, 3, 0.150f, 0.062f, 0.0230f, kSteel, 0xe0e0e4, 0.0046f }, { 61, 0, 0.116f, 0.033f, 0.0210f, kSteel, 0xffffff, 0.0050f },
    { 63, 0, 0.115f, 0.034f, 0.0220f, kSteel, 0xffffff, 0.0048f },
};
const MagazineOf * MagazineFor(int item) {
    for (size_t i = 0; i < sizeof(kMagazines) / sizeof(kMagazines[0]); i++) if (kMagazines[i].item == item) return &kMagazines[i];
    return nullptr;
}

void Magazine(const Pen & p, int kind, float high, float deep, float thick, int stuff, uint32_t tint, float caliber) {
    const Pen body = p.With(stuff, tint);
    const float h = high * 0.5f, d = deep * 0.5f, t = thick * 0.5f;
    if (5 == kind) {
        body.In(About(0, 90)).Lathe({ V2(0, -h), V2(t * 0.85f, -h), V2(t, -h + 0.004f), V2(t, h - 0.012f), V2(t * 0.9f, h - 0.008f), V2(t * 0.9f, h), V2(0, h) }, 28, 0.2f);
        for (int i = 0; i < 5; i++) body.In(Shift(0, 0, -h + 0.03f + (high - 0.06f) * (float)i / 4)).In(About(0, 90)).Lathe({ V2(t, -0.003f), V2(t * 1.04f, -0.002f), V2(t * 1.04f, 0.002f), V2(t, 0.003f) }, 28, 0.6f);
        body.Box(0, t + 0.004f, h * 0.55f, 0.010f, 0.010f, 0.022f, 0.003f);
        return;
    }
    if (6 == kind) {
        p.With(kGlass, 0x9a7a58).Box(0, 0, 0, t, d, h, 0.008f, 1, 3);
        for (int i = 0; i < 13; i++) p.With(kBrass).Rod(V3(-t * 0.8f, -d * 0.25f, -h * 0.70f + 0.0165f * (float)i), V3(t * 0.8f, -d * 0.25f, -h * 0.70f + 0.0165f * (float)i), 0.0050f, 10, 0.001f);
        p.With(kPolymer).Box(0, 0, h * 0.86f, t * 1.05f, d * 1.05f, h * 0.15f, 0.006f);
        return;
    }
    // The body: slices from the bottom up, moved along a curve.
    const float bend = 2 == kind ? 0.036f : 3 == kind ? 0.012f : 0.0f, slant = 0 == kind ? 0.012f : 0.0f;
    const auto shift = [&](float y) { const float s = (h - y) / high; return -bend * s * s * 1.0f - slant * (s - 0.5f); };
    std::vector<Loop> l;
    const int cuts = bend > 0 ? 14 : 4;
    l.push_back(Pen::At(-h + 0.006f, t, d, 0.004f, 0, shift(-h), 0.2f));
    for (int i = 1; i <= cuts; i++) { const float y = -h + 0.006f + (high - 0.016f) * (float)i / (float)cuts; l.push_back(Pen::At(y, t, d, 0.004f, 0, shift(y))); }
    const float top = -h + 0.006f + high - 0.016f;
    l.push_back(Pen::At(top + 0.0020f, t * 0.92f, d * 0.985f, 0.0035f, 0, shift(top), 1));
    l.push_back(Pen::At(top + 0.0040f, t * 0.60f, d * 0.975f, 0.0030f, 0, shift(top), 1));
    body.Loft(l, true, true);
    // The floor plate, and ribs pressed into the sides.
    body.With(stuff, 0 == kind ? 0xb0b0b0 : tint).Box(0, -h + 0.004f, shift(-h), t * 1.14f, 0.0045f, d * 1.06f, 0.0022f);
    if (0 != kind) for (int s = -1; s <= 1; s += 2) for (int k = -1; k <= 1; k++) {
        std::vector<Step> rib;
        for (int i = 0; i <= 10; i++) { const float y = -h + high * (0.09f + 0.66f * (float)i / 10); const Step q = { V3((float)s * (t - 0.0006f), y, shift(y) + d * 0.52f * (float)k), V3(0, 0, 1), V3((float)s, 0, 0) }; rib.push_back(q); }
        body.Strap(rib, 0 == k ? d * 0.10f : d * 0.13f, 0.0015f, false);
    } else for (int i = 0; i < 6; i++) p.With(kPolymer, 0x303030).In(Sideways(t - 0.0002f, -h * 0.60f + high * 0.115f * (float)i, shift(0) + d * 0.3f, 1)).Lathe({ V2(0, 0), V2(0.0018f, 0), V2(0.0018f, 0.0005f), V2(0, 0.0005f) }, 10);
    // The lips, and two rounds showing.
    for (int s = -1; s <= 1; s += 2) body.Box((float)s * t * 0.80f, h - 0.0050f, shift(h) + d * 0.18f, t * 0.16f, 0.0055f, d * 0.62f, 0.0014f);
    const float r = std::min(caliber, t * 0.60f), reach = deep * 0.93f;
    Round(p, V3(t * 0.16f, h - 0.0035f, shift(h)), r, reach);
    Round(p, V3(-t * 0.18f, h - 0.0035f - r * 1.5f, shift(h) - 0.001f), r, reach);
}

void BeltBox(const Pen & p, bool cloth) {
    const Pen b = cloth ? p.With(kCordura, 0xc8ccb0) : p.With(kPaint, 0xffffff);
    b.Box(0, -0.012f, 0, 0.036f, 0.058f, 0.066f, 0.008f, 1, 3);
    b.Box(0, 0.050f, 0.004f, 0.038f, 0.008f, 0.068f, 0.004f);
    for (int s = -1; s <= 1; s += 2) for (int k = -1; k <= 1; k++) b.Box((float)s * 0.0362f, -0.014f, 0.036f * (float)k, 0.0014f, 0.046f, 0.0060f, 0.0012f);
    p.With(kSteel).Box(0, 0.028f, -0.0675f, 0.012f, 0.014f, 0.0024f, 0.0015f);
    // A length of belt coming out of the top.
    for (int i = 0; i < 7; i++) {
        const float x = -0.030f + 0.0125f * (float)i, y = 0.064f + 0.010f * sinf((float)i * 0.45f);
        Round(p, V3(x, y, 0), 0.0046f, 0.056f);
        p.With(kSteel).In(Shift(x + 0.0061f, y, 0.006f)).Box(0, 0, 0, 0.0052f, 0.0052f, 0.0060f, 0.0014f);
    }
}

// ------------------------------------------------------------------------------------------
// Guns. The bore is at u = 0, the trigger near f = 0; moved to their middle afterwards.
// ------------------------------------------------------------------------------------------

const uint32_t kGunmetal = 0xffffff, kGreen = 0x8a9466, kSand = 0xc8b48c;

void TriggerAndGuard(const Pen & p, float f, float u, float size = 0.022f) {
    if (p.marks) p.marks->trigger = V2(f + 0.004f - p.place.at.z, u - 0.011f);
    std::vector<V3> w;
    for (int i = 0; i <= 12; i++) { const float a = kPi * (float)i / 12; w.push_back(V3(0, u - sinf(a) * size * 1.05f, -(f + cosf(a) * size * 1.35f))); }
    p.With(kSteel).Wire(w, 0.0024f, false, 8);
    p.With(kSteel).Cut({ { f + 0.004f, u + 0.002f, 0 }, { f - 0.004f, u + 0.002f, 0 }, { f - 0.001f, u - 0.012f, 0.002f }, { f + 0.005f, u - 0.019f, 0.001f }, { f + 0.006f, u - 0.017f, 0.001f }, { f + 0.004f, u - 0.008f, 0.002f } }, 0.0028f, 0.0008f);
}

void Grip(const Pen & p, float f, float u, float high, int stuff, uint32_t tint, float half = 0.0140f, float lean = 0.030f) {
    if (p.marks) {
        // The web of the hand is right under what is over the grip, so its middle is this far down.
        const float down = std::min(0.046f, 0.52f * high), t = down / high;
        p.marks->grip = true;
        p.marks->gripAt = V2(f - lean * (t < 0.35f ? t * 0.93f : 0.325f + (t - 0.35f) * 1.04f), u - down);
        p.marks->gripHalf = half;
    }
    p.With(stuff, tint).Cut({ { f + 0.024f, u, 0.004f }, { f + 0.022f - lean * 0.3f, u - high * 0.35f, 0.012f }, { f + 0.020f - lean, u - high, 0.007f }, { f - 0.020f - lean, u - high * 0.96f, 0.007f }, { f - 0.020f - lean * 0.35f, u - high * 0.35f, 0.02f }, { f - 0.026f, u, 0.005f } }, half, 0.0060f);
}

void Rail(const Pen & p, float f0, float f1, float u, float turn = 0) {
    const Pen r = p.With(kSteel, 0xd8d8dc).In(About(2, turn));
    r.Box(0, u + 0.0014f, -(f0 + f1) * 0.5f, 0.0078f, 0.0020f, (f1 - f0) * 0.5f, 0.0008f, 1, 1);
    const int n = (int)((f1 - f0) / 0.0100f);
    for (int i = 0; i < n; i++) r.Box(0, u + 0.0052f, -(f0 + 0.0055f + 0.0100f * (float)i), 0.0104f, 0.0028f, 0.0027f, 0.0009f, 1, 1);
}

void Pins(const Pen & p, float half, std::initializer_list<V2> at, float r = 0.0026f) {
    for (const V2 & a : at) p.With(kBare, 0xb0b0b4).Rod(V3(-half - 0.0008f, a.y, -a.x), V3(half + 0.0008f, a.y, -a.x), r, 12, 0.0005f);
}

void Barrel(const Pen & p, float f0, float f1, float r, int stuff = kSteel, uint32_t tint = 0xffffff) {
    p.With(stuff, tint).Rod(V3(0, 0, -f0), V3(0, 0, -f1), r, 20, r * 0.12f);
    p.With(kPolymer, 0x202020).Rod(V3(0, 0, -(f1 - 0.001f)), V3(0, 0, -(f1 + 0.0004f)), r * 0.48f, 12);
}

void Scope(const Pen & p, float f0, float f1, float u, float r, uint32_t tint = 0xffffff) {
    const Pen s = p.With(kSteel, tint).In(Shift(0, u, 0)).In(About(0, -90));
    const float n = f1 - f0;
    s.Lathe({ V2(r * 0.86f, f0 + 0.002f), V2(r * 1.02f, f0), V2(r * 1.05f, f0 + 0.004f), V2(r * 1.05f, f0 + n * 0.16f), V2(r * 0.66f, f0 + n * 0.24f), V2(r * 0.66f, f0 + n * 0.62f), V2(r * 1.25f, f0 + n * 0.78f), V2(r * 1.30f, f1 - 0.004f), V2(r * 1.26f, f1), V2(r * 1.12f, f1 - 0.002f) }, 28, 0.2f);
    p.With(kGlass, 0x5a4a80).In(Shift(0, u, 0)).In(About(0, -90)).Lathe({ V2(0, f1 - 0.010f), V2(r * 1.14f, f1 - 0.010f), V2(r * 0.8f, f1 - 0.007f), V2(0, f1 - 0.005f) }, 24);
    p.With(kGlass, 0x3a3a50).In(Shift(0, u, 0)).In(About(0, -90)).Lathe({ V2(0, f0 + 0.008f), V2(r * 0.9f, f0 + 0.008f), V2(r * 0.9f, f0 + 0.009f), V2(0, f0 + 0.009f) }, 24);
    p.With(kSteel, tint).Rod(V3(0, u, -(f0 + n * 0.42f)), V3(0, u + r * 1.45f, -(f0 + n * 0.42f)), r * 0.52f, 18, 0.0014f);
    p.With(kSteel, tint).Rod(V3(0, u, -(f0 + n * 0.42f)), V3(r * 1.45f, u, -(f0 + n * 0.42f)), r * 0.52f, 18, 0.0014f);
    for (int i = 0; i < 2; i++) { const float f = f0 + n * (0.29f + 0.27f * (float)i); p.With(kSteel).Box(0, u - r * 0.55f, -f, r * 0.92f, r * 1.0f, 0.0075f, 0.002f); p.With(kSteel).In(Shift(0, u, -f)).In(About(0, 90)).Lathe({ V2(r * 0.68f, -0.0075f), V2(r * 0.86f, -0.0070f), V2(r * 0.86f, 0.0070f), V2(r * 0.68f, 0.0075f) }, 24, 0.4f); }
}

void Silencer(const Pen & p, float f0, float f1, float r) {
    p.With(kSteel, 0xd8d8dc).Rod(V3(0, 0, -f0), V3(0, 0, -f1), r, 26, 0.0025f);
    for (int i = 0; i < 3; i++) p.With(kSteel, 0xb8b8bc).Rod(V3(0, 0, -(f0 + 0.006f + 0.008f * (float)i)), V3(0, 0, -(f0 + 0.010f + 0.008f * (float)i)), r * 1.035f, 26, 0.0008f);
    p.With(kPolymer, 0x202020).Rod(V3(0, 0, -f1), V3(0, 0, -(f1 + 0.0004f)), r * 0.35f, 14);
}

void GunMagazine(const Pen & p, int item, float f, float u, float lean);

void Ak(const Pen & p, int item) {
    const bool wood = 7 == item, galil = 13 == item;
    const int stuff = wood ? kWood : kPolymer;
    const Pen metal = p.With(kSteel);
    metal.Cut({ { -0.055f, 0.008f, 0.002f }, { -0.055f, -0.032f, 0.004f }, { 0.040f, -0.038f, 0.002f }, { 0.200f, -0.032f, 0.003f }, { 0.215f, 0.008f, 0.002f } }, 0.0155f, 0.0016f);
    // The dust cover, ribbed.
    metal.Cut({ { -0.055f, 0.006f, 0.001f }, { 0.150f, 0.006f, 0.001f }, { 0.150f, 0.024f, 0.004f }, { -0.045f, 0.028f, 0.012f }, { -0.055f, 0.018f, 0.005f } }, 0.0148f, 0.0075f);
    for (int i = 0; i < 5; i++) metal.Box(0, 0.0255f, -(-0.010f + 0.030f * (float)i), 0.0110f, 0.0022f, 0.0030f, 0.0016f);
    p.With(kPolymer, 0x505054).Box(0.0142f, 0.0085f, -0.105f, 0.0022f, 0.0060f, 0.035f, 0.0012f);
    metal.As(kPartSlide).Rod(V3(0.010f, 0.010f, -0.118f), V3(0.034f, 0.012f, -0.121f), 0.0042f, 12, 0.001f);
    metal.As(kPartSlide).Box(0.0142f, 0.0100f, -0.100f, 0.0030f, 0.0045f, 0.024f, 0.0014f);
    metal.Cut({ { -0.022f, 0.002f, 0.002f }, { 0.010f, 0.004f, 0.002f }, { 0.062f, -0.004f, 0.002f }, { 0.062f, -0.009f, 0.002f }, { 0.004f, -0.006f, 0.002f }, { -0.022f, -0.010f, 0.003f } }, 0.0180f, 0.0008f);
    Pins(p, 0.0155f, { V2(-0.036f, -0.020f), V2(0.012f, -0.026f), V2(0.034f, -0.022f), V2(0.196f, -0.010f) });
    // Wood in front, over and under the barrel.
    p.With(stuff).Cut({ { 0.212f, 0.004f, 0.002f }, { 0.212f, -0.032f, 0.007f }, { 0.300f, -0.036f, 0.02f }, { 0.375f, -0.028f, 0.005f }, { 0.375f, 0.004f, 0.002f } }, 0.0200f, 0.0085f);
    p.Front(0.215f, 0.370f, -0.036f, 0.036f);
    p.With(stuff).Cut({ { 0.222f, 0.012f, 0.002f }, { 0.370f, 0.012f, 0.002f }, { 0.370f, 0.036f, 0.007f }, { 0.222f, 0.038f, 0.007f } }, 0.0150f, 0.0080f);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 3; i++) p.With(kPolymer, 0x303030).Box((float)s * 0.0146f, 0.024f, -(0.262f + 0.032f * (float)i), 0.0014f, 0.0028f, 0.0110f, 0.0010f, 1, 1);
    metal.Box(0, 0.004f, -0.380f, 0.0165f, 0.026f, 0.0065f, 0.003f);
    Barrel(p, 0.21f, 0.560f, 0.0082f);
    metal.Rod(V3(0, 0.026f, -0.375f), V3(0, 0.026f, -0.440f), 0.0092f, 16, 0.001f);
    metal.Cut({ { 0.432f, -0.011f, 0.003f }, { 0.462f, -0.011f, 0.003f }, { 0.452f, 0.034f, 0.004f }, { 0.430f, 0.036f, 0.004f } }, 0.0105f, 0.003f);
    metal.Cut({ { 0.516f, -0.012f, 0.003f }, { 0.548f, -0.012f, 0.003f }, { 0.538f, 0.034f, 0.003f }, { 0.524f, 0.034f, 0.003f } }, 0.0100f, 0.003f);
    metal.Wire(Circle(V3(0, 0.046f, -0.531f), V3(1, 0, 0), V3(0, 1, 0), 0.0100f, 18), 0.0022f, true);
    metal.Rod(V3(0, 0.032f, -0.531f), V3(0, 0.049f, -0.531f), 0.0014f, 8);
    p.With(kSteel, 0xe0e0e0).Rod(V3(0, 0, -0.555f), V3(0, 0, -0.592f), 0.0125f, 20, 0.0016f);
    metal.Cut({ { 0.166f, 0.022f, 0.002f }, { 0.216f, 0.022f, 0.002f }, { 0.212f, 0.036f, 0.002f }, { 0.172f, 0.044f, 0.002f } }, 0.0100f, 0.0015f);
    metal.Box(0, 0.014f, -0.186f, 0.0115f, 0.0095f, 0.0360f, 0.0030f);
    metal.Rod(V3(0, -0.018f, -0.380f), V3(0, -0.018f, -0.555f), 0.0024f, 8);
    // Behind.
    if (wood) {
        p.With(kWood).Cut({ { -0.050f, 0.006f, 0.004f }, { -0.050f, -0.030f, 0.005f }, { -0.110f, -0.046f, 0.03f }, { -0.285f, -0.112f, 0.006f }, { -0.290f, 0.000f, 0.008f }, { -0.120f, -0.002f, 0.02f } }, 0.0180f, 0.0085f);
        metal.Box(0, -0.056f, 0.2900f, 0.0175f, 0.056f, 0.0030f, 0.0022f);
    } else {
        for (int k = 0; k < 2; k++) metal.Rod(V3(0, -0.002f - 0.026f * (float)k, 0.050f), V3(0, -0.004f - 0.084f * (float)k, 0.262f), 0.0052f, 12);
        p.With(kPolymer).Cut({ { -0.256f, 0.010f, 0.004f }, { -0.256f, -0.100f, 0.006f }, { -0.276f, -0.106f, 0.004f }, { -0.280f, 0.012f, 0.004f } }, 0.0150f, 0.005f);
    }
    Grip(p, -0.012f, -0.034f, 0.095f, wood ? kWood : kPolymer, 0xe8e8e8);
    TriggerAndGuard(p, 0.036f, -0.036f);
    GunMagazine(p, item, 0.118f, -0.030f, galil ? 6.0f : 7.0f);
    if (39 == item) Scope(p, 0.02f, 0.16f, 0.055f, 0.0165f);
}

void Ar(const Pen & p, int item) {
    const bool quiet = 60 == item, sand = 38 == item, bullpup = false;
    (void)bullpup;
    const uint32_t tint = sand ? kSand : 0xffffff;
    const int skin = sand ? kPaint : kSteel;
    const Pen upper = p.With(skin, sand ? 0xe8d8b0 : 0xe4e4e8);
    const float far = sand ? 0.40f : 0.35f;
    upper.Cut({ { -0.060f, -0.010f, 0.003f }, { 0.168f, -0.010f, 0.002f }, { 0.168f, 0.022f, 0.003f }, { -0.060f, 0.022f, 0.004f } }, 0.0160f, 0.006f);
    p.With(skin, sand ? 0xe0d0a8 : 0xd4d4d8).Cut({ { -0.058f, -0.008f, 0.003f }, { -0.058f, -0.026f, 0.006f }, { -0.030f, -0.036f, 0.004f }, { 0.062f, -0.036f, 0.003f }, { 0.070f, -0.062f, 0.004f }, { 0.146f, -0.058f, 0.004f }, { 0.154f, -0.014f, 0.004f }, { 0.168f, -0.008f, 0.002f } }, 0.0140f, 0.003f);
    p.With(kPolymer, 0x484848).Box(0.0156f, 0.004f, -0.095f, 0.0012f, 0.0085f, 0.032f, 0.001f);
    p.With(kSteel).Rod(V3(0.012f, 0.002f, 0.004f), V3(0.024f, 0.004f, 0.012f), 0.0048f, 14, 0.0012f);
    Pins(p, 0.0140f, { V2(-0.044f, -0.020f), V2(0.010f, -0.026f), V2(0.030f, -0.024f), V2(0.160f, -0.018f) });
    for (int s = -1; s <= 1; s += 2) { p.With(kSteel).In(Sideways((float)s * 0.0138f, -0.022f, 0.024f, (float)s)).Lathe({ V2(0.0050f, 0), V2(0.0050f, 0.0016f), V2(0.0038f, 0.0024f), V2(0, 0.0024f) }, 16, 0.4f); p.With(kSteel).Box((float)s * 0.0160f, -0.0185f, 0.018f, 0.0010f, 0.0022f, 0.0085f, 0.0009f); }
    Rail(p, -0.055f, 0.165f, 0.022f);
    // The handle to cock it by, a T at the back under the rail.
    p.As(kPartSlide).With(kSteel, 0xd0d0d4).Box(0, 0.0170f, 0.0640f, 0.0230f, 0.0042f, 0.0052f, 0.0018f);
    p.As(kPartSlide).With(kSteel, 0xd0d0d4).Box(0, 0.0170f, 0.0540f, 0.0060f, 0.0036f, 0.0100f, 0.0012f);
    p.Front(0.175f, far, -0.026f, 0.026f);
    // The handguard: vents and rails.
    p.With(kPolymer, sand ? 0xf8e0b0 : 0xd8d8dc).Cut({ { 0.168f, -0.026f, 0.007f }, { far, -0.024f, 0.007f }, { far, 0.026f, 0.007f }, { 0.168f, 0.027f, 0.007f } }, 0.0225f, 0.010f);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) p.With(kPolymer, 0x303030).Box((float)s * 0.0222f, 0.008f, -(0.190f + (far - 0.21f) * (float)i / 4), 0.0012f, 0.0036f, 0.0095f, 0.0010f, 1, 1);
    Rail(p, 0.172f, far - 0.004f, 0.025f);
    for (int k = 1; k < 4; k++) if (!quiet || 2 == k) Rail(p, 0.200f, far - 0.030f, 2 == k ? 0.0235f : 0.0215f, 90.0f * (float)k);
    Barrel(p, 0.16f, quiet ? far + 0.03f : far + 0.115f, sand ? 0.0098f : 0.0084f);
    if (quiet) Silencer(p, far + 0.012f, far + 0.205f, 0.0185f);
    else { p.With(kSteel).Rod(V3(0, 0, -(far + 0.105f)), V3(0, 0, -(far + 0.150f)), 0.0112f, 18, 0.001f); for (int i = 0; i < 4; i++) { const float a = kPi / 2 * (float)i; p.With(kPolymer, 0x202020).In(About(2, a * 180 / kPi)).Box(0, 0.0108f, -(far + 0.128f), 0.0014f, 0.0010f, 0.0130f, 0.0008f, 1, 1); } }
    p.With(kSteel).Cut({ { far + 0.006f, -0.010f, 0.002f }, { far + 0.040f, -0.010f, 0.002f }, { far + 0.030f, 0.052f, 0.003f }, { far + 0.018f, 0.052f, 0.003f } }, 0.0085f, 0.002f);
    // Behind: the tube and a stock that slides.
    p.With(kSteel).Rod(V3(0, 0.002f, 0.050f), V3(0, 0.002f, 0.200f), 0.0142f, 22, 0.001f);
    p.With(kPolymer, tint == kSand ? 0xf8e0b0 : 0xf0f0f0).Cut({ { -0.110f, 0.022f, 0.006f }, { -0.105f, -0.018f, 0.005f }, { -0.160f, -0.032f, 0.02f }, { -0.248f, -0.118f, 0.007f }, { -0.264f, -0.112f, 0.005f }, { -0.262f, 0.022f, 0.006f } }, 0.0175f, 0.007f);
    p.With(kRubber).Cut({ { -0.260f, 0.020f, 0.003f }, { -0.262f, -0.112f, 0.003f }, { -0.272f, -0.108f, 0.004f }, { -0.270f, 0.018f, 0.004f } }, 0.0178f, 0.004f);
    Grip(p, -0.018f, -0.034f, 0.095f, kPolymer, tint == kSand ? 0xf8e0b0 : 0xffffff);
    TriggerAndGuard(p, 0.032f, -0.036f);
    GunMagazine(p, item, 0.106f, -0.055f, 6.0f);
    if (sand || 11 == item) Scope(p, -0.02f, 0.23f, 0.062f, 0.0165f);
    else {
        p.With(kSteel).Cut({ { -0.045f, 0.028f, 0.002f }, { -0.010f, 0.028f, 0.002f }, { -0.014f, 0.040f, 0.002f }, { -0.040f, 0.040f, 0.002f } }, 0.0125f, 0.002f);
        p.With(kSteel).Wire(Circle(V3(0, 0.048f, 0.027f), V3(1, 0, 0), V3(0, 1, 0), 0.0075f, 16), 0.0020f, true);
    }
}

void Bullpup(const Pen & p, int item) {
    const bool aug = 8 == item;
    const uint32_t tint = aug ? 0xd8e0b0 : 0xffffff;
    p.With(aug ? kPaint : kPolymer, tint).Cut({ { -0.300f, 0.026f, 0.010f }, { -0.306f, -0.100f, 0.010f }, { -0.240f, -0.104f, 0.02f }, { -0.205f, -0.042f, 0.012f }, { -0.095f, -0.040f, 0.010f }, { -0.060f, -0.036f, 0.01f }, { 0.095f, -0.040f, 0.012f }, { 0.110f, -0.006f, 0.008f }, { 0.080f, 0.022f, 0.010f }, { -0.100f, 0.030f, 0.02f } }, 0.0205f, 0.009f);
    p.With(kSteel).Cut({ { 0.040f, 0.010f, 0.003f }, { 0.150f, 0.010f, 0.003f }, { 0.150f, 0.040f, 0.004f }, { -0.090f, 0.042f, 0.006f }, { -0.090f, 0.026f, 0.003f } }, 0.0130f, 0.004f);
    Barrel(p, 0.10f, 0.330f, 0.0085f);
    p.With(kSteel).Rod(V3(0, 0, -0.325f), V3(0, 0, -0.372f), 0.0112f, 18, 0.001f);
    if (aug) p.As(kPartSlide).With(kSteel).Rod(V3(-0.012f, 0.026f, -0.128f), V3(-0.036f, 0.026f, -0.128f), 0.0046f, 14, 0.001f);
    else p.As(kPartSlide).With(kSteel).Box(0, 0.052f, -0.070f, 0.0060f, 0.0075f, 0.0100f, 0.002f);
    if (aug) p.Front(0.100f, 0.185f, -0.040f, 0.020f); else p.Front(0.100f, 0.250f, -0.030f, 0.012f);
    p.With(kSteel).Cut({ { 0.150f, -0.012f, 0.003f }, { 0.185f, -0.012f, 0.003f }, { 0.180f, 0.030f, 0.003f }, { 0.150f, 0.036f, 0.003f } }, 0.0115f, 0.003f);
    if (aug) {
        Scope(p, -0.045f, 0.125f, 0.070f, 0.0155f);
        p.With(kSteel).Box(0, 0.046f, -0.026f, 0.0095f, 0.0080f, 0.0480f, 0.0024f);
        Grip(p.In(Shift(0, 0, -0.150f)), 0.012f, -0.012f, 0.090f, kPaint, tint, 0.0125f, 0.0f);
        // The hand guard round the whole grip.
        std::vector<V3> w;
        for (int i = 0; i <= 14; i++) { const float a = kPi * (float)i / 14; w.push_back(V3(0, -0.040f - sinf(a) * 0.088f, -(0.030f + cosf(a) * 0.062f))); }
        p.With(kPaint, tint).Wire(w, 0.0062f, false, 10);
        if (p.marks) p.marks->trigger = V2(0.040f, -0.055f);
    } else {
        p.With(kPolymer).Cut({ { -0.070f, 0.040f, 0.004f }, { -0.050f, 0.085f, 0.008f }, { 0.150f, 0.085f, 0.012f }, { 0.175f, 0.036f, 0.004f }, { 0.150f, 0.036f, 0.004f }, { 0.135f, 0.068f, 0.010f }, { -0.036f, 0.068f, 0.010f }, { -0.045f, 0.040f, 0.004f } }, 0.0100f, 0.0035f);
        p.With(kPolymer, 0xd0d0d0).Cut({ { 0.095f, -0.030f, 0.004f }, { 0.255f, -0.022f, 0.008f }, { 0.255f, 0.010f, 0.006f }, { 0.095f, 0.012f, 0.004f } }, 0.0185f, 0.008f);
        TriggerAndGuard(p, 0.035f, -0.040f, 0.026f);
    }
    Grip(p, -0.012f, -0.034f, 0.098f, aug ? kPaint : kPolymer, tint, 0.0155f, 0.020f);
    GunMagazine(p, item, -0.150f, -0.034f, 4.0f);
}

void Sniper(const Pen & p, int item) {
    const bool awp = 9 == item;
    const Pen stock = p.With(awp ? kPaint : kPolymer, awp ? 0xe4ecc0 : 0xffffff);
    stock.Cut({ { 0.340f, -0.004f, 0.006f }, { 0.335f, -0.034f, 0.008f }, { 0.060f, -0.048f, 0.010f }, { 0.040f, -0.040f, 0.010f }, { -0.004f, -0.040f, 0.012f }, { -0.040f, -0.126f, 0.010f }, { -0.076f, -0.118f, 0.010f }, { -0.066f, -0.058f, 0.018f }, { -0.130f, -0.062f, 0.02f }, { -0.330f, -0.124f, 0.010f }, { -0.345f, -0.012f, 0.010f }, { -0.200f, -0.002f, 0.02f }, { -0.140f, -0.022f, 0.02f }, { -0.070f, -0.012f, 0.012f }, { -0.040f, -0.004f, 0.006f } }, awp ? 0.0230f : 0.0200f, 0.009f);
    p.With(kRubber).Cut({ { -0.340f, -0.010f, 0.004f }, { -0.326f, -0.126f, 0.004f }, { -0.342f, -0.128f, 0.005f }, { -0.358f, -0.010f, 0.005f } }, awp ? 0.0225f : 0.0195f, 0.005f);
    p.With(kSteel).Rod(V3(0, 0.006f, 0.060f), V3(0, 0.006f, -0.190f), 0.0165f, 26, 0.002f);
    p.With(kPolymer, 0x404040).Box(0.0130f, 0.010f, -0.055f, 0.0045f, 0.0080f, 0.040f, 0.002f);
    // The bolt.
    const Pen bolt = p.As(kPartSlide);
    bolt.With(kBare, 0xe8e8ec).Rod(V3(0, 0.006f, 0.095f), V3(0, 0.006f, 0.030f), 0.0100f, 18, 0.0015f);
    bolt.With(kBare, 0xe8e8ec).Wire({ V3(0.008f, 0.004f, 0.046f), V3(0.024f, -0.004f, 0.044f), V3(0.040f, -0.020f, 0.042f), V3(0.048f, -0.032f, 0.042f) }, 0.0042f, false, 12);
    bolt.With(kPolymer).In(Shift(0.051f, -0.037f, 0.042f)).Lathe({ V2(0, -0.0095f), V2(0.0060f, -0.0075f), V2(0.0092f, 0), V2(0.0060f, 0.0075f), V2(0, 0.0095f) }, 18);
    p.With(kSteel).In(About(0, -90)).Lathe({ V2(0.0150f, 0.180f), V2(0.0150f, 0.210f), V2(0.0118f, 0.300f), V2(0.0098f, awp ? 0.660f : 0.600f) }, 24);
    Barrel(p, 0.55f, awp ? 0.665f : 0.605f, 0.0098f);
    if (awp) { p.With(kSteel).Cut({ { 0.655f, -0.012f, 0.003f }, { 0.725f, -0.014f, 0.004f }, { 0.725f, 0.014f, 0.004f }, { 0.655f, 0.012f, 0.003f } }, 0.0150f, 0.004f); for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 2; i++) p.With(kPolymer, 0x202020).Box((float)s * 0.0148f, 0, -(0.678f + 0.024f * (float)i), 0.0010f, 0.0075f, 0.0070f, 0.0008f, 1, 1); }
    Scope(p, -0.060f, 0.270f, 0.056f, 0.0205f);
    TriggerAndGuard(p, 0.010f, -0.040f);
    GunMagazine(p, item, 0.110f, -0.036f, 0.0f);
    if (p.marks) { p.marks->grip = true; p.marks->gripAt = V2(-0.037f, -0.082f); p.marks->gripHalf = 0.0190f; }
    p.Front(0.160f, 0.330f, -0.044f, 0.000f);
}

void Smg(const Pen & p, int item) {
    switch (item) {
    case 17:   // a square box with the magazine in the grip
        p.With(kSteel).Cut({ { -0.090f, -0.022f, 0.002f }, { 0.150f, -0.022f, 0.002f }, { 0.150f, 0.026f, 0.003f }, { -0.090f, 0.026f, 0.003f } }, 0.0225f, 0.0025f);
        p.With(kSteel, 0xe0e0e0).Cut({ { -0.090f, -0.050f, 0.004f }, { 0.150f, -0.046f, 0.004f }, { 0.150f, -0.020f, 0.002f }, { -0.090f, -0.020f, 0.002f } }, 0.0200f, 0.0025f);
        p.With(kPolymer, 0x404040).Box(0.0222f, 0.004f, -0.040f, 0.0012f, 0.0090f, 0.026f, 0.001f);
        p.Front(0.090f, 0.150f, -0.046f, 0.020f);
        p.As(kPartSlide).With(kSteel).Rod(V3(0, 0.024f, -0.060f), V3(0, 0.046f, -0.060f), 0.0065f, 16, 0.0015f);
        Barrel(p, 0.14f, 0.215f, 0.0095f);
        Grip(p, 0.012f, -0.044f, 0.100f, kSteel, 0xd8d8d8, 0.0165f, 0.004f);
        TriggerAndGuard(p, 0.062f, -0.048f);
        GunMagazine(p, item, 0.010f, -0.085f, 0.0f);
        for (int s = -1; s <= 1; s += 2) p.With(kSteel).Rod(V3((float)s * 0.019f, -0.020f, 0.085f), V3((float)s * 0.019f, -0.020f, 0.165f), 0.0030f, 8);
        p.With(kSteel).Rod(V3(-0.019f, -0.020f, 0.165f), V3(0.019f, -0.020f, 0.165f), 0.0036f, 8);
        return;
    case 19:   // all in one smooth shell, the magazine along the top
        p.With(kPolymer).Cut({ { -0.245f, 0.018f, 0.010f }, { -0.245f, -0.108f, 0.014f }, { -0.130f, -0.110f, 0.02f }, { -0.105f, -0.060f, 0.02f }, { -0.050f, -0.058f, 0.02f }, { -0.040f, -0.112f, 0.012f }, { 0.012f, -0.114f, 0.014f }, { 0.024f, -0.070f, 0.018f }, { 0.070f, -0.068f, 0.018f }, { 0.080f, -0.112f, 0.014f }, { 0.140f, -0.104f, 0.02f }, { 0.165f, -0.030f, 0.02f }, { 0.165f, 0.018f, 0.008f } }, 0.0260f, 0.012f);
        p.With(kSteel).Box(0, 0.026f, 0.020f, 0.0170f, 0.012f, 0.180f, 0.004f);
        Barrel(p, 0.15f, 0.250f, 0.0088f);
        p.With(kSteel).Rod(V3(0, 0, -0.215f), V3(0, 0, -0.258f), 0.0122f, 18, 0.0015f);
        for (int s = -1; s <= 1; s += 2) p.With(kSteel).Box((float)s * 0.012f, 0.066f, -0.060f, 0.0030f, 0.026f, 0.016f, 0.002f);
        p.With(kSteel).In(Shift(0, 0.084f, 0)).In(About(0, -90)).Lathe({ V2(0.0110f, 0.012f), V2(0.0135f, 0.010f), V2(0.0135f, 0.108f), V2(0.0110f, 0.110f) }, 24, 0.3f);
        if (p.marks) { p.marks->grip = true; p.marks->gripAt = V2(-0.016f, -0.082f); p.marks->gripHalf = 0.0200f; p.marks->trigger = V2(0.040f, -0.055f); }
        p.Front(0.080f, 0.145f, -0.108f, -0.040f);
        for (int s = -1; s <= 1; s += 2) p.As(kPartSlide).With(kSteel).Box((float)s * 0.0270f, 0.004f, -0.120f, 0.0050f, 0.0060f, 0.0090f, 0.002f);
        Magazine(p.As(kPartMagazine).In(Shift(0, 0.054f, 0.062f)), 6, 0.255f, 0.028f, 0.036f, kGlass, 0, 0.0028f);
        return;
    default: break;
    }
    const bool mp5 = 23 == item, bizon = 26 == item, mp7 = 33 == item, mp9 = 34 == item;
    if (mp5 || bizon) {
        p.With(kSteel).Rod(V3(0, 0.006f, 0.150f), V3(0, 0.006f, -0.170f), 0.0185f, 26, 0.003f);
        p.With(kSteel, 0xe0e0e0).Cut({ { -0.140f, -0.036f, 0.005f }, { 0.150f, -0.030f, 0.004f }, { 0.170f, 0.004f, 0.004f }, { -0.150f, 0.004f, 0.004f } }, 0.0155f, 0.003f);
        p.With(kPolymer, 0x404040).Box(0.0168f, 0.010f, -0.060f, 0.0030f, 0.0070f, 0.024f, 0.0015f);
        if (mp5) p.As(kPartSlide).With(kSteel).Rod(V3(-0.012f, 0.024f, -0.200f), V3(-0.040f, 0.030f, -0.200f), 0.0050f, 14, 0.0012f);
        else p.As(kPartSlide).With(kSteel).Rod(V3(0.012f, 0.012f, -0.080f), V3(0.036f, 0.013f, -0.082f), 0.0042f, 12, 0.001f);
        p.Front(0.170f, 0.290f, bizon ? -0.070f : -0.030f, bizon ? 0.034f : 0.006f);
        if (mp5) { Silencer(p, 0.165f, 0.400f, 0.0205f); p.With(kPolymer).Cut({ { 0.168f, -0.030f, 0.006f }, { 0.290f, -0.028f, 0.008f }, { 0.290f, 0.004f, 0.005f }, { 0.168f, 0.006f, 0.005f } }, 0.0245f, 0.010f); }
        else { p.With(kPolymer).Cut({ { 0.165f, 0.004f, 0.004f }, { 0.300f, 0.002f, 0.006f }, { 0.300f, 0.032f, 0.006f }, { 0.165f, 0.034f, 0.006f } }, 0.0185f, 0.008f); Barrel(p, 0.28f, 0.400f, 0.0085f); }
        for (int s = -1; s <= 1; s += 2) p.With(kSteel).Rod(V3((float)s * 0.0125f, 0.004f, 0.145f), V3((float)s * 0.0125f, 0.000f, 0.300f), 0.0042f, 10);
        p.With(kPolymer).Cut({ { -0.292f, 0.022f, 0.006f }, { -0.292f, -0.098f, 0.008f }, { -0.312f, -0.102f, 0.006f }, { -0.314f, 0.022f, 0.006f } }, 0.0165f, 0.006f);
        p.With(kSteel).Wire(Circle(V3(0, 0.036f, -0.150f), V3(1, 0, 0), V3(0, 1, 0), 0.0105f, 18), 0.0022f, true);
        p.With(kSteel).Rod(V3(0, 0.024f, 0.120f), V3(0, 0.044f, 0.120f), 0.0088f, 16, 0.002f);
        Grip(p, -0.040f, -0.034f, 0.095f, kPolymer, 0xffffff);
        TriggerAndGuard(p, 0.010f, -0.038f);
        if (bizon) Magazine(p.As(kPartMagazine).In(Shift(0, -0.038f, -0.190f)), 5, 0.250f, 0.05f, 0.056f, kSteel, 0xd8d8d8, 0.004f);
        else GunMagazine(p, item, 0.095f, -0.030f, 5.0f);
        return;
    }
    const float back = mp7 ? -0.120f : mp9 ? -0.110f : -0.170f, front = mp7 ? 0.150f : mp9 ? 0.160f : 0.200f;
    p.With(kPolymer).Cut({ { back, -0.036f, 0.006f }, { front, -0.034f, 0.008f }, { front, 0.018f, 0.006f }, { back, 0.024f, 0.006f } }, 0.0205f, 0.007f);
    p.With(kSteel, 0xd8d8dc).Cut({ { back + 0.01f, 0.014f, 0.002f }, { front - 0.01f, 0.012f, 0.002f }, { front - 0.01f, 0.028f, 0.003f }, { back + 0.01f, 0.030f, 0.003f } }, 0.0130f, 0.003f);
    Rail(p, back + 0.02f, front - 0.02f, 0.0285f);
    p.With(kPolymer, 0x404040).Box(0.0205f, 0.006f, -0.050f, 0.0014f, 0.0080f, 0.028f, 0.001f);
    Pins(p, 0.0205f, { V2(back + 0.02f, -0.022f), V2(0.045f, -0.026f), V2(front - 0.02f, -0.020f) });
    Barrel(p, front - 0.01f, front + 0.055f, 0.0098f);
    if (mp7) { p.As(kPartSlide).With(kSteel, 0xd0d0d4).Box(0, 0.0230f, 0.1260f, 0.0200f, 0.0045f, 0.0060f, 0.002f); }
    else { p.As(kPartSlide).With(kSteel).Rod(V3(-0.012f, 0.018f, -(front - 0.045f)), V3(-0.034f, 0.019f, -(front - 0.045f)), 0.0046f, 14, 0.001f); }
    if (mp9) p.Front(front - 0.070f, front, -0.036f, 0.020f); else p.Front(front - 0.075f, front, -0.034f, 0.018f);
    if (!mp9) { p.With(kPolymer, 0xe0e0e0).Cut({ { front - 0.070f, -0.034f, 0.003f }, { front - 0.030f, -0.034f, 0.003f }, { front - 0.034f, -0.105f, 0.008f }, { front - 0.062f, -0.105f, 0.008f } }, 0.0130f, 0.006f); }
    for (int s = -1; s <= 1; s += 2) p.With(kSteel).Rod(V3((float)s * 0.013f, 0.000f, -back - 0.01f), V3((float)s * 0.013f, 0.000f, -back + 0.095f), 0.0038f, 10);
    p.With(kPolymer).Cut({ { back - 0.092f, 0.022f, 0.005f }, { back - 0.092f, -0.070f, 0.007f }, { back - 0.106f, -0.072f, 0.005f }, { back - 0.108f, 0.022f, 0.005f } }, 0.0175f, 0.005f);
    const bool inGrip = mp7;
    Grip(p, inGrip ? 0.004f : -0.020f, -0.034f, 0.098f, kPolymer, 0xe8e8e8, inGrip ? 0.0170f : 0.0145f, inGrip ? 0.012f : 0.026f);
    TriggerAndGuard(p, inGrip ? 0.052f : 0.026f, -0.038f);
    GunMagazine(p, item, inGrip ? -0.002f : 0.085f, inGrip ? -0.075f : -0.032f, inGrip ? 4.0f : 2.0f);
}

void Shotgun(const Pen & p, int item) {
    const bool sawn = 29 == item, mag7 = 27 == item, pump = 25 != item;
    const float muzzle = sawn ? 0.300f : mag7 ? 0.300f : 0.560f;
    p.With(kSteel).Cut({ { -0.060f, 0.018f, 0.010f }, { -0.055f, -0.034f, 0.006f }, { 0.040f, -0.040f, 0.004f }, { 0.150f, -0.036f, 0.004f }, { 0.155f, 0.020f, 0.003f }, { -0.030f, 0.022f, 0.010f } }, 0.0175f, 0.005f);
    p.With(kPolymer, 0x404040).Box(0.0170f, 0.004f, -0.090f, 0.0014f, 0.0090f, 0.036f, 0.0012f);
    Pins(p, 0.0175f, { V2(0.004f, -0.026f), V2(0.030f, -0.026f), V2(0.135f, -0.028f) });
    Barrel(p, 0.140f, muzzle, 0.0118f);
    if (!mag7) p.With(kSteel).Rod(V3(0, -0.026f, -0.140f), V3(0, -0.026f, -(muzzle - (sawn ? 0.03f : 0.09f))), 0.0122f, 22, 0.002f);
    const int wood = sawn ? kWood : kPolymer;
    if (pump) {
        const float f0 = sawn || mag7 ? 0.175f : 0.230f, f1 = f0 + (sawn || mag7 ? 0.095f : 0.140f);
        p.Front(f0, f1, -0.046f, -0.006f);
        p.As(kPartSlide).With(wood).Cut({ { f0, -0.046f, 0.008f }, { f1, -0.044f, 0.008f }, { f1, -0.008f, 0.005f }, { f0, -0.006f, 0.005f } }, 0.0225f, 0.010f);
        for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 9; i++) p.As(kPartSlide).With(wood, 0xd0d0d0).Box((float)s * 0.0222f, -0.027f, -(f0 + 0.012f + (f1 - f0 - 0.024f) * (float)i / 8), 0.0016f, 0.0125f, 0.0022f, 0.0010f, 1, 1);
        p.As(kPartSlide).With(kSteel).Rod(V3(0, -0.026f, -(f0 - 0.040f)), V3(0, -0.026f, -f0), 0.0060f, 12);
    } else p.As(kPartSlide).With(kSteel).Rod(V3(0.012f, 0.004f, -0.105f), V3(0.038f, 0.004f, -0.106f), 0.0042f, 12, 0.001f);
    if (!pump) { p.Front(0.165f, 0.335f, -0.046f, 0.008f); p.With(kPolymer).Cut({ { 0.160f, -0.046f, 0.010f }, { 0.340f, -0.042f, 0.010f }, { 0.340f, 0.004f, 0.006f }, { 0.160f, 0.010f, 0.006f } }, 0.0215f, 0.010f); }
    p.With(kBrass).Rod(V3(0, 0.010f, -(muzzle - 0.012f)), V3(0, 0.0165f, -(muzzle - 0.012f)), 0.0024f, 12);
    if (sawn) Grip(p, -0.030f, -0.022f, 0.105f, wood, 0xffffff, 0.0165f, 0.045f);
    // This one's grip is the well of its magazine.
    else if (mag7) p.With(wood).Cut({ { 0.011f, -0.020f, 0.004f }, { 0.007f, -0.122f, 0.006f }, { -0.071f, -0.122f, 0.006f }, { -0.069f, -0.060f, 0.02f }, { -0.063f, -0.020f, 0.006f } }, 0.0175f, 0.0060f);
    else {
        p.With(kPolymer).Cut({ { -0.050f, 0.012f, 0.006f }, { -0.045f, -0.034f, 0.006f }, { -0.085f, -0.100f, 0.012f }, { -0.112f, -0.094f, 0.010f }, { -0.110f, -0.050f, 0.02f }, { -0.330f, -0.106f, 0.008f }, { -0.340f, 0.000f, 0.008f }, { -0.120f, 0.004f, 0.03f } }, 0.0185f, 0.008f);
        p.With(kRubber).Cut({ { -0.334f, 0.000f, 0.003f }, { -0.326f, -0.106f, 0.003f }, { -0.346f, -0.108f, 0.005f }, { -0.354f, 0.002f, 0.005f } }, 0.0180f, 0.005f);
    }
    TriggerAndGuard(p, 0.014f, -0.036f);
    if (p.marks && mag7) { p.marks->grip = true; p.marks->gripAt = V2(-0.030f, -0.070f); p.marks->gripHalf = 0.0175f; }
    if (p.marks && !sawn && !mag7) { p.marks->grip = true; p.marks->gripAt = V2(-0.078f, -0.050f); p.marks->gripHalf = 0.0185f; }
    if (mag7) GunMagazine(p, item, -0.031f, -0.034f, 0.0f);
}

void MachineGun(const Pen & p, int item) {
    const bool negev = 28 == item;
    p.With(kSteel).Cut({ { -0.080f, -0.044f, 0.004f }, { 0.200f, -0.044f, 0.004f }, { 0.205f, 0.030f, 0.004f }, { -0.080f, 0.034f, 0.008f } }, 0.0220f, 0.004f);
    p.With(kSteel, 0xd8d8d8).Cut({ { -0.060f, 0.026f, 0.003f }, { 0.150f, 0.026f, 0.003f }, { 0.145f, 0.046f, 0.006f }, { -0.040f, 0.048f, 0.008f } }, 0.0245f, 0.005f);
    Rail(p, -0.020f, 0.130f, 0.047f);
    p.With(kPolymer).Cut({ { 0.200f, -0.040f, 0.008f }, { 0.340f, -0.036f, 0.010f }, { 0.340f, 0.004f, 0.006f }, { 0.200f, 0.008f, 0.006f } }, 0.0245f, 0.010f);
    Barrel(p, 0.20f, 0.560f, 0.0120f);
    for (int i = 0; i < 12; i++) p.With(kSteel).Rod(V3(0, 0, -(0.350f + 0.010f * (float)i)), V3(0, 0, -(0.3535f + 0.010f * (float)i)), 0.0148f, 18, 0.0006f);
    p.With(kSteel).Rod(V3(0, 0, -0.555f), V3(0, 0, -0.600f), 0.0140f, 18, 0.0015f);
    p.With(kSteel).Rod(V3(0, -0.026f, -0.330f), V3(0, -0.026f, -0.480f), 0.0085f, 16, 0.001f);
    for (int s = -1; s <= 1; s += 2) { p.With(kSteel).Rod(V3((float)s * 0.012f, -0.034f, -0.465f), V3((float)s * 0.020f, -0.046f, -0.230f), 0.0050f, 12, 0.001f); p.With(kRubber).Rod(V3((float)s * 0.020f, -0.046f, -0.240f), V3((float)s * 0.0205f, -0.047f, -0.218f), 0.0085f, 14, 0.002f); }
    p.With(kSteel).Wire({ V3(0, 0.020f, -0.220f), V3(0.006f, 0.070f, -0.230f), V3(0.006f, 0.076f, -0.250f), V3(0.006f, 0.076f, -0.320f), V3(0.004f, 0.070f, -0.335f), V3(0, 0.014f, -0.345f) }, 0.0048f, false, 10);
    p.With(negev ? kPolymer : kSteel).Cut({ { -0.078f, 0.020f, 0.006f }, { -0.078f, -0.036f, 0.006f }, { -0.180f, -0.046f, 0.02f }, { -0.300f, -0.104f, 0.010f }, { -0.318f, -0.100f, 0.008f }, { -0.316f, 0.018f, 0.010f } }, 0.0195f, 0.008f);
    Grip(p, -0.020f, -0.042f, 0.095f, kPolymer, 0xffffff);
    TriggerAndGuard(p, 0.030f, -0.044f);
    p.Front(0.205f, 0.335f, -0.040f, 0.008f);
    p.As(kPartSlide).With(kSteel).Rod(V3(0.020f, 0.006f, -0.140f), V3(0.046f, 0.006f, -0.142f), 0.0050f, 14, 0.0012f);
    BeltBox(p.As(kPartMagazine).In(Shift(0, -0.108f, -0.110f)), negev);
    for (int i = 0; i < 5; i++) Round(p, V3(-0.024f - 0.004f * (float)i, 0.022f - 0.012f * (float)i, -0.100f), 0.0044f, 0.052f);
}

struct Slide { float length, high, wide, grip, gripDeep; int stuff; uint32_t top, frame; int frameStuff; bool quiet, square; };

void Pistol(const Pen & p, int item) {
    Slide s = { 0.180f, 0.026f, 0.0130f, 0.100f, 0.0f, kSteel, 0xffffff, 0xffffff, kPolymer, false, false };
    if (1 == item) { s.length = 0.262f; s.high = 0.034f; s.wide = 0.0160f; s.grip = 0.110f; s.stuff = kBare; s.top = 0xd8d8dc; s.frame = 0xd0d0d4; s.frameStuff = kBare; }
    else if (4 == item) { s.square = true; s.length = 0.185f; }
    else if (61 == item) { s.quiet = true; s.length = 0.190f; }
    else if (2 == item) { s.length = 0.210f; s.stuff = kSteel; s.frameStuff = kSteel; }
    else if (3 == item) { s.length = 0.205f; s.high = 0.028f; }
    else if (30 == item) {
        p.With(kSteel).Rod(V3(0, 0.004f, 0.100f), V3(0, 0.004f, -0.090f), 0.0175f, 24, 0.002f);
        p.With(kPolymer).Cut({ { -0.090f, -0.030f, 0.005f }, { 0.130f, -0.030f, 0.005f }, { 0.130f, 0.000f, 0.004f }, { -0.090f, 0.000f, 0.004f } }, 0.0165f, 0.004f);
        p.With(kSteel, 0xd8d8d8).Rod(V3(0, 0, -0.085f), V3(0, 0, -0.190f), 0.0145f, 22, 0.002f);
        for (int i = 0; i < 12; i++) { const float a = kPi / 2 * (float)(i % 4); p.With(kPolymer, 0x202020).In(About(2, a * 180 / kPi)).In(Shift(0, 0.0142f, -(0.108f + 0.028f * (float)(i / 4)))).Lathe({ V2(0, 0), V2(0.0046f, 0), V2(0.0046f, 0.0007f), V2(0, 0.0007f) }, 14); }
        Barrel(p, 0.18f, 0.205f, 0.0080f);
        p.As(kPartSlide).With(kSteel).Rod(V3(-0.014f, 0.006f, -0.060f), V3(-0.034f, 0.007f, -0.060f), 0.0044f, 14, 0.001f);
        Grip(p, -0.045f, -0.026f, 0.090f, kPolymer, 0xe8e8e8, 0.0145f, 0.018f);
        TriggerAndGuard(p, -0.002f, -0.031f);
        GunMagazine(p, item, 0.055f, -0.028f, 0.0f);
        return;
    }
    const float back = -0.045f, front = back + s.length;
    const Pen top = p.As(kPartSlide);
    top.With(s.stuff, s.top).Cut({ { back, -0.008f, 0.002f }, { front, -0.008f, 0.002f }, { front, s.high - 0.008f, s.square ? 0.003f : 0.007f }, { back, s.high - 0.008f, 0.004f } }, s.wide, s.square ? 0.0022f : 0.0042f);
    // Grooves to pull it by, the port, and the sights.
    for (int k = -1; k <= 1; k += 2) for (int i = 0; i < 7; i++) top.With(s.stuff, 0x707074).Box((float)k * (s.wide - 0.0004f), 0.004f, -(back + 0.010f + 0.0042f * (float)i), 0.0007f, s.high * 0.34f, 0.0011f, 0.0005f, 1, 1);
    top.With(kBare, 0xc8c8cc).Box(0.0028f, s.high - 0.0108f, -(back + s.length * 0.52f), s.wide * 0.80f, 0.0034f, 0.0165f, 0.0012f);
    top.With(kSteel).Box(0, s.high - 0.0050f, -(front - 0.012f), 0.0018f, 0.0034f, 0.0034f, 0.0008f);
    for (int k = -1; k <= 1; k += 2) top.With(kSteel).Box((float)k * 0.0052f, s.high - 0.0048f, -(back + 0.010f), 0.0030f, 0.0034f, 0.0034f, 0.0008f);
    p.With(s.frameStuff, s.frame).Cut({ { back + 0.004f, -0.006f, 0.002f }, { back - 0.012f, -0.010f, 0.004f }, { back + 0.004f, -0.026f, 0.006f }, { 0.012f, -0.026f, 0.004f }, { front - 0.012f, -0.022f, 0.004f }, { front - 0.008f, -0.006f, 0.002f } }, s.wide * 0.96f, 0.0028f);
    Barrel(p, front - 0.01f, front + 0.0015f, 0.0068f, kBare, 0xc0c0c4);
    if (s.quiet) Silencer(p, front + 0.002f, front + 0.140f, 0.0145f);
    if (1 == item) { p.With(kBare, 0xd8d8dc).Cut({ { 0.030f, s.high - 0.010f, 0.002f }, { front - 0.002f, s.high - 0.010f, 0.002f }, { front - 0.004f, s.high - 0.002f, 0.002f }, { 0.034f, s.high - 0.002f, 0.002f } }, 0.0055f, 0.0015f); }
    Grip(p, back + 0.030f, -0.018f, s.grip, s.frameStuff, s.frame, s.wide * 1.08f, 0.018f);
    // What the palm and fingers hold.
    for (int k = -1; k <= 1; k += 2) p.With(kRubber).Cut({ { back + 0.044f, -0.034f, 0.006f }, { back + 0.026f, -0.018f - s.grip * 0.90f, 0.006f }, { back - 0.002f, -0.018f - s.grip * 0.86f, 0.006f }, { back + 0.012f, -0.034f, 0.006f } }, s.wide * 1.08f + 0.0008f, 0.0012f);
    p.With(kSteel).Box(-s.wide - 0.0006f, -0.013f, -(back + 0.052f), 0.0012f, 0.0024f, 0.0135f, 0.0010f);
    Pins(p, s.wide * 0.96f, { V2(back + 0.036f, -0.016f), V2(back + 0.070f, -0.016f) }, 0.0018f);
    if (1 == item || 2 == item || 61 == item) p.With(kSteel).Cut({ { back + 0.002f, 0.002f, 0.001f }, { back - 0.012f, 0.012f, 0.003f }, { back - 0.015f, 0.007f, 0.002f }, { back - 0.004f, -0.006f, 0.002f } }, 0.0042f, 0.001f);
    TriggerAndGuard(p, back + 0.082f, -0.024f, 0.0195f);
    // The foot of the magazine, and the magazine it belongs to, which is in the grip.
    if (const MagazineOf * m = MagazineFor(item)) Magazine(p.As(kPartMagazine).In(Shift(0, -0.018f - s.grip * 0.985f, -(back + 0.012f))).In(About(0, 10.0f)).In(Shift(0, m->high * 0.5f, 0)), m->kind, m->high, m->deep * 0.94f, std::min(m->thick, 1.7f * s.wide), m->stuff, m->tint, m->caliber);
    p.As(kPartMagazine).With(kPolymer).Box(0, -0.018f - s.grip * 0.985f, -(back + 0.012f), s.wide * 1.04f, 0.0040f, 0.0215f, 0.002f);
}

void Revolver(const Pen & p) {
    const Pen m = p.With(kBare, 0xb8b8bc);
    m.Cut({ { -0.050f, 0.020f, 0.006f }, { -0.056f, -0.020f, 0.006f }, { 0.050f, -0.036f, 0.006f }, { 0.052f, -0.022f, 0.004f }, { 0.000f, -0.020f, 0.003f }, { 0.000f, 0.018f, 0.003f }, { 0.052f, 0.018f, 0.003f }, { 0.052f, 0.028f, 0.004f }, { -0.020f, 0.030f, 0.006f } }, 0.0115f, 0.003f);
    m.In(Shift(0, -0.001f, 0)).In(About(0, -90)).Lathe({ V2(0, 0.002f), V2(0.0185f, 0.002f), V2(0.0200f, 0.004f), V2(0.0200f, 0.046f), V2(0.0185f, 0.049f), V2(0, 0.049f) }, 32, 0.3f);
    for (int i = 0; i < 8; i++) p.With(kPolymer, 0x303030).In(Shift(0, -0.001f, 0)).In(About(2, 45.0f * (float)i + 22)).Box(0, 0.0198f, -0.034f, 0.0030f, 0.0014f, 0.013f, 0.0013f);
    m.Cut({ { 0.050f, -0.024f, 0.004f }, { 0.200f, -0.014f, 0.006f }, { 0.204f, 0.026f, 0.005f }, { 0.050f, 0.028f, 0.004f } }, 0.0105f, 0.004f);
    Barrel(p, 0.19f, 0.206f, 0.0085f, kBare, 0xb8b8bc);
    p.With(kSteel).Cut({ { 0.170f, 0.024f, 0.001f }, { 0.200f, 0.024f, 0.001f }, { 0.194f, 0.036f, 0.002f } }, 0.0022f, 0.0006f);
    m.As(kPartSlide).Cut({ { -0.046f, 0.014f, 0.002f }, { -0.066f, 0.030f, 0.003f }, { -0.072f, 0.024f, 0.002f }, { -0.054f, 0.002f, 0.003f } }, 0.0045f, 0.001f);
    Grip(p, -0.040f, -0.012f, 0.108f, kWood, 0xffffff, 0.0165f, 0.026f);
    TriggerAndGuard(p, 0.012f, -0.030f);
}

void ZeusGun(const Pen & p) {
    p.With(kPlastic, 0xe8c020).Cut({ { -0.060f, -0.016f, 0.006f }, { 0.075f, -0.016f, 0.004f }, { 0.080f, 0.018f, 0.005f }, { -0.040f, 0.024f, 0.012f }, { -0.062f, 0.012f, 0.008f } }, 0.0165f, 0.0055f);
    p.With(kPolymer).Cut({ { 0.066f, -0.020f, 0.003f }, { 0.096f, -0.020f, 0.003f }, { 0.096f, 0.018f, 0.003f }, { 0.066f, 0.018f, 0.003f } }, 0.0175f, 0.003f);
    for (int s = -1; s <= 1; s += 2) { p.With(kPlastic, 0xe8e8ec).Box((float)s * 0.0070f, 0.0f, -0.0966f, 0.0055f, 0.0120f, 0.0010f, 0.0008f); p.With(kBare).Rod(V3((float)s * 0.0130f, 0.012f, -0.094f), V3((float)s * 0.0130f, 0.012f, -0.101f), 0.0016f, 8); }
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) p.With(kPolymer).Cut({ { -0.030f + 0.018f * (float)i, -0.008f, 0.001f }, { -0.022f + 0.018f * (float)i, -0.008f, 0.001f }, { -0.014f + 0.018f * (float)i, 0.010f, 0.001f }, { -0.022f + 0.018f * (float)i, 0.010f, 0.001f } }, 0.0170f, 0.0006f);
    Grip(p, -0.030f, -0.010f, 0.095f, kPlastic, 0xe0b81c, 0.0150f, 0.016f);
    for (int k = -1; k <= 1; k += 2) p.With(kRubber).Box((float)k * 0.0150f, -0.060f, 0.040f, 0.0012f, 0.030f, 0.0120f, 0.0010f);
    TriggerAndGuard(p, 0.010f, -0.016f, 0.020f);
}

void KnifeOf(const Pen & p, bool ct) {
    if (p.marks) { p.marks->grip = true; p.marks->gripAt = V2(-0.056f, 0.0f); p.marks->gripHalf = 0.0120f; }
    // Blade forward, edge down.
    p.With(kBare, ct ? 0xb0b0b6 : 0xf0f0f4).Cut({ { -0.002f, -0.015f, 0.002f }, { 0.090f, -0.016f, 0.02f }, { 0.150f, 0.006f, 0 }, { 0.105f, 0.012f, 0.02f }, { -0.002f, 0.013f, 0.001f } }, 0.0021f, 0.0014f);
    p.With(kBare, 0xffffff).Cut({ { 0.004f, -0.0165f, 0.001f }, { 0.090f, -0.0178f, 0.02f }, { 0.138f, 0.0010f, 0 }, { 0.088f, -0.0100f, 0.02f }, { 0.004f, -0.0090f, 0.001f } }, 0.0012f, 0.0010f);
    for (int s = -1; s <= 1; s += 2) p.With(kSteel).Box((float)s * 0.0018f, 0.004f, -0.052f, 0.0006f, 0.0016f, 0.036f, 0.0005f, 1, 1);
    p.With(kSteel).Box(0, -0.002f, 0.003f, 0.0085f, 0.0245f, 0.0045f, 0.003f);
    if (ct) {
        p.With(kRubber).Cut({ { -0.006f, 0.013f, 0.003f }, { -0.006f, -0.014f, 0.003f }, { -0.045f, -0.011f, 0.02f }, { -0.112f, -0.017f, 0.006f }, { -0.118f, 0.012f, 0.006f }, { -0.060f, 0.014f, 0.03f } }, 0.0120f, 0.0060f);
        for (int i = 0; i < 6; i++) p.With(kPolymer).Box(0, 0, 0.026f + 0.0145f * (float)i, 0.0128f, 0.0135f, 0.0026f, 0.0024f);
    } else {
        p.With(kWood).Cut({ { -0.006f, 0.012f, 0.003f }, { -0.006f, -0.013f, 0.003f }, { -0.050f, -0.010f, 0.03f }, { -0.108f, -0.018f, 0.008f }, { -0.116f, 0.010f, 0.008f }, { -0.055f, 0.013f, 0.03f } }, 0.0110f, 0.0065f);
        for (int i = 0; i < 3; i++) p.With(kBrass).Rod(V3(-0.0114f, 0.000f, 0.026f + 0.032f * (float)i), V3(0.0114f, 0.000f, 0.026f + 0.032f * (float)i), 0.0034f, 14, 0.0006f);
    }
}

void Lever(const Pen & p, float r, float y, uint32_t tint) {
    // The fuse head, the lever down the side, and the ring.
    p.With(kSteel, tint).Lathe({ V2(0, y), V2(0.0105f, y), V2(0.0105f, y + 0.006f), V2(0.0085f, y + 0.008f), V2(0.0085f, y + 0.020f), V2(0.0060f, y + 0.023f), V2(0, y + 0.023f) }, 20, 0.4f);
    p.With(kSteel, tint).Box(0, y + 0.0215f, -0.004f, 0.0072f, 0.0050f, 0.0145f, 0.0018f);
    std::vector<Step> down;
    for (int i = 0; i <= 12; i++) { const float t = (float)i / 12; const Step s = { V3(0, y + 0.0255f - t * 0.072f, -(0.0135f + (r - 0.008f) * std::min(1.0f, t * 2.2f))), V3(1, 0, 0), Unit(V3(0, 0.25f * (1 - t), -1)) }; down.push_back(s); }
    p.With(kSteel, tint).Strap(down, 0.0062f, 0.0011f, false);
}

void Grenade(const Pen & p, int item) {
    switch (item) {
    case 44: {
        const float r = 0.0310f;
        std::vector<V2> ball;
        ball.push_back(V2(0, -0.0300f)); ball.push_back(V2(0.0120f, -0.0300f));
        for (int i = 2; i < 15; i++) { const float a = kPi * (float)i / 16; ball.push_back(V2(sinf(a) * r, -cosf(a) * 0.0315f)); }
        ball.push_back(V2(0.0110f, 0.0300f)); ball.push_back(V2(0, 0.0300f));
        const Pen q = p.In(Shift(0, -0.012f, 0));
        q.With(kPaint, 0xc4d09c).Lathe(ball, 36);
        q.With(kPaint, 0xe8d060).In(Shift(0, 0.018f, 0)).Lathe({ V2(0.0258f, -0.0022f), V2(0.0262f, -0.0020f), V2(0.0242f, 0.0022f), V2(0.0236f, 0.0020f) }, 36);
        q.With(kPaint, 0xc4d09c).Lathe({ V2(r * 0.99f, -0.0022f), V2(r * 1.025f, -0.0012f), V2(r * 1.025f, 0.0012f), V2(r * 0.99f, 0.0022f) }, 36, 0.7f);
        Lever(q, r, 0.0290f, 0xd8d8d8);
        q.In(Shift(0.0170f, 0.0480f, 0)).In(About(1, 90)).With(kBare).Wire(Circle(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), 0.0110f, 20), 0.0010f, true, 8);
        return;
    }
    case 46: {   // a bottle and a rag
        p.With(kGlass, 0x8a6a30).Lathe({ V2(0, -0.085f), V2(0.0290f, -0.085f), V2(0.0325f, -0.080f), V2(0.0325f, 0.004f), V2(0.0290f, 0.018f), V2(0.0160f, 0.038f), V2(0.0125f, 0.050f), V2(0.0125f, 0.072f), V2(0.0145f, 0.074f), V2(0.0145f, 0.080f), V2(0.0110f, 0.081f) }, 32);
        p.With(kPaper, 0xf0e4c8).Lathe({ V2(0.0327f, -0.062f), V2(0.0329f, -0.062f), V2(0.0329f, -0.018f), V2(0.0327f, -0.018f) }, 32);
        std::vector<Step> rag;
        for (int i = 0; i <= 14; i++) { const float t = (float)i / 14; const Step s = { V3(0.004f * sinf(t * 9), 0.070f + 0.040f * sinf(t * 2.2f), -0.034f * t * t), V3(1, 0, 0.2f * sinf(t * 6)), Unit(V3(0, 0.4f + t, -0.6f)) }; rag.push_back(s); }
        p.With(kCanvas, 0xf0e8d8).Strap(rag, 0.0095f, 0.0016f, false);
        p.With(kCanvas, 0xe8dcc8).Lathe({ V2(0.0128f, 0.056f), V2(0.0155f, 0.058f), V2(0.0162f, 0.064f), V2(0.0150f, 0.070f), V2(0.0128f, 0.072f) }, 20);
        return;
    }
    default: break;
    }
    // The can-shaped ones.
    struct Can { int item; float r, high; uint32_t body, stripe; int stuff; } cans[] = {
        { 43, 0.0205f, 0.095f, 0x9098a0, 0x4060a0, kSteel }, { 45, 0.0290f, 0.118f, 0x98a4a8, 0xe8e8e8, kPaint }, { 47, 0.0275f, 0.105f, 0xd8c890, 0x303030, kPaint }, { 48, 0.0290f, 0.112f, 0xd05030, 0xf0d040, kPaint },
    };
    for (size_t i = 0; i < 4; i++) if (cans[i].item == item) {
        const Can & c = cans[i];
        const float h = c.high * 0.5f;
        const Pen q = p.In(Shift(0, -0.014f, 0));
        q.With(c.stuff, c.body).Lathe({ V2(0, -h), V2(c.r * 0.90f, -h), V2(c.r, -h + 0.0025f), V2(c.r, -h + 0.006f), V2(c.r * 0.965f, -h + 0.0075f), V2(c.r * 0.965f, h - 0.0075f), V2(c.r, h - 0.006f), V2(c.r, h - 0.0025f), V2(c.r * 0.90f, h), V2(0, h) }, 36, 0.15f);
        q.With(c.stuff, c.stripe).Lathe({ V2(c.r * 0.968f, -0.0070f), V2(c.r * 0.975f, -0.0068f), V2(c.r * 0.975f, 0.0068f), V2(c.r * 0.968f, 0.0070f) }, 36);
        if (43 == item) for (int row = 0; row < 3; row++) for (int k = 0; k < 6; k++) q.With(kPolymer, 0x181818).In(About(1, 60.0f * (float)k + 30.0f * (float)row)).In(Outward(0, -0.028f + 0.028f * (float)row, -c.r * 0.950f)).Lathe({ V2(0, 0), V2(0.0050f, 0), V2(0.0050f, 0.0009f), V2(0, 0.0009f) }, 16);
        Lever(q, c.r, h - 0.001f, 0xd0d0d0);
        q.In(Shift(0.0160f, h + 0.0180f, 0)).In(About(1, 90)).With(kBare).Wire(Circle(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), 0.0110f, 20), 0.0010f, true, 8);
    }
}

void Bomb(const Pen & p) {
    // The long way across, its face to the front, its display at the top.
    const Pen q = p.In(About(0, -90)).In(About(1, 180));
    for (int i = -1; i <= 1; i++) {
        q.With(kPaper, 0xd8c090).Rod(V3(-0.095f, -0.006f, 0.034f * (float)i), V3(0.095f, -0.006f, 0.034f * (float)i), 0.0195f, 26, 0.003f);
        for (int s = -1; s <= 1; s += 2) q.With(kPolymer).Rod(V3((float)s * 0.0600f, -0.006f, 0.034f * (float)i), V3((float)s * 0.0760f, -0.006f, 0.034f * (float)i), 0.0200f, 26, 0.0006f);
    }
    q.With(kPolymer).Box(0, 0.018f, 0.004f, 0.056f, 0.0100f, 0.040f, 0.0035f, 1, 3);
    q.With(kSteel).Box(0, 0.0285f, -0.0215f, 0.046f, 0.0012f, 0.0115f, 0.0010f);
    Pen lit = q.With(kGlass, 0x401010);
    lit.glow = 0.25f;
    lit.Box(0, 0.0296f, -0.0215f, 0.041f, 0.0008f, 0.0088f, 0.0006f);
    for (int d = 0; d < 7; d++) { Pen seg = q.With(kPlastic, 0xff3020); seg.glow = 1.0f; for (int k = 0; k < 3; k++) seg.Box(-0.0325f + 0.0108f * (float)d, 0.0306f, -0.0275f + 0.0060f * (float)k, 0.0028f, 0.0003f, 0.0007f, 0.0002f, 1, 1); }
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) q.With(kRubber, 0xe8e8e8).Box(-0.0330f + 0.0190f * (float)c, 0.0290f, 0.0020f + 0.0125f * (float)r, 0.0075f, 0.0022f, 0.0046f, 0.0014f);
    Pen lamp = q.With(kPlastic, 0xff2818);
    lamp.glow = 0.8f;
    lamp.In(Shift(0.043f, 0.0280f, 0.016f)).Lathe({ V2(0.0030f, 0), V2(0.0030f, 0.0025f), V2(0.0018f, 0.0045f), V2(0, 0.0052f) }, 14);
    static const uint32_t wires[4] = { 0xd03028, 0x3060c0, 0xe0c030, 0x40a050 };
    for (int i = 0; i < 4; i++) {
        std::vector<V3> w;
        for (int k = 0; k <= 12; k++) { const float t = (float)k / 12; w.push_back(V3(0.054f + 0.030f * sinf(t * kPi) + 0.002f * (float)i, 0.020f - 0.016f * t + 0.010f * sinf(t * kPi), -0.020f + 0.013f * (float)i + 0.012f * t)); }
        q.With(kPlastic, wires[i]).Wire(w, 0.0014f, false, 8);
    }
}

// --- for practice ---------------------------------------------------------------------------------

void TargetPlate(const Pen & p, uint32_t ground = 0xdbd8d0, uint32_t ring = 0xd8401f) {
    const Pen face = p.In(Shift(0, -0.17f, 0)).In(About(0, 90));
    face.With(kPlastic, ground).Lathe({ V2(0, 0.0060f), V2(0.148f, 0.0060f), V2(0.150f, 0.0040f), V2(0.150f, -0.0040f), V2(0.148f, -0.0060f), V2(0, -0.0060f) }, 56);
    face.With(kPlastic, ring).Lathe({ V2(0.050f, 0.0060f), V2(0.050f, 0.0086f), V2(0.030f, 0.0086f), V2(0.030f, 0.0060f) }, 40);
    face.With(kPlastic, ring).Lathe({ V2(0.108f, 0.0060f), V2(0.108f, 0.0086f), V2(0.088f, 0.0086f), V2(0.088f, 0.0060f) }, 56);
    for (int s = -1; s <= 1; s += 2) p.With(kSteel).Box((float)s * 0.055f, -0.0250f, -0.0070f, 0.0090f, 0.0350f, 0.0025f, 0.0010f);
}

// The plate hangs at 1.45 m; nought is the floor under it.
void TargetStand(const Pen & p) {
    const Pen steel = p.With(kPaint, 0x3c4046);
    for (int s = -1; s <= 1; s += 2) {
        steel.Box((float)s * 0.215f, 0.73f, 0, 0.0160f, 0.73f, 0.0160f, 0.0020f);
        steel.Box((float)s * 0.215f, 0.0150f, 0, 0.0200f, 0.0150f, 0.24f, 0.0020f);
        for (int k = -1; k <= 1; k += 2) steel.In(Shift((float)s * 0.215f, 0.16f, (float)k * 0.095f)).In(About(0, (float)k * -38.0f)).Box(0, 0, 0, 0.0080f, 0.165f, 0.0080f, 0.0015f);
    }
    steel.Box(0, 1.465f, 0, 0.235f, 0.0160f, 0.0160f, 0.0020f);
    p.With(kBare).Rod(V3(-0.075f, 1.45f, -0.004f), V3(0.075f, 1.45f, -0.004f), 0.0060f, 16, 0.0010f);
}

void TargetMan(const Pen & p) {
    // A board cut to the outline of head and shoulders, on two feet of wood.
    const Pen board = p.With(kPaper, 0xcfae78);
    board.Box(0, 1.10f, 0, 0.225f, 0.36f, 0.0050f, 0.0040f);
    board.Box(0, 1.60f, 0, 0.085f, 0.115f, 0.0050f, 0.0040f);
    board.Box(0, 1.475f, 0, 0.150f, 0.030f, 0.0050f, 0.0040f);
    const Pen face = p.In(Shift(0, 1.18f, 0)).In(About(0, 90));
    static const float rings[3] = { 0.165f, 0.110f, 0.055f };
    for (int i = 0; i < 3; i++) face.With(kPaint, 0x2a2a2c).Lathe({ V2(rings[i], 0.0050f), V2(rings[i], 0.0080f), V2(rings[i] - 0.006f, 0.0080f), V2(rings[i] - 0.006f, 0.0050f) }, 56);
    face.With(kPaint, 0xd0492c).Lathe({ V2(0.020f, 0.0050f), V2(0.020f, 0.0080f), V2(0, 0.0080f) }, 32);
    const Pen head = p.In(Shift(0, 1.615f, 0)).In(About(0, 90));
    head.With(kPaint, 0x2a2a2c).Lathe({ V2(0.060f, 0.0050f), V2(0.060f, 0.0080f), V2(0.055f, 0.0080f), V2(0.055f, 0.0050f) }, 40);
    head.With(kPaint, 0xd0492c).Lathe({ V2(0.014f, 0.0050f), V2(0.014f, 0.0080f), V2(0, 0.0080f) }, 28);
    for (int s = -1; s <= 1; s += 2) {
        p.With(kPaint, 0x8a6a42).Box((float)s * 0.150f, 0.42f, 0.0140f, 0.0200f, 0.42f, 0.0090f, 0.0015f);
        p.With(kPaint, 0x8a6a42).Box((float)s * 0.150f, 0.0180f, 0, 0.0200f, 0.0180f, 0.24f, 0.0015f);
    }
}

// A round spot that is a little lighter at its rim, as a hole in cardboard or lead on steel is.
void TargetHole(const Pen & p) {
    const Pen face = p.In(About(0, 90));
    face.With(kPaper, 0x15130f).Lathe({ V2(0.0055f, 0), V2(0, 0) }, 14);
    face.With(kPaper, 0x6f675a).Lathe({ V2(0.0082f, -0.0002f), V2(0.0055f, 0) }, 14);
}

#include "MirvVrGearRange.inl"

// In the gun: its top a little inside, leaning back at the bottom.
void GunMagazine(const Pen & p, int item, float f, float u, float lean) {
    const MagazineOf * m = MagazineFor(item);
    if (!m) return;
    Magazine(p.As(kPartMagazine).In(Shift(0, u, -f)).In(About(0, lean)).In(Shift(0, -m->high * 0.5f + 0.014f, 0)), m->kind, m->high, m->deep, m->thick, m->stuff, m->tint, m->caliber);
}

bool Weapon(int item, const Pen & p) {
    switch (item) {
    case 7: case 13: case 39: Ak(p, item); return true;
    case 11: case 16: case 38: case 60: Ar(p, item); return true;
    case 8: case 10: Bullpup(p, item); return true;
    case 9: case 40: Sniper(p, item); return true;
    case 17: case 19: case 23: case 24: case 26: case 33: case 34: Smg(p, item); return true;
    case 25: case 27: case 29: case 35: Shotgun(p, item); return true;
    case 14: case 28: MachineGun(p, item); return true;
    case 1: case 2: case 3: case 4: case 30: case 32: case 36: case 61: case 63: Pistol(p, item); return true;
    case 64: Revolver(p); return true;
    case 31: ZeusGun(p); return true;
    case 41: case 42: KnifeOf(p, true); return true;
    case 59: KnifeOf(p, false); return true;
    case 43: case 44: case 45: case 46: case 47: case 48: Grenade(p, item); return true;
    case 49: Bomb(p); return true;
    }
    if (80 == item || (item >= 500 && item < 600)) { KnifeOf(p, true); return true; }
    return false;
}

void Centre(std::vector<Triangle> & t, Marks * marks = nullptr) {
    V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (size_t i = 0; i < t.size(); i++) for (int k = 0; k < 3; k++) {
        const V3 & p = t[i].c[k].at;
        lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
        hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
    }
    const V3 mid = Mix(lo, hi, 0.5f);
    for (size_t i = 0; i < t.size(); i++) for (int k = 0; k < 3; k++) t[i].c[k].at = t[i].c[k].at - mid;
    if (!marks) return;
    const V2 by(-mid.z, mid.y);
    marks->gripAt = V2(marks->gripAt.x - by.x, marks->gripAt.y - by.y);
    marks->trigger = V2(marks->trigger.x - by.x, marks->trigger.y - by.y);
    marks->front0 -= by.x; marks->front1 -= by.x; marks->frontLow -= by.y; marks->frontHigh -= by.y;
}

bool Draw(int thing, const Pen & p) {
    if (kBlock == thing) { p.With(kPlastic, 0xffffff).Box(0, 0, 0, 1, 1, 1, 0.01f, 1, 1); return true; }
    if (thing >= kMagazine && thing < kThingCount) {
        const MagazineOf * m = MagazineFor(thing - kMagazine);
        if (!m) return false;
        Magazine(p, m->kind, m->high, m->deep, m->thick, m->stuff, m->tint, m->caliber);
        Centre(p.out);
        return true;
    }
    if (thing >= kWeapon) {
        if (!Weapon(thing - kWeapon, p)) return false;
        Centre(p.out, p.marks);
        return true;
    }
    switch (thing) {
    case kBeltT: case kBeltCt: Belt(p, kBeltCt == thing); return true;
    case kRigT: case kRigCt: Rig(p, kRigCt == thing, false); return true;
    case kBodyRigT: case kBodyRigCt: Rig(p, kBodyRigCt == thing, true); return true;
    case kPouchT: case kPouchCt: Pouch(p, kPouchCt == thing, 0.0375f, 0.0175f, 0.105f, false); return true;
    case kSmallPouchT: case kSmallPouchCt: Pouch(p, kSmallPouchCt == thing, 0.0215f, 0.0150f, 0.070f, true); return true;
    case kBoxPouchT: case kBoxPouchCt: Pouch(p, kBoxPouchCt == thing, 0.0740f, 0.0430f, 0.090f, false); return true;
    case kShellCardT: case kShellCardCt: ShellCard(p, kShellCardCt == thing); return true;
    case kBombStrapsT: case kBombStrapsCt: BombStraps(p, kBombStrapsCt == thing); return true;
    case kSlingT: case kSlingCt: Sling(p, kSlingCt == thing); return true;
    case kTargetStand: TargetStand(p); return true;
    case kTargetPlate: TargetPlate(p); return true;
    case kTargetMan: TargetMan(p); return true;
    case kTargetStart: TargetPlate(p, 0x2374d8, 0xf4f8fc); return true;
    case kTargetLamp: p.With(kPlastic, 0xffffff).Box(0, 0, 0, 0.045f, 0.011f, 0.011f, 0.006f); return true;
    case kTargetHole: TargetHole(p); return true;
    case kRangeRoom: RangeRoom(p); return true;
    case kRangeScore: RangeScore(p); return true;
    case kRangeDoor: RangeDoor(p); return true;
    case kBirdBody: BirdBody(p); return true;
    case kBirdHead: BirdHead(p); return true;
    case kBirdFan: BirdFan(p); return true;
    case kBirdLeg: BirdLeg(p); return true;
    case kPin:
        // A ring to put a finger through, in the plane of x and y, and the pin behind it.
        p.With(kBare).Wire(Circle(V3(0, 0, 0), V3(1, 0, 0), V3(0, 1, 0), 0.0155f, 28), 0.0014f, true, 10);
        p.With(kBare).Wire(Circle(V3(0.0006f, 0.0004f, -0.0024f), V3(1, 0, 0), V3(0, 1, 0), 0.0153f, 28), 0.0013f, true, 10);
        for (int s = -1; s <= 1; s += 2) p.With(kBare).Wire({ V3(0.0016f * (float)s, -0.0170f, -0.0010f), V3(0.0013f * (float)s, -0.0165f, -0.0120f), V3(0.0012f * (float)s, -0.0165f, -0.0300f), V3(0.0030f * (float)s, -0.0165f, -0.0380f) }, 0.0011f, false, 8);
        return true;
    case kLighter:
        p.With(kBare, 0xd8d4cc).Box(0, 0, 0, 0.0185f, 0.0210f, 0.0062f, 0.0026f, 1, 3);
        p.With(kSteel).Box(0, 0.0215f, 0, 0.0170f, 0.0010f, 0.0054f, 0.0008f);
        p.With(kBare, 0xe8e4dc).In(Shift(0.0195f, 0.0225f, 0)).In(About(2, -105)).Box(0.0175f, 0.0090f, 0, 0.0185f, 0.0095f, 0.0062f, 0.0026f, 1, 3);
        p.With(kBare, 0xe0dcd4).Box(-0.002f, 0.0285f, 0, 0.0085f, 0.0065f, 0.0048f, 0.0012f);
        for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) p.With(kPolymer, 0x202020).In(Outward(-0.0075f + 0.0036f * (float)i, 0.0290f, 0)).In(Shift(0, s > 0 ? 0.0046f : -0.0052f, 0)).Lathe({ V2(0, 0), V2(0.0011f, 0), V2(0.0011f, 0.0006f), V2(0, 0.0006f) }, 10);
        p.With(kSteel).Rod(V3(0.0095f, 0.0310f, -0.0034f), V3(0.0095f, 0.0310f, 0.0034f), 0.0044f, 16, 0.0006f);
        p.With(kCanvas, 0xf0e8d8).Rod(V3(-0.002f, 0.0330f, 0), V3(-0.002f, 0.0375f, 0), 0.0013f, 8);
        return true;
    case kFlame: {
        Pen q = p.With(kPlastic, 0xff9a30);
        q.glow = 1.0f;
        q.Lathe({ V2(0, 0), V2(0.0035f, 0.002f), V2(0.0062f, 0.008f), V2(0.0060f, 0.014f), V2(0.0036f, 0.023f), V2(0.0012f, 0.031f), V2(0, 0.034f) }, 16);
        return true;
    }
    case kLoader:
        // Eight rounds on a disc, pointing down, a knob on top.
        p.With(kPolymer).Lathe({ V2(0, 0.004f), V2(0.0215f, 0.004f), V2(0.0220f, 0.006f), V2(0.0220f, 0.011f), V2(0.0205f, 0.013f), V2(0.0080f, 0.013f), V2(0.0080f, 0.022f), V2(0.0090f, 0.024f), V2(0.0090f, 0.030f), V2(0.0075f, 0.031f), V2(0, 0.031f) }, 32, 0.3f);
        for (int i = 0; i < 8; i++) { const float a = kPi / 4 * (float)i; Round(p.In(Shift(cosf(a) * 0.0145f, -0.012f, sinf(a) * 0.0145f)).In(About(0, -90)), V3(0, 0, 0), 0.0050f, 0.036f); }
        return true;
    case kShell: Shell(p, 0.064f); return true;
    case kPistolRound: Round(p, V3(0, 0, 0), 0.0050f, 0.030f); return true;      // pointing ahead, as they leave a gun
    case kRifleRound: Round(p, V3(0, 0, 0), 0.0048f, 0.057f); return true;
    case kRadio: RadioSet(p); return true;
    case kRadioLight: RadioLights(p); return true;
    case kRadioClipT: case kRadioClipCt: RadioClip(p, kRadioClipCt == thing); return true;
    case kWatch: Watch(p); return true;
    case kWatchStrapT: case kWatchStrapCt: WatchStrap(p, kWatchStrapCt == thing); return true;
    case kBox: BeltBox(p, false); Centre(p.out); return true;
    case kGlowBall: p.With(kPlastic, 0xffffff).Lathe({ V2(0, -1), V2(0.38f, -0.92f), V2(0.71f, -0.71f), V2(0.92f, -0.38f), V2(1, 0), V2(0.92f, 0.38f), V2(0.71f, 0.71f), V2(0.38f, 0.92f), V2(0, 1) }, 20); return true;
    }
    return false;
}
