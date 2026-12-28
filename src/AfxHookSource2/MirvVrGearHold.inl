// Where the hands go on a weapon: what our own say of themselves while they are made, and the
// same places found on CS2's models. Part of MirvVrGear.cpp, included inside its anonymous
// namespace.
//
// Nobody writes down where the grip of a model is, and it cannot be guessed from its size: a
// silencer or a longer stock moves the middle by a hand's width. But the outline of a gun round
// its grip, seen from the side, is the same whoever made the model: what is over it, the guard
// before it, and nothing behind it. So that part of our own outline is laid over theirs and moved
// about until it fits.

struct Extent {
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    int count = 0;
    void Add(const float p[3]) { for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } count++; }
    void Middle(float out[3]) const { for (int k = 0; k < 3; k++) out[k] = 0.5f * (lo[k] + hi[k]); }
};

// The outline from the side: z along, y up, in cells of three millimetres.
struct Outline {
    static const int kAlong = 420, kHigh = 150;
    static constexpr float kCell = 0.003f;
    std::vector<uint8_t> full;
    Outline() : full((size_t)kAlong * kHigh, 0) {}
    static int X(float z) { return (int)floorf(z / kCell) + kAlong / 2; }
    static int Y(float y) { return (int)floorf(y / kCell) + kHigh / 2; }
    bool At(int x, int y) const { return x >= 0 && y >= 0 && x < kAlong && y < kHigh && 0 != full[(size_t)(y * kAlong + x)]; }
    void Fill(const Mesh & m, const std::vector<uint8_t> * part, int without) {
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            if (part && (*part)[i / 3] == without) continue;
            float a[3][2];
            for (int k = 0; k < 3; k++) { const float * p = m.vertices[m.indices[i + (size_t)k]].at; a[k][0] = p[2] / kCell + kAlong / 2; a[k][1] = p[1] / kCell + kHigh / 2; }
            const int x0 = std::max(0, (int)floorf(std::min(a[0][0], std::min(a[1][0], a[2][0])))), x1 = std::min(kAlong - 1, (int)floorf(std::max(a[0][0], std::max(a[1][0], a[2][0]))));
            const int y0 = std::max(0, (int)floorf(std::min(a[0][1], std::min(a[1][1], a[2][1])))), y1 = std::min(kHigh - 1, (int)floorf(std::max(a[0][1], std::max(a[1][1], a[2][1]))));
            const float whole = (a[1][0] - a[0][0]) * (a[2][1] - a[0][1]) - (a[1][1] - a[0][1]) * (a[2][0] - a[0][0]), turn = whole < 0 ? -1.0f : 1.0f;
            // The points themselves, so that what is thinner than a cell is not lost.
            for (int k = 0; k < 3; k++) { const int x = (int)floorf(a[k][0]), y = (int)floorf(a[k][1]); if (x >= 0 && y >= 0 && x < kAlong && y < kHigh) full[(size_t)(y * kAlong + x)] = 1; }
            if (fabsf(whole) < 1e-6f) continue;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                const float px = (float)x + 0.5f, py = (float)y + 0.5f;
                bool in = true;
                for (int k = 0; k < 3 && in; k++) { const float * u = a[k], * v = a[(k + 1) % 3]; in = ((v[0] - u[0]) * (py - u[1]) - (v[1] - u[1]) * (px - u[0])) * turn >= -1e-4f; }
                if (in) full[(size_t)(y * kAlong + x)] = 1;
            }
        }
    }
};

// How big whatever is between two places along the gun is, and in a band of its height.
Extent Between(const Mesh & m, const std::vector<uint8_t> * part, int without, float z0, float z1, float low, float high) {
    Extent e;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        if (part && (*part)[i / 3] == without) continue;
        const float * p[3];
        for (int k = 0; k < 3; k++) p[k] = m.vertices[m.indices[i + (size_t)k]].at;
        // Long triangles reach right through: points along their edges as well.
        for (int k = 0; k < 3; k++) for (int n = 0; n < 8; n++) {
            const float t = (float)n / 8.0f, * a = p[k], * b = p[(k + 1) % 3];
            const float q[3] = { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t };
            if (q[2] >= z0 && q[2] <= z1 && q[1] >= low && q[1] <= high) e.Add(q);
        }
    }
    return e;
}

