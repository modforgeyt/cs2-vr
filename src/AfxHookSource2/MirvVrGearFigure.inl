// A body to wear the belt: a CT in a navy uniform with a plate carrier, a T in a field jacket
// and jeans. Its head is left out, since nobody sees their own. Part of MirvVrGear.cpp.

namespace {

namespace Fig = MirvVrFigure;
V3 From(const Fig::V3 & p) { return V3(p.x, p.y, p.z); }

// Which part of the body something belongs to, which says what bones may move it.
enum { kTorso = 1, kArmL, kArmR, kLegL, kLegR, kHands };

// Creases that run round a sleeve, the way cloth gathers. About -0.5 to 0.5.
float Crease(float round, float along, int seed) {
    const float slant = 0.22f * (Noise(along * 0.9f, 0.3f, 8, 8, seed + 5) - 0.5f);
    const float a = Noise(round + slant, along, 3, 16, seed), b = Noise(round - slant * 1.5f, along + 0.13f, 5, 32, seed + 9);
    const float fold = 1.0f - fabsf(2.0f * a - 1.0f), small = 1.0f - fabsf(2.0f * b - 1.0f);
    return (fold * fold - 0.35f) * 0.8f + (small * small - 0.35f) * 0.35f;
}

// Something round and long: a ring at each of its points, wider one way than the other.
struct Ring {
    V3 at, right, front;         // the ring lies in these two directions
    float half, ahead, behind;   // how far it goes to each side, to the front and to the back
    float square;                // 2 is an ellipse, more is squarer
    float fold;                  // how deep its creases are
};
Ring Hoop(const V3 & at, const V3 & right, const V3 & front, float half, float ahead, float behind, float fold = 0, float square = 2.0f) { const Ring r = { at, right, front, half, ahead, behind, square, fold }; return r; }
Ring Between(const Ring & a, const Ring & b, float t) {
    const Ring r = { Mix(a.at, b.at, t), Unit(Mix(a.right, b.right, t)), Unit(Mix(a.front, b.front, t)), a.half + (b.half - a.half) * t, a.ahead + (b.ahead - a.ahead) * t, a.behind + (b.behind - a.behind) * t, a.square + (b.square - a.square) * t, a.fold + (b.fold - a.fold) * t };
    return r;
}
// Smooth between the rings that are given, `cuts` more of them to each.
std::vector<Ring> Finer(const std::vector<Ring> & in, int cuts) {
    std::vector<Ring> out;
    for (size_t i = 0; i + 1 < in.size(); i++) for (int k = 0; k < cuts; k++) {
        const float t = (float)k / (float)cuts;
        Ring r = Between(in[i], in[i + 1], t);
        const auto curve = [t](float p0, float p1, float p2, float p3) { return 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t); };
        const Ring & a = in[i ? i - 1 : 0], & b = in[i], & c = in[i + 1], & d = in[std::min(i + 2, in.size() - 1)];
        r.at = V3(curve(a.at.x, b.at.x, c.at.x, d.at.x), curve(a.at.y, b.at.y, c.at.y, d.at.y), curve(a.at.z, b.at.z, c.at.z, d.at.z));
        r.half = std::max(0.0005f, curve(a.half, b.half, c.half, d.half));
        r.ahead = std::max(0.0005f, curve(a.ahead, b.ahead, c.ahead, d.ahead));
        r.behind = std::max(0.0005f, curve(a.behind, b.behind, c.behind, d.behind));
        out.push_back(r);
    }
    out.push_back(in.back());
    return out;
}
V3 OnHoop(const Ring & r, float round) {
    const float a = 2 * kPi * round, c = cosf(a), s = sinf(a), p = 2.0f / r.square;
    return r.at + r.right * ((c < 0 ? -1.0f : 1.0f) * powf(fabsf(c), p) * r.half) + r.front * ((s < 0 ? -1.0f : 1.0f) * powf(fabsf(s), p) * (s > 0 ? r.ahead : r.behind));
}
void Tube(const Pen & p, const std::vector<Ring> & rings, int sides, int seed, bool capFirst = false, bool capLast = false) {
    const Pen::Whole whole(p.out);
    std::vector<Corner> sheet;
    float along = 0, wide = 0;
    for (size_t i = 0; i < rings.size(); i++) wide = std::max(wide, rings[i].half + 0.5f * (rings[i].ahead + rings[i].behind));
    for (size_t i = 0; i < rings.size(); i++) {
        const Ring & r = rings[i];
        if (i) along += Length(r.at - rings[i - 1].at);
        for (int k = 0; k < sides; k++) {
            const float t = (float)k / (float)sides;
            Corner c;
            c.at = OnHoop(r, t);
            float high = 0;
            if (r.fold > 0) {
                high = Crease(t, along * 1.35f + 0.37f * (float)seed, 200 + seed);
                c.at = c.at + Unit(c.at - r.at) * (high * r.fold);
            }
            c.uv = V2(kPi * wide * t, along);
            c.wear = std::max(0.0f, high * 0.9f);
            sheet.push_back(c);
        }
    }
    p.Sheet(sheet, sides, true);
    for (int end = 0; end < 2; end++) {
        if (!(end ? capLast : capFirst)) continue;
        const Corner * ring = &sheet[end ? (rings.size() - 1) * (size_t)sides : 0];
        Corner mid;
        mid.at = V3(0, 0, 0);
        for (int k = 0; k < sides; k++) mid.at = mid.at + ring[k].at * (1.0f / (float)sides);
        mid.uv = V2(0, 0);
        mid.wear = 0;
        for (int k = 0; k < sides; k++) {
            Corner a = ring[k], b = ring[(k + 1) % sides];
            a.uv = V2(Dot(a.at - mid.at, rings[0].right), Dot(a.at - mid.at, rings[0].front)); b.uv = V2(Dot(b.at - mid.at, rings[0].right), Dot(b.at - mid.at, rings[0].front));
            if (end) p.Tri(mid, a, b); else p.Tri(mid, b, a);
        }
    }
}

// A band that lies on a tube, from one height to another: a cuff, a strap round a leg.
std::vector<Step> Round(const Ring & r, float over, int sides) {
    std::vector<Step> path;
    const V3 up = Unit(Cross(r.right, r.front));
    for (int k = 0; k < sides; k++) { const V3 at = OnHoop(r, (float)k / (float)sides), out = Unit(at - r.at); const Step s = { at + out * over, up, out }; path.push_back(s); }
    return path;
}
Ring RingAt(const std::vector<Ring> & rings, float t) {
    const float f = std::min(0.9999f, std::max(0.0f, t)) * (float)(rings.size() - 1);
    return Between(rings[(size_t)f], rings[(size_t)f + 1], f - floorf(f));
}

