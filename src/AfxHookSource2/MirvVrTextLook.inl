// The look of the mod's menus in the headset: that of CS2's own, as menu-style.md has it. Dark blue
// ground, a grey bar at the top and the bottom, thin lines, and the chosen thing on light blue.
// Part of MirvVrText.cpp, included inside its anonymous namespace.

#include "MirvVrFonts.inl"

// CS2 writes in Stratum2 and Noto Sans. The first is sealed in the game's files, so these are the
// nearest free ones, which the mod brings along: small, under names of their own, and only for this
// program. Windows' own letters take over where they can not be had.
struct Faces { const wchar_t * caps, * wide, * plain, * strong; };
const Faces & Letters() {
    static const Faces all = [] {
        const auto add = [](const unsigned * data, unsigned size, const wchar_t * name, const wchar_t * otherwise) {
            DWORD many = 0;
            return AddFontMemResourceEx((void *)data, size, nullptr, &many) && many ? name : otherwise;
        };
        Faces f;
        f.caps = add(kFontCaps, kFontCapsSize, L"Vrmenu Caps", L"Bahnschrift");
        f.wide = add(kFontWide, kFontWideSize, L"Vrmenu Wide", L"Bahnschrift");
        f.plain = add(kFontText, kFontTextSize, L"Vrmenu Text", L"Segoe UI");
        f.strong = add(kFontStrong, kFontStrongSize, L"Vrmenu Strong", L"Segoe UI Semibold");
        return f;
    }();
    return all;
}

const COLORREF kSoft = RGB(170, 180, 188), kHead = RGB(139, 152, 162), kInk = RGB(231, 235, 238), kPure = RGB(255, 255, 255);
const COLORREF kBar = RGB(42, 47, 54), kBlue = RGB(45, 90, 114), kPale = RGB(165, 220, 247), kTick = RGB(143, 208, 240);
const COLORREF kWarn = RGB(232, 182, 76), kGreen = RGB(78, 154, 63);
const unsigned char kSheetAlpha = 247;

std::string Capitals(std::string s) { for (char & c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }

// The ground, as CS2's when it has blurred what is behind its menu: two blue lights and a brown one.
void Ground(Canvas & c) {
    static std::vector<unsigned char> made;
    static int w = 0, h = 0;
    if (w != c.width || h != c.height) {
        w = c.width; h = c.height;
        made.resize((size_t)w * h * 4);
        const float lights[3][8] = { { 0.06f, 1.02f, 0.85f, 0.80f, 58, 104, 134, 0.62f }, { 0.84f, 0.24f, 0.72f, 0.66f, 64, 108, 138, 0.56f }, { 0.58f, 0.68f, 0.50f, 0.46f, 112, 88, 60, 0.38f } };
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const float u = (float)x / w, v = (float)y / h;
            float p[3] = { 23 - 8 * v, 34 - 10 * v, 43 - 11 * v };
            for (const float * l : lights) {
                const float dx = (u - l[0]) / l[2], dy = (v - l[1]) / l[3], d = sqrtf(dx * dx + dy * dy), a = d < 1 ? l[7] * (1 - d) * (1 - d) * (1 + 2 * d) : 0;
                for (int k = 0; k < 3; k++) p[k] += (l[4 + k] - p[k]) * a;
            }
            // A little noise, or the headset shows steps in it.
            const float grain = (Speck(x, y) - 0.5f) * 1.6f;
            for (int k = 0; k < 3; k++) made[4 * ((size_t)y * w + x) + (2 - k)] = (unsigned char)std::min(255.0f, std::max(0.0f, p[k] * 0.86f + grain + 0.5f));
        }
    }
    GdiFlush();
    memcpy(c.bits, made.data(), made.size());
}

// A see-through colour over what is there; `to` is how much of it is left at the right end.
void Over(Canvas & c, int x, int y, int w, int h, COLORREF colour, float a, float to = -1.0f) {
    GdiFlush();
    if (to < 0) to = a;
    const float rgb[3] = { (float)GetBValue(colour), (float)GetGValue(colour), (float)GetRValue(colour) };
    for (int j = std::max(0, y); j < std::min(c.height, y + h); j++) for (int i = std::max(0, x); i < std::min(c.width, x + w); i++) {
        unsigned char * p = c.bits + 4 * ((size_t)j * c.width + i);
        const float s = a + (to - a) * (float)(i - x) / (float)(w > 1 ? w - 1 : 1);
        for (int k = 0; k < 3; k++) p[k] = (unsigned char)((float)p[k] + (rgb[k] - (float)p[k]) * s + 0.5f);
    }
}
void Line(Canvas & c, int x, int y, int w) { Over(c, x, y, w, 1, kPure, 0.16f); }
void Edge(Canvas & c, int x, int y, int w, int h, COLORREF colour, float a, int thick = 2) {
    Over(c, x, y, w, thick, colour, a); Over(c, x, y + h - thick, w, thick, colour, a);
    Over(c, x, y + thick, thick, h - 2 * thick, colour, a); Over(c, x + w - thick, y + thick, thick, h - 2 * thick, colour, a);
}

