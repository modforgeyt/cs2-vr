// The panels of MirvVrHud.h as pictures. Part of MirvVrText.cpp, included inside its namespace.

namespace {

struct Colour { float r, g, b; };
const Colour kPanelDark = { 0.055f, 0.075f, 0.105f }, kEdge = { 0.60f, 0.72f, 0.84f }, kInset = { 0.13f, 0.17f, 0.22f };
const Colour kTeamT = { 0.92f, 0.74f, 0.34f }, kTeamCt = { 0.44f, 0.68f, 1.0f }, kLife = { 0.45f, 0.85f, 0.50f }, kHurt = { 0.95f, 0.30f, 0.26f };
COLORREF Ref(const Colour & c) { return RGB((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255)); }

// Somewhere to draw that can be seen through: premultiplied, painted one thing over another.
struct Glass {
    int w, h;
    std::vector<float> px;
    Glass(int a, int b) : w(a), h(b), px((size_t)a * b * 4, 0.0f) {}
    void Dot(int x, int y, const Colour & c, float a) {
        if (x < 0 || y < 0 || x >= w || y >= h || !(a > 0.0f)) return;
        if (a > 1.0f) a = 1.0f;
        float * p = &px[((size_t)y * w + x) * 4];
        p[0] = c.r * a + p[0] * (1 - a); p[1] = c.g * a + p[1] * (1 - a); p[2] = c.b * a + p[2] * (1 - a); p[3] = a + p[3] * (1 - a);
    }
    // How far a point is outside a box whose four corners are rounded each in its own way: left
    // and right at the top, then at the bottom.
    static float Off(float x, float y, float l, float t, float r, float b, const float radius[4]) {
        const bool right = x > (l + r) * 0.5f, low = y > (t + b) * 0.5f;
        return FromBox(x, y, (l + r) * 0.5f, (t + b) * 0.5f, (r - l) * 0.5f, (b - t) * 0.5f, radius[(low ? 2 : 0) + (right ? 1 : 0)]);
    }
    void Box(float l, float t, float r, float b, const float radius[4], const Colour & c, float a, float line = 0.0f) {
        for (int y = std::max(0, (int)t - 1); y < std::min(h, (int)b + 2); y++) for (int x = std::max(0, (int)l - 1); x < std::min(w, (int)r + 2); x++) {
            const float d = Off(x + 0.5f, y + 0.5f, l, t, r, b, radius);
            float in = 0.5f - d;
            if (line > 0.0f) in = std::min(in, d + line + 0.5f);
            Dot(x, y, c, a * std::min(std::max(in, 0.0f), 1.0f));
        }
    }
    void Box(float l, float t, float r, float b, float radius, const Colour & c, float a, float line = 0.0f) { const float all[4] = { radius, radius, radius, radius }; Box(l, t, r, b, all, c, a, line); }
    // From one point to another, thicker at one end than at the other.
    void Limb(float ax, float ay, float ra, float bx, float by, float rb, const Colour & c, float a) {
        const float r = std::max(ra, rb) + 1.0f, dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
        for (int y = std::max(0, (int)(std::min(ay, by) - r)); y < std::min(h, (int)(std::max(ay, by) + r) + 1); y++)
            for (int x = std::max(0, (int)(std::min(ax, bx) - r)); x < std::min(w, (int)(std::max(ax, bx) + r) + 1); x++) {
                const float px_ = x + 0.5f - ax, py = y + 0.5f - ay, t = l2 > 0 ? std::min(std::max((px_ * dx + py * dy) / l2, 0.0f), 1.0f) : 0.0f;
                const float ex = px_ - dx * t, ey = py - dy * t;
                Dot(x, y, c, a * std::min(std::max(ra + (rb - ra) * t - sqrtf(ex * ex + ey * ey) + 0.5f, 0.0f), 1.0f));
            }
    }
    void Disc(float cx, float cy, float r, const Colour & c, float a, float line = 0.0f) { Box(cx - r, cy - r, cx + r, cy + r, r, c, a, line); }