// The torso as rings from the seat up, for the clothes and for what is worn over them.
std::vector<Ring> TorsoRings(bool ct) {
    const V3 r(1, 0, 0), f(0, 0, -1);
    const float wide = ct ? 0.0f : 0.004f;
    return Finer({
        Hoop(V3(0, 0.862f, 0.060f), r, f, 0.120f, 0.075f, 0.095f, 0.004f, 2.2f),
        Hoop(V3(0, 0.905f, 0.058f), r, f, 0.166f, 0.112f, 0.128f, 0.005f, 2.4f),
        Hoop(V3(0, 0.955f, 0.058f), r, f, 0.176f + wide, 0.134f, 0.140f, 0.005f, 2.3f),
        Hoop(V3(0, 1.010f, 0.058f), r, f, 0.172f + wide, 0.143f, 0.138f, 0.005f, 2.2f),
        Hoop(V3(0, 1.070f, 0.058f), r, f, 0.166f + wide, 0.140f, 0.128f, 0.007f, 2.2f),
        Hoop(V3(0, 1.150f, 0.060f), r, f, 0.165f + wide, 0.134f, 0.122f, 0.007f, 2.3f),
        Hoop(V3(0, 1.240f, 0.064f), r, f, 0.171f + wide, 0.134f, 0.122f, 0.006f, 2.4f),
        Hoop(V3(0, 1.320f, 0.070f), r, f, 0.176f + wide, 0.130f, 0.120f, 0.005f, 2.4f),
        Hoop(V3(0, 1.385f, 0.074f), r, f, 0.172f, 0.112f, 0.112f, 0.004f, 2.3f),
        Hoop(V3(0, 1.428f, 0.078f), r, f, 0.160f, 0.088f, 0.094f, 0.003f, 2.1f),
        Hoop(V3(0, 1.456f, 0.080f), r, f, 0.120f, 0.072f, 0.078f, 0.002f, 2.0f),
        Hoop(V3(0, 1.476f, 0.080f), r, f, 0.076f, 0.064f, 0.070f, 0.001f, 2.0f) }, 6);
}

// The four bones that do the most.
void Most(const float * all, Skin & out) {
    float w[Fig::kBones], sum = 0;
    memcpy(w, all, sizeof(w));
    for (int k = 0; k < 4; k++) {
        int most = 0;
        for (int i = 1; i < Fig::kBones; i++) if (w[i] > w[most]) most = i;
        out.bone[k] = (uint8_t)most;
        out.share[k] = w[most] > 0 ? w[most] : 0.0f;
        sum += out.share[k];
        w[most] = 0;
    }
    for (int k = 0; k < 4; k++) out.share[k] = sum > 0 ? out.share[k] / sum : (0 == k ? 1.0f : 0.0f);
}

#include "MirvVrGearHand.inl"

struct Tailor {
    const Pen & p;
    const Fig::Build & b;
    bool ct;
    Pen cloth, trousers, glove, boot, thread;
    Tailor(const Pen & pen, const Fig::Build & build, bool c) : p(pen), b(build), ct(c),
        cloth(c ? pen.With(kCloth, 0x72809a) : pen.With(kCloth, 0x8a8260)), trousers(c ? pen.With(kCloth, 0x6a7690) : pen.With(kDenim, 0xffffff)),
        glove(c ? pen.With(kCloth, 0x767a82) : pen.With(kLeather, 0xc8b8a4)), boot(c ? pen.With(kLeather, 0x98a0ac) : pen.With(kLeather, 0xffe8c8)), thread(pen.With(kPaper, c ? 0x7a7e88 : kTan)) {}

    mutable std::unordered_map<std::vector<int>, Skin, Hash3> moved;      // for each point of the hands, by where it is

    Pen On(const Pen & q, int part) const { Pen o(q); o.part = part; return o; }
    V3 J(int bone) const { return From(b.joint[bone]); }

    void Torso() const {
        const std::vector<Ring> rings = TorsoRings(ct);
        // Trousers up to the belt, and the jacket from there.
        std::vector<Ring> low, high;
        for (size_t i = 0; i < rings.size(); i++) { if (rings[i].at.y < 1.004f) low.push_back(rings[i]); if (rings[i].at.y > (ct ? 0.985f : 0.930f)) high.push_back(rings[i]); }
        Tube(On(trousers, kTorso), low, 56, 3, true, false);
        for (size_t i = 0; i < high.size(); i++) { const float skirt = ct ? 0.0f : 0.010f * Ease(1.05f, 0.94f, high[i].at.y); high[i].half += 0.003f + skirt; high[i].ahead += 0.003f + skirt; high[i].behind += 0.003f + skirt; high[i].fold *= 1.4f; }
        Tube(On(cloth, kTorso), high, 64, 1);
        // The neck of the shirt and the collar.
        const V3 r(1, 0, 0), f(0, 0, -1);
        const Pen shirt = On(ct ? p.With(kCloth, 0x525c70) : p.With(kCloth, 0x46423e), kTorso);
        Tube(shirt, { Hoop(V3(0, 1.440f, 0.078f), r, f, 0.075f, 0.064f, 0.068f), Hoop(V3(0, 1.468f, 0.078f), r, f, 0.066f, 0.058f, 0.062f), Hoop(V3(0, 1.490f, 0.076f), r, f, 0.063f, 0.055f, 0.060f), Hoop(V3(0, 1.492f, 0.076f), r, f, 0.058f, 0.050f, 0.055f), Hoop(V3(0, 1.460f, 0.078f), r, f, 0.050f, 0.044f, 0.048f) }, 36, 5, false, true);
        const auto collar = [&](float up, float outw) { return Hoop(V3(0, 1.452f + up, 0.080f + 0.2f * up), r, V3(0, 0, -1), 0.080f + outw, 0.072f + outw, 0.074f + outw); };
        Tube(On(cloth, kTorso), Finer({ collar(0, 0.002f), collar(0.030f, 0.004f), collar(0.036f, 0.007f), collar(0.030f, 0.011f), collar(ct ? 0.012f : -0.002f, ct ? 0.012f : 0.022f), collar(ct ? 0.010f : -0.004f, ct ? 0.008f : 0.018f) }, 3), 44, 7);
        // The front edge of the jacket, where it is done up.
        std::vector<Step> front;
        for (float y = ct ? 1.03f : 0.95f; y < 1.43f; y += 0.012f) {
            const Ring h = At(high, y);
            const V3 at = OnHoop(h, 0.25f);
            const Step s = { at + V3(0, 0, -0.0025f), V3(1, 0, 0), V3(0, 0, -1) };
            front.push_back(s);
        }
        On(cloth, kTorso).Strap(front, 0.017f, 0.0020f, false);
        for (int k = -1; k <= 1; k += 2) On(thread, kTorso).Stitches(front, 0.0135f * (float)k, 0.0021f);
        if (!ct) for (int i = 0; i < 5; i++) { const Ring h = At(high, 0.985f + 0.095f * (float)i); On(p.With(kSteel), kTorso).In(Outward(0.0f, h.at.y, OnHoop(h, 0.25f).z - 0.0046f)).Stud(0.0072f); }
        if (ct) Carrier(high); else Pockets(high);
    }
    static Ring At(const std::vector<Ring> & rings, float y) { for (size_t i = 0; i + 1 < rings.size(); i++) if (rings[i + 1].at.y >= y) return Between(rings[i], rings[i + 1], std::max(0.0f, (y - rings[i].at.y) / std::max(1e-5f, rings[i + 1].at.y - rings[i].at.y))); return rings.back(); }

