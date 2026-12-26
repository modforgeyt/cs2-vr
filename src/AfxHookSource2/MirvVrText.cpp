#include "stdafx.h"

#include "MirvVrText.h"

#include <windows.h>
#include <string.h>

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

    void Fill(int x, int y, int w, int h, COLORREF colour) {
        RECT r = { x, y, x + w, y + h };
        HBRUSH brush = CreateSolidBrush(colour);
        if (brush) { FillRect(dc, &r, brush); DeleteObject(brush); }
    }

    void Text(const std::string & text, int x, int y, int w, int h, int size, UINT align, COLORREF colour, bool bold = false, const wchar_t * face = L"Segoe UI") {
        HFONT font = CreateFontW(-size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
        if (!font) return;
        HGDIOBJ old = SelectObject(dc, font);
        SetTextColor(dc, colour);
        wchar_t wide[256] = L"";
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 255);
        RECT r = { x, y, x + w, y + h };
        DrawTextW(dc, wide, -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        DeleteObject(font);
    }

    int Wide(const std::string & text, int size) {
        HFONT font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        if (!font) return 0;
        HGDIOBJ old = SelectObject(dc, font);
        wchar_t wide[256] = L"";
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 255);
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

const COLORREF kBack = RGB(24, 28, 34), kRow = RGB(36, 42, 51), kHot = RGB(66, 92, 130);
const COLORREF kText = RGB(236, 239, 243), kQuiet = RGB(160, 170, 182), kAccent = RGB(240, 176, 60);
// The VR menu, in the manner of CS2's own settings: dark blue, thin lines, light blue for
// what is chosen. CS2's typeface is in a sealed file, and Bahnschrift is Windows' nearest.
const COLORREF kSheet = RGB(20, 28, 39), kLine = RGB(48, 58, 72), kButton = RGB(40, 52, 68), kOver = RGB(58, 88, 116);
const COLORREF kChosen = RGB(130, 216, 255), kPlain = RGB(204, 204, 204);

} // namespace

bool DrawMenu(const MenuState & s, Picture & out) {
    using namespace AfxVrSettings;
    Canvas c(kMenuWidth, kMenuHeight);
    if (!c.bits) return false;
    const wchar_t * const face = L"Bahnschrift";

    c.Fill(0, 0, kMenuWidth, kMenuHeight, kSheet);
    c.Text("VR SETTINGS", kMenuMargin, 12, 600, 70, 44, DT_LEFT, kPlain, true, face);

    const int inner = kMenuWidth - 2 * kMenuMargin;
    c.Fill(kMenuMargin, kMenuTabTop + kMenuTabHeight - 2, inner, 2, kLine);
    for (int p = 0; p < kPageCount; p++) {
        int x = kMenuMargin + inner * p / kPageCount, next = kMenuMargin + inner * (p + 1) / kPageCount;
        if (p == s.hover.tab && p != s.page) c.Fill(x, kMenuTabTop, next - x, kMenuTabHeight - 2, kButton);
        if (p == s.page) c.Fill(x, kMenuTabTop + kMenuTabHeight - 6, next - x, 6, kChosen);
        std::string title = PageName(p);
        for (size_t i = 0; i < title.size(); i++) if (title[i] >= 'a' && title[i] <= 'z') title[i] -= 32;
        c.Text(title, x, kMenuTabTop, next - x, kMenuTabHeight - 6, 34, DT_CENTER, p == s.page ? kChosen : kPlain, true, face);
    }

    int index = 0;
    const int right = kMenuWidth - kMenuMargin;
    const std::vector<MenuRow> & rows = MenuRows();
    for (size_t i = 0; i < rows.size(); i++) {
        const MenuRow & row = rows[i];
        if (row.page != s.page) continue;
        const int y = kMenuRowTop + kMenuRowHeight * index++;
        const int h = kMenuRowHeight - 6;
        const bool hot = s.hover.item == row.item;
        if (!row.adjustable) {
            c.Fill(kMenuMargin, y, inner, h, hot ? kOver : kButton);
            c.Text(row.label, kMenuMargin, y, inner, h, 34, DT_CENTER, hot ? kText : kPlain, false, face);
            continue;
        }
        c.Fill(kMenuMargin, y + h + 2, inner, 1, kLine);
        c.Text(row.label, kMenuMargin + 16, y, right - 4 * kMenuButton - kMenuMargin - 24, h, 34, DT_LEFT, kPlain, false, face);
        c.Fill(right - 4 * kMenuButton, y, kMenuButton, h, hot && s.hover.direction < 0 ? kOver : kButton);
        c.Text("-", right - 4 * kMenuButton, y, kMenuButton, h, 44, DT_CENTER, kText, true, face);
        c.Text(ValueText(s.settings, row.item, s.currentRate), right - 3 * kMenuButton, y, 2 * kMenuButton, h, 30, DT_CENTER, kChosen, false, face);
        c.Fill(right - kMenuButton, y, kMenuButton, h, hot && s.hover.direction > 0 ? kOver : kButton);
        c.Text("+", right - kMenuButton, y, kMenuButton, h, 44, DT_CENTER, kText, true, face);
    }

    if (s.needsRestart) c.Text("Some changes start with the next launch.", kMenuMargin, 912, inner, 44, 30, DT_LEFT, kChosen, false, face);
    c.Text(s.status, kMenuMargin, 960, inner, 48, 28, DT_LEFT, kQuiet, false, face);
    c.Take(out, 255);
    return true;
}