    // Words, drawn by Windows on black and once more on white: what differs is what shows through.
    template <class Draw> void Words(Draw draw) {
        Canvas black(w, h), white(w, h);
        if (!black.bits || !white.bits) return;
        black.Fill(0, 0, w, h, RGB(0, 0, 0));
        white.Fill(0, 0, w, h, RGB(255, 255, 255));
        draw(black); draw(white);
        GdiFlush();
        for (size_t i = 0; i < px.size(); i += 4) {
            const int g = white.bits[i + 1] - black.bits[i + 1];
            const float a = 1.0f - std::min(std::max(g, 0), 255) / 255.0f;
            if (a <= 0.0f) continue;
            for (int k = 0; k < 3; k++) px[i + k] = black.bits[i + 2 - k] / 255.0f + px[i + k] * (1 - a);
            px[i + 3] = a + px[i + 3] * (1 - a);
        }
    }
    void Take(Picture & out) const {
        out.width = w; out.height = h;
        out.rgba.resize(px.size());
        for (size_t i = 0; i < px.size(); i++) out.rgba[i] = (unsigned char)(std::min(std::max(px[i], 0.0f), 1.0f) * 255.0f + 0.5f);
    }
};

// A panel at a corner of the view: round where it faces the middle, and a lighter edge there.
void CornerPanel(Glass & g, float height, bool left, bool top) {
    const float w = (float)g.w - 4, y0 = top ? 2.0f : g.h - height - 2.0f, y1 = y0 + height;
    float radius[4] = { 12, 12, 12, 12 };
    radius[(top ? 2 : 0) + (left ? 1 : 0)] = 56;
    g.Box(2, y0, 2 + w, y1, radius, kPanelDark, 0.70f);
    g.Box(2, y0, 2 + w, y1, radius, kEdge, 0.55f, 3.0f);
}

// The side of a gun, out of the mod's own model of it, pale and lit from above.
struct GunPicture { int w = 0, h = 0; std::vector<float> a, light; };
const GunPicture & PictureOf(int item) {
    static std::vector<std::pair<int, GunPicture>> all;          // the one thread that draws
    for (const auto & p : all) if (p.first == item) return p.second;
    all.push_back({ item, GunPicture() });
    GunPicture & out = all.back().second;
    MirvVrGear::Mesh mesh;
    if (!MirvVrGear::Build(MirvVrGear::kWeapon + item, mesh) || mesh.vertices.empty()) return out;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (const MirvVrGear::Vertex & v : mesh.vertices) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], v.at[k]); hi[k] = std::max(hi[k], v.at[k]); }
    const float longest = hi[2] - lo[2], tall = hi[1] - lo[1];
    if (!(longest > 0.01f && tall > 0.005f)) return out;
    const int fine = 3, w = 600, h = std::min(260, std::max(40, (int)(600 * tall / longest) + 1));
    const float scale = std::min((w * fine - 2) / longest, (h * fine - 2) / tall);
    const int W = w * fine, H = h * fine;
    std::vector<float> depth((size_t)W * H, -1e9f), light((size_t)W * H, 0.0f);
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        float x[3], y[3], z[3], n = 0;
        for (int k = 0; k < 3; k++) {
            const MirvVrGear::Vertex & v = mesh.vertices[mesh.indices[i + k]];
            x[k] = (hi[2] - v.at[2]) * scale + 1; y[k] = (hi[1] - v.at[1]) * scale + 1; z[k] = v.at[0];
            n += (0.62f + 0.38f * v.out[1] + 0.12f * fabsf(v.out[0])) / 3;
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (fabsf(area) < 1e-6f) continue;
        const int x0 = std::max(0, (int)std::min(x[0], std::min(x[1], x[2]))), x1 = std::min(W - 1, (int)std::max(x[0], std::max(x[1], x[2])) + 1);
        const int y0 = std::max(0, (int)std::min(y[0], std::min(y[1], y[2]))), y1 = std::min(H - 1, (int)std::max(y[0], std::max(y[1], y[2])) + 1);
        for (int py = y0; py <= y1; py++) for (int pq = x0; pq <= x1; pq++) {
            const float a = ((x[1] - pq) * (y[2] - py) - (x[2] - pq) * (y[1] - py)) / area, b = ((x[2] - pq) * (y[0] - py) - (x[0] - pq) * (y[2] - py)) / area, c = 1 - a - b;
            if (a < 0 || b < 0 || c < 0) continue;
            const float d = a * z[0] + b * z[1] + c * z[2];
            const size_t at = (size_t)py * W + pq;
            if (d > depth[at]) { depth[at] = d; light[at] = n; }
        }
    }
    out.w = w; out.h = h;
    out.a.assign((size_t)w * h, 0.0f); out.light.assign((size_t)w * h, 0.0f);
    for (int py = 0; py < H; py++) for (int pq = 0; pq < W; pq++) {
        const size_t at = (size_t)py * W + pq, to = (size_t)(py / fine) * w + pq / fine;
        if (depth[at] > -1e8f) { out.a[to] += 1.0f; out.light[to] += light[at]; }
    }
    for (size_t i = 0; i < out.a.size(); i++) if (out.a[i] > 0) { out.light[i] /= out.a[i]; out.a[i] /= fine * fine; }
    return out;
}
void DrawGun(Glass & g, int item, float l, float t, float r, float b, float strong) {
    const GunPicture & p = PictureOf(item);
    if (!p.w) return;
    const float scale = std::min((r - l) / p.w, (b - t) / p.h), w = p.w * scale, h = p.h * scale, x0 = (l + r - w) * 0.5f, y0 = (t + b - h) * 0.5f;
    for (int y = (int)y0; y < (int)(y0 + h); y++) for (int x = (int)x0; x < (int)(x0 + w); x++) {
        // The mean of what falls on this point.
        const int sx0 = (int)((x - x0) / scale), sx1 = std::max(sx0 + 1, (int)((x + 1 - x0) / scale)), sy0 = (int)((y - y0) / scale), sy1 = std::max(sy0 + 1, (int)((y + 1 - y0) / scale));
        float a = 0, light = 0; int n = 0;
        for (int sy = std::max(0, sy0); sy < std::min(p.h, sy1); sy++) for (int sx = std::max(0, sx0); sx < std::min(p.w, sx1); sx++) { const size_t i = (size_t)sy * p.w + sx; a += p.a[i]; light += p.light[i] * p.a[i]; n++; }
        if (!n || a <= 0) continue;
        const float s = light / a;
        g.Dot(x, y, { 0.90f * s, 0.94f * s, 0.99f * s }, a / n * strong);
    }
}