    // A flat bag that follows the round of the chest: `x` its middle, as an angle from the front.
    void Bulge(const Pen & q, const std::vector<Ring> & on, float degrees, float y, float halfWide, float halfHigh, float thick, float r, float over = 0) const {
        const Ring h = At(on, y);
        const V3 at = OnHoop(h, 0.25f - degrees / 360.0f), a = OnHoop(h, 0.25f - (degrees - 6) / 360.0f), c = OnHoop(h, 0.25f - (degrees + 6) / 360.0f);
        Place o;
        o.right = Unit(c - a);
        o.up = V3(0, 1, 0);
        o.back = Cross(o.right, o.up);
        o.at = at - o.back * (thick * 0.6f + over);
        q.In(o).Box(0, 0, 0, halfWide, halfHigh, thick, r, 3, 3);
    }

    void Pockets(const std::vector<Ring> & on) const {
        // Two on the chest and two below, each with a flap and a button.
        for (int s = -1; s <= 1; s += 2) {
            Bulge(On(cloth, kTorso), on, 32.0f * (float)s, 1.205f, 0.050f, 0.055f, 0.007f, 0.006f);
            Bulge(On(cloth, kTorso), on, 32.0f * (float)s, 1.254f, 0.053f, 0.017f, 0.0105f, 0.004f);
            const Ring h = At(on, 1.243f);
            const V3 at = OnHoop(h, 0.25f - 32.0f * (float)s / 360.0f), out = Unit(at - h.at);
            Place o; o.at = at + out * 0.0165f; o.up = out; o.right = V3(0, 1, 0); o.back = Cross(o.right, o.up);
            On(p.With(kSteel), kTorso).In(o).Stud(0.0065f);
        }
    }

    void Carrier(const std::vector<Ring> & on) const {
        // Plates front and back, a wide band round the sides, straps over the shoulders.
        const Pen shell = On(p.With(kCloth, 0x62666e), kTorso), band = On(p.With(kWebbing, 0xffffff), kTorso), sew = On(thread, kTorso);
        std::vector<Ring> vest;
        for (float y = 1.075f; y < 1.365f; y += 0.015f) {
            Ring h = At(on, y);
            const float edge = 1.0f - Ease(1.095f, 1.075f, y) - Ease(1.340f, 1.360f, y);
            h.fold = 0; h.square = 2.9f;
            h.half += 0.004f + 0.004f * edge; h.ahead += 0.010f + 0.012f * edge; h.behind += 0.008f + 0.010f * edge;
            vest.push_back(h);
        }
        const float topY = vest.back().at.y;
        // It is open under the arms from the ribs up.
        std::vector<Corner> sheet;
        const int across = 28;
        for (int side = 0; side < 2; side++) {
            const Pen::Whole whole(p.out);
            sheet.clear();
            float run = 0;
            for (size_t i = 0; i < vest.size(); i++) {
                const float y = vest[i].at.y, reach = 0.245f - 0.115f * Ease(1.190f, 1.300f, y);        // how far round it goes
                if (i) run += 0.015f;
                for (int k = 0; k <= across; k++) {
                    const float t = 2 * (float)k / across - 1, round = (side ? 0.75f : 0.25f) + t * reach;
                    Corner c;
                    c.at = OnHoop(vest[i], round);
                    if (0 == k || across == k || 0 == i || vest.size() == i + 1) c.at = c.at + Unit(V3(vest[i].at.x - c.at.x, 0, vest[i].at.z - c.at.z)) * 0.012f;
                    c.uv = V2(t * reach * 1.0f, run);
                    c.wear = 0 == k || across == k || 0 == i || vest.size() == i + 1 ? 0.6f : 0.0f;
                    sheet.push_back(c);
                }
            }
            shell.Sheet(sheet, across + 1, false);
        }
        // Webbing across it, sewn down every inch and a half.
        for (int side = 0; side < 2; side++) for (int row = 0; row < 6; row++) {
            const float y = 1.100f + 0.038f * (float)row, reach = std::min(0.235f, 0.240f - 0.115f * Ease(1.190f, 1.300f, y));
            std::vector<Step> path;
            const Ring h = At(vest, y);
            for (int k = 0; k <= 30; k++) { const V3 at = OnHoop(h, (side ? 0.75f : 0.25f) + reach * (2 * (float)k / 30 - 1)), out = Unit(at - h.at); const Step s = { at + out * 0.0016f, V3(0, 1, 0), out }; path.push_back(s); }
            band.Strap(path, 0.0125f, 0.0012f, false);
            for (size_t k = 2; k + 2 < path.size(); k += 3) { const Step & at = path[k]; const V3 d = Unit(path[k + 1].at - path[k - 1].at); const std::vector<Step> s = { { at.at + V3(0, -0.0108f, 0), d, at.out }, { at.at + V3(0, 0.0108f, 0), d, at.out } }; sew.Stitches(s, 0, 0.0013f, 0.0030f, 0.0012f, 0.0005f); }
        }
        // Straps over the shoulders, padded.
        for (int s = -1; s <= 1; s += 2) {
            std::vector<Step> path;
            const Ring h = At(vest, topY);
            const float x = 0.082f * (float)s;
            const V3 from = V3(x, topY - 0.020f, h.at.z - h.ahead * 0.93f), to = V3(x, topY - 0.020f, h.at.z + h.behind * 0.93f);
            for (int k = 0; k <= 22; k++) {
                const float t = (float)k / 22, a = kPi * t;
                const V3 at(x + 0.014f * (float)s * sinf(a), from.y + 0.112f * powf(sinf(a), 0.75f), from.z + (to.z - from.z) * (0.5f - 0.5f * cosf(a)));
                const Step q = { at, V3(1, 0.32f * -(float)s, 0), V3(0, 1, 0) };
                path.push_back(q);
            }
            for (size_t k = 0; k < path.size(); k++) { const V3 d = Unit(path[std::min(k + 1, path.size() - 1)].at - path[k ? k - 1 : 0].at); path[k].wide = Unit(path[k].wide - d * Dot(path[k].wide, d)); V3 o = Unit(Cross(path[k].wide, d)); if (Dot(o, path[k].at - V3(0, 1.30f, 0.07f)) < 0) o = o * -1.0f; path[k].out = o; }
            shell.Strap(path, 0.030f, 0.0065f, false, 0.004f);
            for (int k = -1; k <= 1; k += 2) sew.Stitches(path, 0.0250f * (float)k, 0.0066f);
        }
    }

