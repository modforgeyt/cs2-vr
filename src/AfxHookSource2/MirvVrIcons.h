#pragma once

// CS2's own icons for the display in a match: line drawings (SVG) that lie in the installed
// game and are read while it runs, like the models of MirvVrModels.h. None of them is in this
// project or its downloads. What cannot be read is drawn as before, by the mod itself.
//
// Only what icons are made of: filled and stroked shapes, groups, and a few words of style. It
// is not a browser: no scripts, no links, no files, no text. Nothing in a file is trusted: every
// count, size and depth has an end, and a drawing that is not whole is not used.
//
// No game, no headset, no Windows. Tested in tests/test-icons.cpp.

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "MirvVrModels.h"

namespace MirvVrIcons {

// How much of each point is covered, and how bright what covers it is. White where CS2 paints
// it in the player's colour.
struct Icon {
    int w = 0, h = 0;
    std::vector<float> a, light;
    bool Is() const { return w > 0 && h > 0; }
};

namespace detail {

const size_t kMostBytes = 1u << 20, kMostPoints = 400000;
const int kDeepest = 48, kMostShapes = 4000;

struct Point { double x, y; };
struct Matrix {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Point Of(double x, double y) const { return { a * x + c * y + e, b * x + d * y + f }; }
};
inline Matrix Mul(const Matrix & m, const Matrix & n) {
    Matrix r;
    r.a = m.a * n.a + m.c * n.b; r.b = m.b * n.a + m.d * n.b;
    r.c = m.a * n.c + m.c * n.d; r.d = m.b * n.c + m.d * n.d;
    r.e = m.a * n.e + m.c * n.f + m.e; r.f = m.b * n.e + m.d * n.f + m.f;
    return r;
}

struct Paint { bool on = true; float light = 0.0f; };            // black unless it says otherwise
struct Look {
    Paint fill, stroke;
    double wide = 1.0, opacity = 1.0, fillOpacity = 1.0, strokeOpacity = 1.0;
    bool evenOdd = false, shown = true;
    Look() { stroke.on = false; }
};
struct Shape {
    std::vector<std::vector<Point>> lines;
    bool evenOdd = false;
    float light = 1.0f, a = 1.0f;
};

inline bool Space(char c) { return ' ' == c || '\t' == c || '\n' == c || '\r' == c || '\f' == c; }
inline bool Digit(char c) { return c >= '0' && c <= '9'; }

// Numbers one after another, as a path has them: "10-5.5.5e1". Not strtod, which goes by the
// language of the PC.
struct Numbers {
    const char * p, * end;
    Numbers(const std::string & s) : p(s.data()), end(s.data() + s.size()) {}
    Numbers(std::string && s) = delete;                 // it would be gone before its numbers are read
    Numbers(const char * from, const char * to) : p(from), end(to) {}
    void Skip() { while (p < end && (Space(*p) || ',' == *p)) p++; }
    bool Next(double & out) {
        Skip();
        const char * q = p;
        bool minus = false, any = false;
        if (q < end && ('-' == *q || '+' == *q)) minus = '-' == *q++;
        double v = 0, part = 0.1;
        for (; q < end && Digit(*q); q++) { v = v * 10 + (*q - '0'); any = true; }
        if (q < end && '.' == *q) for (q++; q < end && Digit(*q); q++) { v += (*q - '0') * part; part *= 0.1; any = true; }
        if (!any) return false;
        if (q + 1 < end && ('e' == *q || 'E' == *q)) {
            const char * r = q + 1;
            bool down = false;
            if ('-' == *r || '+' == *r) down = '-' == *r++;
            if (r < end && Digit(*r)) {
                int e = 0;
                for (; r < end && Digit(*r); r++) if (e < 100) e = e * 10 + (*r - '0');
                v *= pow(10.0, down ? -e : e);
                q = r;
            }
        }
        if (!(v < 1e7)) return false;
        p = q;
        out = minus ? -v : v;
        return true;
    }
    // The two marks of an arc, which may stand together: "01".
    bool Flag(bool & out) {
        Skip();
        if (p >= end || ('0' != *p && '1' != *p)) return false;
        out = '1' == *p++;
        return true;
    }
};
inline double Number(const std::string & s, double otherwise) { double v; Numbers n(s); return n.Next(v) ? v : otherwise; }

inline std::string Trim(const std::string & s) {
    size_t a = 0, b = s.size();
    while (a < b && Space(s[a])) a++;
    while (b > a && Space(s[b - 1])) b--;
    return s.substr(a, b - a);
}

inline Paint Colour(const std::string & said) {
    Paint p;
    const std::string s = Trim(said);
    const auto hex = [](char c) { return Digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    const auto bright = [](double r, double g, double b) { return (float)(std::min)((std::max)((0.30 * r + 0.59 * g + 0.11 * b) / 255.0, 0.0), 1.0); };
    p.light = 1.0f;                      // a blend, a name not known here: as if white
    if ("none" == s || "transparent" == s) p.on = false;
    else if ("black" == s) p.light = 0.0f;
    else if (!s.empty() && '#' == s[0]) {
        int v[8] = {}, n = 0;
        for (size_t i = 1; i < s.size() && n < 8; i++, n++) if ((v[n] = hex(s[i])) < 0) return p;
        if (n >= 6) p.light = bright(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5]);
        else if (n >= 3) p.light = bright(v[0] * 17, v[1] * 17, v[2] * 17);
    } else if (0 == s.compare(0, 3, "rgb")) {
        const size_t at = s.find('(');
        double v[3] = {};
        bool whole = std::string::npos != at;
        if (whole) { Numbers n(s.data() + at + 1, s.data() + s.size()); for (int i = 0; i < 3; i++) { whole = whole && n.Next(v[i]); if (whole && n.p < n.end && '%' == *n.p) { v[i] *= 2.55; n.p++; } } }
        if (whole) p.light = bright(v[0], v[1], v[2]);
    }
    return p;
}

inline void Say(Look & look, const std::string & name, const std::string & value) {
    const std::string v = Trim(value);
    if ("fill" == name) { if ("inherit" != v) look.fill = Colour(v); }
    else if ("stroke" == name) { if ("inherit" != v) look.stroke = Colour(v); }
    else if ("stroke-width" == name) look.wide = (std::max)(0.0, Number(v, look.wide));
    else if ("fill-rule" == name) look.evenOdd = "evenodd" == v;
    else if ("opacity" == name) look.opacity *= (std::min)((std::max)(Number(v, 1.0), 0.0), 1.0);
    else if ("fill-opacity" == name) look.fillOpacity = (std::min)((std::max)(Number(v, 1.0), 0.0), 1.0);
    else if ("stroke-opacity" == name) look.strokeOpacity = (std::min)((std::max)(Number(v, 1.0), 0.0), 1.0);
    else if ("display" == name && "none" == v) look.shown = false;
    else if ("visibility" == name) look.shown = "hidden" != v && "collapse" != v;
}
// "fill:#fff;stroke:none"
inline void SayAll(Look & look, const std::string & said) {
    for (size_t at = 0; at < said.size();) {
        size_t end = said.find(';', at);
        if (std::string::npos == end) end = said.size();
        const size_t colon = said.find(':', at);
        if (colon < end) {
            std::string value = said.substr(colon + 1, end - colon - 1);
            const size_t loud = value.find('!');
            if (std::string::npos != loud) value.resize(loud);
            Say(look, Trim(said.substr(at, colon - at)), value);
        }
        at = end + 1;
    }
}

inline Matrix Transform(const std::string & said) {
    Matrix all;
    for (size_t at = 0; at < said.size();) {
        const size_t open = said.find('(', at), close = said.find(')', at);
        if (std::string::npos == open || std::string::npos == close || close < open) break;
        size_t from = at;
        while (from < open && (Space(said[from]) || ',' == said[from])) from++;
        const std::string what = Trim(said.substr(from, open - from));
        Numbers n(said.data() + open + 1, said.data() + close);
        double v[6] = {};
        int count = 0;
        while (count < 6 && n.Next(v[count])) count++;
        const double r = v[0] * 3.14159265358979 / 180.0;
        Matrix m;
        if ("matrix" == what && 6 == count) { m.a = v[0]; m.b = v[1]; m.c = v[2]; m.d = v[3]; m.e = v[4]; m.f = v[5]; }
        else if ("translate" == what) { m.e = v[0]; m.f = v[1]; }
        else if ("scale" == what && count) { m.a = v[0]; m.d = count > 1 ? v[1] : v[0]; }
        else if ("rotate" == what) {
            m.a = cos(r); m.b = sin(r); m.c = -sin(r); m.d = cos(r);
            m.e = v[1] - m.a * v[1] - m.c * v[2]; m.f = v[2] - m.b * v[1] - m.d * v[2];
        }
        else if ("skewX" == what) m.c = tan(r);
        else if ("skewY" == what) m.b = tan(r);
        all = Mul(all, m);
        at = close + 1;
    }
    return all;
}

typedef std::vector<std::vector<Point>> Lines;

// A path in its own measure, its curves in short straight pieces.
struct Pen {
    Lines lines;
    std::vector<bool> closed;
    size_t points = 0;
    Point at = { 0, 0 }, start = { 0, 0 };
    bool open = false;
    void Move(Point p) { at = start = p; open = false; }
    void Line(Point p) {
        if (!open) { lines.push_back(std::vector<Point>(1, at)); closed.push_back(false); open = true; points++; }
        lines.back().push_back(p); points++;
        at = p;
    }
    void Curve(Point b, Point c, Point d) {
        const Point a = at;
        const int n = 14;
        for (int i = 1; i <= n; i++) {
            const double t = (double)i / n, u = 1 - t;
            Line({ u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x, u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y });
        }
    }
    void Bend(Point b, Point c) {
        const Point a = at;
        Curve({ a.x + (b.x - a.x) * 2 / 3, a.y + (b.y - a.y) * 2 / 3 }, { c.x + (b.x - c.x) * 2 / 3, c.y + (b.y - c.y) * 2 / 3 }, c);
    }
    void Arc(double rx, double ry, double turn, bool large, bool sweep, Point to) {
        const Point from = at;
        rx = fabs(rx); ry = fabs(ry);
        const double r = turn * 3.14159265358979 / 180.0, co = cos(r), si = sin(r);
        const double dx = (from.x - to.x) / 2, dy = (from.y - to.y) / 2, x = co * dx + si * dy, y = co * dy - si * dx;
        if (rx < 1e-9 || ry < 1e-9 || (0 == dx && 0 == dy)) { Line(to); return; }
        const double big = x * x / (rx * rx) + y * y / (ry * ry);
        if (big > 1) { rx *= sqrt(big); ry *= sqrt(big); }
        const double under = rx * rx * y * y + ry * ry * x * x;
        double k = sqrt((std::max)(0.0, (rx * rx * ry * ry - under) / under));
        if (large == sweep) k = -k;
        const double cx = k * rx * y / ry, cy = -k * ry * x / rx;
        const double mx = co * cx - si * cy + (from.x + to.x) / 2, my = si * cx + co * cy + (from.y + to.y) / 2;
        const double begin = atan2((y - cy) / ry, (x - cx) / rx);
        double sweepBy = atan2((-y - cy) / ry, (-x - cx) / rx) - begin;
        if (sweep && sweepBy < 0) sweepBy += 2 * 3.14159265358979;
        if (!sweep && sweepBy > 0) sweepBy -= 2 * 3.14159265358979;
        const int n = 2 + (int)(fabs(sweepBy) * 8);
        for (int i = 1; i < n; i++) {
            const double t = begin + sweepBy * i / n;
            Line({ mx + co * rx * cos(t) - si * ry * sin(t), my + si * rx * cos(t) + co * ry * sin(t) });
        }
        Line(to);
    }
    void Close() { if (open) { lines.back().push_back(start); closed.back() = true; points++; } at = start; open = false; }
};

// What it has drawn when something in it makes no sense counts, as in a browser.
inline void Path(const std::string & said, Pen & pen) {
    Numbers n(said);
    char how = 0, before = 0;
    Point hand = { 0, 0 };               // the last curve's second handle
    for (n.Skip(); n.p < n.end && pen.points < kMostPoints; n.Skip()) {
        const char c = *n.p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) { how = c; n.p++; }
        else if (!how || 'z' == how || 'Z' == how) return;
        const bool from = how >= 'a';
        const char kind = from ? (char)(how - 32) : how;
        const Point o = from ? pen.at : Point{ 0, 0 };
        double v[7] = {};
        const auto take = [&](int count) { for (int i = 0; i < count; i++) if (!n.Next(v[i])) return false; return true; };
        const auto pt = [&](int i) { return Point{ o.x + v[i], o.y + v[i + 1] }; };
        const bool cubic = 'C' == before || 'S' == before, square = 'Q' == before || 'T' == before;
        const Point back = { 2 * pen.at.x - hand.x, 2 * pen.at.y - hand.y };
        switch (kind) {
        case 'M': if (!take(2)) return; pen.Move(pt(0)); how = from ? 'l' : 'L'; break;
        case 'L': if (!take(2)) return; pen.Line(pt(0)); break;
        case 'H': if (!take(1)) return; pen.Line({ o.x + v[0], pen.at.y }); break;
        case 'V': if (!take(1)) return; pen.Line({ pen.at.x, o.y + v[0] }); break;
        case 'C': if (!take(6)) return; hand = pt(2); pen.Curve(pt(0), pt(2), pt(4)); break;
        case 'S': { if (!take(4)) return; const Point b = cubic ? back : pen.at; hand = pt(0); pen.Curve(b, pt(0), pt(2)); break; }
        case 'Q': if (!take(4)) return; hand = pt(0); pen.Bend(pt(0), pt(2)); break;
        case 'T': if (!take(2)) return; hand = square ? back : pen.at; pen.Bend(hand, pt(0)); break;
        case 'A': {
            bool large, sweep;
            if (!take(3) || !n.Flag(large) || !n.Flag(sweep)) return;
            const double rx = v[0], ry = v[1], turn = v[2];
            if (!take(2)) return;
            pen.Arc(rx, ry, turn, large, sweep, pt(0));
            break;
        }
        case 'Z': pen.Close(); break;
        default: return;
        }
        before = kind;
    }
}

struct Tag {
    std::string name;
    std::vector<std::pair<std::string, std::string>> said;
    bool ends = false, alone = false;
    std::string At(const char * what) const { for (const auto & s : said) if (s.first == what) return s.second; return std::string(); }
};

struct Reader {
    const char * p, * end;
    // Past the next of these letters.
    bool Past(const char * what) {
        const size_t n = strlen(what);
        for (; (size_t)(end - p) >= n; p++) if (0 == memcmp(p, what, n)) { p += n; return true; }
        p = end;
        return false;
    }
    bool Is(const char * what) const { const size_t n = strlen(what); return (size_t)(end - p) >= n && 0 == memcmp(p, what, n); }
    // The next tag. False at the end, or where it is no longer one.
    bool Next(Tag & t) {
        t = Tag();
        for (;;) {
            while (p < end && '<' != *p) p++;
            if (p >= end) return false;
            if (Is("<!--")) { if (!Past("-->")) return false; continue; }
            if (Is("<![CDATA[")) { if (!Past("]]>")) return false; continue; }
            if (Is("<?")) { if (!Past("?>")) return false; continue; }
            if (Is("<!")) {                 // with a list of its own in brackets, from a drawing program
                int deep = 0;
                for (; p < end; p++) { if ('[' == *p) deep++; else if (']' == *p) deep--; else if ('>' == *p && deep <= 0) break; }
                continue;
            }
            break;
        }
        p++;
        if (p < end && '/' == *p) { t.ends = true; p++; }
        while (p < end && !Space(*p) && '>' != *p && '/' != *p) t.name += *p++;
        if (t.name.size() > 60) return false;
        while (p < end) {
            while (p < end && Space(*p)) p++;
            if (p >= end) return false;
            if ('>' == *p) { p++; return true; }
            if ('/' == *p) { t.alone = true; p++; continue; }
            std::string name;
            while (p < end && !Space(*p) && '=' != *p && '>' != *p && '/' != *p) name += *p++;
            while (p < end && Space(*p)) p++;
            if (p >= end || '=' != *p) { if (name.empty()) return false; continue; }
            p++;
            while (p < end && Space(*p)) p++;
            if (p >= end || ('"' != *p && '\'' != *p)) return false;
            const char quote = *p++;
            const char * from = p;
            while (p < end && quote != *p) p++;
            if (p >= end || t.said.size() > 100) return false;
            t.said.push_back(std::make_pair(name, std::string(from, p)));
            p++;
        }
        return false;
    }
};

struct Rule { std::string who, what; };
inline void Rules(const std::string & text, std::vector<Rule> & out) {
    for (size_t at = 0; at < text.size() && out.size() < 500;) {
        const size_t open = text.find('{', at), close = std::string::npos == open ? open : text.find('}', open);
        if (std::string::npos == close) return;
        const std::string what = text.substr(open + 1, close - open - 1);
        for (size_t a = at; a < open;) {
            size_t b = (std::min)(text.find(',', a), open);
            std::string who = Trim(text.substr(a, b - a));
            const size_t note = who.rfind("*/");
            if (std::string::npos != note) who = Trim(who.substr(note + 2));
            if (who.size() > 9 && 0 == who.compare(0, 9, "<![CDATA[")) who = Trim(who.substr(9));
            out.push_back({ who, what });
            a = b + 1;
        }
        at = close + 1;
    }
}

inline bool Holds(const std::string & list, const std::string & word) {
    for (size_t at = 0; at < list.size();) {
        while (at < list.size() && Space(list[at])) at++;
        size_t end = at;
        while (end < list.size() && !Space(list[end])) end++;
        if (end - at == word.size() && 0 == list.compare(at, end - at, word)) return true;
        at = end;
    }
    return false;
}

// The outline of a line with a width: a box for each piece and a disc at each point, all the
// same way round, so that together they are one shape.
inline void Outline(const Lines & lines, double wide, Lines & out, size_t & points) {
    const double r = wide / 2;
    for (const auto & l : lines) for (size_t i = 0; i < l.size() && points < kMostPoints; i++) {
        std::vector<Point> disc;
        for (int k = 0; k < 10; k++) disc.push_back({ l[i].x + r * cos(k * 3.14159265358979 / 5), l[i].y + r * sin(k * 3.14159265358979 / 5) });
        points += 10;
        out.push_back(disc);
        if (!i) continue;
        const double dx = l[i].x - l[i - 1].x, dy = l[i].y - l[i - 1].y, n = sqrt(dx * dx + dy * dy);
        if (n < 1e-9) continue;
        const double sx = -dy / n * r, sy = dx / n * r;
        out.push_back({ { l[i - 1].x - sx, l[i - 1].y - sy }, { l[i].x - sx, l[i].y - sy }, { l[i].x + sx, l[i].y + sy }, { l[i - 1].x + sx, l[i - 1].y + sy } });
        points += 4;
    }
}

struct Drawing { std::vector<Shape> shapes; double x = 0, y = 0, w = 0, h = 0; };

inline bool Known(const std::string & name) { return "svg" == name || "g" == name || "a" == name || "switch" == name; }

inline bool Read(const char * text, size_t size, Drawing & out) {
    if (size > kMostBytes) return false;
    Reader r = { text, text + size };
    std::vector<Rule> rules;
    // Its styles first, wherever they stand.
    for (Tag t; r.Next(t);) if ("style" == t.name && !t.ends && !t.alone) {
        const char * from = r.p;
        if (!r.Past("</style")) return false;
        Rules(std::string(from, r.p), rules);
    }
    r.p = text;
    struct Level { std::string name; Look look; Matrix at; };
    std::vector<Level> levels;
    size_t points = 0;
    for (Tag t; r.Next(t);) {
        if (t.ends) {
            if (levels.empty() || levels.back().name != t.name) return false;
            levels.pop_back();
            if (levels.empty()) return out.w > 0 && out.h > 0;     // the whole of it was there
            continue;
        }
        if (levels.empty() && "svg" != t.name) return false;
        if (!levels.empty() && !Known(t.name) && !t.alone) {
            // A shape may have a title inside it. Anything else that is not a shape is left out,
            // with all that is in it.
            int deep = 1;
            for (Tag u; deep > 0;) { if (!r.Next(u)) return false; if (u.name == t.name && !u.alone) deep += u.ends ? -1 : 1; }
        }
        Level now;
        now.name = t.name;
        if (!levels.empty()) { now.look = levels.back().look; now.at = levels.back().at; }
        for (const auto & s : t.said) Say(now.look, s.first, s.second);
        const std::string classes = t.At("class"), id = t.At("id");
        for (const Rule & rule : rules) if (!rule.who.empty() && (rule.who == t.name || ('.' == rule.who[0] && Holds(classes, rule.who.substr(1))) || ('#' == rule.who[0] && id == rule.who.substr(1)))) SayAll(now.look, rule.what);
        SayAll(now.look, t.At("style"));
        now.at = Mul(now.at, Transform(t.At("transform")));
        if (Known(t.name)) {
            if (levels.empty()) {
                const std::string window = t.At("viewBox");
                Numbers box(window);
                if (!box.Next(out.x) || !box.Next(out.y) || !box.Next(out.w) || !box.Next(out.h)) { out.x = out.y = 0; out.w = Number(t.At("width"), 0); out.h = Number(t.At("height"), 0); }
                if (!(out.w > 0 && out.h > 0)) return false;
            }
            if (t.alone) { if (levels.empty()) return false; continue; }
            if ((int)levels.size() >= kDeepest) return false;
            levels.push_back(now);
            continue;
        }
        Pen pen;
        const auto at = [&t](const char * name) { return Number(t.At(name), 0.0); };
        if ("path" == t.name) Path(t.At("d"), pen);
        else if ("polygon" == t.name || "polyline" == t.name) {
            const std::string said = t.At("points");
            Numbers n(said);
            Point q;
            for (bool first = true; pen.points < kMostPoints && n.Next(q.x) && n.Next(q.y); first = false) { if (first) pen.Move(q); else pen.Line(q); }
            if ("polygon" == t.name) pen.Close();
        }
        else if ("line" == t.name) { pen.Move({ at("x1"), at("y1") }); pen.Line({ at("x2"), at("y2") }); }
        else if ("circle" == t.name || "ellipse" == t.name) {
            const double rx = "circle" == t.name ? at("r") : at("rx"), ry = "circle" == t.name ? at("r") : at("ry"), x = at("cx"), y = at("cy");
            if (rx > 0 && ry > 0) { pen.Move({ x - rx, y }); pen.Arc(rx, ry, 0, false, true, { x + rx, y }); pen.Arc(rx, ry, 0, false, true, { x - rx, y }); pen.Close(); }
        }
        else if ("rect" == t.name) {
            const double x = at("x"), y = at("y"), w = at("width"), h = at("height");
            double rx = Number(t.At("rx"), -1), ry = Number(t.At("ry"), -1);
            if (rx < 0) rx = ry;
            if (ry < 0) ry = rx;
            rx = (std::min)((std::max)(rx, 0.0), w / 2); ry = (std::min)((std::max)(ry, 0.0), h / 2);
            if (w > 0 && h > 0) {
                pen.Move({ x + rx, y }); pen.Line({ x + w - rx, y }); pen.Arc(rx, ry, 0, false, true, { x + w, y + ry });
                pen.Line({ x + w, y + h - ry }); pen.Arc(rx, ry, 0, false, true, { x + w - rx, y + h });
                pen.Line({ x + rx, y + h }); pen.Arc(rx, ry, 0, false, true, { x, y + h - ry });
                pen.Line({ x, y + ry }); pen.Arc(rx, ry, 0, false, true, { x + rx, y }); pen.Close();
            }
        }
        else continue;
        points += pen.points;
        if (points > kMostPoints || (int)out.shapes.size() > kMostShapes) return false;
        const Look & look = now.look;
        if (!look.shown || pen.lines.empty()) continue;
        for (int pass = 0; pass < 2; pass++) {
            const Paint & paint = pass ? look.stroke : look.fill;
            const double a = look.opacity * (pass ? look.strokeOpacity : look.fillOpacity);
            if (!paint.on || !(a > 0) || (pass && !(look.wide > 0))) continue;
            Shape s;
            if (pass) Outline(pen.lines, look.wide, s.lines, points); else s.lines = pen.lines;
            s.evenOdd = !pass && look.evenOdd;
            s.light = paint.light;
            s.a = (float)a;
            for (auto & l : s.lines) for (Point & q : l) {
                q = now.at.Of(q.x, q.y);
                if (!(fabs(q.x) < 1e7 && fabs(q.y) < 1e7)) return false;
            }
            out.shapes.push_back(std::move(s));
        }
    }
    return false;                        // it ends before it is over
}

// Fills one shape over what is there. `scale` and `left`, `top` bring it to the picture.
inline void Fill(const Shape & s, double left, double top, double scale, Icon & icon) {
    struct Edge { double x0, y0, x1, y1; int way; };
    const int fine = 6;                  // lines to a row
    std::vector<Edge> edges;
    for (const auto & l : s.lines) for (size_t i = 0, n = l.size(); i < n; i++) {
        const Point & a = l[i], & b = l[(i + 1) % n];
        Edge e = { (a.x - left) * scale, (a.y - top) * scale * fine, (b.x - left) * scale, (b.y - top) * scale * fine, 1 };
        if (e.y0 == e.y1) continue;
        if (e.y0 > e.y1) { std::swap(e.x0, e.x1); std::swap(e.y0, e.y1); e.way = -1; }
        if (e.y1 > 0 && e.y0 < icon.h * fine) edges.push_back(e);
    }
    std::sort(edges.begin(), edges.end(), [](const Edge & a, const Edge & b) { return a.y0 < b.y0; });
    std::vector<size_t> live;
    std::vector<std::pair<double, int>> cross;
    std::vector<float> row((size_t)icon.w);
    size_t next = 0;
    for (int y = 0; y < icon.h; y++) {
        std::fill(row.begin(), row.end(), 0.0f);
        bool any = false;
        for (int k = 0; k < fine; k++) {
            const double at = y * fine + k + 0.5;
            while (next < edges.size() && edges[next].y0 <= at) live.push_back(next++);
            cross.clear();
            for (size_t i = 0; i < live.size();) {
                const Edge & e = edges[live[i]];
                if (e.y1 <= at) { live[i] = live.back(); live.pop_back(); continue; }
                cross.push_back(std::make_pair(e.x0 + (e.x1 - e.x0) * (at - e.y0) / (e.y1 - e.y0), e.way));
                i++;
            }
            std::sort(cross.begin(), cross.end());
            int wound = 0;
            for (size_t i = 0; i + 1 < cross.size(); i++) {
                wound += cross[i].second;
                if (s.evenOdd ? !(i % 2 == 0) : !wound) continue;
                const double x0 = (std::max)(cross[i].first, 0.0), x1 = (std::min)(cross[i + 1].first, (double)icon.w);
                if (!(x1 > x0)) continue;
                any = true;
                for (int x = (int)x0; x < icon.w && x < x1; x++) row[(size_t)x] += (float)(((std::min)(x1, x + 1.0) - (std::max)(x0, (double)x)) / fine);
            }
        }
        if (any) for (int x = 0; x < icon.w; x++) if (row[(size_t)x] > 0) {
            const size_t i = (size_t)y * icon.w + x;
            const float a = (std::min)(row[(size_t)x], 1.0f) * s.a;
            const float all = a + icon.a[i] * (1 - a);
            if (all > 0) icon.light[i] = (s.light * a + icon.light[i] * icon.a[i] * (1 - a)) / all;
            icon.a[i] = all;
        }
    }
}

} // namespace detail