const wchar_t * const kHudFace = L"Bahnschrift";

void DrawTeams(const AfxVrHud::State & s, Glass & g) {
    const int teams[2] = { 2, 3 };
    const int most = std::max(AfxVrHud::Count(s, 2), AfxVrHud::Count(s, 3)), rows = std::min(std::max(most, 5), 10), step = 52;
    CornerPanel(g, 128.0f + step * rows, false, true);
    std::vector<const AfxVrHud::Player *> shown[2];
    for (int t = 0; t < 2; t++) {
        for (const AfxVrHud::Player & p : s.players) if (p.team == teams[t]) shown[t].push_back(&p);
        const float x = 30.0f + 306 * t;
        const Colour & c = t ? kTeamCt : kTeamT;
        g.Box(x, 96, x + 274, 100, 1.5f, c, 0.8f);
        for (int i = 0; i < (int)shown[t].size() && i < rows; i++) {
            const float y = 132.0f + step * i;
            if (shown[t][i]->alive) g.Disc(x + 14, y, 12, c, 1.0f);
            else g.Disc(x + 14, y, 11, { 0.5f, 0.55f, 0.6f }, 0.8f, 3.0f);
        }
    }
    g.Words([&](Canvas & c) {
        for (int t = 0; t < 2; t++) {
            const int x = 30 + 306 * t;
            const Colour & k = t ? kTeamCt : kTeamT;
            c.Text(t ? "CT" : "T", x, 18, 120, 76, 66, DT_LEFT, Ref(k), true, kHudFace);
            const int left = AfxVrHud::Alive(s, teams[t]);
            c.Text(std::to_string(left) + " alive", x + 110, 34, 164, 56, 34, DT_RIGHT, kText, false, kHudFace);
            for (int i = 0; i < (int)shown[t].size() && i < rows; i++) {
                const AfxVrHud::Player & p = *shown[t][i];
                std::string name = p.name;
                if (i == rows - 1 && (int)shown[t].size() > rows) name = "and " + std::to_string((int)shown[t].size() - rows + 1) + " more";
                c.Text(name, x + 38, 108 + step * i, 236, 48, 32, DT_LEFT, p.alive ? (p.me ? RGB(255, 255, 255) : kPlain) : RGB(118, 128, 140), p.me, kHudFace);
            }
        }
    });
}