    // A sleeve, its cuff, a glove with every finger.
    void Arm(int s) const {
        const int part = s ? kArmR : kArmL;
        const V3 shoulder = J(Fig::Of(s, Fig::kUpperArm)), elbow = J(Fig::Of(s, Fig::kForearm)), wrist = J(Fig::Of(s, Fig::kHand));
        const V3 u = Unit(elbow - shoulder), l = Unit(wrist - elbow), front(0, 0, -1);
        const auto across = [&](const V3 & d) { return Unit(Cross(front, d)); };
        const auto ahead = [&](const V3 & d) { return Unit(Cross(d, across(d))); };
        const V3 bend = Unit(u + l);
        const float big = ct ? 0.89f : 0.93f;
        const auto ring = [&](const V3 & at, const V3 & d, float r, float fold, float squash = 1.0f) { return Hoop(at, across(d), ahead(d), r * big, r * big * squash, r * big * squash, fold); };
        const float out = s ? 1.0f : -1.0f;
        const V3 in = Unit(V3(-out, 0.55f, 0));
        std::vector<Ring> sleeve = Finer({
            // It starts inside the shoulder of the jacket and comes out flush with it.
            Hoop(shoulder + V3(-0.075f * out, -0.040f, 0.008f), across(Unit(u - in * 1.4f)), ahead(Unit(u - in * 1.4f)), 0.046f, 0.062f, 0.062f, 0.000f), Hoop(shoulder + V3(-0.030f * out, -0.042f, 0.006f), across(Unit(u - in * 1.1f)), ahead(Unit(u - in * 1.1f)), 0.064f, 0.074f, 0.072f, 0.001f),
            Hoop(shoulder + V3(0.004f * out, -0.036f, 0.004f), across(Unit(u - in * 0.5f)), ahead(Unit(u - in * 0.5f)), 0.067f, 0.073f, 0.071f, 0.003f), ring(shoulder + u * 0.062f + V3(0, -0.008f, 0), Unit(u - in * 0.15f), 0.068f, 0.004f), ring(shoulder + u * 0.120f, u, 0.062f, 0.005f), ring(shoulder + u * 0.190f, u, 0.057f, 0.006f),
            ring(elbow - u * 0.035f, u, 0.055f, 0.011f), ring(elbow, bend, 0.056f, 0.012f), ring(elbow + l * 0.040f, l, 0.055f, 0.011f), ring(elbow + l * 0.110f, l, 0.050f, 0.006f), ring(elbow + l * 0.180f, l, 0.043f, 0.004f),
            ring(wrist - l * 0.052f, l, 0.0385f, 0.004f), ring(wrist - l * 0.030f, l, 0.0370f, 0.0015f) }, 7);
        Tube(On(cloth, part), sleeve, 44, 20 + s);
        // The cuff, with the hem turned in, and its tab. It has a ring where each row of stitches
        // is, so that a bent wrist takes both the same way.
        std::vector<Ring> cuff = { ring(wrist - l * 0.066f, l, 0.0385f, 0), ring(wrist - l * 0.064f, l, 0.0410f, 0), ring(wrist - l * 0.060f, l, 0.04076f, 0), ring(wrist - l * 0.050f, l, 0.04017f, 0), ring(wrist - l * 0.040f, l, 0.03957f, 0), ring(wrist - l * 0.032f, l, 0.03910f, 0), ring(wrist - l * 0.026f, l, 0.03874f, 0), ring(wrist - l * 0.022f, l, 0.0385f, 0), ring(wrist - l * 0.020f, l, 0.0370f, 0), ring(wrist - l * 0.022f, l, 0.0345f, 0), ring(wrist - l * 0.045f, l, 0.0335f, 0) };
        Tube(On(cloth, part), cuff, 40, 0);
        for (int k = 0; k < 2; k++) On(thread, part).Stitches(Closed(Round(ring(wrist - l * (k ? 0.026f : 0.060f), l, k ? 0.0389f : 0.0409f, 0), 0.0002f, 40)), 0, 0);
        Hand(s, part);
    }
    static std::vector<Step> Closed(std::vector<Step> p) { p.push_back(p[0]); return p; }