void PartsOf(const Mesh & m, std::vector<uint8_t> & part) {
    part.assign(m.indices.size() / 3, 0);
    size_t at = m.parts[0] / 3;
    for (int k = 1; k < kParts; k++) for (uint32_t i = 0; i < m.parts[k] / 3 && at < part.size(); i++) part[at++] = (uint8_t)k;
}

// What can be measured on any model once its grip is known.
void Measure(const Mesh & m, const std::vector<uint8_t> & part, GunPlaces & o) {
    Extent whole, kind[kParts];
    for (size_t i = 0; i < part.size(); i++) for (int k = 0; k < 3; k++) { const float * p = m.vertices[m.indices[3 * i + (size_t)k]].at; whole.Add(p); kind[part[i]].Add(p); }
    o.hasMagazine = kind[kPartMagazine].count > 0;
    o.hasSlide = kind[kPartSlide].count > 0;
    if (o.hasMagazine) kind[kPartMagazine].Middle(o.magazine);
    if (o.hasSlide) kind[kPartSlide].Middle(o.slide);
    // The muzzle: the middle of the last centimetre.
    const Extent end = Between(m, nullptr, 0, whole.lo[2], whole.lo[2] + 0.010f, -1.0f, 1.0f);
    if (end.count) { end.Middle(o.muzzle); o.muzzle[2] = whole.lo[2]; }
}

void FindPlaces(int item, const Marks & marks, const Mesh & m, GunPlaces & o) {
    std::vector<uint8_t> part;
    PartsOf(m, part);
    if (!marks.grip) {
        // A grenade, or the bomb: held round its middle.
        o.known = item >= 43 && item <= 49;
        return;
    }
    o.known = true;
    o.grip[1] = marks.gripAt.y; o.grip[2] = -marks.gripAt.x;
    o.gripHalf = marks.gripHalf;
    o.trigger[1] = marks.trigger.y; o.trigger[2] = -marks.trigger.x;
    Measure(m, part, o);
    const bool pistol = o.hasSlide && !marks.front;
    if (pistol) {
        // Its slide is taken hold of at the back, where the grooves are, and the sights are on it.
        Extent slide;
        for (size_t i = 0; i < part.size(); i++) if (kPartSlide == part[i]) for (int k = 0; k < 3; k++) slide.Add(m.vertices[m.indices[3 * i + (size_t)k]].at);
        if (slide.hi[2] - slide.lo[2] > 0.10f) o.slide[2] = slide.hi[2] - 0.028f;
        o.sights = slide.hi[1] + 0.001f;
    } else {
        // The highest thing within a forearm of the eye: a sight, or a scope's middle.
        const Extent top = Between(m, &part, kPartMagazine, o.grip[2] - 0.22f, o.grip[2] + 0.06f, o.grip[1], 1.0f);
        const bool scoped = 9 == item || 40 == item || 11 == item || 38 == item || 8 == item || 39 == item;
        o.sights = top.count ? top.hi[1] - (scoped ? 0.022f : 0.004f) : o.grip[1] + 0.10f;
    }
    if (!o.hasMagazine) {
        // Shells go in from below, just ahead of the guard; a revolver's rounds behind its cylinder.
        const bool wheel = 64 == item;
        o.magazine[1] = o.trigger[1] + (wheel ? 0.040f : 0.002f);
        o.magazine[2] = o.trigger[2] - (wheel ? 0.020f : 0.100f);
    }
    if (marks.front) {
        const Extent e = Between(m, &part, kPartMagazine, -marks.front1, -marks.front0, marks.frontLow - 0.004f, marks.frontHigh + 0.004f);
        if (e.count) { e.Middle(o.front); for (int k = 0; k < 3; k++) o.frontHalf[k] = 0.5f * (e.hi[k] - e.lo[k]); o.front[0] = 0.0f; }
    }
}