void DrawGuns(const AfxVrHud::State & s, Glass & g) {
    CornerPanel(g, (float)g.h - 4, true, false);
    const bool first = s.main && s.hand == s.main, second = s.pistol && s.hand == s.pistol;
    g.Box(24, 26, 612, 226, 18, kInset, 0.85f);
    g.Box(24, 26, 612, 226, 18, first ? Colour{ 0.51f, 0.85f, 1.0f } : kEdge, first ? 1.0f : 0.35f, first ? 5.0f : 3.0f);
    if (s.main) DrawGun(g, s.main, 48, 44, 588, 208, first ? 1.0f : 0.72f);
    g.Box(24, 306, 284, 426, 14, kInset, 0.85f);
    g.Box(24, 306, 284, 426, 14, second ? Colour{ 0.51f, 0.85f, 1.0f } : kEdge, second ? 1.0f : 0.35f, second ? 5.0f : 3.0f);
    if (s.pistol) DrawGun(g, s.pistol, 44, 318, 264, 414, second ? 1.0f : 0.72f);
    const AfxVrBody::Gun * a = AfxVrBody::GunByIndex(s.main), * b = AfxVrBody::GunByIndex(s.pistol);
    const std::string ammo = AfxVrHud::AmmoText(s);
    const COLORREF few = s.noMagazine || (s.rounds >= 0 && s.rounds * 4 <= AfxVrBody::AmmoFor(AfxVrBody::GunByIndex(s.hand)).rounds) ? RGB(255, 120, 100) : kText;
    g.Words([&](Canvas & c) {
        if (!a) c.Text("No main gun", 24, 26, 588, 200, 34, DT_CENTER, kQuiet, false, kHudFace);
        if (a) c.Text(a->name, 28, 232, 300, 64, 48, DT_LEFT, first ? kChosen : kPlain, true, kHudFace);
        if (first) c.Text(ammo, 300, 232, 312, 64, 46, DT_RIGHT, few, true, kHudFace);
        if (b) c.Text(b->name, 304, second ? 308 : 334, 310, 60, 42, DT_LEFT, second ? kChosen : kPlain, true, kHudFace);
        if (second) c.Text(ammo, 304, 366, 310, 56, 42, DT_LEFT, few, true, kHudFace);
        int size = 28;
        while (size > 18 && c.Wide(s.extras, size) > 590) size--;
        c.Text(s.extras, 28, 436, 600, 46, size, DT_LEFT, kQuiet, false, kHudFace);
    });
}

void DrawHealth(const AfxVrHud::State & s, Glass & g) {
    CornerPanel(g, (float)g.h - 4, false, false);
    const float part = std::min(std::max((float)s.health / 100.0f, 0.0f), 1.0f);
    const bool low = s.health <= 25;
    const Colour & c = low ? kHurt : kLife;
    // A cross.
    g.Box(44, 82, 108, 106, 5, c, 1.0f);
    g.Box(64, 62, 88, 126, 5, c, 1.0f);
    g.Box(40, 170, 560, 200, 15, kInset, 0.95f);
    if (part > 0.0f) g.Box(40, 170, 40 + std::max(30.0f, 520 * part), 200, 15, c, 1.0f);
    // A shield.
    if (s.armour > 0) for (int y = 0; y < 66; y++) {
        const float half = y < 34 ? 27.0f : 27.0f * sqrtf(std::max(0.0f, 1.0f - (y - 34) * (y - 34) / 1024.0f));
        for (int x = -29; x <= 29; x++) g.Dot(388 + x, 62 + y, kTeamCt, std::min(std::max(half - fabsf((float)x) + 0.5f, 0.0f), 1.0f) * 0.95f);
    }
    g.Words([&](Canvas & k) {
        k.Text(std::to_string(s.health), 128, 32, 230, 124, 120, DT_LEFT, low ? RGB(255, 130, 115) : kText, true, kHudFace);
        if (s.armour > 0) k.Text(std::to_string(s.armour), 430, 46, 150, 100, 66, DT_LEFT, kPlain, true, kHudFace);
        if (s.money >= 0) k.Text("$" + std::to_string(s.money), 40, 212, 300, 50, 38, DT_LEFT, RGB(160, 214, 130), false, kHudFace);
    });
}