    // Part of a hand's skin as cloth or leather that much over it.
    void Cover(const HandMaker & h, const Pen & q, const HandMaker::Tris & t, float over, bool bare = false) const {
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            Corner c[3];
            const V3 face = Cross(t[i + 1].at - t[i].at, t[i + 2].at - t[i].at);
            const float up = fabsf(Dot(face, h.n)), side = fabsf(Dot(face, h.thumb)), end = fabsf(Dot(face, h.y));
            for (int k = 0; k < 3; k++) {
                const Dressed & d = t[i + (size_t)k];
                c[k].at = d.at + d.out * (over + d.fold * (bare ? 1.0f : 0.5f));
                const V3 o = c[k].at - h.wrist;
                const float along = Dot(o, h.y), across = Dot(o, h.thumb), high = Dot(o, h.n);
                c[k].uv = end > up && end > side ? V2(across, high) : up > side ? V2(across, along) : V2(high, along);
                c[k].wear = 0.55f * d.round * std::max(0.0f, d.back);
                Moves(c[k].at, d);
            }
            q.Tri(c[0], c[1], c[2]);
        }
    }
    // The edge of such a part: from one height over the skin to another.
    void Lip(const HandMaker & h, const Pen & q, const HandMaker::Tris & edge, float from, float to, bool turned) const {
        for (size_t i = 0; i + 1 < edge.size(); i += 2) {
            const Dressed & a = edge[i + (turned ? 1 : 0)], & e = edge[i + (turned ? 0 : 1)];
            const auto corner = [&](const Dressed & d, float over) { Corner c; c.at = d.at + d.out * over; c.uv = V2(Dot(c.at, h.y) + Dot(c.at, h.thumb), over); c.wear = 0.4f; Moves(c.at, d); return c; };
            q.Quad(corner(a, from), corner(e, from), corner(e, to), corner(a, to));
        }
    }
    // On the end of each finger, following its skin, the root and the corners sunk into it.
    void Nails(const HandMaker & h, const HandMaker::Tris & t) const {
        for (int f = 0; f < 5; f++) {
            const V3 d = h.J(f, 2), e = h.J(f, 3), to = Unit(e - d);
            const V3 top = 0 == f ? h.n * 0.45f + h.thumb * 0.90f : h.n, fr = Unit(top - to * Dot(top, to)), si = Unit(Cross(to, fr));
            const float wide = 0 == f ? 0.0074f : 4 == f ? 0.0046f : 0.0055f, from = 0 == f ? 0.0165f : 0.0135f, till = 0.0008f;
            const int over = 11, down = 11;
            std::vector<Corner> nail;
            Dressed moves;
            memset(moves.bone, 0, sizeof(moves.bone));
            moves.bone[Fig::Finger(h.s, f, 2)] = 1;
            bool all = true;
            for (int i = 0; i < down; i++) for (int k = 0; k < over; k++) {
                const float u = 2 * (float)k / (float)(over - 1) - 1, v = 2 * (float)i / (float)(down - 1) - 1;
                const float x = wide * u * sqrtf(1 - 0.40f * v * v), back = 0.5f * (from + till) - 0.5f * (from - till) * v * sqrtf(1 - 0.30f * u * u), rim = std::max(fabsf(u), fabsf(v));
                // Outwards from the middle of the finger, and a little on past its end.
                const V3 mid = e - to * std::max(back, 0.0042f);
                Corner c;
                if (!h.Skin1(t, f, mid + si * (x * 0.55f), Unit(fr * 1.0f + si * (x / wide * 0.62f) + to * std::max(0.0f, (0.0042f - back) / 0.0060f)), c.at)) { all = false; break; }
                const V3 out = Unit(c.at - mid);
                c.at = c.at + out * (rim > 0.99f ? (v > 0.9f ? 0.0002f : -0.0004f) : 0.00045f);
                c.uv = V2(u * 0.004f, v * 0.005f);
                c.wear = 0;
                nail.push_back(c);
                Moves(c.at, moves);
            }
            if (!all) continue;
            const Pen q = On(p.With(kPlastic, 0xe6b4a6), kHands);
            const size_t start = q.out.size();
            q.Sheet(nail, over, false);
            // Its front is outside, whichever hand it is.
            if (start < q.out.size() && Dot(Cross(q.out[start].c[1].at - q.out[start].c[0].at, q.out[start].c[2].at - q.out[start].c[0].at), fr) < 0) for (size_t i = start; i < q.out.size(); i++) std::swap(q.out[i].c[1], q.out[i].c[2]);
        }
    }
    void Moves(const V3 & at, const Dressed & d) const {
        Skin k;
        Most(d.bone, k);
        moved[Place3(at)] = k;
    }

    void Hand(int s, int part) const {
        const V3 wrist = J(Fig::Of(s, Fig::kHand));
        const Fig::V3 fingers = Fig::Unit(b.joint[Fig::Finger(s, 2, 0)] - b.joint[Fig::Of(s, Fig::kHand)], Fig::Vec(0, -1, 0)), side = b.joint[Fig::Finger(s, 1, 0)] - b.joint[Fig::Finger(s, 4, 0)];
        const V3 y = From(fingers), n = From(Fig::BackOfHand(s, fingers, side)), t = Unit(Cross(y, n)) * (s ? 1.0f : -1.0f);
        const V3 thumb = Dot(t, From(side)) < 0 ? t * -1.0f : t;
        const auto at = [&](float along, float to, float back) { return wrist + y * along + thumb * to + n * back; };
        const HandMaker h(b, s, wrist, y, n, thumb);
        // The wrist itself is in the cuff.
        const HandMaker::Tris all = HandMaker::Above(h.All(), [&](const Dressed & d) { return Dot(d.at - wrist, y) + 0.004f; });
        const auto past = [](const Dressed & d) { return -d.past; };
        const auto back = [](const Dressed & d) { return d.back + 0.10f; };
        const auto palm = [&](const Dressed & d) { return -back(d); };
        HandMaker::Tris edge, hem;
        if (ct) {
            // Cloth over the back, and a palm of something that holds a gun.
            Cover(h, On(glove, kHands), HandMaker::Above(all, back, &edge), 0.0014f);
            Cover(h, On(p.With(kRubber, 0xb0b4bc), kHands), HandMaker::Above(all, palm), 0.0008f);
            Lip(h, On(glove, kHands), edge, 0.0014f, 0.0006f, false);
        } else {
            const HandMaker::Tris on = HandMaker::Above(all, past, &hem);
            Cover(h, On(glove, kHands), HandMaker::Above(on, back, &edge), 0.0016f);
            Cover(h, On(p.With(kLeather, 0x9c8a74), kHands), HandMaker::Above(on, palm), 0.0010f);
            Lip(h, On(glove, kHands), edge, 0.0016f, 0.0008f, false);
            Lip(h, On(p.With(kLeather, 0xe0cdb4), kHands), hem, 0.0019f, -0.0004f, true);
            Cover(h, On(p.With(kSkin, 0xffffff), kHands), HandMaker::Above(all, [](const Dressed & d) { return d.past + 0.004f; }), 0, true);
            Nails(h, all);
        }
        // It goes on into the sleeve.
        const Pen skin = On(glove, part);
        Tube(skin, Finer({ Hoop(at(-0.050f, 0.000f, 0), thumb, n, 0.0300f, 0.0235f, 0.0235f, 0), Hoop(at(-0.024f, 0.000f, 0), thumb, n, 0.0305f, 0.0225f, 0.0225f, 0), Hoop(at(0.002f, 0.001f, 0), thumb, n, 0.0312f, 0.0212f, 0.0214f, 0, 2.1f), Hoop(at(0.004f, 0.001f, 0), thumb, n, 0.0290f, 0.0190f, 0.0190f, 0, 2.1f) }, 4), 32, 0, false, false);
        // The back of the glove: hard knuckles for a CT, seams for a T, and a strap at the wrist.
        const auto on = [&](float along, float to, float back) { Place o; o.at = at(along, to, back); o.right = thumb; o.up = n; o.back = Cross(o.right, o.up); return o; };
        if (ct) {
            const Pen hard = On(p.With(kPolymer, 0xe0e0e4), part);
            for (int f = 0; f < 4; f++) hard.In(on(0.083f - 0.004f * fabsf((float)f - 1.2f), 0.030f - 0.0205f * (float)f, 0.0135f - 0.0018f * fabsf((float)f - 1.3f))).Box(0, 0, 0, 0.0090f, 0.0045f, 0.0120f, 0.0040f, 1, 3);
            hard.In(on(0.050f, 0.0f, 0.0150f)).Box(0, 0, 0, 0.0260f, 0.0022f, 0.0130f, 0.0020f, 1, 2);
            for (int k = 0; k < 3; k++) On(p.With(kRubber, 0xffffff), part).In(on(0.044f + 0.006f * (float)k, 0.0f, 0.0168f)).Box(0, 0, 0, 0.0220f, 0.0012f, 0.0014f, 0.0008f);
        } else {
            for (int f = 0; f < 3; f++) { std::vector<Step> seam; for (int k = 0; k <= 8; k++) { const float a = 0.018f + 0.062f * (float)k / 8; const Step q = { at(a, 0.016f - 0.0165f * (float)f, 0.0163f - 0.022f * (a - 0.02f) * 0.6f), thumb, n }; seam.push_back(q); } On(glove, part).Strap(seam, 0.0016f, 0.0012f, false); On(thread, part).Stitches(seam, 0.0026f, 0.0002f, 0.0026f, 0.0014f, 0.0004f); }
        }
        const Ring w = Hoop(at(-0.006f, 0.001f, 0), thumb, n, 0.0312f, 0.0212f, 0.0214f, 0, 2.1f);
        On(ct ? p.With(kWebbing, 0xd0d0d4) : p.With(kLeather, 0xa89888), part).Strap(Round(w, 0.0012f, 36), 0.0095f, 0.0013f, true);
        On(ct ? p.With(kPolymer) : p.With(kBrass), part).In(on(-0.006f, 0.004f, 0.0238f)).Box(0, 0, 0, 0.0100f, 0.0014f, 0.0085f, 0.0012f);
    }

    void Leg(int s) const {
        const int part = s ? kLegR : kLegL;
        const float x = s ? 1.0f : -1.0f;
        const V3 hip = J(Fig::Of(s, Fig::kThigh)), knee = J(Fig::Of(s, Fig::kShin)), ankle = J(Fig::Of(s, Fig::kFoot)), r(1, 0, 0), f(0, 0, -1);
        const float big = ct ? 1.05f : 1.0f;
        const auto ring = [&](const V3 & at, float half, float ahead, float behind, float fold) { return Hoop(at, r, f, half * big, ahead * big, behind * big, fold, 2.1f); };
        std::vector<Ring> leg = Finer({
            ring(hip + V3(-0.006f * x, 0.020f, 0), 0.080f, 0.086f, 0.098f, 0.003f), ring(hip + V3(0.000f, -0.045f, 0.004f), 0.090f, 0.098f, 0.104f, 0.006f), ring(Mix(hip, knee, 0.30f), 0.088f, 0.094f, 0.092f, 0.007f),
            ring(Mix(hip, knee, 0.60f), 0.077f, 0.083f, 0.079f, 0.007f), ring(Mix(hip, knee, 0.88f), 0.067f, 0.073f, 0.068f, 0.010f), ring(knee, 0.064f, 0.071f, 0.063f, 0.011f), ring(Mix(knee, ankle, 0.14f), 0.062f, 0.064f, 0.068f, 0.011f),
            ring(Mix(knee, ankle, 0.36f), 0.061f, 0.058f, 0.073f, 0.008f), ring(Mix(knee, ankle, 0.58f), 0.057f, 0.056f, 0.068f, 0.010f), ring(Mix(knee, ankle, ct ? 0.72f : 0.80f), 0.058f, 0.058f, 0.067f, 0.012f), ring(Mix(knee, ankle, ct ? 0.77f : 0.93f), 0.049f, 0.050f, 0.056f, ct ? 0.004f : 0.010f) }, 7);
        Tube(On(trousers, part), leg, 48, 30 + s);
        // The seam down the outside, sewn twice.
        for (int inside = 0; inside < 2; inside++) {
            std::vector<Step> seam;
            for (size_t i = 5; i + 4 < leg.size(); i++) { const V3 at = OnHoop(leg[i], (s > 0) != (inside > 0) ? 0.0f : 0.5f), out = V3((s > 0) != (inside > 0) ? 1.0f : -1.0f, 0, 0); const Step q = { at + out * (leg[i].fold * 0.25f + 0.0006f), V3(0, 0, 1), out }; seam.push_back(q); }
            On(trousers, part).Strap(seam, 0.0042f, 0.0011f, false);
            for (int k = -1; k <= 1; k += 2) On(p.With(kPaper, ct ? 0x8a94aa : 0xc89858), part).Stitches(seam, 0.0030f * (float)k, 0.0012f);
        }
        if (ct) {
            // A pocket on the thigh and a pad on the knee.
            const Ring h = RingAt(leg, 0.36f);
            Place o; o.at = h.at + V3(x * (h.half + 0.006f), 0, 0); o.right = V3(0, 0, -x); o.up = V3(0, 1, 0); o.back = Cross(o.right, o.up);
            On(trousers, part).In(o).Box(0, 0, 0, 0.062f, 0.085f, 0.013f, 0.010f, 3, 3);
            On(trousers, part).In(o).Box(0, 0.066f, -0.004f, 0.066f, 0.026f, 0.0135f, 0.007f, 3, 2);
            for (int k = -1; k <= 1; k += 2) On(p.With(kPolymer), part).In(o).Box(0.040f * (float)k, 0.050f, -0.0178f, 0.008f, 0.0035f, 0.0016f, 0.0014f);
            const Ring kr = RingAt(leg, 0.50f);
            std::vector<Loop> pad;
            for (int i = 0; i <= 10; i++) { const float t = (float)i / 10, a = kPi * t; pad.push_back(Pen::At(-0.085f + 0.170f * t, 0.012f + 0.050f * sqrtf(sinf(a) + 0.001f), 0.006f + 0.020f * sinf(a), 0.018f, 0, 0, 0.3f)); }
            On(p.With(kPlastic, 0x4c5058), part).In(Shift(kr.at.x, knee.y + 0.004f, kr.at.z - kr.ahead - 0.002f)).Loft(pad, true, true, 5);
            for (int k = -1; k <= 1; k += 2) { const Ring at = RingAt(leg, 0.50f + 0.055f * (float)k); On(p.With(kWebbing, 0xccced2), part).Strap(Round(at, 0.0050f, 40), 0.0110f, 0.0014f, true); }
        } else {
            // Pockets of a pair of jeans, and the hem turned up.
            const Ring hem = leg.back();
            Ring a = hem, c = hem, d = hem; a.at.y += 0.028f; a.half += 0.010f; a.ahead += 0.010f; a.behind += 0.010f; c.at.y -= 0.004f; c.half += 0.011f; c.ahead += 0.011f; c.behind += 0.011f; d.at.y += 0.004f; d.half += 0.005f; d.ahead += 0.005f; d.behind += 0.005f;
            a.fold = c.fold = d.fold = 0;
            Ring top = a; top.half -= 0.005f; top.ahead -= 0.005f; top.behind -= 0.005f;
            Tube(On(p.With(kDenim, 0xe8ecf4), part), { top, a, c, d }, 48, 0);
        }
        Boot(s, part);
    }

    void Boot(int s, int part) const {
        const V3 ankle = J(Fig::Of(s, Fig::kFoot)), ball = J(Fig::Of(s, Fig::kToes)), toe = From(b.toe[s]), r(1, 0, 0), f(0, 0, -1);
        const float lean = (toe.x - ankle.x) / std::max(0.01f, ankle.z - toe.z);
        const auto x = [&](float z) { return ankle.x + (ankle.z - z) * lean; };
        // The shaft.
        const Pen leather = On(boot, part);
        const float top = ct ? 0.275f : 0.225f;
        std::vector<Ring> shaft = Finer({ Hoop(V3(ankle.x, top - 0.006f, ankle.z + 0.002f), r, f, 0.0440f, 0.0460f, 0.0520f, 0), Hoop(V3(ankle.x, top, ankle.z + 0.002f), r, f, 0.0500f, 0.0520f, 0.0580f, 0), Hoop(V3(ankle.x, top - 0.030f, ankle.z + 0.002f), r, f, 0.0490f, 0.0500f, 0.0570f, 0.002f), Hoop(V3(ankle.x, 0.150f, ankle.z), r, f, 0.0430f, 0.0460f, 0.0500f, 0.004f), Hoop(V3(ankle.x, 0.105f, ankle.z - 0.002f), r, f, 0.0410f, 0.0560f, 0.0520f, 0.003f), Hoop(V3(ankle.x, 0.070f, ankle.z - 0.004f), r, f, 0.0400f, 0.0700f, 0.0570f, 0, 2.2f), Hoop(V3(ankle.x, 0.035f, ankle.z - 0.004f), r, f, 0.0390f, 0.0800f, 0.0600f, 0, 2.4f) }, 5);
        Tube(leather, shaft, 40, 40 + s);
        // The foot, from the heel to the toe.
        const V3 up(0, 1, 0);
        const auto slice = [&](float z, float half, float high, float low = 0.018f) { return Hoop(V3(x(z), low + (high - low) * 0.42f, z), r, up, half, (high - low) * 0.58f, (high - low) * 0.42f, 0, 2.6f); };
        Tube(leather, Finer({ slice(ankle.z + 0.064f, 0.018f, 0.055f), slice(ankle.z + 0.058f, 0.032f, 0.078f), slice(ankle.z + 0.030f, 0.0385f, 0.096f), slice(ankle.z - 0.030f, 0.0400f, 0.106f), slice(ankle.z - 0.080f, 0.0440f, 0.088f), slice(ball.z, 0.0485f, 0.072f), slice(ball.z - 0.045f, 0.0470f, 0.064f), slice(toe.z + 0.012f, 0.0360f, 0.054f), slice(toe.z - 0.004f, 0.0180f, 0.044f), slice(toe.z - 0.007f, 0.0060f, 0.034f) }, 4), 36, 0, true, true);
        // The sole, with a heel and a tread.
        const Pen rubber = On(p.With(kRubber, ct ? 0xffffff : 0xe8d8c0), part);
        const auto sole = [&](float z, float half) { return Pen::Point{ -z, half, 0.010f }; };
        (void)sole;
        std::vector<Corner> edge;
        const int n = 40;
        const auto outline = [&](float t) {
            // Round the foot: out to the ball, narrow at the arch, round at both ends.
            const float a = 2 * kPi * t, c = cosf(a), q = sinf(a), zMid = 0.5f * (ankle.z + 0.070f + toe.z - 0.012f), zHalf = 0.5f * (ankle.z + 0.070f - toe.z + 0.012f), along = -c;
            const float half = 0.046f + 0.0075f * Ease(-0.1f, 0.45f, along) - 0.0050f * Ease(0.35f, 0.0f, fabsf(along + 0.15f));
            const float z = zMid + c * zHalf;
            return V3(x(z) + (q < 0 ? -1.0f : 1.0f) * powf(fabsf(q), 0.62f) * half, 0, z);
        };
        {
            const Pen::Whole whole(p.out);
            const float ys[5] = { 0.000f, 0.003f, 0.018f, 0.026f, 0.027f }, in[5] = { 0.94f, 0.985f, 1.0f, 0.985f, 0.90f };
            for (int k = 0; k < 5; k++) for (int i = 0; i < n; i++) { const float t = (float)i / n; const V3 o = outline(t), mid(x(-0.02f), 0, -0.02f); Corner c; c.at = mid + (o - mid) * in[k] + V3(0, ys[k], 0); c.uv = V2(0.60f * t, ys[k]); c.wear = 1 == k ? 0.5f : 0; edge.push_back(c); }
            rubber.Sheet(edge, n, true);
            Corner mid; mid.at = V3(x(-0.02f), 0, -0.02f); mid.uv = V2(0, 0); mid.wear = 0;
            for (int i = 0; i < n; i++) { Corner a = edge[(size_t)i], c = edge[(size_t)((i + 1) % n)]; a.uv = V2(a.at.x, a.at.z); c.uv = V2(c.at.x, c.at.z); rubber.Tri(mid, c, a); }
        }
        std::vector<Step> welt;
        for (int i = 0; i <= n; i++) { const V3 o = outline((float)i / n), mid(x(-0.02f), 0, -0.02f), d = Unit(o - mid); const Step q = { mid + (o - mid) * 0.955f + V3(0, 0.0272f, 0), d, V3(0, 1, 0) }; welt.push_back(q); }
        On(p.With(kPaper, ct ? 0x808288 : 0xd8b888), part).Stitches(welt, 0, 0.0003f, 0.0042f, 0.0022f);
        // Laces, crossed over the instep and up the shaft, through their eyes.
        const Pen lace = On(p.With(kWebbing, ct ? 0xffffff : 0xffe8c0), part), eye = On(p.With(ct ? kSteel : kBrass), part);
        const int rows = ct ? 9 : 7;
        std::vector<V3> hole[2];
        for (int i = 0; i < rows; i++) {
            const float t = (float)i / (float)(rows - 1);
            V3 mid;
            if (t < 0.42f) { const float q = t / 0.42f; mid = Mix(V3(0, 0.0815f, ball.z + 0.030f), V3(0, 0.1150f, ankle.z - 0.046f), q); }
            else { const float q = (t - 0.42f) / 0.58f, y = 0.128f + (top - 0.022f - 0.128f) * q; mid = V3(0, y, ankle.z - Along(shaft, y)); }
            for (int k = 0; k < 2; k++) hole[k].push_back(V3(x(mid.z) + (k ? 0.0165f : -0.0165f), mid.y - 0.0030f, mid.z + (t < 0.42f ? 0.002f : 0.0035f)));
        }
        for (int i = 0; i < rows; i++) for (int k = 0; k < 2; k++) {
            const V3 & h = hole[k][(size_t)i];
            const bool flat = (float)i / (float)(rows - 1) < 0.42f;
            Place o; o.at = h; o.up = flat ? Unit(V3(k ? 0.35f : -0.35f, 0.88f, -0.32f)) : Unit(V3(k ? 0.38f : -0.38f, 0.05f, -0.9f)); o.right = Unit(Cross(o.up, V3(0, 0.3f, 1))); o.back = Cross(o.right, o.up);
            eye.In(o).Stud(0.0044f);
            const V3 over = o.up * 0.0040f;
            if (i + 1 < rows) { const V3 & g = hole[1 - k][(size_t)i + 1]; const V3 m = Mix(h, g, 0.5f) + (flat ? V3(0, 0.0085f, -0.002f) : V3(0, 0, -0.0085f)); lace.Wire({ h + over, Mix(h + over, m, 0.5f) + o.up * 0.001f, m, Mix(m, g + over, 0.5f) + o.up * 0.001f, g + over }, 0.0017f, false, 6); }
            else lace.Wire({ hole[0][(size_t)i] + over, Mix(hole[0][(size_t)i], hole[1][(size_t)i], 0.5f) + V3(0, 0, -0.0088f), hole[1][(size_t)i] + V3(0, 0, -0.004f) }, 0.0017f, false, 6);
        }
    }
    static float Along(const std::vector<Ring> & shaft, float y) { for (size_t i = 6; i + 1 < shaft.size(); i++) if (shaft[i + 1].at.y <= y) return shaft[i].ahead - (shaft[i].at.z - shaft[0].at.z) + 0.002f; return 0.05f; }
};

