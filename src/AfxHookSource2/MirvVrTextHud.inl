// The panels of MirvVrHud.h as pictures. Part of MirvVrText.cpp, included inside its namespace.

namespace {

struct Colour { float r, g, b; };
const Colour kPanelDark = { 0.055f, 0.075f, 0.105f }, kInset = { 0.13f, 0.17f, 0.22f };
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

// CS2's own icons, out of the installed game. For the one thread that draws.
MirvVrIcons::Set & Icons() { static MirvVrIcons::Set * all = new MirvVrIcons::Set; return *all; }

Colour Of(const AfxVrHud::Tint & t) { return { t.r, t.g, t.b }; }
Colour Mixed(const Colour & a, const Colour & b, float part) { return { a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part }; }
const Colour kWhite = { 1.0f, 1.0f, 1.0f };

// In one colour, as CS2 paints them, as large as fits: at the left of its place or in the middle.
// Says how wide it came out, 0 if there is no such icon.
float DrawIcon(Glass & g, const MirvVrIcons::Icon & p, float l, float t, float r, float b, const Colour & c, float strong, bool middle) {
    if (!p.Is()) return 0.0f;
    const float scale = std::min((r - l) / p.w, (b - t) / p.h), w = p.w * scale, h = p.h * scale, x0 = middle ? (l + r - w) * 0.5f : l, y0 = (t + b - h) * 0.5f;
    for (int y = (int)floorf(y0); y < (int)ceilf(y0 + h); y++) for (int x = (int)floorf(x0); x < (int)ceilf(x0 + w); x++) {
        // The mean of what falls on this point, by how much of it does.
        const float fx0 = std::max((x - x0) / scale, 0.0f), fx1 = std::min((x + 1 - x0) / scale, (float)p.w), fy0 = std::max((y - y0) / scale, 0.0f), fy1 = std::min((y + 1 - y0) / scale, (float)p.h);
        if (!(fx1 > fx0 && fy1 > fy0)) continue;
        float a = 0, light = 0;
        for (int sy = (int)fy0; sy < p.h && sy < fy1; sy++) for (int sx = (int)fx0; sx < p.w && sx < fx1; sx++) {
            const float part = (std::min(fx1, sx + 1.0f) - std::max(fx0, (float)sx)) * (std::min(fy1, sy + 1.0f) - std::max(fy0, (float)sy));
            const size_t i = (size_t)sy * p.w + sx;
            a += p.a[i] * part; light += p.a[i] * p.light[i] * part;
        }
        if (a <= 0) continue;
        const float s = light / a;
        g.Dot(x, y, { c.r * s, c.g * s, c.b * s }, a * scale * scale * strong);
    }
    return w;
}
const MirvVrIcons::Icon & HudIcon(const char * name) { return Icons().Of(std::string(MirvVrIcons::kHud) + name); }
const MirvVrIcons::Icon & UiIcon(const char * name) { return Icons().Of(std::string(MirvVrIcons::kUi) + name); }

// The dark behind CS2's display: no frame, strongest at the outer edge of the view and gone
// towards the middle.
void Shade(Glass & g, float t, float b, bool left) {
    for (int y = std::max(0, (int)t); y < std::min(g.h, (int)b); y++) for (int x = 0; x < g.w; x++) {
        const float in = (left ? x + 0.5f : g.w - x - 0.5f) / g.w;
        const float side = std::min(in / 0.03f, 1.0f) * (in < 0.70f ? 1.0f : std::max(0.0f, 1.0f - (in - 0.70f) / 0.30f));
        const float end = std::min(std::min(y + 0.5f - t, b - y - 0.5f) / 14.0f, 1.0f);
        const float soft = side * side * (3 - 2 * side);
        g.Dot(x, y, { 0.0f, 0.0f, 0.0f }, 0.74f * soft * std::max(end, 0.0f));
    }
}

const Colour kNameCt = { 0.710f, 0.831f, 0.933f }, kNameT = { 0.918f, 0.820f, 0.541f }, kGone = { 0.55f, 0.57f, 0.60f }, kBomb = { 1.0f, 0.694f, 0.212f }, kCritical = { 1.0f, 0.16f, 0.12f };

void DrawTeams(const AfxVrHud::State & s, Glass & g) {
    const int teams[2] = { 2, 3 };
    const int most = std::max(AfxVrHud::Count(s, 2), AfxVrHud::Count(s, 3)), rows = std::min(std::max(most, 5), 10), step = 46;
    std::vector<const AfxVrHud::Player *> shown[2];
    bool logo[2];
    for (int t = 0; t < 2; t++) {
        for (const AfxVrHud::Player & p : s.players) if (p.team == teams[t]) shown[t].push_back(&p);
        const float x = 22.0f + 306 * t, y1 = 92.0f + step * rows;
        const Colour & c = t ? kNameCt : kNameT;
        g.Box(x, 6, x + 292, y1, 6, { 0.0f, 0.0f, 0.0f }, 0.62f);
        g.Box(x, 6, x + 292, 76, 6, Mixed({ 0, 0, 0 }, c, 0.55f), 0.55f);
        g.Box(x, 73, x + 292, 76, 0.0f, c, 0.95f);
        logo[t] = DrawIcon(g, HudIcon(t ? "radar/radarctlogo" : "radar/radartlogo"), x + 14, 17, x + 62, 63, c, 1.0f, true) > 0;
        for (int i = 0; i < (int)shown[t].size() && i < rows; i++) {
            const float y = 106.0f + step * i;
            if (shown[t][i]->me) g.Box(x + 4, y - 21, x + 288, y + 21, 4, c, 0.20f);
            if (shown[t][i]->alive) g.Box(x + 12, y - 15, x + 19, y + 15, 2, c, 1.0f);
            else if (!(DrawIcon(g, UiIcon("elimination"), x + 9, y - 12, x + 33, y + 12, kGone, 0.9f, true) > 0)) g.Disc(x + 21, y, 9, kGone, 0.8f, 3.0f);
        }
    }
    g.Words([&](Canvas & c) {
        for (int t = 0; t < 2; t++) {
            const int x = 22 + 306 * t;
            const Colour & k = t ? kNameCt : kNameT;
            if (!logo[t]) c.Text(t ? "CT" : "T", x + 16, 8, 100, 62, 48, DT_LEFT, Ref(k), true, kHudFace);
            c.Text(std::to_string(AfxVrHud::Alive(s, teams[t])), x + 110, 6, 72, 66, 56, DT_RIGHT, RGB(255, 255, 255), true, kHudFace);
            c.Text("alive", x + 194, 20, 90, 48, 30, DT_LEFT, Ref(Mixed(k, kWhite, 0.4f)), false, kHudFace);
            for (int i = 0; i < (int)shown[t].size() && i < rows; i++) {
                const AfxVrHud::Player & p = *shown[t][i];
                std::string name = p.name;
                if (i == rows - 1 && (int)shown[t].size() > rows) name = "and " + std::to_string((int)shown[t].size() - rows + 1) + " more";
                const int in = p.alive ? 32 : 44;
                c.Text(name, x + in, 83 + step * i, 286 - in, 46, 32, DT_LEFT, p.alive ? (p.me ? RGB(255, 255, 255) : Ref(Mixed(k, kWhite, 0.25f))) : RGB(142, 148, 156), p.me, kHudFace);
            }
        }
    });
}

// A weapon's icon, or the side of the mod's own model where CS2's cannot be read. Says how much
// of its place it takes, from the left.
float DrawWeapon(Glass & g, int item, float l, float t, float r, float b, const Colour & c, bool held) {
    const float w = DrawIcon(g, Icons().OfItem(item), l, t, r, b, held ? Mixed(c, kWhite, 0.45f) : c, held ? 1.0f : 0.55f, false);
    if (w > 0) return w;
    DrawGun(g, item, l, t, r, b, held ? 1.0f : 0.62f);
    return r - l;
}

void DrawGuns(const AfxVrHud::State & s, Glass & g) {
    const Colour c = Of(AfxVrHud::TintOf(s));
    const bool first = s.main && s.hand == s.main, second = s.pistol && s.hand == s.pistol;
    if (s.main) Shade(g, 2, 208, true);
    if (s.pistol) Shade(g, 212, 290, true);
    if (!s.others.empty()) Shade(g, 294, 352, true);
    if (first) g.Box(6, 12, 13, 198, 3, c, 1.0f);
    if (second) g.Box(6, 220, 13, 282, 3, c, 1.0f);
    if (s.main) DrawWeapon(g, s.main, 34, 18, 390, 140, c, first);
    const int name = s.pistol ? 34 + (int)DrawWeapon(g, s.pistol, 34, 225, 176, 277, c, second) + 16 : 0;
    // What is left for the one in the hand: the rounds in it, and what the others come in.
    const AfxVrBody::Gun * a = AfxVrBody::GunByIndex(s.main), * b = AfxVrBody::GunByIndex(s.pistol), * hand = AfxVrBody::GunByIndex(s.hand);
    const bool counts = (first || second) && hand && AfxVrBody::kFeedNone != hand->feed && s.rounds >= 0;
    const bool few = counts && (s.noMagazine || s.rounds * 4 <= AfxVrBody::AmmoFor(hand).rounds);
    // At the end of its row, behind the name.
    const float at = first ? 143.0f : 221.0f, end = 460.0f;
    bool spare = false;
    if (counts && s.spare >= 0) spare = DrawIcon(g, HudIcon(AfxVrHud::SpareIcon(s.hand)), end + 12, at + 14, end + 40, at + 47, s.spare ? c : kCritical, 0.95f, true) > 0;
    // The rest of the belt, one by one.
    float x = 34;
    std::string rest;
    std::vector<std::pair<float, int>> twos;
    for (size_t i = 0; i < s.others.size(); i++) {
        const int item = s.others[i];
        int many = 0;
        bool before = false;
        for (size_t k = 0; k < s.others.size(); k++) if (s.others[k] == item) { many++; before = before || k < i; }
        if (before) continue;
        const float w = DrawIcon(g, Icons().OfItem(item), x, 305, x + 64, 340, 49 == item ? kBomb : s.hand == item ? Mixed(c, kWhite, 0.45f) : c, s.hand == item || 49 == item ? 1.0f : 0.80f, false);
        if (w > 0) {
            x += w + 8;
            if (many > 1) { twos.push_back(std::make_pair(x, many)); x += 24; }
            x += 16;
        } else {
            const AfxVrBody::Gun * gun = AfxVrBody::GunByIndex(item);
            if (!rest.empty()) rest += ", ";
            if (many > 1) rest += std::to_string(many) + " ";
            rest += std::string(gun ? gun->name : "") + (many > 1 ? "s" : "");
        }
    }
    const COLORREF bright = RGB(255, 255, 255), dim = Ref(Mixed(c, { 0.6f, 0.6f, 0.6f }, 0.35f)), low = RGB(255, 74, 60);
    g.Words([&](Canvas & w) {
        if (a) w.Text(a->name, 34, 143, 270, 60, 40, DT_LEFT, first ? bright : dim, first, kHudFace);
        const std::string rounds = !counts ? "" : s.noMagazine ? "empty" : std::to_string(s.rounds);
        const int tall = s.noMagazine ? 36 : first ? 62 : 54, wide = counts ? w.Wide(rounds, tall, true, kHudFace) : 0;
        if (b) {
            // As large as fits before the rounds.
            const int room = (second && counts ? (int)end - wide - 14 : 570) - name;
            int size = 36;
            while (size > 22 && w.Wide(b->name, size, second, kHudFace) > room) size--;
            w.Text(b->name, name, 223, room, 56, size, DT_LEFT, second ? bright : dim, second, kHudFace);
        }
        if (counts) {
            w.Text(rounds, (int)end - 160, (int)at - 4, 160, 68, tall, DT_RIGHT, few ? low : bright, true, kHudFace);
            if (s.spare >= 0) {
                const std::string left = std::to_string(s.spare);
                if (spare) w.Text(left, (int)end + 46, (int)at + 2, 74, 56, 38, DT_LEFT, s.spare ? Ref(c) : low, true, kHudFace);
                else w.Text(left + (AfxVrBody::kFeedShells == hand->feed ? "" : 1 == s.spare ? " mag" : " mags"), (int)end + 12, (int)at + 3, 108, 54, 30, DT_LEFT, s.spare ? Ref(c) : low, true, kHudFace);
            }
        }
        for (const auto & t : twos) w.Text(std::to_string(t.second), (int)t.first, 299, 28, 46, 32, DT_LEFT, bright, true, kHudFace);
        int size = 26;
        while (size > 18 && w.Wide(rest, size, false, kHudFace) > 560 - (int)x) size--;
        w.Text(rest, (int)x, 300, 570 - (int)x, 46, size, DT_LEFT, dim, false, kHudFace);
    });
}

void DrawHealth(const AfxVrHud::State & s, Glass & g) {
    const Colour mine = Of(AfxVrHud::TintOf(s));
    const float part = std::min(std::max((float)s.health / 100.0f, 0.0f), 1.0f);
    const bool low = s.health <= 20;
    const Colour c = low ? kCritical : mine;
    Shade(g, 2, 212, false);
    g.Box(487, 12, 494, 202, 3, c, 1.0f);
    if (!(DrawIcon(g, HudIcon("health_cross"), 100, 46, 144, 90, c, 1.0f, true) > 0)) {
        g.Box(101, 60, 143, 75, 2, c, 1.0f);
        g.Box(114, 47, 129, 89, 2, c, 1.0f);
    }
    // A thin bar with a mark at each quarter.
    g.Box(100, 124, 468, 138, 2, { 0, 0, 0 }, 0.60f);
    if (part > 0.0f) g.Box(100, 124, 100 + std::max(6.0f, 368 * part), 138, 2, c, 1.0f);
    for (int i = 1; i < 4; i++) g.Box(100 + 92.0f * i - 1.5f, 124, 100 + 92.0f * i + 1.5f, 138, 0.0f, { 0, 0, 0 }, 0.55f);
    if (s.armour > 0 && !(DrawIcon(g, HudIcon("armor"), 336, 48, 371, 88, mine, 0.95f, true) > 0)) for (int y = 0; y < 38; y++) {
        // A shield.
        const float half = y < 20 ? 15.5f : 15.5f * sqrtf(std::max(0.0f, 1.0f - (y - 20) * (y - 20) / 324.0f));
        for (int x = -17; x <= 17; x++) g.Dot(353 + x, 49 + y, mine, std::min(std::max(half - fabsf((float)x) + 0.5f, 0.0f), 1.0f) * 0.95f);
    }
    g.Words([&](Canvas & k) {
        k.Text(std::to_string(s.health), 156, 14, 180, 106, 96, DT_LEFT, low ? RGB(255, 74, 60) : RGB(255, 255, 255), true, kHudFace);
        if (s.armour > 0) k.Text(std::to_string(s.armour), 380, 28, 96, 80, 48, DT_LEFT, Ref(Mixed(mine, kWhite, 0.35f)), true, kHudFace);
        if (s.money >= 0) k.Text("$" + std::to_string(s.money), 100, 148, 370, 54, 42, DT_LEFT, Ref(Mixed(mine, kWhite, 0.15f)), true, kHudFace);
    });
}

// A ring with a point at the top, for CS2's own round map to sit in.
void DrawRing(const AfxVrHud::State & s, Glass & g) {
    const Colour line = Of(AfxVrHud::TintOf(s));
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
        g.Dot(x, y, edge > 0 ? line : kPanelDark, a * (edge > 0 ? 0.55f + 0.35f * edge : 0.80f));
    }
}

} // namespace