// Straight strokes with smooth sides: arrows, the tick and the X.
void Stroke(Canvas & c, float ax, float ay, float bx, float by, float thick, COLORREF colour) {
    GdiFlush();
    const float rgb[3] = { (float)GetBValue(colour), (float)GetGValue(colour), (float)GetRValue(colour) }, dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, r = thick * 0.5f;
    for (int y = std::max(0, (int)(std::min(ay, by) - r - 1)); y < std::min(c.height, (int)(std::max(ay, by) + r + 2)); y++)
        for (int x = std::max(0, (int)(std::min(ax, bx) - r - 1)); x < std::min(c.width, (int)(std::max(ax, bx) + r + 2)); x++) {
            const float px = x + 0.5f - ax, py = y + 0.5f - ay, t = std::min(std::max((px * dx + py * dy) / l2, 0.0f), 1.0f), ex = px - dx * t, ey = py - dy * t;
            const float a = std::min(std::max(r - sqrtf(ex * ex + ey * ey) + 0.5f, 0.0f), 1.0f);
            unsigned char * p = c.bits + 4 * ((size_t)y * c.width + x);
            for (int k = 0; k < 3; k++) p[k] = (unsigned char)((float)p[k] + (rgb[k] - (float)p[k]) * a + 0.5f);
        }
}
void Arrow(Canvas & c, int x, int y, int side, float size, COLORREF colour) {
    const float o = (float)side * size * 0.5f;
    Stroke(c, x - o, y - size, x + o, (float)y, size * 0.36f, colour);
    Stroke(c, x + o, (float)y, x - o, y + size, size * 0.36f, colour);
}
void TickBox(Canvas & c, int x, int y, int size, bool on, bool hot) {
    if (!on) { Over(c, x, y, size, size, RGB(0, 0, 0), 0.25f); Edge(c, x, y, size, size, hot ? kPure : RGB(213, 219, 224), 1.0f, 3); return; }
    c.Fill(x, y, size, size, hot ? kPure : RGB(236, 240, 243));
    const float s = (float)size;
    Stroke(c, x + s * 0.22f, y + s * 0.52f, x + s * 0.42f, y + s * 0.72f, s * 0.13f, RGB(16, 32, 43));
    Stroke(c, x + s * 0.42f, y + s * 0.72f, x + s * 0.79f, y + s * 0.28f, s * 0.13f, RGB(16, 32, 43));
}

// What every sheet begins with: the ground, the bar with its name, and the X where there is one.
void Head(Canvas & c, const char * name, bool closes, bool closeHot) {
    using namespace AfxVrSettings;
    Ground(c);
    Over(c, 0, 0, c.width, kMenuBar, kBar, 0.96f);
    c.Text(name, kMenuMargin, 0, 700, kMenuBar, 50, DT_LEFT, kPure, false, Letters().caps);
    if (!closes) return;
    const int x = c.width - kMenuMargin - kMenuClose, m = kMenuClose / 2;
    if (closeHot) Over(c, x, 8, kMenuClose, kMenuBar - 16, kPure, 0.18f);
    Stroke(c, x + m - 13.0f, kMenuBar / 2 - 13.0f, x + m + 13.0f, kMenuBar / 2 + 13.0f, 4.5f, closeHot ? kPure : kInk);
    Stroke(c, x + m - 13.0f, kMenuBar / 2 + 13.0f, x + m + 13.0f, kMenuBar / 2 - 13.0f, 4.5f, closeHot ? kPure : kInk);
}
void Foot(Canvas & c, const std::string & text, COLORREF colour) {
    using namespace AfxVrSettings;
    Over(c, 0, kMenuFoot, c.width, c.height - kMenuFoot, kBar, 0.96f);
    int size = 27;
    while (size > 20 && c.Wide(text, size, false, Letters().plain) > c.width - 2 * kMenuMargin) size--;
    c.Text(text, kMenuMargin, kMenuFoot, c.width - 2 * kMenuMargin, c.height - kMenuFoot, size, DT_LEFT, colour, false, Letters().plain);
}