// A ring with a point at the top, for CS2's own round map to sit in.
void DrawRing(Glass & g) {
    using namespace AfxVrHud;
    const float outer = kRingHole + kRingWide;
    // The two straight sides of the point touch the ring where they meet it at a right angle.
    const float up = kRingY - kRingPoint, cosine = outer / up, sine = sqrtf(1.0f - cosine * cosine);
    for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++) {
        const float dx = fabsf(x + 0.5f - kRingX), dy = kRingY - (y + 0.5f), r = sqrtf(dx * dx + dy * dy);
        const bool point = -dx * cosine + dy * sine > 0.0f;
        const float out = point ? dx * sine + dy * cosine - outer : r - outer;
        const float hole = kRingHole - r;
        const float a = std::min(std::max(0.5f - out, 0.0f), 1.0f) * std::min(std::max(0.5f - hole, 0.0f), 1.0f);
        if (a <= 0.0f) continue;
        const float edge = std::max(1.0f - fabsf(out + 2.0f) / 2.5f, 1.0f - fabsf(hole + 2.0f) / 2.5f);
        g.Dot(x, y, edge > 0 ? kEdge : kPanelDark, a * (edge > 0 ? 0.55f + 0.35f * edge : 0.80f));
    }
}

} // namespace

bool DrawHud(int panel, const AfxVrHud::State & state, Picture & out) {
    Glass g(AfxVrHud::PanelWidth(panel), AfxVrHud::PanelHeight(panel));
    switch (panel) {
    case AfxVrHud::kTeams:  DrawTeams(state, g); break;
    case AfxVrHud::kGuns:   DrawGuns(state, g); break;
    case AfxVrHud::kHealth: DrawHealth(state, g); break;
    default:                DrawRing(g); break;
    }
    g.Take(out);
    return true;
}