bool DrawHud(int panel, const AfxVrHud::State & state, Picture & out) {
    Icons().Use(state.icons);
    Glass g(AfxVrHud::PanelWidth(panel), AfxVrHud::PanelHeight(panel));
    switch (panel) {
    case AfxVrHud::kTeams:  DrawTeams(state, g); break;
    case AfxVrHud::kGuns:   DrawGuns(state, g); break;
    case AfxVrHud::kHealth: DrawHealth(state, g); break;
    default:                DrawRing(state, g); break;
    }
    g.Take(out);
    return true;
}

std::string HudIcons() {
    if (!Icons().Open()) return "the mod's own icons, for CS2's could not be opened";
    return std::to_string(Icons().ReadSoFar()) + " of CS2's own icons, read from the installed game" + (Icons().Missed() ? ", " + std::to_string(Icons().Missed()) + " could not be used" : std::string());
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
    g.Box(212, 906, 812, 922, 8, kInset, 1.0f);
    if (s.measure.held > 0.02f) g.Box(212, 906, 212 + 600 * s.measure.held, 922, 8, good, 1.0f);
    const float x0 = (float)(kMenuWidth - kMenuMargin - kMenuClose);
    const Colour over = { 58 / 255.0f, 88 / 255.0f, 116 / 255.0f };
    g.Box(x0, 10, x0 + kMenuClose, 74, 1.0f, kItemClose == s.hover.item ? over : button, 1.0f);

    g.Words([&](Canvas & k) {
        k.Text("BODY CALIBRATION", kMenuMargin, 12, 700, 70, 44, DT_LEFT, kPlain, true, kHudFace);
        k.Text("X", (int)x0, 10, kMenuClose, 64, 40, DT_CENTER, kText, true, kHudFace);
        k.Text(done ? Outcome(s.measure.eyes, s.measure.reach) : Words(say, seated), 0, 124, kMenuWidth, 64, 42, DT_CENTER, right ? RGB(150, 230, 160) : kChosen, true, kHudFace);
        k.Text(done ? "Your belt, body and arms are set to that. Do it again on the Body page." : seated ? "Sit up straight first, facing ahead." : "Stand up straight first, facing ahead.",
            0, 192, kMenuWidth, 44, 30, DT_CENTER, kPlain, false, kHudFace);
        k.Text(done ? "" : "Not now: press the menu button, or point at X. It stays on the Body page.", 0, 944, kMenuWidth, 44, 28, DT_CENTER, kQuiet, false, kHudFace);
    });
    g.Take(out);
    for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 255;
    return true;
}
