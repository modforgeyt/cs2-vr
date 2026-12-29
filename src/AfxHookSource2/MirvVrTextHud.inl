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

// Numbers and words of the display in CS2's manner. Names are the players' own and may have any
// letters in them, so those are Windows' to write.
#define kHudFace Letters().wide
const wchar_t * const kNameFace = L"Segoe UI";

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

// The dark behind CS2's display: no frame, strongest at the outer edge of the view, which is the
// right one, and gone towards the middle.
void Shade(Glass & g, float t, float b) {
    for (int y = std::max(0, (int)t); y < std::min(g.h, (int)b); y++) for (int x = 0; x < g.w; x++) {
        const float in = (g.w - x - 0.5f) / g.w;
        const float side = std::min(in / 0.03f, 1.0f) * (in < 0.70f ? 1.0f : std::max(0.0f, 1.0f - (in - 0.70f) / 0.30f));
        const float end = std::min(std::min(y + 0.5f - t, b - y - 0.5f) / 14.0f, 1.0f);
        const float soft = side * side * (3 - 2 * side);
        g.Dot(x, y, { 0.0f, 0.0f, 0.0f }, 0.74f * soft * std::max(end, 0.0f));
    }
}

const Colour kNameCt = { 0.710f, 0.831f, 0.933f }, kNameT = { 0.918f, 0.820f, 0.541f }, kGone = { 0.55f, 0.57f, 0.60f }, kCritical = { 1.0f, 0.16f, 0.12f };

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
                c.Text(name, x + in, 83 + step * i, 286 - in, 46, 32, DT_LEFT, p.alive ? (p.me ? RGB(255, 255, 255) : Ref(Mixed(k, kWhite, 0.25f))) : RGB(142, 148, 156), p.me, kNameFace);
            }
        }
    });
}

void DrawHealth(const AfxVrHud::State & s, Glass & g) {
    const Colour mine = Of(AfxVrHud::TintOf(s));
    const float part = std::min(std::max((float)s.health / 100.0f, 0.0f), 1.0f);
    const bool low = s.health <= 20;
    const Colour c = low ? kCritical : mine;
    Shade(g, 2, 212);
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

// A ring for CS2's own round map to sit in, with a point at the top. In the case on the arm it is
// a ring alone.
void DrawRing(const AfxVrHud::State & s, Glass & g) {
    const Colour line = Of(AfxVrHud::TintOf(s));
    using namespace AfxVrHud;
    const float outer = kRingHole + kRingWide;
    // The two straight sides of the point touch the ring where they meet it at a right angle.
    const float up = kRingY - kRingPoint, cosine = outer / up, sine = sqrtf(1.0f - cosine * cosine);
    for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++) {
        const float dx = fabsf(x + 0.5f - kRingX), dy = kRingY - (y + 0.5f), r = sqrtf(dx * dx + dy * dy);
        const bool point = !s.worn && -dx * cosine + dy * sine > 0.0f;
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
    const Colour body = { 0.33f, 0.40f, 0.47f }, arm = { 0.60f, 0.68f, 0.75f };
    const Colour want = { 0.65f, 0.86f, 0.97f }, good = { 0.45f, 0.75f, 0.38f };
    const int say = s.measure.say;
    const bool seated = s.settings.seated, done = kDone == say, right = kPull == say || kStill == say || done;
    const Faces & face = Letters();
    {
        Canvas c(kMenuWidth, kMenuHeight);
        if (!c.bits) return false;
        Head(c, "BODY CALIBRATION", true, kItemClose == s.hover.item);
        Foot(c, done ? "Do it again on the Body page, whenever you like." : "Not now: press the menu button, or point at the X. It stays on the Body page.", kSoft);
        GdiFlush();
        for (size_t i = 0; i < g.px.size(); i += 4) { for (int k = 0; k < 3; k++) g.px[i + k] = c.bits[i + 2 - k] / 255.0f; g.px[i + 3] = 1.0f; }
    }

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
    const Colour white = { 1, 1, 1 };
    g.Box(212.0f, 896.0f, 812.0f, 906.0f, 0.0f, white, 0.20f);
    if (s.measure.held > 0.02f) g.Box(212.0f, 896.0f, 212.0f + 600.0f * s.measure.held, 906.0f, 0.0f, good, 1.0f);

    g.Words([&](Canvas & k) {
        k.Text(Capitals(done ? Outcome(s.measure.eyes, s.measure.reach) : Words(say, seated)), 0, 104, kMenuWidth, 76, 52, DT_CENTER, right ? RGB(150, 214, 128) : kPale, false, face.caps);
        k.Text(done ? "Your belt, body and arms are set to that." : seated ? "Sit up straight first, facing ahead." : "Stand up straight first, facing ahead.",
            0, 178, kMenuWidth, 44, 28, DT_CENTER, kInk, false, face.plain);
    });
    g.Take(out);
    for (unsigned char & v : out.rgba) v = (unsigned char)(v * kSheetAlpha / 255);
    return true;
}