// The drawing as large as fits, without the empty edge round it. Not if there is nothing in it,
// or nothing but one full sheet.
inline bool Draw(const char * text, size_t size, int mostWide, int mostHigh, Icon & out) {
    using namespace detail;
    out = Icon();
    Drawing d;
    if (mostWide < 1 || mostHigh < 1 || mostWide > 2048 || mostHigh > 2048 || !Read(text, size, d) || d.shapes.empty()) return false;
    double lo[2] = { 1e9, 1e9 }, hi[2] = { -1e9, -1e9 };
    float bright = 0;
    for (const Shape & s : d.shapes) {
        bright = (std::max)(bright, s.light);
        for (const auto & l : s.lines) for (const Point & q : l) { lo[0] = (std::min)(lo[0], q.x); lo[1] = (std::min)(lo[1], q.y); hi[0] = (std::max)(hi[0], q.x); hi[1] = (std::max)(hi[1], q.y); }
    }
    // What lies outside its own window is not seen.
    lo[0] = (std::max)(lo[0], d.x); lo[1] = (std::max)(lo[1], d.y); hi[0] = (std::min)(hi[0], d.x + d.w); hi[1] = (std::min)(hi[1], d.y + d.h);
    const double w = hi[0] - lo[0], h = hi[1] - lo[1];
    if (!(w > 1e-6 && h > 1e-6)) return false;
    const double scale = (std::min)(mostWide / w, mostHigh / h);
    out.w = (std::min)(mostWide, (std::max)(1, (int)ceil(w * scale - 1e-6)));
    out.h = (std::min)(mostHigh, (std::max)(1, (int)ceil(h * scale - 1e-6)));
    out.a.assign((size_t)out.w * out.h, 0.0f);
    out.light.assign(out.a.size(), 0.0f);
    for (Shape & s : d.shapes) {
        // Drawn in black alone, it is a cut-out all the same.
        if (bright < 0.4f) s.light = 1.0f;
        Fill(s, lo[0], lo[1], scale, out);
    }
    double sum = 0;
    // A sheet in one tone; with holes or lines on it in another it is something.
    for (size_t i = 0; i < out.a.size(); i++) sum += out.a[i] * (std::max)(out.light[i], 0.05f);
    sum /= (double)out.a.size();
    if (sum < 0.0005 || sum > 0.985) { out = Icon(); return false; }
    return true;
}