// How much of each bone moves a point of this part, the most first.
void Weigh(const Fig::Build & b, int part, const float at[3], Skin & out) {
    float w[Fig::kBones] = {};
    const V3 p(at[0], at[1], at[2]);
    const auto J = [&](int bone) { return From(b.joint[bone]); };
    const auto torso = [&](float much) {
        // Up the back, each bone handing over to the next half way along the one below it.
        const int bone[5] = { Fig::kPelvis, Fig::kSpineLow, Fig::kSpineHigh, Fig::kChest, Fig::kNeck };
        const float from[5] = { 0, 1.050f, 1.150f, 1.270f, 1.466f }, over[5] = { 0, 0.035f, 0.045f, 0.055f, 0.022f };
        float left = much;
        for (int i = 4; i >= 1; i--) { const float t = Ease(from[i] - over[i], from[i] + over[i], p.y) * left; w[bone[i]] += t; left -= t; }
        w[Fig::kPelvis] += left;
    };
    if (kTorso == part) {
        // The shoulders lift the cloth beside the neck, and the thighs pull at the seat.
        const int s = p.x > 0;
        const float side = Ease(0.045f, 0.150f, fabsf(p.x)) * Ease(1.300f, 1.420f, p.y) * 0.75f;
        const float seat = Ease(0.965f, 0.865f, p.y) * 0.80f, half = Ease(-0.055f, 0.055f, p.x);
        torso(1 - side - seat * (1 - side));
        w[Fig::Of(s, Fig::kClavicle)] += side;
        w[Fig::Of(0, Fig::kThigh)] += seat * (1 - side) * (1 - half);
        w[Fig::Of(1, Fig::kThigh)] += seat * (1 - side) * half;
    } else if (kArmL == part || kArmR == part) {
        const int s = kArmR == part;
        const V3 a = J(Fig::Of(s, Fig::kUpperArm)), e = J(Fig::Of(s, Fig::kForearm)), h = J(Fig::Of(s, Fig::kHand));
        const V3 u = Unit(e - a), l = Unit(h - e), bend = Unit(u + l);
        const float fore = Length(h - e), top = Dot(p - a, u), low = Dot(p - e, l) / fore;
        const float arm = Ease(-0.055f, 0.050f, top), after = Ease(-0.045f, 0.045f, Dot(p - e, bend)), hand = Ease(-0.030f, 0.004f, Dot(p - h, l));
        const float cap = 1 - arm, chest = cap * Ease(0.02f, -0.07f, top);
        w[Fig::Of(s, Fig::kClavicle)] += cap - chest;
        w[Fig::kChest] += chest;
        w[Fig::Of(s, Fig::kUpperArm)] += arm * (1 - after);
        const float rest = arm * after, first = Ease(0.05f, 0.42f, low), second = Ease(0.45f, 0.88f, low);
        w[Fig::Of(s, Fig::kForearm)] += rest * (1 - hand) * (1 - first);
        w[Fig::Of(s, Fig::kForearmA)] += rest * (1 - hand) * first * (1 - second);
        w[Fig::Of(s, Fig::kForearmB)] += rest * (1 - hand) * first * second;
        w[Fig::Of(s, Fig::kHand)] += rest * hand;
    } else if (kLegL == part || kLegR == part) {
        const int s = kLegR == part;
        const V3 h = J(Fig::Of(s, Fig::kThigh)), k = J(Fig::Of(s, Fig::kShin)), a = J(Fig::Of(s, Fig::kFoot)), t = J(Fig::Of(s, Fig::kToes));
        const float hip = Ease(0.070f, -0.060f, p.y - h.y), knee = Ease(0.060f, -0.060f, p.y - k.y), ankle = Ease(0.050f, -0.030f, p.y - a.y - 0.010f), toes = Ease(0.022f, -0.022f, p.z - t.z) * Ease(0.12f, 0.09f, p.y);
        w[Fig::kPelvis] += 1 - hip;
        w[Fig::Of(s, Fig::kThigh)] += hip * (1 - knee);
        w[Fig::Of(s, Fig::kShin)] += hip * knee * (1 - ankle);
        w[Fig::Of(s, Fig::kFoot)] += hip * knee * ankle * (1 - toes);
        w[Fig::Of(s, Fig::kToes)] += hip * knee * ankle * toes;
    } else {
        w[Fig::kPelvis] = 1;
    }
    Most(w, out);
}

} // namespace