// The body calibration: how to stand, what is still wrong with it, and what came out.
bool DrawMeasure(const MenuState & s, Picture & out) {
    using namespace AfxVrSettings;
    using namespace AfxVrMeasure;
    Glass g(kMenuWidth, kMenuHeight);
    const Colour sheet = { 20 / 255.0f, 28 / 255.0f, 39 / 255.0f }, body = { 0.36f, 0.43f, 0.51f }, arm = { 0.56f, 0.65f, 0.74f };
    const Colour want = { 0.51f, 0.85f, 1.0f }, good = { 0.45f, 0.85f, 0.50f }, button = { 0.157f, 0.204f, 0.267f };
    for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++) g.Dot(x, y, sheet, 1.0f);

    const int say = s.measure.say;
    const bool seated = s.settings.seated, done = kDone == say, right = kPull == say || kStill == say || done;
    const float mid = 512, top = 330, shoulder = top + 118;
    // Somebody standing, from the front, a little in front of the floor they stand on.
    const float hip = shoulder + 190, foot = seated ? hip + 150 : hip + 235;
    if (seated) { g.Box(mid - 105, hip + 6, mid + 105, hip + 40, 14, kInset, 1.0f); g.Box(mid - 88, hip + 40, mid - 72, foot + 8, 6, kInset, 1.0f); g.Box(mid + 72, hip + 40, mid + 88, foot + 8, 6, kInset, 1.0f); }
    g.Box(mid - 300, foot + 14, mid + 300, foot + 18, 2, kInset, 1.0f);
    for (int side = -1; side <= 1; side += 2) {
        const float o = (float)side;
        g.Limb(mid + o * 30, hip, 34, mid + o * 40, (hip + foot) / 2, 25, body, 1.0f);
        g.Limb(mid + o * 40, (hip + foot) / 2, 25, mid + o * 42, foot - 4, 16, body, 1.0f);
        g.Limb(mid + o * 42, foot, 14, mid + o * 62, foot + 2, 11, body, 1.0f);
        g.Limb(mid + o * 58, shoulder + 18, 30, mid + o * 38, shoulder + 105, 32, body, 1.0f);
        g.Limb(mid + o * 38, shoulder + 105, 32, mid + o * 32, hip, 36, body, 1.0f);
    }
    g.Limb(mid, shoulder + 30, 46, mid, hip - 10, 44, body, 1.0f);
    g.Limb(mid, top + 70, 20, mid, shoulder + 10, 24, body, 1.0f);
    g.Limb(mid, top + 18, 42, mid, top + 52, 32, arm, 1.0f);
    const bool off = kSpread == say || kLevel == say || kHandsUnseen == say;
    const Colour hand = right ? good : off ? want : arm;
    for (int side = -1; side <= 1; side += 2) {
        const float o = (float)side;
        g.Limb(mid + o * 76, shoulder + 8, 25, mid + o * 190, shoulder + 10, 20, arm, 1.0f);
        g.Limb(mid + o * 190, shoulder + 10, 20, mid + o * 300, shoulder + 10, 14, arm, 1.0f);
        // The fist with a controller in it.
        g.Limb(mid + o * 326, shoulder - 26, 9, mid + o * 326, shoulder + 40, 9, kInset, 1.0f);
        g.Disc(mid + o * 324, shoulder + 8, 24, hand, 1.0f);
        g.Disc(mid + o * 324, shoulder + 8, 38, hand, right ? 0.9f : 0.5f, 4);
    }
    // From one hand to the other: what is measured.
    const float line = top - 26;
    g.Box(mid - 324, line - 2, mid + 324, line + 2, 2, right ? good : want, 0.8f);
    for (int side = -1; side <= 1; side += 2) g.Box(mid + side * 324 - 2, line - 14, mid + side * 324 + 2, line + 14, 2, right ? good : want, 0.8f);
    // How long there is to hold still.
    g.Box(212, 846, 812, 866, 10, kInset, 1.0f);
    if (s.measure.held > 0.02f) g.Box(212, 846, 212 + 600 * s.measure.held, 866, 10, good, 1.0f);
    const float x0 = (float)(kMenuWidth - kMenuMargin - kMenuClose);
    const Colour over = { 58 / 255.0f, 88 / 255.0f, 116 / 255.0f };
    g.Box(x0, 10, x0 + kMenuClose, 74, 1.0f, kItemClose == s.hover.item ? over : button, 1.0f);

    g.Words([&](Canvas & k) {
        k.Text("BODY CALIBRATION", kMenuMargin, 12, 700, 70, 44, DT_LEFT, kPlain, true, kHudFace);
        k.Text("X", (int)x0, 10, kMenuClose, 64, 40, DT_CENTER, kText, true, kHudFace);
        k.Text(done ? Outcome(s.measure.eyes, s.measure.reach) : Words(say, seated), 0, 124, kMenuWidth, 64, 42, DT_CENTER, right ? RGB(150, 230, 160) : kChosen, true, kHudFace);
        k.Text(done ? "Your belt, body and arms are set to that. Do it again on the Body page." : seated ? "Sit up straight first, facing ahead." : "Stand up straight first, facing ahead.",
            0, 192, kMenuWidth, 44, 30, DT_CENTER, kPlain, false, kHudFace);
        k.Text(done ? "" : "Not now: press the menu button, or point at X. It stays on the Body page.", 0, 914, kMenuWidth, 44, 28, DT_CENTER, kQuiet, false, kHudFace);
    });
    g.Take(out);
    for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 255;
    return true;
}