// The words in one of CS2's files: a resource whose data are the drawing after a few of its own
// bytes.
inline bool Words(const MirvVrModels::Bytes & file, std::string & out) {
    size_t at, size;
    if (!MirvVrModels::ReadData(file, at, size)) return false;
    const char * const p = (const char *)file.data() + at, * const end = p + size, * const begin = "<svg";
    const char * const from = std::search(p, end, begin, begin + 4);
    if (from == end) return false;
    out.assign(from, end);
    return true;
}

const char * const kEquipment = "panorama/images/icons/equipment/", * const kHud = "panorama/images/hud/", * const kUi = "panorama/images/icons/ui/";

// The name of a weapon's icon, by CS2's own item number.
inline const char * NameOf(int item) {
    static const struct { int item; const char * name; } all[] = {
        { 1, "deagle" }, { 2, "elite" }, { 3, "fiveseven" }, { 4, "glock" }, { 7, "ak47" }, { 8, "aug" }, { 9, "awp" }, { 10, "famas" },
        { 11, "g3sg1" }, { 13, "galilar" }, { 14, "m249" }, { 16, "m4a1" }, { 17, "mac10" }, { 19, "p90" }, { 23, "mp5sd" }, { 24, "ump45" },
        { 25, "xm1014" }, { 26, "bizon" }, { 27, "mag7" }, { 28, "negev" }, { 29, "sawedoff" }, { 30, "tec9" }, { 31, "taser" }, { 32, "hkp2000" },
        { 33, "mp7" }, { 34, "mp9" }, { 35, "nova" }, { 36, "p250" }, { 38, "scar20" }, { 39, "sg556" }, { 40, "ssg08" }, { 41, "knifegg" }, { 42, "knife" },
        { 43, "flashbang" }, { 44, "hegrenade" }, { 45, "smokegrenade" }, { 46, "molotov" }, { 47, "decoy" }, { 48, "incgrenade" }, { 49, "c4" }, { 59, "knife_t" },
        { 60, "m4a1_silencer" }, { 61, "usp_silencer" }, { 63, "cz75a" }, { 64, "revolver" },
    };
    for (const auto & a : all) if (a.item == item) return a.name;
    return nullptr;
}

