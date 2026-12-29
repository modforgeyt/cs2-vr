#include "stdafx.h"

#include "MirvVrText.h"
#include "MirvVrIcons.h"

#include <windows.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <thread>
#include <vector>

// Windows has macros of these names.
#undef min
#undef max

#pragma comment(lib, "gdi32.lib")

namespace MirvVrText {
namespace {

// A memory bitmap to draw on, freed whatever happens.
struct Canvas {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ before = nullptr;
    unsigned char * bits = nullptr;
    int width, height;

    Canvas(int w, int h) : width(w), height(h) {
        dc = CreateCompatibleDC(nullptr);
        if (!dc) return;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;                 // top row first
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!bitmap) { bits = nullptr; return; }
        before = SelectObject(dc, bitmap);
        SetBkMode(dc, TRANSPARENT);
    }
    ~Canvas() {
        if (before) SelectObject(dc, before);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
    Canvas(const Canvas &) = delete;
    Canvas & operator=(const Canvas &) = delete;

    // CS2's capitals stand a little apart.
    static int Spaced(const wchar_t * face, int size) { return 0 == wcscmp(face, L"Vrmenu Caps") || 0 == wcscmp(face, L"Vrmenu Wide") ? (size + 20) / 40 : 0; }

    void Fill(int x, int y, int w, int h, COLORREF colour) {
        RECT r = { x, y, x + w, y + h };
        HBRUSH brush = CreateSolidBrush(colour);
        if (brush) { FillRect(dc, &r, brush); DeleteObject(brush); }
    }

    void Text(const std::string & text, int x, int y, int w, int h, int size, UINT align, COLORREF colour, bool bold = false, const wchar_t * face = L"Segoe UI") {
        HFONT font = CreateFontW(-size, 0, 0, 0, bold && 0 != wcsncmp(face, L"Vrmenu", 6) ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        if (!font) return;
        HGDIOBJ old = SelectObject(dc, font);
        SetTextColor(dc, colour);
        SetTextCharacterExtra(dc, Spaced(face, size));
        wchar_t wide[256] = L"";
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 255);
        RECT r = { x, y, x + w, y + h };
        DrawTextW(dc, wide, -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        DeleteObject(font);
    }

    int Wide(const std::string & text, int size, bool bold = false, const wchar_t * face = L"Segoe UI") {
        HFONT font = CreateFontW(-size, 0, 0, 0, bold && 0 != wcsncmp(face, L"Vrmenu", 6) ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        if (!font) return 0;
        HGDIOBJ old = SelectObject(dc, font);
        wchar_t wide[256] = L"";
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 255);
        SetTextCharacterExtra(dc, Spaced(face, size));
        SIZE extent = {};
        GetTextExtentPoint32W(dc, wide, (int)wcslen(wide), &extent);
        SelectObject(dc, old);
        DeleteObject(font);
        return (int)extent.cx;
    }

    // GDI writes blue, green, red and no alpha; the headset wants the other order and one.
    void Take(Picture & out, unsigned char alpha) {
        GdiFlush();
        out.width = width;
        out.height = height;
        out.rgba.resize((size_t)width * (size_t)height * 4);
        for (size_t i = 0; i < out.rgba.size(); i += 4) {
            out.rgba[i + 0] = (unsigned char)(bits[i + 2] * alpha / 255);
            out.rgba[i + 1] = (unsigned char)(bits[i + 1] * alpha / 255);
            out.rgba[i + 2] = (unsigned char)(bits[i + 0] * alpha / 255);
            out.rgba[i + 3] = alpha;
        }
    }
};

} // namespace

namespace {

// --- things that look as if they had been made: a height at each point, lit from above ---

float Soft(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
// How far outside a rectangle with round corners a point is; negative inside.
float FromBox(float x, float y, float cx, float cy, float hx, float hy, float r) {
    const float dx = fabsf(x - cx) - hx + r, dy = fabsf(y - cy) - hy + r, ox = std::max(dx, 0.0f), oy = std::max(dy, 0.0f);
    return sqrtf(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - r;
}
float Speck(int x, int y) { unsigned n = (unsigned)x * 374761393u + (unsigned)y * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return (float)((n ^ (n >> 16)) & 1023) / 1023.0f; }
float Blotch(float x, float y) {
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    const float fx = Soft(0, 1, x - (float)ix), fy = Soft(0, 1, y - (float)iy);
    return (Speck(ix, iy) * (1 - fx) + Speck(ix + 1, iy) * fx) * (1 - fy) + (Speck(ix, iy + 1) * (1 - fx) + Speck(ix + 1, iy + 1) * fx) * fy;
}

struct Relief {
    int w, h;
    std::vector<float> high, colour, gloss;              // colour: three to a point, 0 to 255
    Relief(int a, int b) : w(a), h(b), high((size_t)a * b, 0.0f), colour((size_t)a * b * 3, 0.0f), gloss((size_t)a * b, 0.0f) {}
    float At(int x, int y) const { x = std::min(std::max(x, 0), w - 1); y = std::min(std::max(y, 0), h - 1); return high[(size_t)y * w + x]; }
    void Shine(Picture & out) const {
        // What is lower than all round it gets less light.
        std::vector<float> wide = high, turn(high.size());
        const int reach = 9;
        for (int pass = 0; pass < 2; pass++) {
            for (int y = 0; y < h; y++) {
                float sum = 0;
                const auto get = [&](int x) { return wide[(size_t)std::min(std::max(x, 0), w - 1) + (size_t)y * w]; };
                for (int x = -reach; x <= reach; x++) sum += get(x);
                for (int x = 0; x < w; x++) { turn[(size_t)y * w + x] = sum / (2 * reach + 1); sum += get(x + reach + 1) - get(x - reach); }
            }
            for (int x = 0; x < w; x++) {
                float sum = 0;
                const auto get = [&](int y) { return turn[(size_t)std::min(std::max(y, 0), h - 1) * w + x]; };
                for (int y = -reach; y <= reach; y++) sum += get(y);
                for (int y = 0; y < h; y++) { wide[(size_t)y * w + x] = sum / (2 * reach + 1); sum += get(y + reach + 1) - get(y - reach); }
            }
        }
        out.width = w;
        out.height = h;
        out.rgba.resize((size_t)w * h * 4);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x;
            const float dx = 0.5f * (At(x + 1, y) - At(x - 1, y)), dy = 0.5f * (At(x, y + 1) - At(x, y - 1));
            const float n = 1.0f / sqrtf(dx * dx + dy * dy + 1), nx = -dx * n, ny = -dy * n, nz = n;
            const float lit = std::max(0.0f, nx * -0.36f + ny * -0.62f + nz * 0.70f);
            const float half = std::max(0.0f, nx * -0.195f + ny * -0.336f + nz * 0.921f);
            const float open = std::min(1.10f, std::max(0.42f, 1.0f + 0.075f * (high[i] - wide[i])));
            const float sharp = gloss[i], spark = sharp * powf(half, 8.0f + 60.0f * sharp) * 90.0f;
            for (int c = 0; c < 3; c++) out.rgba[4 * i + c] = (unsigned char)std::min(255.0f, std::max(0.0f, colour[3 * i + c] * (0.34f + 0.94f * lit) * open + spark));
            out.rgba[4 * i + 3] = 255;
        }
    }
    void Colour(size_t i, float r, float g, float b, float much) { colour[3 * i] += (r - colour[3 * i]) * much; colour[3 * i + 1] += (g - colour[3 * i + 1]) * much; colour[3 * i + 2] += (b - colour[3 * i + 2]) * much; }
};

// The board of the keypad with all its keys, none of them touched.
Picture MakeBoard() {
    Picture made;
    using namespace AfxVrBomb;
    Relief r(kPadWidth, kPadHeight);
    Canvas letters(kPadWidth, kPadHeight);
    if (letters.bits) {
        letters.Fill(0, 0, kPadWidth, kPadHeight, RGB(0, 0, 0));
        for (int i = 0; i < kKeys; i++) { const Key k = KeyAt(i); letters.Text(std::string(1, k.what), k.x, k.y - 2, kKeyWidth, kKeyHeight, 58, DT_CENTER, RGB(255, 255, 255), true); }
        GdiFlush();
    }
    for (int y = 0; y < kPadHeight; y++) for (int x = 0; x < kPadWidth; x++) {
        const size_t i = (size_t)y * kPadWidth + x;
        const float fx = (float)x + 0.5f, fy = (float)y + 0.5f, dirt = Blotch(fx / 46, fy / 46) * 0.6f + Blotch(fx / 13, fy / 13) * 0.4f, grain = Speck(x, y);
        // A steel plate painted black, its paint gone at the edges.
        const float rim = FromBox(fx, fy, kPadWidth * 0.5f, kPadHeight * 0.5f, kPadWidth * 0.5f - 1, kPadHeight * 0.5f - 1, 20);
        r.high[i] = 11 * Soft(0, -13, rim) + 0.25f * grain;
        const float base = 40 + 13 * dirt + 4 * grain, worn = Soft(-9, -1, rim + 12 * (dirt - 0.62f));
        r.Colour(i, base, base * 0.98f, base * 0.94f, 1);
        r.Colour(i, 146, 144, 138, worn * 0.8f);
        r.gloss[i] = 0.25f + 0.4f * worn;
        // The window of the display, let in.
        const float glass = FromBox(fx, fy, kPadWidth * 0.5f, 74, kPadWidth * 0.5f - 18, 53, 9);
        if (glass < 6) {
            r.high[i] -= 7 * Soft(4, -1, glass);
            if (glass < -1) { r.Colour(i, 21, 13, 10, 1); r.gloss[i] = 0.12f; r.high[i] = 4 - 0.05f * grain; }
        }
        // A screw in each corner by the display and by the last key.
        static const float screws[4][2] = { { 11, 12 }, { kPadWidth - 11, 12 }, { kPadWidth - 11, kPadHeight - 12 }, { 11, kPadHeight - 12 } };
        for (int k = 0; k < 4; k++) {
            const float sx = fx - screws[k][0], sy = fy - screws[k][1], d = sqrtf(sx * sx + sy * sy), a = 0.6f + 1.1f * (float)k;
            if (d > 9) continue;
            const float slot = fabsf(sx * sinf(a) - sy * cosf(a)), slot2 = fabsf(sx * cosf(a) + sy * sinf(a));
            r.high[i] = 11 + 3.2f * Soft(8, 4, d) - 2.8f * Soft(1.7f, 0.8f, std::min(slot, slot2)) * Soft(6.5f, 5.0f, d);
            r.Colour(i, 128, 126, 122, 1 - 0.4f * dirt);
            r.gloss[i] = 0.7f;
        }
        for (int k = 0; k < kKeys; k++) {
            const Key key = KeyAt(k);
            const float cx = (float)key.x + kKeyWidth * 0.5f, cy = (float)key.y + kKeyHeight * 0.5f, d = FromBox(fx, fy, cx, cy, kKeyWidth * 0.5f - 6, kKeyHeight * 0.5f - 6, 15);
            if (d > 5) continue;
            r.high[i] -= 6 * Soft(5, 1, d);                 // the hole it stands in
            if (d > 0) continue;
            // A rubber key, a little hollow in the middle, its top rubbed smooth.
            const float mx = (fx - cx) / (kKeyWidth * 0.5f), my = (fy - cy) / (kKeyHeight * 0.5f), hollow = std::max(0.0f, 1 - mx * mx - my * my);
            r.high[i] = 4 + 14 * Soft(0, -11, d) - 3.5f * hollow + 0.35f * grain;
            const float rub = hollow * (0.5f + 0.5f * dirt), kc = ('C' == key.what ? 0.0f : 1.0f);
            r.Colour(i, (kc > 0 ? 74 : 132) + 12 * rub + 5 * grain, (kc > 0 ? 74 : 44) + 12 * rub + 5 * grain, (kc > 0 ? 72 : 36) + 12 * rub + 5 * grain, 1);
            r.gloss[i] = 0.16f + 0.25f * rub;
            if (letters.bits) {
                const float ink = (float)letters.bits[4 * i + 1] / 255.0f;
                r.Colour(i, 232, 230, 220, ink * (0.97f - 0.35f * Soft(0.55f, 0.85f, dirt) * grain));
            }
        }
    }
    r.Shine(made);
    for (int y = 0; y < kPadHeight; y++) for (int x = 0; x < kPadWidth; x++) {
        const float there = Soft(1.5f, -0.5f, FromBox((float)x + 0.5f, (float)y + 0.5f, kPadWidth * 0.5f, kPadHeight * 0.5f, kPadWidth * 0.5f - 1, kPadHeight * 0.5f - 1, 16));
        unsigned char * p = &made.rgba[4 * ((size_t)y * kPadWidth + x)];
        for (int k = 0; k < 4; k++) p[k] = (unsigned char)((float)p[k] * there);
    }
    return made;
}
const Picture & Board() { static const Picture made = MakeBoard(); return made; }

// One figure of a display with seven bars, leaning a little. `bars`: the lowest bit is the top
// one, then clockwise, and the middle one last.
void Figure(Picture & out, float left, float top, float wide, float tall, int bars, const int lit[3], const int out_[3]) {
    const float t = wide * 0.115f;
    const float at[7][4] = { { 0.5f, 0, 0.5f, 0 }, { 1, 0.25f, 0, 0.25f }, { 1, 0.75f, 0, 0.25f }, { 0.5f, 1, 0.5f, 0 }, { 0, 0.75f, 0, 0.25f }, { 0, 0.25f, 0, 0.25f }, { 0.5f, 0.5f, 0.5f, 0 } };
    for (int y = std::max(0, (int)(top - 14)); y < std::min(out.height, (int)(top + tall + 14)); y++) for (int x = std::max(0, (int)(left - 14)); x < std::min(out.width, (int)(left + wide + 18)); x++) {
        const float fy = ((float)y + 0.5f - top), fx = (float)x + 0.5f - left - (tall * 0.5f - fy) * 0.09f;
        float close = 1e9f, closeLit = 1e9f;
        for (int k = 0; k < 7; k++) {
            const float cx = at[k][0] * wide, cy = at[k][1] * tall, hx = at[k][2] * wide, hy = at[k][3] * tall;
            const float dx = std::max(0.0f, fabsf(fx - cx) - std::max(0.0f, hx - t * 1.35f)), dy = std::max(0.0f, fabsf(fy - cy) - std::max(0.0f, hy - t * 1.35f)), d = dx + dy - t;      // pointed ends
            close = std::min(close, d);
            if (bars & (1 << k)) closeLit = std::min(closeLit, d);
        }
        unsigned char * p = &out.rgba[4 * ((size_t)y * out.width + x)];
        const float unlit = Soft(0.9f, -0.6f, close), on = Soft(0.9f, -0.6f, closeLit), glow = closeLit < 14 ? 0.30f * powf(1 - std::max(0.0f, closeLit) / 14, 2.0f) : 0.0f;
        for (int c = 0; c < 3; c++) {
            float v = p[c] + (out_[c] - p[c]) * unlit;
            v += (lit[c] - v) * std::max(on, glow);
            p[c] = (unsigned char)std::min(255.0f, std::max(0.0f, v));
        }
    }
}

} // namespace

bool DrawKeypad(const AfxVrBomb::Keypad & pad, bool wrong, Picture & out) {
    using namespace AfxVrBomb;
    out = Board();
    if (out.rgba.empty()) return false;
    static const int bars[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    static const int amber[3] = { 255, 176, 66 }, red[3] = { 255, 74, 48 }, green[3] = { 120, 255, 130 }, dark[3] = { 38, 24, 18 };
    // WRONG in seven bars is no word, so it says Error.
    static const int error[7] = { 0, 0x79, 0x50, 0x50, 0x5c, 0x50, 0 };
    for (int i = 0; i < 7; i++) {
        const int figure = wrong ? error[i] : (size_t)i < pad.typed.size() && pad.typed[(size_t)i] >= '0' && pad.typed[(size_t)i] <= '9' ? bars[pad.typed[(size_t)i] - '0'] : pad.typed.empty() ? 0x40 : 0;
        Figure(out, 40.0f + 45.0f * (float)i, 42, 27, 64, figure, wrong ? red : pad.right ? green : amber, dark);
    }
    for (int i = 0; i < kKeys; i++) {
        const bool lit = i == pad.under, down = i == pad.down;
        if (!lit && !down) continue;
        const Key k = KeyAt(i);
        for (int y = k.y; y < k.y + kKeyHeight; y++) for (int x = k.x; x < k.x + kKeyWidth && x < kPadWidth; x++) {
            const float d = FromBox((float)x + 0.5f, (float)y + 0.5f, (float)k.x + kKeyWidth * 0.5f, (float)k.y + kKeyHeight * 0.5f, kKeyWidth * 0.5f - 6, kKeyHeight * 0.5f - 6, 15);
            const float in = Soft(1, -1, d);
            unsigned char * p = &out.rgba[4 * ((size_t)y * kPadWidth + x)];
            const float add[3] = { down ? 120.0f : 10.0f, down ? 78.0f : 46.0f, down ? 10.0f : 84.0f };
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)std::min(255.0f, (float)p[c] + in * add[c] * (0.35f + 0.65f * (1 - (float)p[c] / 255.0f)));
        }
    }
    return true;
}

namespace {

bool MakeNote(Picture & out) {
    Canvas c(kNoteWidth, kNoteHeight);
    if (!c.bits) return false;
    const wchar_t * const hand = L"Segoe Print";      // Windows' handwriting
    c.Fill(0, 0, kNoteWidth, kNoteHeight, RGB(0, 0, 0));
    c.Text("Code", 0, 34, kNoteWidth, 76, 50, DT_CENTER, RGB(200, 200, 200), false, hand);
    c.Text(AfxVrBomb::Code(), 0, 112, kNoteWidth, 130, 92, DT_CENTER, RGB(255, 255, 255), true, hand);
    GdiFlush();
    Relief r(kNoteWidth, kNoteHeight);
    const float fold = 54;
    for (int y = 0; y < kNoteHeight; y++) for (int x = 0; x < kNoteWidth; x++) {
        const size_t i = (size_t)y * kNoteWidth + x;
        const float fx = (float)x, fy = (float)y, v = fy / kNoteHeight, u = fx / kNoteWidth;
        // Paper: flat where the glue is, then bending away from it, with a crease or two.
        const float corner = (fx - (kNoteWidth - fold)) + (fy - (kNoteHeight - fold)) - fold;
        r.high[i] = 34 * v * v * (0.8f + 0.4f * u) + 1.6f * Blotch(fx / 60, fy / 34) + 0.22f * Blotch(fx / 3, fy / 3) + 0.12f * Speck(x, y);
        const float crease = fabsf(fx * 0.30f + fy - 236 + 6 * Blotch(fx / 40, 3));
        r.high[i] -= 0.5f * Soft(4, 0, crease);
        const float tone = 1 - 0.07f * Blotch(fx / 90, fy / 90) - 0.03f * Speck(x, y);
        r.Colour(i, 236 * tone, 200 * tone, 74 * tone, 1);
        r.Colour(i, 214, 178, 60, 0.45f * Soft(52, 40, fy));
        const float ink = (float)c.bits[4 * i + 1] / 255.0f * (0.86f + 0.14f * Speck(x / 2, y / 2));
        r.Colour(i, 30, 38, 96, ink * 0.93f);
        // The corner that has come loose, folded over, and its shadow.
        if (corner < 0 && corner > -fold * 1.02f && fx > kNoteWidth - fold - 6 && fy > kNoteHeight - fold - 6) {
            const bool flap = fx >= kNoteWidth - fold && fy >= kNoteHeight - fold;
            if (flap) { r.high[i] += 5 + 4 * Soft(-fold, 0, corner); const float t = 0.80f + 0.20f * Soft(-6, -fold, corner); r.Colour(i, 246 * t, 218 * t, 116 * t, 1); }
            else r.Colour(i, 140, 112, 30, 0.55f);
        }
    }
    r.Shine(out);
    for (int y = 0; y < kNoteHeight; y++) for (int x = 0; x < kNoteWidth; x++) {
        const float corner = ((float)x - (kNoteWidth - fold)) + ((float)y - (kNoteHeight - fold)) - fold, edge = std::min(std::min((float)x, (float)(kNoteWidth - 1 - x)), std::min((float)y, (float)(kNoteHeight - 1 - y)));
        const float there = std::min(Soft(1, -1, corner), Soft(-0.5f, 1.5f, edge));
        unsigned char * p = &out.rgba[4 * ((size_t)y * kNoteWidth + x)];
        for (int k = 0; k < 4; k++) p[k] = (unsigned char)((float)p[k] * there);
    }
    return true;
}
const Picture & Note() { static const Picture made = [] { Picture p; MakeNote(p); return p; }(); return made; }

} // namespace

bool DrawNote(Picture & out) {
    out = Note();
    return !out.rgba.empty();
}

// Neither may keep a frame waiting when it is first wanted, so they are made ahead of that.
void Prepare() { static bool once = false; if (!once) { once = true; std::thread([] { Board(); Note(); }).detach(); } }

namespace {
#include "MirvVrTextLook.inl"
}

bool DrawMeasure(const MenuState & s, Picture & out);

bool DrawMenu(const MenuState & s, Picture & out) {
    using namespace AfxVrSettings;
    if (s.measuring) return DrawMeasure(s, out);
    Canvas c(kMenuWidth, kMenuHeight);
    if (!c.bits) return false;
    const Faces & face = Letters();
    Head(c, "VR SETTINGS", true, kItemClose == s.hover.item);
    Over(c, 0, kMenuTabTop, kMenuWidth, kMenuTabHeight, RGB(10, 18, 24), 0.80f);
    for (int p = 0; p < kPageCount; p++) {
        const Tab t = TabAt(p);
        if (p == s.page) c.Fill(t.x, kMenuTabTop + 11, t.w, kMenuTabHeight - 22, kBlue);
        else if (p == s.hover.tab) Over(c, t.x, kMenuTabTop + 11, t.w, kMenuTabHeight - 22, kPure, 0.12f);
        c.Text(Capitals(PageName(p)), t.x, kMenuTabTop, t.w, kMenuTabHeight, 27, DT_CENTER, p == s.page ? kPale : p == s.hover.tab ? kPure : RGB(217, 222, 226), false, face.wide);
    }

    int index = 0;
    const int right = kMenuWidth - kMenuMargin, inner = kMenuWidth - 2 * kMenuMargin;
    const std::vector<MenuRow> & rows = MenuRows();
    for (size_t i = 0; i < rows.size(); i++) {
        const MenuRow & row = rows[i];
        if (row.page != s.page) continue;
        const int h = RowHeight(s.page), y = kMenuRowTop + h * index++, middle = y + h / 2;
        const bool hot = s.hover.item == row.item;
        const int size = h < 50 ? 27 : 30, value = h < 50 ? 32 : 36;
        if (!row.adjustable) {
            Over(c, kMenuMargin, y + 4, inner, h - 8, kPure, hot ? 0.24f : 0.11f);
            c.Text(Capitals(row.label), kMenuMargin, y, inner, h, value, DT_CENTER, hot ? kPure : kInk, false, face.caps);
            continue;
        }
        if (hot) { Over(c, kMenuMargin, y, inner / 2, h, kPure, 0.0f, 0.10f); Over(c, kMenuMargin + inner / 2, y, inner - inner / 2, h, kPure, 0.10f, 0.10f); }
        Line(c, kMenuMargin, y + h - 1, inner);
        c.Text(row.label, kMenuMargin + 8, y, right - 4 * kMenuButton - kMenuMargin - 16, h, size, DT_LEFT, hot ? kPure : kInk, false, hot ? face.strong : face.plain);
        if (IsSwitch(row.item)) { TickBox(c, right - kMenuButton / 2 - 17, middle - 17, 34, IsOn(s.settings, row.item), hot); continue; }
        // An arrow at each side of the value, and a bar under a number that has two ends.
        for (int way = -1; way <= 1; way += 2) {
            const int x = way < 0 ? right - 4 * kMenuButton : right - kMenuButton;
            const bool now = hot && s.hover.direction == way;
            if (now) Over(c, x, y + 3, kMenuButton, h - 6, kBlue, 0.95f);
            Arrow(c, x + kMenuButton / 2, middle, way, 11, now ? kPure : RGB(217, 222, 226));
        }
        const float along = Along(s.settings, row.item);
        const int x = right - 3 * kMenuButton, w = 2 * kMenuButton, up = along < 0 ? 0 : 7;
        std::string says = Capitals(ValueText(s.settings, row.item, s.currentRate));
        int fit = value;
        while (fit > 22 && c.Wide(says, fit, false, face.caps) > w - 4) fit--;
        c.Text(says, x, y - up, w, h, fit, DT_CENTER, kPure, false, face.caps);
        if (along >= 0) {
            const int from = x + 16, wide = w - 32, at = from + (int)((float)wide * std::min(along, 1.0f)), low = y + h - 15;
            Over(c, from, low, wide, 5, kPure, 0.25f);
            Over(c, from, low, at - from, 5, kPure, 0.80f);
            c.Fill(at - 7, low - 3, 14, 11, kPure);
        }
    }

    if (kPageButtons == s.page) {
        // What every button does, from the list that the test checks.
        using namespace AfxVrControls;
        int count = 0;
        const Binding * all = Bindings(count);
        for (int hand = 0; hand < 2; hand++) {
            const int x = kMenuMargin + hand * (inner / 2 + 14), w = inner / 2 - 14;
            c.Text(hand ? "RIGHT HAND" : "LEFT HAND", x, kMenuRowTop - 8, w, 48, 36, DT_LEFT, kPale, false, face.caps);
            int row = 0;
            for (int i = 0; i < count; i++) {
                if (all[i].hand != hand || (AfxVrControls::kMenu == all[i].input && !s.menuButton)) continue;
                // With the belt off a few do something else.
                if (all[i].when == (unsigned)(s.settings.belt ? kBeltOff : kPlaying)) continue;
                if (kPair == all[i].when && s.settings.onePull) continue;
                const int y = kMenuRowTop + 42 + 63 * row++;
                std::string name = InputName(hand, all[i].input, s.index);
                if (UseName(all[i].use)[0]) name += std::string(", ") + UseName(all[i].use);
                Line(c, x, y, w);
                c.Text(Capitals(name), x, y + 5, w, 22, 20, DT_LEFT, kHead, false, face.wide);
                c.Text(all[i].does, x, y + 26, w, 34, 26, DT_LEFT, kInk, false, face.plain);
            }
        }
    }
    if (s.needsRestart) Foot(c, "Some changes start with the next launch.", kWarn);
    else Foot(c, s.status, kSoft);
    c.Take(out, kSheetAlpha);
    return true;
}

#include "MirvVrTextHud.inl"

bool DrawSign(const SignState & s, Picture & out) {
    using namespace AfxVrStage;
    Canvas c(kSignWidth, kSignHeight);
    if (!c.bits) return false;
    const Faces & face = Letters();
    // CS2's own two colors, and the same two a good deal darker.
    const COLORREF light[2] = { RGB(226, 184, 95), RGB(143, 185, 234) }, back[2] = { RGB(66, 52, 24), RGB(28, 48, 74) }, over[2] = { RGB(120, 92, 36), RGB(50, 88, 134) };
    Ground(c);
    Over(c, 0, 0, kSignWidth, 84, kBar, 0.96f);
    const char * const says[] = { "Point at one of them and pull the trigger", "One moment...", "Still here? That side may be full" };
    c.Text("PICK YOUR SIDE", 40, 0, 420, 84, 50, DT_LEFT, kPure, false, face.caps);
    c.Text(says[s.says], 400, 0, kSignWidth - 440, 84, 27, DT_RIGHT, SignState::kRefused == s.says ? kWarn : kSoft, false, face.plain);
    for (int i = 0; i < 4; i++) {
        const Box b = SignBox(i, s.ctOnTheLeft);
        const bool hot = b.is == s.over;
        if (i > 1) {
            Over(c, b.x, b.y, b.w, b.h, kPure, hot ? 0.24f : 0.11f);
            c.Text(kAuto == b.is ? "LET CS2 PICK" : "JUST WATCH", b.x, b.y, b.w, b.h, 38, DT_CENTER, hot ? kPure : kInk, false, face.caps);
            continue;
        }
        const int side = kCt == b.is;
        Over(c, b.x, b.y, b.w, b.h, hot ? over[side] : back[side], 0.92f);
        c.Fill(b.x, b.y + b.h - 5, b.w, 5, light[side]);
        if (hot) Edge(c, b.x, b.y, b.w, b.h, light[side], 1.0f, 3);
        c.Text(side ? "COUNTER-TERRORISTS" : "TERRORISTS", b.x, b.y + 10, b.w, 66, 46, DT_CENTER, hot ? kPure : light[side], false, face.caps);
        const int n = s.count[side];
        c.Text(0 == n ? std::string("nobody yet") : 1 == n ? std::string("1 player") : std::to_string(n) + " players", b.x, b.y + 74, b.w, 40, 27, DT_CENTER, hot ? kPure : kInk, false, face.plain);
    }
    c.Take(out, kSheetAlpha);
    return true;
}

bool DrawRange(const AfxVrRange::Score & s, Picture & out) {
    using namespace AfxVrRange;
    const int w = kScorePixelsWide, h = kScorePixelsHigh;
    Canvas c(w, h);
    if (!c.bits) return false;
    const Faces & face = Letters();
    // Not the menus' ground: that one is kept for one size at a time, on another thread.
    c.Fill(0, 0, w, h, RGB(17, 25, 33));
    Over(c, 0, 0, w, 78, kBar, 1.0f);
    c.Fill(0, 78, w, 3, kTick);
    c.Text("PRACTICE RANGE", 36, 0, 520, 78, 52, DT_LEFT, kPure, false, face.caps);
    const bool busy = kRunning == s.state || kCounting == s.state;
    c.Text(NextInWords(s), 560, 0, w - 596, 78, 40, DT_RIGHT, busy ? RGB(126, 226, 150) : kPale, false, face.plain);
    const int all = s.hits + s.misses;
    const struct { const char * name; std::string says; COLORREF colour; } cells[6] = {
        { "HITS", std::to_string(s.hits), kPure }, { "MISSES", std::to_string(s.misses), kPure },
        { "HIT RATE", all ? std::to_string((int)(100.0f * (float)s.hits / (float)all + 0.5f)) + "%" : std::string("-"), kPure }, { "POINTS", std::to_string(s.points), kPure },
        { "TIME", s.time > 0.0f || kRunning == s.state ? Clock(s.time) : std::string("-"), kRunning == s.state ? RGB(126, 226, 150) : kPure },
        { "BEST", s.best > 0.0f ? Clock(s.best) : std::string("-"), s.newBest && kDone == s.state ? RGB(255, 206, 92) : kPure },
    };
    const int each = (w - 72) / 6;
    for (int i = 0; i < 6; i++) {
        const int x = 36 + i * each;
        if (i) Over(c, x - 8, 112, 2, 178, kPure, 4 == i ? 0.45f : 0.16f);
        c.Text(cells[i].name, x + 8, 100, each - 24, 46, 32, DT_CENTER, kHead, false, face.wide);
        int size = 118;
        while (size > 50 && c.Wide(cells[i].says, size, false, face.caps) > each - 28) size -= 4;
        c.Text(cells[i].says, x + 8, 146, each - 24, 146, size, DT_CENTER, cells[i].colour, false, face.caps);
    }
    Over(c, 0, 310, w, h - 310, kBar, 1.0f);
    c.Text("LAST SHOT", 36, 310, 220, h - 310, 32, DT_LEFT, kHead, false, face.wide);
    c.Text(LastInWords(s), 250, 310, w - 286, h - 310, 38, DT_LEFT, -1 == s.lastTarget ? kWarn : kInk, false, face.plain);
    if (s.wrong && kFree != s.state) c.Text(std::to_string(s.wrong) + (1 == s.wrong ? " shot" : " shots") + " off the lit one", w - 560, 310, 524, h - 310, 34, DT_RIGHT, kSoft, false, face.plain);
    c.Take(out, 255);
    return true;
}

bool DrawLine(const std::string & text, int width, int height, Picture & out) {
    Canvas c(width, height);
    if (!c.bits) return false;
    // As CS2 puts up its own messages: dark, with a light line at both ends.
    const wchar_t * const face = Letters().strong;
    c.Fill(0, 0, width, height, RGB(9, 15, 20));
    const int edge = std::max(2, width / 260);
    // Smaller where it would not fit: a line without its end says nothing.
    int size = height * 6 / 10;
    while (size > height * 3 / 10 && c.Wide(text, size, false, face) > width - 24 - 2 * edge) size--;
    c.Text(text, 0, 0, width, height, size, DT_CENTER, kInk, false, face);
    c.Fill(0, 0, edge, height, kTick);
    c.Fill(width - edge, 0, edge, height, kTick);
    c.Take(out, 214);
    return true;
}

} // namespace MirvVrText
