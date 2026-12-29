#include "MirvVrGear.h"
#include "MirvVrHandMesh.h"
#include "MirvVrRange.h"

#include <math.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <map>
#include <unordered_map>

namespace MirvVrGear {
namespace {

const float kPi = 3.14159265f;

struct V3 {
    float x, y, z;
    V3() : x(0), y(0), z(0) {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(const V3 & o) const { return V3(x + o.x, y + o.y, z + o.z); }
    V3 operator-(const V3 & o) const { return V3(x - o.x, y - o.y, z - o.z); }
    V3 operator*(float s) const { return V3(x * s, y * s, z * s); }
};
float Dot(const V3 & a, const V3 & b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(const V3 & a, const V3 & b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
float Length(const V3 & a) { return sqrtf(Dot(a, a)); }
V3 Unit(const V3 & a) { const float n = Length(a); return n > 1e-12f ? a * (1.0f / n) : V3(0, 1, 0); }
V3 Mix(const V3 & a, const V3 & b, float t) { return a + (b - a) * t; }

struct V2 { float x, y; V2() : x(0), y(0) {} V2(float a, float b) : x(a), y(b) {} };

// Where a thing being built stands.
struct Place {
    V3 at, right, up, back;
    Place() : right(1, 0, 0), up(0, 1, 0), back(0, 0, 1) {}
    V3 Do(const V3 & p) const { return at + right * p.x + up * p.y + back * p.z; }
    V3 Turn(const V3 & p) const { return right * p.x + up * p.y + back * p.z; }
    Place Then(const Place & in) const { Place o; o.at = Do(in.at); o.right = Turn(in.right); o.up = Turn(in.up); o.back = Turn(in.back); return o; }
};
Place Shift(float x, float y, float z) { Place p; p.at = V3(x, y, z); return p; }
Place About(int axis, float degrees) {
    const float c = cosf(degrees * kPi / 180), s = sinf(degrees * kPi / 180);
    Place p;
    if (0 == axis) { p.up = V3(0, c, s); p.back = V3(0, -s, c); }
    else if (1 == axis) { p.right = V3(c, 0, -s); p.back = V3(s, 0, c); }
    else { p.right = V3(c, s, 0); p.up = V3(-s, c, 0); }
    return p;
}
Place Of(const Frame & f) { Place p; p.at = V3(f.at[0], f.at[1], f.at[2]); p.right = V3(f.right[0], f.right[1], f.right[2]); p.up = V3(f.up[0], f.up[1], f.up[2]); p.back = V3(f.back[0], f.back[1], f.back[2]); return p; }

// How much of each stuff one repeat of its picture covers.
const float kRepeat[kStuffCount] = { 0.12f, 0.06f, 0.040f, 0.032f, 0.075f, 0.040f, 0.08f, 0.16f, 0.08f, 0.030f, 0.10f, 0.10f, 0.08f, 0.08f, 0.045f, 0.050f, 0.10f };

struct Corner { V3 at; V2 uv; float wear; };
struct Triangle { Corner c[3]; int stuff; uint32_t tint; float glow; float smooth; int part; };

// What a gun says of itself while it is made: where a hand goes on it, forward and up of its bore.
struct Marks {
    bool grip = false, front = false;
    V2 gripAt, trigger;                  // the middle of a hand round it, and the finger on the trigger
    float gripHalf = 0.0145f;
    float front0 = 0, front1 = 0, frontLow = 0, frontHigh = 0;      // what the other hand holds
};

struct Pen {
    std::vector<Triangle> & out;
    Marks * marks = nullptr;
    Place place;
    int stuff = kSteel;
    uint32_t tint = 0xffffff;
    float glow = 0.0f;
    float smooth = 50.0f;                // corners sharper than this stay sharp
    int part = 0;                        // of a body
    explicit Pen(std::vector<Triangle> & o) : out(o) {}

    Pen In(const Place & p) const { Pen q(*this); q.place = place.Then(p); return q; }
    Pen With(int s, uint32_t t = 0xffffff) const { Pen q(*this); q.stuff = s; q.tint = t; return q; }
    Pen As(int p) const { Pen q(*this); q.part = p; return q; }
    void Front(float f0, float f1, float low, float high) const { if (marks) { marks->front = true; marks->front0 = f0; marks->front1 = f1; marks->frontLow = low; marks->frontHigh = high; } }
    Pen & operator=(const Pen &) = delete;

    void Tri(const Corner & a, const Corner & b, const Corner & c) const {
        Triangle t = { { a, b, c }, stuff, tint, glow, smooth, part };
        for (int i = 0; i < 3; i++) t.c[i].at = place.Do(t.c[i].at);
        if (Length(Cross(t.c[1].at - t.c[0].at, t.c[2].at - t.c[0].at)) > 2e-8f) out.push_back(t);       // a sliver has no side to light
    }
    void Quad(const Corner & a, const Corner & b, const Corner & c, const Corner & d) const { Tri(a, b, c); Tri(a, c, d); }

    // Turns what was added since `from` inside out if it is that way now.
    struct Whole {
        std::vector<Triangle> & out;
        size_t from;
        explicit Whole(std::vector<Triangle> & o) : out(o), from(o.size()) {}
        ~Whole() {
            if (from >= out.size()) return;
            const V3 o = out[from].c[0].at;
            float inside = 0;
            for (size_t i = from; i < out.size(); i++) inside += Dot(out[i].c[0].at - o, Cross(out[i].c[1].at - o, out[i].c[2].at - o));
            if (inside < 0) for (size_t i = from; i < out.size(); i++) std::swap(out[i].c[1], out[i].c[2]);
        }
    };

    // A sheet of points, `across` wide, joined up.
    void Sheet(const std::vector<Corner> & p, int across, bool closed) const {
        const int rows = (int)p.size() / across;
        for (int r = 0; r + 1 < rows; r++) for (int i = 0; i + 1 < across + (closed ? 1 : 0); i++) {
            const int j = (i + 1) % across;
            Corner a = p[(size_t)(r * across + i)], b = p[(size_t)(r * across + j)], c = p[(size_t)((r + 1) * across + j)], d = p[(size_t)((r + 1) * across + i)];
            if (closed && 0 == j) { const float turn = 2 * a.uv.x - p[(size_t)(r * across + i - 1)].uv.x; b.uv.x = c.uv.x = turn; }
            Quad(a, b, c, d);
        }
    }

    // A box with rounded edges. `cuts` lets it be bent afterwards.
    void Box(float cx, float cy, float cz, float hx, float hy, float hz, float r, int cuts = 1, int round = 2) const {
        const Whole whole(out);
        const float h[3] = { hx, hy, hz }, mid[3] = { cx, cy, cz };
        r = std::min(r, 0.999f * std::min(hx, std::min(hy, hz)));
        for (int axis = 0; axis < 3; axis++) for (int side = -1; side <= 1; side += 2) {
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            const auto line = [&](float half) {
                std::vector<V2> o;                               // where on the flat part, and the angle
                for (int k = 0; k <= round; k++) o.push_back(V2(-(half - r), -45.0f + 45.0f * (float)k / (float)round));
                for (int k = 1; k < cuts; k++) o.push_back(V2(-(half - r) + 2 * (half - r) * (float)k / (float)cuts, 0));
                for (int k = 0; k <= round; k++) o.push_back(V2(half - r, 45.0f * (float)k / (float)round));
                return o;
            };
            const std::vector<V2> us = line(h[u]), vs = line(h[v]);
            std::vector<Corner> sheet;
            for (size_t j = 0; j < vs.size(); j++) for (size_t i = 0; i < us.size(); i++) {
                const float a = tanf(us[i].y * kPi / 180), b = tanf(vs[j].y * kPi / 180), n = r / sqrtf(a * a + b * b + 1);
                float p[3];
                p[axis] = mid[axis] + (float)side * (h[axis] - r + n);
                p[u] = mid[u] + us[i].x + a * n;
                p[v] = mid[v] + vs[j].x + b * n;
                Corner c;
                c.at = V3(p[0], p[1], p[2]);
                c.uv = V2(p[u], p[v]);
                c.wear = std::max(fabsf(us[i].y), fabsf(vs[j].y)) / 45.0f;
                sheet.push_back(c);
            }
            if (side < 0) for (size_t j = 0; j < vs.size(); j++) std::reverse(sheet.begin() + (long)(j * us.size()), sheet.begin() + (long)((j + 1) * us.size()));
            Sheet(sheet, (int)us.size(), false);
        }
    }

    // Turned on a lathe: radius and height, from the bottom up, about y. Sharp corners stay so.
    void Lathe(const std::vector<V2> & line, int sides = 24, float worn = 0.0f) const {
        const Whole whole(out);
        std::vector<Corner> sheet;
        float run = 0.0f;
        for (size_t k = 0; k < line.size(); k++) {
            const size_t r = line.size() - 1 - k;                // from the top down, so that it faces out
            if (k) run += sqrtf((line[r].x - line[r + 1].x) * (line[r].x - line[r + 1].x) + (line[r].y - line[r + 1].y) * (line[r].y - line[r + 1].y));
            float around = 0.0f;
            for (size_t i = 0; i < line.size(); i++) around = std::max(around, line[i].x);
            for (int i = 0; i < sides; i++) {
                const float a = -2 * kPi * (float)i / (float)sides;
                Corner c;
                c.at = V3(cosf(a) * line[r].x, line[r].y, sinf(a) * line[r].x);
                c.uv = V2(2 * kPi * around * (float)i / (float)sides, run);
                c.wear = worn;
                sheet.push_back(c);
            }
        }
        Sheet(sheet, sides, true);
    }
    void Rod(const V3 & a, const V3 & b, float r, int sides = 14, float edge = 0.0f) const {
        Place p;
        p.at = a;
        p.up = Unit(b - a);
        p.right = Unit(Cross(fabsf(p.up.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0), p.up));
        p.back = Cross(p.right, p.up);
        const float n = Length(b - a);
        edge = std::min(edge, 0.45f * std::min(r, n));
        std::vector<V2> l;
        l.push_back(V2(0, 0)); l.push_back(V2(r - edge, 0)); if (edge > 0) l.push_back(V2(r, edge));
        if (edge > 0) l.push_back(V2(r, n - edge));
        l.push_back(V2(r - edge, n)); l.push_back(V2(0, n));
        In(p).Lathe(l, sides);
    }

    // Rounded rectangles stacked up y: a pouch, a holster, a magazine. x by z.
    struct Loop { float y, hx, hz, r, cx, cz; float wear; };
    static Loop At(float y, float hx, float hz, float r, float cx = 0, float cz = 0, float wear = 0) { Loop l = { y, hx, hz, r, cx, cz, wear }; return l; }
    void Loft(const std::vector<Loop> & loops, bool capLow, bool capHigh, int round = 4) const {
        const Whole whole(out);
        std::vector<Corner> sheet;
        const int across = 4 * (round + 1);
        float run = 0.0f;
        for (size_t k = 0; k < loops.size(); k++) {
            const Loop & l = loops[loops.size() - 1 - k];
            if (k) { const Loop & was = loops[loops.size() - k]; run += Length(V3(l.y - was.y, l.hx - was.hx, l.hz - was.hz)); }
            std::vector<Corner> ring;
            const float r = std::min(l.r, 0.999f * std::min(l.hx, l.hz));
            for (int q = 0; q < 4; q++) for (int i = 0; i <= round; i++) {
                const float a = -(kPi / 2) * ((float)q + (float)i / (float)round);
                const float sx = 0 == q || 3 == q ? 1.0f : -1.0f, sz = q < 2 ? -1.0f : 1.0f;
                Corner c;
                c.at = V3(l.cx + sx * (l.hx - r) + cosf(a) * r, l.y, l.cz + sz * (l.hz - r) + sinf(a) * r);
                c.wear = l.wear;
                ring.push_back(c);
            }
            // Measured once round, by the first ring, so that the weave runs straight.
            static thread_local std::vector<float> along;
            if (0 == k) {
                along.assign((size_t)across, 0);
                const Loop & big = *std::max_element(loops.begin(), loops.end(), [](const Loop & a, const Loop & b) { return a.hx + a.hz < b.hx + b.hz; });
                const float scale = (big.hx + big.hz) / std::max(1e-4f, l.hx + l.hz);
                for (int i = 1; i < across; i++) along[(size_t)i] = along[(size_t)i - 1] + scale * Length(ring[(size_t)i].at - ring[(size_t)i - 1].at);
            }
            for (int i = 0; i < across; i++) { ring[(size_t)i].uv = V2(along[(size_t)i], run); sheet.push_back(ring[(size_t)i]); }
            if ((0 == k && capHigh) || (k + 1 == loops.size() && capLow)) {
                Corner mid;
                mid.at = V3(l.cx, l.y, l.cz);
                mid.uv = V2(l.cx, l.cz);
                mid.wear = l.wear;
                for (int i = 0; i < across; i++) {
                    Corner a = ring[(size_t)i], b = ring[(size_t)((i + 1) % across)];
                    a.uv = V2(a.at.x, a.at.z); b.uv = V2(b.at.x, b.at.z);
                    if (0 == k && capHigh) Tri(mid, b, a); else Tri(mid, a, b);
                }
            }
        }
        Sheet(sheet, across, true);
    }

    // Something flat and shaped, seen from the side: `line` goes round it, forward and up, each
    // corner with its own rounding. `half` its half thickness, with bevelled edges.
    struct Point { float f, u, r; };
    void Cut(const std::vector<Point> & line, float half, float bevel) const {
        const Whole whole(out);
        std::vector<V2> p;
        const size_t n = line.size();
        float area = 0;
        for (size_t i = 0; i < n; i++) area += line[i].f * line[(i + 1) % n].u - line[(i + 1) % n].f * line[i].u;
        for (size_t k = 0; k < n; k++) {
            const size_t i = area > 0 ? k : n - 1 - k;
            const Point & b = line[i], & a = line[(i + (area > 0 ? n - 1 : 1)) % n], & c = line[(i + (area > 0 ? 1 : n - 1)) % n];
            V2 ba(a.f - b.f, a.u - b.u), bc(c.f - b.f, c.u - b.u);
            const float la = sqrtf(ba.x * ba.x + ba.y * ba.y), lc = sqrtf(bc.x * bc.x + bc.y * bc.y);
            if (b.r <= 0 || la < 1e-6f || lc < 1e-6f) { p.push_back(V2(b.f, b.u)); continue; }
            const float r = std::min(b.r, 0.45f * std::min(la, lc));
            const V2 s(b.f + ba.x / la * r, b.u + ba.y / la * r), e(b.f + bc.x / lc * r, b.u + bc.y / lc * r);
            const int cuts = 4;
            for (int q = 0; q <= cuts; q++) {
                const float t = (float)q / (float)cuts, w = 1 - t;
                p.push_back(V2(w * w * s.x + 2 * w * t * b.f + t * t * e.x, w * w * s.y + 2 * w * t * b.u + t * t * e.y));
            }
        }
        const size_t m = p.size();
        // The same line drawn in by the bevel.
        std::vector<V2> in(m);
        for (size_t i = 0; i < m; i++) {
            const V2 & a = p[(i + m - 1) % m], & b = p[i], & c = p[(i + 1) % m];
            V2 n1(-(b.y - a.y), b.x - a.x), n2(-(c.y - b.y), c.x - b.x);
            const float l1 = std::max(1e-9f, sqrtf(n1.x * n1.x + n1.y * n1.y)), l2 = std::max(1e-9f, sqrtf(n2.x * n2.x + n2.y * n2.y));
            n1.x /= l1; n1.y /= l1; n2.x /= l2; n2.y /= l2;
            V2 s(n1.x + n2.x, n1.y + n2.y);
            const float d = std::max(0.06f, 0.5f * (s.x * s.x + s.y * s.y));
            in[i] = V2(b.x + s.x * bevel / d, b.y + s.y * bevel / d);
        }
        const auto corner = [](float x, const V2 & q, float wear) { Corner c; c.at = V3(x, q.y, -q.x); c.uv = V2(q.x, q.y); c.wear = wear; return c; };
        // The flats, by cutting off ears.
        std::vector<int> left;
        for (size_t i = 0; i < m; i++) left.push_back((int)i);
        const auto side = [&](int a, int b, int c) { return (in[b].x - in[a].x) * (in[c].y - in[a].y) - (in[b].y - in[a].y) * (in[c].x - in[a].x); };
        int tries = 0;
        for (size_t i = 0; left.size() > 2 && tries < 20000; tries++) {
            const size_t c = left.size();
            const int a = left[i % c], b = left[(i + 1) % c], d = left[(i + 2) % c];
            bool ear = side(a, b, d) > 0 || 3 == c;
            for (size_t k = 0; ear && c > 3 && k < c; k++) {
                const int q = left[k];
                if (q == a || q == b || q == d) continue;
                if (side(a, b, q) >= 0 && side(b, d, q) >= 0 && side(d, a, q) >= 0) ear = false;
            }
            if (!ear) { i++; if (tries % 2000 == 1999) ear = true; else continue; }
            if (side(a, b, d) > 0) {             // one that is inside out lies over its neighbours
                Tri(corner(half, in[a], 0), corner(half, in[d], 0), corner(half, in[b], 0));
                Tri(corner(-half, in[a], 0), corner(-half, in[b], 0), corner(-half, in[d], 0));
            }
            left.erase(left.begin() + (long)((i + 1) % c));
            if (i >= left.size()) i = 0;
        }
        // The edges.
        float run = 0;
        for (size_t i = 0; i < m; i++) {
            const size_t j = (i + 1) % m;
            const float step = sqrtf((p[j].x - p[i].x) * (p[j].x - p[i].x) + (p[j].y - p[i].y) * (p[j].y - p[i].y));
            for (int s = -1; s <= 1; s += 2) {
                const float x = (float)s;
                Corner a = corner(x * half, in[i], 0.3f), b = corner(x * half, in[j], 0.3f), c = corner(x * (half - bevel), p[j], 1), d = corner(x * (half - bevel), p[i], 1);
                if (s > 0) Quad(a, b, c, d); else Quad(d, c, b, a);
            }
            Corner a = corner(half - bevel, p[i], 0.2f), b = corner(half - bevel, p[j], 0.2f), c = corner(-(half - bevel), p[j], 0.2f), d = corner(-(half - bevel), p[i], 0.2f);
            a.uv = V2(run, half); d.uv = V2(run, -half); b.uv = V2(run + step, half); c.uv = V2(run + step, -half);
            Quad(a, b, c, d);
            run += step;
        }
        // The bevel is a facet of its own, or the flats would look dented.
        for (size_t i = whole.from; i < out.size(); i++) out[i].smooth = std::min(out[i].smooth, 30.0f);
    }

    // A strap along a path: `wide` points across it and `out` away from what it lies on.
    struct Step { V3 at, wide, out; };
    void Strap(const std::vector<Step> & path, float halfWide, float halfThick, bool closed, float bulge = 0.0f) const {
        const Whole whole(out);
        // Its section, round from one edge to the other, with rounded edges.
        std::vector<V2> s;
        const float r = halfThick * 0.95f;
        const int round = 3;
        for (int k = 0; k <= round; k++) { const float a = -kPi / 2 + kPi / 2 * (float)k / round; s.push_back(V2(halfWide - r + cosf(a) * r, sinf(a) * r)); }
        for (int k = 0; k <= round; k++) { const float a = kPi / 2 * (float)k / round; s.push_back(V2(halfWide - r + cosf(a) * r, sinf(a) * r)); }
        if (bulge > 0) for (int k = 1; k < 6; k++) { const float t = 1 - (float)k / 3.0f; s.push_back(V2(t * (halfWide - r), halfThick + bulge * (1 - t * t))); }
        for (int k = 0; k <= round; k++) { const float a = kPi / 2 + kPi / 2 * (float)k / round; s.push_back(V2(-(halfWide - r) + cosf(a) * r, sinf(a) * r)); }
        for (int k = 0; k <= round; k++) { const float a = kPi + kPi / 2 * (float)k / round; s.push_back(V2(-(halfWide - r) + cosf(a) * r, sinf(a) * r)); }
        std::vector<Corner> sheet;
        float run = 0;
        const size_t n = path.size() + (closed ? 1 : 0);
        for (size_t i = 0; i < n; i++) {
            const Step & p = path[i % path.size()];
            if (i) run += Length(p.at - path[i - 1].at);
            float round2 = 0;
            for (size_t k = 0; k < s.size(); k++) {
                if (k) round2 += sqrtf((s[k].x - s[k - 1].x) * (s[k].x - s[k - 1].x) + (s[k].y - s[k - 1].y) * (s[k].y - s[k - 1].y));
                Corner c;
                c.at = p.at + p.wide * s[k].x + p.out * s[k].y;
                c.uv = V2(run, round2);
                c.wear = fabsf(s[k].x) > halfWide - r * 1.2f ? 0.8f : 0.0f;
                sheet.push_back(c);
            }
        }
        Sheet(sheet, (int)s.size(), true);
        if (!closed) for (int end = 0; end < 2; end++) {
            const size_t row = end ? (n - 1) * s.size() : 0;
            for (size_t k = 1; k + 1 < s.size(); k++) { if (end) Tri(sheet[row], sheet[row + k], sheet[row + k + 1]); else Tri(sheet[row], sheet[row + k + 1], sheet[row + k]); }
        }
    }

    // Thread, one stitch after another along a line that lies on something.
    void Stitches(const std::vector<Step> & path, float side, float over, float length = 0.0036f, float gap = 0.0018f, float thick = 0.00055f) const {
        float total = 0;
        for (size_t i = 1; i < path.size(); i++) total += Length(path[i].at - path[i - 1].at);
        size_t at = 0;
        float passed = 0;
        const auto point = [&](float d, V3 & p, V3 & wide, V3 & up) {
            while (at + 2 < path.size() && d > passed + Length(path[at + 1].at - path[at].at)) { passed += Length(path[at + 1].at - path[at].at); at++; }
            const float len = std::max(1e-6f, Length(path[at + 1].at - path[at].at)), t = (d - passed) / len;
            wide = Unit(Mix(path[at].wide, path[at + 1].wide, t));
            up = Unit(Mix(path[at].out, path[at + 1].out, t));
            p = Mix(path[at].at, path[at + 1].at, t) + wide * side + up * over;
        };
        for (float d = gap; d + length < total; d += length + gap) {
            V3 a, b, w1, w2, u1, u2;
            point(d, a, w1, u1);
            point(d + length, b, w2, u2);
            // A flat six-sided grain.
            const V3 mid = Mix(a, b, 0.5f) + u1 * (thick * 0.9f);
            const V3 ring[4] = { a, Mix(a, b, 0.5f) + w1 * thick, b, Mix(a, b, 0.5f) - w1 * thick };
            Corner c[4], top;
            for (int k = 0; k < 4; k++) { c[k].at = ring[k]; c[k].uv = V2(ring[k].x, ring[k].y); c[k].wear = 0; }
            top.at = mid; top.uv = V2(mid.x, mid.y); top.wear = 0;
            for (int k = 0; k < 4; k++) {
                const Corner & e = c[(k + 1) % 4];
                if (Dot(Cross(e.at - c[k].at, top.at - c[k].at), u1) > 0) Tri(c[k], e, top); else Tri(e, c[k], top);
            }
        }
    }

    // A round wire through some points.
    void Wire(const std::vector<V3> & path, float r, bool closed, int sides = 8) const {
        const Whole whole(out);
        std::vector<Corner> sheet;
        const size_t n = path.size() + (closed ? 1 : 0);
        V3 side(0, 0, 0);
        float run = 0;
        for (size_t i = 0; i < n; i++) {
            const V3 & here = path[i % path.size()];
            const V3 & next = path[closed ? (i + 1) % path.size() : std::min(i + 1, path.size() - 1)], & was = path[closed ? (i + path.size() - 1) % path.size() : (i ? i - 1 : 0)];
            const V3 dir = Unit(next - was);
            if (0 == i) side = Unit(Cross(dir, fabsf(dir.y) < 0.8f ? V3(0, 1, 0) : V3(1, 0, 0)));
            side = Unit(side - dir * Dot(side, dir));
            const V3 up = Cross(dir, side);
            if (i) run += Length(here - was) * (closed ? 0.5f : 1.0f);
            for (int k = 0; k < sides; k++) {
                const float a = 2 * kPi * (float)k / (float)sides;
                Corner c;
                c.at = here + side * (cosf(a) * r) + up * (sinf(a) * r);
                c.uv = V2(2 * kPi * r * (float)k / (float)sides, run);
                c.wear = 0.5f;
                sheet.push_back(c);
            }
        }
        Sheet(sheet, sides, true);
    }

    // A press stud or a rivet, its face along +y.
    void Stud(float r) const { Lathe({ V2(r * 1.05f, 0), V2(r * 1.05f, r * 0.18f), V2(r * 0.92f, r * 0.34f), V2(r * 0.70f, r * 0.36f), V2(r * 0.55f, r * 0.46f), V2(r * 0.25f, r * 0.54f), V2(0, r * 0.56f) }, 20, 0.35f); }
};

typedef Pen::Step Step;
typedef Pen::Loop Loop;
typedef Pen::Point Point;

// --- from triangles to something that can be drawn ---------------------------------------

struct Hash3 { size_t operator()(const std::vector<int> & v) const { size_t h = 1469598103934665603ull; for (size_t i = 0; i < v.size(); i++) h = (h ^ (size_t)(uint32_t)v[i]) * 1099511628211ull; return h; } };

// Points closer than this are the same one.
std::vector<int> Place3(const V3 & p) { return std::vector<int>{ (int)floorf(p.x * 50000 + 0.5f), (int)floorf(p.y * 50000 + 0.5f), (int)floorf(p.z * 50000 + 0.5f) }; }

void Finish(const std::vector<Triangle> & in, Mesh & out) {
    out.vertices.clear();
    out.indices.clear();
    const size_t n = in.size();
    std::vector<V3> face(n), slope(n);
    std::unordered_map<std::vector<int>, std::vector<uint32_t>, Hash3> at;      // the triangles at each point
    const auto & key = Place3;
    V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (size_t i = 0; i < n; i++) {
        const Triangle & t = in[i];
        const V3 a = t.c[1].at - t.c[0].at, b = t.c[2].at - t.c[0].at;
        face[i] = Cross(a, b);
        // Which way the picture runs over it.
        const float u1 = t.c[1].uv.x - t.c[0].uv.x, v1 = t.c[1].uv.y - t.c[0].uv.y, u2 = t.c[2].uv.x - t.c[0].uv.x, v2 = t.c[2].uv.y - t.c[0].uv.y;
        const float d = u1 * v2 - u2 * v1;
        slope[i] = fabsf(d) > 1e-14f ? Unit((a * v2 - b * v1) * (d > 0 ? 1.0f : -1.0f)) : Unit(a);
        for (int k = 0; k < 3; k++) {
            at[key(t.c[k].at)].push_back((uint32_t)i);
            const V3 & p = t.c[k].at;
            lo = V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
            hi = V3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
        }
    }

    // How much of the sky each point sees past the rest of the same thing: small cells that have
    // something in them, looked through in sixteen directions.
    const V3 size = hi - lo;
    const float cell = std::max(0.0022f, std::max(size.x, std::max(size.y, size.z)) / 120.0f);
    const int nx = (int)(size.x / cell) + 3, ny = (int)(size.y / cell) + 3, nz = (int)(size.z / cell) + 3;
    std::vector<uint8_t> full((size_t)nx * ny * nz, 0);
    const auto cellAt = [&](const V3 & p) -> int {
        const int x = (int)((p.x - lo.x) / cell) + 1, y = (int)((p.y - lo.y) / cell) + 1, z = (int)((p.z - lo.z) / cell) + 1;
        return x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz ? -1 : (z * ny + y) * nx + x;
    };
    for (size_t i = 0; i < n; i++) {
        const V3 & a = in[i].c[0].at, ab = in[i].c[1].at - a, ac = in[i].c[2].at - a;
        const int steps = 1 + (int)(std::max(Length(ab), std::max(Length(ac), Length(ab - ac))) / (cell * 0.6f));
        for (int u = 0; u <= steps; u++) for (int v = 0; v <= steps - u; v++) { const int c = cellAt(a + ab * ((float)u / steps) + ac * ((float)v / steps)); if (c >= 0) full[(size_t)c] = 1; }
    }
    V3 rays[24];
    for (int i = 0; i < 24; i++) { const float y = 1 - 2 * ((float)i + 0.5f) / 24, r = sqrtf(1 - y * y), a = 2.399963f * (float)i; rays[i] = V3(cosf(a) * r, y, sinf(a) * r); }
    const auto open = [&](const V3 & p, const V3 & normal) {
        float seen = 0, all = 0;
        for (int i = 0; i < 24; i++) {
            const float facing = Dot(rays[i], normal);
            if (facing < 0.15f) continue;
            all += facing;
            float part = 1;
            for (float d = 2.2f; d < 26; d *= 1.32f) { const int c = cellAt(p + normal * (cell * 1.2f) + rays[i] * (cell * d)); if (c < 0) break; if (full[(size_t)c]) { part = std::min(0.75f, d / 26); break; } }
            seen += facing * part;
        }
        return all > 0 ? seen / all : 1.0f;
    };

    std::unordered_map<std::vector<int>, uint32_t, Hash3> known;
    std::unordered_map<std::vector<int>, float, Hash3> lightAt;
    for (size_t i = 0; i < n; i++) {
        const Triangle & t = in[i];
        const V3 own = Unit(face[i]);
        const float limit = cosf(t.smooth * kPi / 180);
        for (int k = 0; k < 3; k++) {
            const std::vector<int> where = key(t.c[k].at);
            V3 normal(0, 0, 0), along(0, 0, 0);
            const std::vector<uint32_t> & near = at[where];
            for (size_t j = 0; j < near.size(); j++) if (Dot(Unit(face[near[j]]), own) > limit) { normal = normal + face[near[j]]; along = along + slope[near[j]] * Length(face[near[j]]); }
            normal = Unit(normal);
            along = along - normal * Dot(normal, along);
            along = Length(along) > 1e-9f ? Unit(along) : Unit(Cross(normal, fabsf(normal.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0)));
            Vertex v = {};
            const V3 & p = t.c[k].at;
            v.at[0] = p.x; v.at[1] = p.y; v.at[2] = p.z;
            v.out[0] = normal.x; v.out[1] = normal.y; v.out[2] = normal.z;
            v.along[0] = along.x; v.along[1] = along.y; v.along[2] = along.z;
            const float u1 = t.c[1].uv.x - t.c[0].uv.x, v1 = t.c[1].uv.y - t.c[0].uv.y, u2 = t.c[2].uv.x - t.c[0].uv.x, v2 = t.c[2].uv.y - t.c[0].uv.y;
            v.along[3] = u1 * v2 - u2 * v1 < 0 ? -1.0f : 1.0f;
            v.uv[0] = t.c[k].uv.x / kRepeat[t.stuff];
            v.uv[1] = t.c[k].uv.y / kRepeat[t.stuff];
            std::vector<int> lit = where;
            lit.push_back((int)(normal.x * 3.9f) * 100 + (int)(normal.y * 3.9f) * 10 + (int)(normal.z * 3.9f));
            auto found = lightAt.find(lit);
            if (lightAt.end() == found) found = lightAt.insert(std::make_pair(lit, open(p, normal))).first;
            const uint32_t sky = (uint32_t)(255 * std::min(1.0f, 0.12f + 0.95f * found->second));
            v.tint = ((t.tint >> 16) & 255) | (t.tint & 0xff00) | ((t.tint & 255) << 16) | (sky << 24);
            v.kind = (uint32_t)t.stuff | ((uint32_t)(255 * std::min(1.0f, std::max(0.0f, t.c[k].wear))) << 8) | ((uint32_t)(255 * t.glow) << 16) | ((uint32_t)t.part << 24);
            std::vector<int> all = where;
            for (int q = 0; q < 3; q++) all.push_back((int)(v.out[q] * 200));
            for (int q = 0; q < 3; q++) all.push_back((int)(v.along[q] * 30));
            all.push_back((int)v.along[3]);
            for (int q = 0; q < 2; q++) all.push_back((int)(v.uv[q] * 2000));
            all.push_back((int)v.tint);
            all.push_back((int)v.kind);
            const auto same = known.find(all);
            if (known.end() != same) { out.indices.push_back(same->second); continue; }
            known[all] = (uint32_t)out.vertices.size();
            out.indices.push_back((uint32_t)out.vertices.size());
            out.vertices.push_back(v);
        }
    }
}

#include "MirvVrGearThings.inl"

Placed PutAt(int thing, int slot, const Place & p, const V3 & size = V3(1, 1, 1)) {
    Placed o;
    o.thing = thing;
    o.slot = slot;
    o.at[0] = p.at.x; o.at[1] = p.at.y; o.at[2] = p.at.z;
    o.size[0] = size.x; o.size[1] = size.y; o.size[2] = size.z;
    // The turn as a quaternion, by its largest part.
    const float m00 = p.right.x, m11 = p.up.y, m22 = p.back.z;
    float q[4];
    if (m00 + m11 + m22 > 0) { const float s = 2 * sqrtf(1 + m00 + m11 + m22); q[3] = s / 4; q[0] = (p.up.z - p.back.y) / s; q[1] = (p.back.x - p.right.z) / s; q[2] = (p.right.y - p.up.x) / s; }
    else if (m00 > m11 && m00 > m22) { const float s = 2 * sqrtf(1 + m00 - m11 - m22); q[3] = (p.up.z - p.back.y) / s; q[0] = s / 4; q[1] = (p.up.x + p.right.y) / s; q[2] = (p.back.x + p.right.z) / s; }
    else if (m11 > m22) { const float s = 2 * sqrtf(1 + m11 - m00 - m22); q[3] = (p.back.x - p.right.z) / s; q[0] = (p.up.x + p.right.y) / s; q[1] = s / 4; q[2] = (p.back.y + p.up.z) / s; }
    else { const float s = 2 * sqrtf(1 + m22 - m00 - m11); q[3] = (p.right.y - p.up.x) / s; q[0] = (p.back.x + p.right.z) / s; q[1] = (p.back.y + p.up.z) / s; q[2] = s / 4; }
    memcpy(o.turn, q, sizeof(q));
    return o;
}

#include "MirvVrGearHold.inl"

// A gun whose front points to `front` and whose top to `top`.
Place Aimed(const V3 & at, const V3 & front, const V3 & top) { Place p; p.at = at; p.back = Unit(front) * -1.0f; p.right = Unit(Cross(top, p.back)); p.up = Cross(p.back, p.right); return p; }

} // namespace

Frame OnRing(float degrees, float radius, float y) {
    const float a = degrees * kPi / 180, s = sinf(a), c = cosf(a);
    const Frame f = { { s * radius, y, -c * radius }, { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } };
    return f;
}

Frame OnStrap(bool body) {
    const Place p = RadioAt(body);
    const Frame f = { { p.at.x, p.at.y, p.at.z }, { p.right.x, p.right.y, p.right.z }, { p.up.x, p.up.y, p.up.z }, { p.back.x, p.back.y, p.back.z } };
    return f;
}

int Dress(const Worn & worn, bool (*known)(int thing, float out[3]), Placed * out) {
    const bool ct = kCt == worn.team;
    const int side = ct ? 1 : 0;
    int n = 0;
    const auto put = [&](const Placed & p) { if (n < kMostPlaced) out[n++] = p; };
    const auto half = [&](int thing, float x, float y, float z) { float h[3] = { x, y, z }; if (known) known(thing, h); return V3(h[0], h[1], h[2]); };
    const Place middle;
    put(PutAt(kBeltT + side, -1, middle));

    if (const int item = worn.item[0]) {
        // The long gun: slung at the right hip, its butt up and back, one side against the body.
        const float length = WeaponLength(item);
        const V3 h = half(kWeapon + item, 0.03f, 0.10f, length * 0.5f);
        const Place f = Of(OnRing(42, 0.238f + h.x, 0.02f));
        const float lean = 24 * kPi / 180;
        const V3 front = f.up * -cosf(lean) - f.right * sinf(lean), top = f.up * sinf(lean) - f.right * cosf(lean);
        put(PutAt(kWeapon + item, 0, Aimed(f.at + front * (h.z * 0.24f) + top * (h.y * 0.25f), front, top)));
        put(PutAt(kSlingT + side, 0, middle, V3(1, 1, 1)));
    }
    const Hung holsters[2] = { kPistolAt, kZeusAt };
    for (int i = 0; i < 2; i++) {
        const int slot = i ? 3 : 1, item = worn.item[slot];
        if (!item) continue;
        // Muzzle down, its top to the front, as far in as the holster is deep.
        const V3 h = half(kWeapon + item, 0.015f, 0.07f, 0.10f);
        const float deep = i ? 0.055f : 0.098f;
        const Place f = Of(OnRing(holsters[i].degrees, holsters[i].radius, holsters[i].y));
        put(PutAt(kWeapon + item, slot, Aimed(f.at + f.up * std::min(0.030f, std::max(-0.02f, h.z - deep)) + f.right * std::max(0.0f, h.y - 0.030f), f.up * -1.0f, f.right * -1.0f)));
    }
    if (const int item = worn.item[2]) {
        // The knife, its handle up.
        const V3 h = half(kWeapon + item, 0.012f, 0.02f, 0.14f);
        const Place f = Of(OnRing(kKnifeAt.degrees, kKnifeAt.radius, kKnifeAt.y));
        put(PutAt(kWeapon + item, 2, Aimed(f.at + f.up * (0.118f - h.z), f.up * -1.0f, f.right)));
    }
    if (const int item = worn.item[4]) {
        // The bomb, low on the front, its face turned up to whoever wears it.
        const Place f = Of(OnRing(-2, 0.252f, -0.030f)).Then(About(0, 38)).Then(About(2, 180));
        put(PutAt(kWeapon + item, 4, f));
        put(PutAt(kBombStrapsT + side, 4, f));
    }
    for (int i = 0; i < 5; i++) if (const int item = worn.item[5 + i]) {
        const V3 h = half(kWeapon + item, 0.03f, 0.06f, 0.03f);
        Place cup = CupAt(i, worn.body);
        cup.at.y *= worn.height;
        const float fit = 46 == item ? 0.80f : 1.0f;     // the bottle is wider than a cup
        put(PutAt(kWeapon + item, 5 + i, cup.Then(Shift(0, std::min(0.070f, h.y * fit - 0.047f), 0)), V3(fit, fit, fit)));
    }

    if (worn.radioClip) {
        Place at = RadioAt(worn.body);
        at.at.y *= worn.height;
        put(PutAt(kRadioClipT + side, -1, at));
        if (worn.radio) { put(PutAt(kRadio, kAtRadio, at)); put(PutAt(kRadioLight, kAtRadio, at)); }
    }

    // Ammunition for the gun in hand, on the left hip: the pouches, and what is in them.
    if (kShells == worn.feed) {
        put(PutAt(kShellCardT + side, kAtPouch, middle));
        for (int i = 0; i < 12 && i < worn.left; i++) put(PutAt(kShell, kAtPouch, Of(OnRing(-88 + 7.2f * ((float)(i % 6) - 2.5f), kRing + 0.0210f, -0.002f - 0.047f * (float)(i / 6)))));
    } else if (kNoFeed != worn.feed) {
        const int places = std::min(5, std::max(1, std::max(worn.places, worn.left)));
        const bool big = kLongMagazines == worn.feed, box = kBoxes == worn.feed;
        const float thick = big ? 0.0175f : box ? 0.0430f : 0.0150f, apart = big ? 0.0860f : box ? 0.0f : 0.0520f, low = big ? 0.105f : box ? 0.090f : 0.070f;
        const int ammo = kLoaders == worn.feed ? (int)kLoader : box ? (int)kBox : kMagazine + worn.gun;
        const V3 h = half(ammo, 0.012f, box ? 0.05f : 0.09f, 0.03f);
        // A wide one, or a bent one, gets a wider pouch.
        const float holds = big ? 0.0375f : box ? 0.0740f : 0.0215f, need = (kLoaders == worn.feed || box ? h.x : h.z) + 0.004f;
        const float wide = std::min(1.3f, std::max(1.0f, need / holds)), fat = std::min(1.4f, std::max(1.0f, ((kLoaders == worn.feed || box ? h.z : h.x) + 0.003f) / thick));
        const int row = big ? (places > 3 ? (places + 1) / 2 : places) : box ? 1 : places;
        for (int i = 0; i < places; i++) {
            const int behind = i / row, across = std::min(row, places - behind * row);
            const float radius = kRing + 0.0130f + thick * fat + (box ? 0.092f : 0.040f) * (float)behind;
            // Behind the knife, however many there are.
            const float each = (apart * wide / radius) * 180 / kPi, middleAt = std::min(-88.0f, -54 - 0.5f * each * (float)row);
            const float degrees = middleAt + each * ((float)(i % row) - 0.5f * (float)(across - 1));
            const Place f = Of(OnRing(degrees, radius, (big ? 0.012f : box ? 0.016f : 0.006f) - 0.018f * (float)behind));
            put(PutAt((big ? kPouchT : box ? kBoxPouchT : kSmallPouchT) + side, kAtPouch, f, V3(wide, 1, fat)));
            if (i >= worn.left) continue;
            const float up = kLoaders == worn.feed ? 0.012f : std::max(h.y - low * 0.90f, 0.012f - h.y);
            put(PutAt(ammo, kAtPouch, f.Then(Shift(0, up, 0)).Then(About(1, box || kLoaders == worn.feed ? 0.0f : 90.0f))));
        }
    }
    if (worn.lighter) put(PutAt(kLighter, kAtPouch, Of(OnRing(-88, kRing + 0.030f, 0.012f))));
    // Last, since the straps over the shoulders go thin near the eyes and show what is under them.
    put(PutAt((worn.body ? kBodyRigT : kRigT) + side, -1, middle, V3(1, worn.height, 1)));
    if (worn.body) {
        // Drawn in or let out to fit whoever wears it. What hangs on it goes with its place on it.
        const Girth & g = worn.girth;
        const auto within = [](float v, float lo, float hi) { return v > lo ? (v < hi ? v : hi) : lo; };
        const float room = 0.005f, x = within((g.half + room) / kRing, 0.75f, 1.4f), z = within((0.5f * (g.ahead + g.behind) + room) / kRing, 0.70f, 1.4f), back = within(0.5f * (g.behind - g.ahead), -0.08f, 0.08f);
        const float chest = within(0.150f - g.chest, -0.10f, 0.05f);
        for (int i = 0; i < n; i++) {
            Placed & o = out[i];
            if (kBodyRigT + side == o.thing || (o.slot >= 5 && o.slot < 10)) { o.at[2] += chest; continue; }
            if (kBeltT + side == o.thing || kSlingT + side == o.thing || kShellCardT + side == o.thing) { o.size[0] *= x; o.size[2] *= z; o.at[2] += back; continue; }
            const float away = sqrtf(o.at[0] * o.at[0] + o.at[2] * o.at[2]);
            if (away < 0.05f) continue;
            const float c = o.at[0] / away, s = o.at[2] / away, edge = kRing / sqrtf(c * c / (x * x) + s * s / (z * z));
            o.at[0] += c * (edge - kRing);
            o.at[2] += s * (edge - kRing) + back;
        }
    }
    return n;
}

bool Build(int thing, Mesh & out, GunPlaces * places) {
    std::vector<Triangle> t;
    Marks marks;
    Pen pen(t);
    pen.marks = &marks;
    if (!Draw(thing, pen) || t.empty()) return false;
    const bool weapon = thing >= kWeapon && thing < kMagazine;
    if (weapon) {
        // The parts that move come after the rest, each in one piece.
        std::stable_sort(t.begin(), t.end(), [](const Triangle & a, const Triangle & b) { return a.part < b.part; });
        size_t count[kParts] = {};
        for (size_t i = 0; i < t.size(); i++) { count[t[i].part]++; t[i].part = 0; }
        for (int k = 0; k < kParts; k++) out.parts[k] = (uint32_t)(3 * count[k]);
    }
    Finish(t, out);
    if (places) {
        *places = GunPlaces();
        if (weapon) FindPlaces(thing - kWeapon, marks, out, *places);
    }
    return true;
}

bool FitPlaces(int item, const Mesh & own, const GunPlaces & ownPlaces, const Mesh & other, std::vector<uint8_t> & part, GunPlaces & out) { return Fit(item, own, ownPlaces, other, part, out); }

} // namespace MirvVrGear

namespace MirvVrGear {

bool MagazineShape(int item, float half[3], float & bow) {
    const MagazineOf * m = MagazineFor(item);
    if (!m) return false;
    half[0] = 0.5f * m->thick;
    half[1] = 0.5f * m->high;
    half[2] = 0.5f * m->deep;
    bow = 2 == m->kind ? -0.009f : 3 == m->kind ? -0.003f : 0.0f;
    return true;
}

float MagazineLength(int item) {
    if (14 == item || 28 == item) return 0.15f;
    if (25 == item || 29 == item || 35 == item) return 0.065f;
    const MagazineOf * m = MagazineFor(item);
    return m ? std::max(m->high, m->deep) : 0.0f;
}

float WeaponLength(int item) {
    static const struct { int item; float length; } all[] = {
        { 1, 0.27f }, { 2, 0.22f }, { 3, 0.21f }, { 4, 0.20f }, { 7, 0.88f }, { 8, 0.79f }, { 9, 1.18f }, { 10, 0.76f }, { 11, 1.02f }, { 13, 0.90f }, { 14, 1.00f }, { 16, 0.80f },
        { 17, 0.32f }, { 19, 0.50f }, { 23, 0.72f }, { 24, 0.62f }, { 25, 0.95f }, { 26, 0.66f }, { 27, 0.55f }, { 28, 0.95f }, { 29, 0.55f }, { 30, 0.27f }, { 31, 0.17f }, { 32, 0.18f },
        { 33, 0.48f }, { 34, 0.45f }, { 35, 1.00f }, { 36, 0.18f }, { 38, 0.95f }, { 39, 0.85f }, { 40, 1.10f }, { 43, 0.13f }, { 44, 0.10f }, { 45, 0.15f }, { 46, 0.24f }, { 47, 0.14f },
        { 48, 0.15f }, { 49, 0.24f }, { 60, 0.88f }, { 61, 0.33f }, { 63, 0.20f }, { 64, 0.28f },
    };
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) if (all[i].item == item) return all[i].length;
    return 41 == item || 42 == item || 59 == item || 80 == item || (item >= 500 && item < 600) ? 0.27f : 0.0f;
}

// ---------------------------------------------------------------------------------
// The stuffs, painted
// ---------------------------------------------------------------------------------

namespace {

uint32_t Mixed(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
float Chance(int x, int y, int seed) { return (float)(Mixed((uint32_t)x * 374761393u ^ Mixed((uint32_t)y * 668265263u ^ (uint32_t)seed)) & 0xffffff) / 16777216.0f; }
int Wrap(int a, int n) { a %= n; return a < 0 ? a + n : a; }

// Smooth noise that repeats after `cells` in each direction. x and y run from 0 to 1.
float Noise(float x, float y, int cx, int cy, int seed) {
    x *= (float)cx; y *= (float)cy;
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    const float a = Chance(Wrap(ix, cx), Wrap(iy, cy), seed), b = Chance(Wrap(ix + 1, cx), Wrap(iy, cy), seed), c = Chance(Wrap(ix, cx), Wrap(iy + 1, cy), seed), d = Chance(Wrap(ix + 1, cx), Wrap(iy + 1, cy), seed);
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}
float Clouds(float x, float y, int cells, int seed, int layers = 5) {
    float sum = 0, size = 0.5f, all = 0;
    for (int i = 0; i < layers; i++) { sum += size * Noise(x, y, cells << i, cells << i, seed + i * 17); all += size; size *= 0.55f; }
    return sum / all;
}
// How far the nearest and the next of some scattered points are: the grain of leather.
void Cells(float x, float y, int cells, int seed, float & first, float & second) {
    x *= (float)cells; y *= (float)cells;
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    first = second = 9;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        const int cx = Wrap(ix + i, cells), cy = Wrap(iy + j, cells);
        const float dx = (float)(ix + i) + Chance(cx, cy, seed) - x, dy = (float)(iy + j) + Chance(cx, cy, seed + 1) - y, d = sqrtf(dx * dx + dy * dy);
        if (d < first) { second = first; first = d; } else if (d < second) second = d;
    }
}
float Ease(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

struct Look { float r, g, b, rough, metal, high; };
Look Lit(float r, float g, float b, float rough, float metal, float high) { const Look l = { r, g, b, rough, metal, high }; return l; }

// Cloth: one yarn over the other in turn, `n` of them across the picture.
float Weave(float x, float y, int n, float & over, int twill) {
    const float u = x * (float)n, v = y * (float)n;
    const int iu = (int)floorf(u), iv = (int)floorf(v);
    const float fu = u - (float)iu, fv = v - (float)iv;
    const bool warp = twill ? 0 == Wrap(iu + iv, 3) % 3 : 0 == ((iu + iv) & 1);
    over = warp ? 1.0f : 0.0f;
    const float across = warp ? sinf(kPi * fu) : sinf(kPi * fv), along = warp ? sinf(kPi * fv) : sinf(kPi * fu);
    return 0.15f + 0.85f * sqrtf(std::max(0.0f, across)) * (0.55f + 0.45f * along);
}

Look At(int stuff, float x, float y) {
    const float c = Clouds(x, y, 4, 11 + stuff), f = Clouds(x, y, 32, 71 + stuff, 4);
    switch (stuff) {
    case kSteel: {
        const float brushed = Noise(x, y, 8, 256, 5), k = 0.040f + 0.030f * c + 0.012f * f;
        return Lit(k * 0.95f, k * 0.98f, k * 1.08f, 0.34f + 0.18f * c + 0.10f * f, 0.85f, 0.5f + 0.10f * f + 0.05f * brushed);
    }
    case kPolymer: {
        float a, b;
        Cells(x, y, 96, 3, a, b);
        const float k = 0.034f + 0.014f * c;
        return Lit(k, k, k * 1.04f, 0.56f + 0.14f * f, 0, 0.5f + 0.30f * Ease(0.55f, 0.1f, a));
    }
    case kWebbing: {
        // Ribs across the strap, of thick yarn packed close: 16 to four centimetres.
        const float u = x * 32, v = y * 16;
        const int iu = (int)floorf(u), iv = (int)floorf(v);
        const float fu = u - (float)iu, shift = (iu & 1) ? 0.5f : 0.0f, fv = v + shift - floorf(v + shift);
        const float yarn = sqrtf(std::max(0.0f, sinf(kPi * fu))) * (0.45f + 0.55f * sqrtf(std::max(0.0f, sinf(kPi * fv))));
        const float fibre = Noise(x, y, 512, 64, 9), k = 0.044f + 0.052f * yarn + 0.022f * fibre * yarn;
        (void)iv;
        return Lit(k, k, k * 1.06f, 0.74f - 0.10f * yarn + 0.08f * f, 0, yarn);
    }
    case kCordura: {
        float over;
        const float w = Weave(x, y, 32, over, 0), fibre = over > 0.5f ? Noise(x, y, 384, 48, 7) : Noise(x, y, 48, 384, 8), k = 0.026f + 0.034f * w + 0.018f * fibre * w + 0.014f * c;
        return Lit(k, k * 1.01f, k * 1.07f, 0.80f - 0.10f * w, 0, w * (0.8f + 0.2f * fibre));
    }
    case kCanvas: {
        // Olive drab, faded and dirty, the yarn not quite even.
        float over;
        const float bend = 0.10f / 34 * (Noise(x, y, 17, 17, 31) - 0.5f), w = Weave(x + bend, y + bend, 34, over, 0);
        const float fibre = over > 0.5f ? Noise(x, y, 256, 34, 7) : Noise(x, y, 34, 256, 8), dirt = Ease(0.42f, 0.70f, c), k = 0.55f + 0.45f * w + 0.18f * (fibre - 0.5f);
        return Lit(k * (0.200f - 0.060f * dirt), k * (0.180f - 0.062f * dirt), k * (0.106f - 0.044f * dirt), 0.92f - 0.06f * w, 0, w * (0.75f + 0.25f * fibre));
    }
    case kLeather: {
        float a, b, big, big2;
        Cells(x, y, 56, 5, a, b);
        Cells(x + 0.05f * c, y + 0.05f * f, 7, 8, big, big2);
        const float grain = Ease(0.0f, 0.32f, b - a), crease = 0.55f + 0.45f * Ease(0.0f, 0.10f, big2 - big), h = 0.15f + 0.55f * grain + 0.30f * crease;
        const float rub = Ease(0.45f, 0.75f, c), k = (0.55f + 0.45f * grain) * (0.70f + 0.30f * crease) * (0.8f + 0.4f * f);
        return Lit(k * (0.112f + 0.070f * rub), k * (0.056f + 0.040f * rub), k * (0.030f + 0.022f * rub), 0.46f + 0.22f * (1 - grain) + 0.14f * rub, 0, h);
    }
    case kBrass: {
        const float stain = Ease(0.45f, 0.72f, c), k = 1.0f - 0.45f * stain;
        return Lit(0.66f * k, 0.45f * k, 0.17f * k, 0.24f + 0.26f * stain + 0.10f * f, 0.95f, 0.5f + 0.08f * f);
    }
    case kWood: {
        // Laminated birch, stained red: long lines with the odd wave.
        const float wave = 0.045f * Noise(x, y, 3, 2, 3), lines = Noise(x, y + wave, 3, 96, 4), fine = Noise(x, y + wave, 12, 256, 6), ply = 0.5f + 0.5f * sinf(2 * kPi * 9 * (y + wave));
        const float k = 0.50f + 0.35f * lines + 0.25f * fine + 0.18f * ply;
        return Lit(0.215f * k, 0.072f * k, 0.022f * k, 0.30f + 0.18f * fine, 0, 0.5f + 0.14f * fine + 0.08f * lines);
    }
    case kPlastic: return Lit(0.80f + 0.10f * c, 0.80f + 0.10f * c, 0.80f + 0.10f * c, 0.32f + 0.14f * f, 0, 0.5f + 0.05f * f);
    case kRubber: {
        const float u = x * 20 - floorf(x * 20) - 0.5f, v = y * 20 - floorf(y * 20) - 0.5f, h = 1 - 2 * std::max(fabsf(u + v), fabsf(u - v)) * 0.95f, k = 0.020f + 0.010f * std::max(0.0f, h);
        return Lit(k, k, k, 0.80f, 0, std::max(0.0f, h));
    }
    case kPaint: {
        const float k = 0.85f + 0.30f * (c - 0.5f);
        return Lit(0.110f * k * 1.9f, 0.118f * k * 1.9f, 0.066f * k * 1.9f, 0.55f + 0.18f * f, 0, 0.4f + 0.30f * f);
    }
    case kBare: {
        const float brushed = Noise(x, y, 4, 384, 5), k = 0.50f + 0.10f * c + 0.06f * brushed;
        return Lit(k, k * 0.99f, k * 0.97f, 0.24f + 0.16f * c + 0.08f * brushed, 0.95f, 0.5f + 0.06f * brushed);
    }
    case kPaper: { const float k = 0.72f + 0.12f * c + 0.08f * f; return Lit(k, k * 0.95f, k * 0.84f, 0.88f, 0, 0.5f + 0.16f * f); }
    case kDenim: {
        // Blue over white in slanting lines, faded where it rubs.
        float over;
        const float w = Weave(x, y, 36, over, 1), fibre = over > 0.5f ? Noise(x, y, 288, 36, 7) : Noise(x, y, 36, 288, 8), fade = 0.40f + 0.25f * c, k = 0.60f + 0.40f * w + 0.22f * (fibre - 0.5f);
        const float white = over > 0.5f ? 0.0f : 0.35f;
        return Lit(k * (0.040f + 0.050f * fade + 0.10f * white), k * (0.062f + 0.062f * fade + 0.11f * white), k * (0.115f + 0.085f * fade + 0.12f * white), 0.90f - 0.05f * w, 0, w * (0.8f + 0.2f * fibre));
    }
    case kCloth: {
        float over;
        const float w = Weave(x, y, 48, over, 1), fibre = over > 0.5f ? Noise(x, y, 384, 48, 7) : Noise(x, y, 48, 384, 8), k = (0.62f + 0.38f * w + 0.14f * (fibre - 0.5f)) * (0.86f + 0.28f * c);
        return Lit(0.42f * k, 0.42f * k, 0.42f * k, 0.93f - 0.05f * w, 0, w * (0.8f + 0.2f * fibre));
    }
    case kSkin: {
        float a, b;
        Cells(x, y, 170, 5, a, b);
        const float lines = Ease(0.0f, 0.22f, b - a), warm = Ease(0.35f, 0.75f, c), k = 0.95f + 0.05f * lines;
        return Lit(k * (0.52f + 0.05f * warm), k * (0.300f - 0.020f * warm), k * (0.205f - 0.020f * warm), 0.52f + 0.10f * f, 0, 0.35f + 0.55f * lines);
    }
    default: return Lit(0.60f, 0.60f, 0.60f, 0.08f + 0.06f * c, 0, 0.5f);
    }
}

} // namespace

void PaintStuff(int stuff, std::vector<uint8_t> & colour, std::vector<uint8_t> & surface) {
    const int n = kPaintSize;
    // How far the surface goes up and down, in points of the picture.
    static const float deep[kStuffCount] = { 1.2f, 2.2f, 7.0f, 6.0f, 6.0f, 6.5f, 1.0f, 2.0f, 0.8f, 9.0f, 2.4f, 0.9f, 1.4f, 0.0f, 5.5f, 4.5f, 0.9f };
    std::vector<Look> look((size_t)n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) look[(size_t)(y * n + x)] = At(stuff, ((float)x + 0.5f) / (float)n, ((float)y + 0.5f) / (float)n);
    colour.resize((size_t)n * n * 4);
    surface.resize((size_t)n * n * 4);
    const auto byte = [](float v) { return (uint8_t)(255.0f * (v < 0 ? 0 : v > 1 ? 1 : v) + 0.5f); };
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const size_t i = (size_t)(y * n + x);
        const Look & l = look[i];
        const float dx = (look[(size_t)(y * n + Wrap(x + 1, n))].high - look[(size_t)(y * n + Wrap(x - 1, n))].high) * 0.5f * deep[stuff];
        const float dy = (look[(size_t)(Wrap(y + 1, n) * n + x)].high - look[(size_t)(Wrap(y - 1, n) * n + x)].high) * 0.5f * deep[stuff];
        const float s = 1 / sqrtf(1 + dx * dx + dy * dy);
        // Stored as the eye sees it, so that the dark ones keep their steps.
        colour[i * 4 + 0] = byte(powf(l.r, 1 / 2.2f)); colour[i * 4 + 1] = byte(powf(l.g, 1 / 2.2f)); colour[i * 4 + 2] = byte(powf(l.b, 1 / 2.2f));
        colour[i * 4 + 3] = byte(l.rough);
        surface[i * 4 + 0] = byte(0.5f - 0.5f * dx * s); surface[i * 4 + 1] = byte(0.5f - 0.5f * dy * s);
        surface[i * 4 + 2] = byte(l.metal); surface[i * 4 + 3] = byte(l.high);
    }
}

#include "MirvVrGearFigure.inl"

} // namespace MirvVrGear