bool Fit(int item, const Mesh & own, const GunPlaces & mine, const Mesh & other, std::vector<uint8_t> & part, GunPlaces & out) {
    out = GunPlaces();
    if (!mine.known || own.indices.empty() || other.indices.empty()) return false;
    if (part.size() != other.indices.size() / 3) part.assign(other.indices.size() / 3, 0);
    if (item >= 43 && item <= 49) { out = mine; return true; }

    std::vector<uint8_t> ownPart;
    PartsOf(own, ownPart);
    Extent whole;
    for (size_t i = 0; i < other.indices.size(); i++) whole.Add(other.vertices[other.indices[i]].at);
    if (item > 49 && 0.0f == mine.muzzle[2] && !mine.hasSlide) return false;
    const bool knife = !mine.hasSlide && !mine.hasMagazine && 31 != item;
    if (knife) {
        // The handle is the end that is not the blade, and longer ones are not held elsewhere.
        out = mine;
        out.grip[1] = 0.0f;
        out.grip[2] = whole.hi[2] - std::min(0.060f, 0.24f * (whole.hi[2] - whole.lo[2]));
        const Extent e = Between(other, nullptr, 0, out.grip[2] - 0.02f, out.grip[2] + 0.02f, -1.0f, 1.0f);
        if (e.count) { out.grip[0] = 0.5f * (e.lo[0] + e.hi[0]); out.grip[1] = 0.5f * (e.lo[1] + e.hi[1]); out.gripHalf = MirvVrFigure::Clamp(0.5f * (e.hi[0] - e.lo[0]), 0.006f, 0.018f); }
        Measure(other, part, out);
        return true;
    }
    // Two guns in one model, or something lying on its side.
    if (whole.hi[0] - whole.lo[0] > (item == 14 || item == 28 || item == 9 || item == 40 ? 0.30f : 0.16f)) return false;

    // --- the outline round the grip ---
    Outline a, b;
    a.Fill(own, nullptr, 0);
    b.Fill(other, nullptr, 0);
    const int gx = Outline::X(mine.grip[2]), gy = Outline::Y(mine.grip[1]);
    const int x0 = gx - 34, x1 = gx + 22, y0 = gy - 24, y1 = gy + 28;        // ahead is less
    int sum = 0;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) sum += a.At(x, y) ? 1 : 0;
    if (sum < 100) return false;
    float best = -1e9f, fits = 0.0f;
    int bx = 0, by = 0;
    const auto look = [&](int dx, int dy) {
        int both = 0, one = 0;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const bool p = a.At(x, y), q = b.At(x + dx, y + dy); both += p && q; one += p != q; }
        const float fit = (float)both / (float)std::max(1, both + one);
        const float score = fit - 0.0012f * (float)std::abs(dx) - 0.0020f * (float)std::abs(dy);
        if (score > best) { best = score; fits = fit; bx = dx; by = dy; }
    };
    for (int dy = -24; dy <= 24; dy += 2) for (int dx = -56; dx <= 56; dx += 2) look(dx, dy);
    { const int cx = bx, cy = by; for (int dy = cy - 2; dy <= cy + 2; dy++) for (int dx = cx - 2; dx <= cx + 2; dx++) look(dx, dy); }
    if (fits < 0.42f) return false;
    const float dz = (float)bx * Outline::kCell, dy = (float)by * Outline::kCell;

    out = mine;
    out.fits = fits;
    const auto moved = [&](float p[3]) { p[1] += dy; p[2] += dz; };
    moved(out.grip); moved(out.trigger); moved(out.magazine); moved(out.slide); moved(out.front); moved(out.muzzle);
    out.sights += dy;

    // --- the grip itself, across what is there ---
    {
        const int y = Outline::Y(out.grip[1]);
        int from = Outline::X(out.grip[2]), to = from;
        if (b.At(from, y)) {
            while (b.At(from - 1, y) && to - from < 40) from--;
            while (b.At(to + 1, y) && to - from < 40) to++;
            const float wide = (float)(to - from + 1) * Outline::kCell;
            if (wide > 0.024f && wide < 0.066f) out.grip[2] += 0.7f * (((float)(from + to + 1) * 0.5f - (float)(Outline::kAlong / 2)) * Outline::kCell - out.grip[2]);
        }
        const Extent e = Between(other, nullptr, 0, out.grip[2] - 0.012f, out.grip[2] + 0.012f, out.grip[1] - 0.012f, out.grip[1] + 0.012f);
        if (e.count) { out.grip[0] = 0.5f * (e.lo[0] + e.hi[0]); out.gripHalf = MirvVrFigure::Clamp(0.5f * (e.hi[0] - e.lo[0]), 0.010f, 0.022f); }
        if (fabsf(out.grip[0]) > 0.02f) out.grip[0] = 0.0f;
    }

    // --- its magazine, where the model does not say which part that is ---
    bool magazine = false;
    for (size_t i = 0; i < part.size() && !magazine; i++) magazine = kPartMagazine == part[i];
    if (!magazine && mine.hasMagazine) {
        // What lies within our own's outline, and clear of the rest of the gun.
        Outline m;
        std::vector<uint8_t> only(ownPart.size());
        for (size_t i = 0; i < only.size(); i++) only[i] = kPartMagazine == ownPart[i] ? 0 : 1;
        m.Fill(own, &only, 1);
        Outline rest;
        rest.Fill(own, &ownPart, kPartMagazine);
        const auto inside = [&](const float p[3]) {
            const int x = Outline::X(p[2] - dz), y = Outline::Y(p[1] - dy);
            if (rest.At(x, y)) return false;
            for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) if (m.At(x + i, y + j)) return true;
            return false;
        };
        size_t found = 0;
        std::vector<uint8_t> maybe = part;
        for (size_t i = 0; i < part.size(); i++) {
            int in = 0;
            for (int k = 0; k < 3; k++) in += inside(other.vertices[other.indices[3 * i + (size_t)k]].at);
            if (in >= 2 && 0 == part[i]) { maybe[i] = kPartMagazine; found++; }
        }
        if (found > 20 && found < part.size() / 2) part.swap(maybe);
    }
    const GunPlaces guess = out;
    Measure(other, part, out);
    if (!out.hasMagazine) memcpy(out.magazine, guess.magazine, sizeof(out.magazine));
    // A part named like it that is somewhere else entirely is another.
    if (out.hasSlide) {
        const float away = sqrtf((out.slide[1] - guess.slide[1]) * (out.slide[1] - guess.slide[1]) + (out.slide[2] - guess.slide[2]) * (out.slide[2] - guess.slide[2]));
        const bool pistol = 0.0f == mine.frontHalf[0];
        if (away > 0.12f || pistol) memcpy(out.slide, guess.slide, sizeof(out.slide));
    } else memcpy(out.slide, guess.slide, sizeof(out.slide));

    // --- the front, as thick as it is there ---
    if (mine.frontHalf[0] > 0.0f) {
        const Extent e = Between(other, &part, kPartMagazine, guess.front[2] - 0.04f, guess.front[2] + 0.04f, guess.front[1] - mine.frontHalf[1] - 0.012f, guess.front[1] + mine.frontHalf[1] + 0.012f);
        if (e.count) {
            e.Middle(out.front);
            out.front[0] = 0.0f; out.front[2] = guess.front[2];
            for (int k = 0; k < 2; k++) out.frontHalf[k] = MirvVrFigure::Clamp(0.5f * (e.hi[k] - e.lo[k]), 0.012f, k ? 0.045f : 0.032f);
        }
    }
    // --- and the sights ---
    {
        const Extent top = Between(other, &part, kPartMagazine, mine.grip[2] + dz - 0.22f, mine.grip[2] + dz + 0.06f, out.grip[1], 1.0f);
        const bool scoped = 9 == item || 40 == item || 11 == item || 38 == item || 8 == item || 39 == item;
        if (top.count && 0.0f != mine.frontHalf[0]) { const float s = top.hi[1] - (scoped ? 0.022f : 0.004f); if (fabsf(s - out.sights) < 0.05f) out.sights = s; }
    }
    return true;
}