// The icons of one installed game. For one thread.
class Set {
public:
    // The folder with pak01_dir.vpk in it. An empty one for none of the game's.
    void Use(const std::string & folder) {
        if (m_Asked && folder == m_Folder) return;
        m_Asked = true;
        m_Folder = folder;
        m_Icons.clear();
        m_Package = MirvVrModels::Package();
        m_Open = !folder.empty() && m_Package.Open(folder + "/pak01_dir.vpk", { "panorama/images/icons/equipment", "panorama/images/icons/ui", "panorama/images/hud" }) && m_Package.Count() > 0;
        m_Read = m_Missed = 0;
    }
    bool Open() const { return m_Open; }
    int ReadSoFar() const { return m_Read; }
    int Missed() const { return m_Missed; }
    // "panorama/images/hud/armor", without its ending. An empty one if it cannot be had.
    const Icon & Of(const std::string & name) {
        static const Icon none;
        if (!m_Open) return none;
        const auto known = m_Icons.find(name);
        if (m_Icons.end() != known) return known->second;
        Icon & icon = m_Icons[name];
        MirvVrModels::Bytes file;
        std::string text;
        const std::string path = name + ".vsvg_c";
        if (m_Package.SizeOf(path) <= detail::kMostBytes && m_Package.Read(path, file) && Words(file, text) && Draw(text.data(), text.size(), 600, 240, icon)) m_Read++;
        else { icon = Icon(); m_Missed++; }
        return icon;
    }
    const Icon & OfItem(int item) { static const Icon none; const char * name = NameOf(item); return name ? Of(std::string(kEquipment) + name) : none; }
private:
    MirvVrModels::Package m_Package;
    std::map<std::string, Icon> m_Icons;
    std::string m_Folder;
    bool m_Asked = false, m_Open = false;
    int m_Read = 0, m_Missed = 0;
};

} // namespace MirvVrIcons