bool DrawKeypad(const AfxVrBomb::Keypad & pad, bool wrong, Picture & out) {
    using namespace AfxVrBomb;
    Canvas c(kPadWidth, kPadHeight);
    if (!c.bits) return false;
    c.Fill(0, 0, kPadWidth, kPadHeight, RGB(46, 44, 38));
    c.Fill(15, 18, kPadWidth - 30, 112, RGB(10, 16, 10));
    const std::string shown = wrong ? "WRONG" : (pad.typed.empty() ? "-------" : pad.typed);
    c.Text(shown, 15, 18, kPadWidth - 30, 112, 62, DT_CENTER, wrong ? RGB(255, 80, 60) : (pad.right ? RGB(120, 255, 120) : RGB(240, 176, 60)), true);
    for (int i = 0; i < kKeys; i++) {
        const Key k = KeyAt(i);
        const bool lit = i == pad.under, down = i == pad.down;
        c.Fill(k.x + 4, k.y + 4, kKeyWidth - 8, kKeyHeight - 8, down ? kAccent : (lit ? kHot : RGB(82, 80, 72)));
        c.Text(std::string(1, k.what), k.x, k.y, kKeyWidth, kKeyHeight, 64, DT_CENTER, down ? RGB(20, 20, 20) : kText, true);
    }
    c.Take(out, 255);
    return true;
}

bool DrawNote(Picture & out) {
    Canvas c(kNoteWidth, kNoteHeight);
    if (!c.bits) return false;
    const wchar_t * const hand = L"Segoe Print";      // Windows' handwriting
    c.Fill(0, 0, kNoteWidth, kNoteHeight, RGB(255, 226, 92));
    c.Fill(0, 0, kNoteWidth, 46, RGB(240, 206, 70));   // where the glue is
    c.Text("Code", 0, 44, kNoteWidth, 76, 52, DT_CENTER, RGB(60, 56, 48), false, hand);
    c.Text(AfxVrBomb::Code(), 0, 118, kNoteWidth, 130, 92, DT_CENTER, RGB(30, 40, 110), true, hand);
    c.Take(out, 255);
    // The corner that has come loose, folded over.
    const int fold = 52;
    for (int y = kNoteHeight - fold; y < kNoteHeight; y++) for (int x = kNoteWidth - fold; x < kNoteWidth; x++) {
        unsigned char * p = &out.rgba[4 * ((size_t)y * kNoteWidth + x)];
        const bool gone = (x - (kNoteWidth - fold)) + (y - (kNoteHeight - fold)) >= fold;
        p[0] = gone ? 0 : 206; p[1] = gone ? 0 : 172; p[2] = gone ? 0 : 52; p[3] = gone ? 0 : 255;
    }
    return true;
}

bool DrawLine(const std::string & text, int width, int height, Picture & out) {
    Canvas c(width, height);
    if (!c.bits) return false;
    c.Fill(0, 0, width, height, RGB(12, 14, 18));
    // Smaller where it would not fit: a line without its end says nothing.
    int size = height * 6 / 10;
    while (size > height * 3 / 10 && c.Wide(text, size) > width - 24) size--;
    c.Text(text, 0, 0, width, height, size, DT_CENTER, kText);
    c.Take(out, 200);
    return true;
}

} // namespace MirvVrText