Girth GirthOf(const Mesh & figure, const std::vector<Skin> & skin, const Fig::Build & build) {
    // Of what the trunk of the body moves: arms and legs do not count.
    std::vector<float> side, front, back, chest, armOut, armIn, armSide;
    Fig::Frame rest[Fig::kBones];
    Fig::Rest(build, rest);
    const Fig::Frame & hand = rest[Fig::Of(0, Fig::kHand)];
    const Fig::V3 down = rest[Fig::Of(0, Fig::kForearm)].turn.y, out = Fig::Unit(hand.turn.z - down * Fig::Dot(hand.turn.z, down), rest[Fig::Of(0, Fig::kForearm)].turn.z), across = Fig::Cross(down, out);
    for (size_t i = 0; i < figure.vertices.size() && i < skin.size(); i++) {
        float trunk = 0, arm = 0;
        for (int k = 0; k < 4; k++) if (skin[i].bone[k] >= Fig::Of(0, Fig::kForearm) && skin[i].bone[k] <= Fig::Of(0, Fig::kHand)) arm += skin[i].share[k];
        if (arm > 0.6f) {
            const Fig::V3 p = Fig::Vec(figure.vertices[i].at) - hand.at;
            if (fabsf(Fig::Dot(p, down) + kWatchUp) < 0.022f) {
                const float o = Fig::Dot(p, out), a = fabsf(Fig::Dot(p, across));
                armSide.push_back(a);
                if (a < 0.02f) (o > 0 ? armOut : armIn).push_back(fabsf(o));
            }
            continue;
        }
        for (int k = 0; k < 4; k++) if (skin[i].bone[k] <= Fig::kChest) trunk += skin[i].share[k];
        if (trunk < 0.6f) continue;
        const float * at = figure.vertices[i].at, y = at[1] - (build.eyes.y - 0.62f), z = at[2] - build.eyes.z - kBehind;
        if (fabsf(y) < 0.020f) { side.push_back(fabsf(at[0])); if (fabsf(at[0]) < 0.10f) (z < 0 ? front : back).push_back(fabsf(z)); }
        if (fabsf(y - kChest) < 0.030f && fabsf(at[0]) < 0.12f && z < 0) chest.push_back(-z);
    }
    // All but the few points that stick out furthest.
    const auto most = [](std::vector<float> & v, float usual, float lo, float hi) {
        if (v.size() < 4) return usual;
        std::sort(v.begin(), v.end());
        return std::min(hi, std::max(lo, v[(v.size() - 1) * 95 / 100]));
    };
    Girth g;
    g.half = most(side, g.half, 0.13f, 0.27f);
    g.ahead = most(front, g.ahead, 0.10f, 0.25f);
    g.behind = most(back, g.behind, 0.10f, 0.25f);
    g.chest = most(chest, g.chest, 0.10f, 0.25f);
    g.armOut = most(armOut, g.armOut, 0.022f, 0.065f);
    g.armIn = most(armIn, g.armIn, 0.022f, 0.065f);
    g.armSide = most(armSide, g.armSide, 0.022f, 0.065f);
    return g;
}

bool BuildFigure(int thing, Mesh & out, std::vector<Skin> & skin, MirvVrFigure::Build & build) {
    if (kFigureT != thing && kFigureCt != thing) return false;
    build = MirvVrFigure::Ordinary();
    std::vector<Triangle> t;
    Pen pen(t);
    pen.smooth = 75.0f;
    const Tailor tailor(pen, build, kFigureCt == thing);
    tailor.Torso();
    for (int s = 0; s < 2; s++) { tailor.Arm(s); tailor.Leg(s); }
    Finish(t, out);
    skin.resize(out.vertices.size());
    for (size_t i = 0; i < out.vertices.size(); i++) {
        Vertex & v = out.vertices[i];
        const auto known = kHands == (int)(v.kind >> 24) ? tailor.moved.find(Place3(V3(v.at[0], v.at[1], v.at[2]))) : tailor.moved.end();
        if (tailor.moved.end() != known) skin[i] = known->second;
        else Weigh(build, (int)(v.kind >> 24), v.at, skin[i]);
        v.kind &= 0xffffff;
    }
    return true;
}
