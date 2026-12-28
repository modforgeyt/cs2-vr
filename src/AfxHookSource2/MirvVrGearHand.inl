// The hands of the body: a real hand's shape (MirvVrHandMesh.h), brought to our own bones and
// dressed in a glove: grey cloth with a dark palm for a CT, leather without finger ends for a T.
// Part of MirvVrGear.cpp.

struct HandPoint {
    V3 at;
    float share[MirvVrHandMesh::kJoints];
};
struct HandShape { std::vector<HandPoint> points; std::vector<uint32_t> index; };

// The shape once more with four triangles for each, on a smooth surface through them (Loop's).
HandShape Smoother(const HandShape & in) {
    HandShape out;
    const size_t n = in.points.size();
    struct Edge { uint32_t across[2]; int count; uint32_t point; };
    std::map<std::pair<uint32_t, uint32_t>, Edge> edges;
    std::vector<std::vector<uint32_t>> near(n);
    for (size_t i = 0; i < in.index.size(); i += 3) for (int k = 0; k < 3; k++) {
        const uint32_t a = in.index[i + (size_t)k], b = in.index[i + (size_t)(k + 1) % 3], c = in.index[i + (size_t)(k + 2) % 3];
        Edge & e = edges.insert(std::make_pair(std::make_pair(std::min(a, b), std::max(a, b)), Edge{ { c, c }, 0, 0 })).first->second;
        if (e.count < 2) e.across[e.count] = c;
        if (0 == e.count++) { near[a].push_back(b); near[b].push_back(a); }
    }
    const auto add = [](HandPoint & to, const HandPoint & p, float much) { to.at = to.at + p.at * much; for (int k = 0; k < MirvVrHandMesh::kJoints; k++) to.share[k] += p.share[k] * much; };
    const auto none = []() { HandPoint p; p.at = V3(0, 0, 0); memset(p.share, 0, sizeof(p.share)); return p; };
    for (size_t i = 0; i < n; i++) {
        const float c = 0.375f + 0.25f * cosf(2 * kPi / (float)near[i].size()), each = (0.625f - c * c) / (float)near[i].size();
        HandPoint p = none();
        // Half of what the rule takes in, so that finger ends keep their length.
        add(p, in.points[i], 1 - 0.5f * each * (float)near[i].size());
        for (uint32_t k : near[i]) add(p, in.points[k], 0.5f * each);
        out.points.push_back(p);
    }
    for (auto & e : edges) {
        HandPoint p = none();
        add(p, in.points[e.first.first], 0.4375f); add(p, in.points[e.first.second], 0.4375f);
        add(p, in.points[e.second.across[0]], 0.0625f); add(p, in.points[e.second.across[1]], 0.0625f);
        e.second.point = (uint32_t)out.points.size();
        out.points.push_back(p);
    }
    for (size_t i = 0; i < in.index.size(); i += 3) {
        const uint32_t a = in.index[i], b = in.index[i + 1], c = in.index[i + 2];
        const auto mid = [&](uint32_t p, uint32_t q) { return edges.at(std::make_pair(std::min(p, q), std::max(p, q))).point; };
        const uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a), four[12] = { a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca };
        out.index.insert(out.index.end(), four, four + 12);
    }
    return out;
}

const HandShape & BareHand() {
    static const HandShape shape = [] {
        using namespace MirvVrHandMesh;
        HandShape s;
        s.points.resize((size_t)kPoints);
        for (int i = 0; i < kPoints; i++) {
            HandPoint & p = s.points[(size_t)i];
            p.at = V3(kAt[i][0] * 1e-5f, kAt[i][1] * 1e-5f, kAt[i][2] * 1e-5f);
            memset(p.share, 0, sizeof(p.share));
            float all = 0;
            for (int k = 0; k < 4; k++) all += kMoved[i][2 * k + 1];
            for (int k = 0; k < 4; k++) if (kMoved[i][2 * k] < kJoints) p.share[kMoved[i][2 * k]] += (float)kMoved[i][2 * k + 1] / all;
        }
        for (int i = 0; i < kTriangles; i++) for (int k = 0; k < 3; k++) s.index.push_back(kTriangle[i][k]);
        return Smoother(Smoother(s));
    }();
    return shape;
}

// One point of a hand on our bones.
struct Dressed {
    V3 at, out;                      // where, and which way the skin looks
    float bone[Fig::kBones];         // what moves it
    int finger;                      // -1 for the palm and the back of the hand
    float past;                      // how far beyond the end of a short glove, for a finger
    float fromJoint = 1.0f, crease = 0.0f;       // how far from its nearest joint, for a finger
    float round;                     // near the middle of a knuckle: 0 to 1
    float back;                      // 1 where it is the back of the hand or a finger, -1 for the inside
    float fold = 0.0f;               // how deep it lies in a fold of the skin
};

struct HandMaker {
    const Fig::Build & b;
    int s;
    V3 wrist, y, n, thumb;
    std::vector<Dressed> points;
    V3 J(int f, int j) const { return From(j < 3 ? b.joint[Fig::Finger(s, f, j)] : b.tip[s][f]); }

    HandMaker(const Fig::Build & build, int side, const V3 & w, const V3 & along, const V3 & back, const V3 & toThumb) : b(build), s(side), wrist(w), y(along), n(back), thumb(toThumb) {
        using namespace MirvVrHandMesh;
        const HandShape & h = BareHand();
        const float sideways = s ? 1.0f : -1.0f;
        struct Frame3 { V3 at, right, up, along; float longer, wider; };
        Frame3 from[kJoints], to[kJoints];
        const auto joint = [](int k) { return V3(kJoint[k][0], kJoint[k][1], kJoint[k][2]); };
        const auto frame = [](const V3 & at, const V3 & next, const V3 & up, float mirror) {
            Frame3 f;
            f.at = at; f.along = Unit(next - at); f.up = Unit(up - f.along * Dot(up, f.along)); f.right = Cross(f.along, f.up) * mirror;
            f.longer = Length(next - at); f.wider = 1;
            return f;
        };
        const auto up = [](int k) { return V3(kBack[k][0], kBack[k][1], kBack[k][2]); };
        from[0] = frame(joint(0), joint(11), up(0), 1);
        to[0] = frame(wrist, J(2, 0), n, sideways);
        const auto palm = [&](const V3 & p) { const V3 d = p - from[0].at; const float size = to[0].longer / from[0].longer; return to[0].at + (to[0].right * Dot(d, from[0].right) + to[0].up * Dot(d, from[0].up) + to[0].along * Dot(d, from[0].along)) * size; };
        for (int f = 0; f < 5; f++) {
            const int first = 0 == f ? 1 : 5 * f + 1, tip = 5 * f + 4;
            const V3 whole = Unit(J(f, 3) - J(f, 0)), top = 0 == f ? n * 0.45f + thumb * 0.90f : n;
            for (int j = 0; j < 3; j++) {
                const int k = first + j;
                V3 next = joint(k + 1);
                if (2 == j) {                 // its last joint is inside the finger's end; ours is at the end
                    const V3 way = Unit(next - joint(k));
                    float far_ = 0;
                    for (const HandPoint & p : h.points) if (p.share[k] + p.share[tip] > 0.5f) far_ = std::max(far_, Dot(p.at - joint(k), way));
                    next = joint(k) + way * far_;
                }
                from[k] = frame(joint(k), next, up(k), 1);
                to[k] = frame(J(f, j), J(f, j + 1), top - whole * Dot(top, whole), sideways);
                to[k].wider = 1.10f;
            }
            from[tip] = from[first + 2]; to[tip] = to[first + 2];
            if (f > 0) { const int k = 5 * f; from[k] = frame(joint(k), joint(k + 1), up(k), 1); to[k] = frame(palm(joint(k)), J(f, 0), n, sideways); }
        }
        for (const HandPoint & p : h.points) {
            Dressed d;
            d.at = V3(0, 0, 0);
            memset(d.bone, 0, sizeof(d.bone));
            float most = 0, fingers[5] = {};
            V3 along(0, 0, 0);
            for (int k = 0; k < kJoints; k++) {
                if (p.share[k] <= 0) continue;
                const V3 q = p.at - from[k].at;
                d.at = d.at + (to[k].at + to[k].right * (Dot(q, from[k].right) * to[k].wider) + to[k].up * (Dot(q, from[k].up) * to[k].wider) + to[k].along * (Dot(q, from[k].along) * to[k].longer / from[k].longer)) * p.share[k];
                along = along + to[k].along * p.share[k];
                const int f = 0 == k ? -1 : k < 5 ? 0 : k / 5, j = 0 == k ? -1 : k < 5 ? k - 1 : k % 5 - 1;
                if (j < 0) { d.bone[Fig::Of(s, Fig::kHand)] += p.share[k]; continue; }
                d.bone[Fig::Finger(s, f, std::min(j, 2))] += p.share[k];
                fingers[f] += p.share[k];
            }
            d.finger = -1;
            for (int f = 0; f < 5; f++) if (fingers[f] > std::max(most, 0.35f)) { most = fingers[f]; d.finger = f; }
            d.past = -0.05f; d.round = 0;
            if (d.finger >= 0) {
                const int j = 0 == d.finger ? 1 : 0;
                const V3 a = J(d.finger, j), way = J(d.finger, j + 1) - a;
                d.past = Dot(d.at - a, Unit(way)) - Length(way) * (0 == d.finger ? 0.30f : 0.62f);
                // The web beside a finger is the palm's, however far out it is.
                float beyond = 0;
                for (int k = j; k < 3; k++) beyond += d.bone[Fig::Finger(s, d.finger, k)];
                d.past = std::min(d.past, (beyond - 0.6f) * 0.05f);
            }
            d.crease = 0;
            if (d.finger >= 0) for (int k = 0 == d.finger ? 1 : 0; k < 3; k++) {       // how far along from each joint
                const V3 way = Unit(Unit(J(d.finger, k + 1) - J(d.finger, k)) + (k > 0 ? Unit(J(d.finger, k) - J(d.finger, k - 1)) : V3(0, 0, 0)));
                const float x = Dot(d.at - J(d.finger, k), way);
                if (k > 0 && fabsf(x) < fabsf(d.fromJoint)) { d.fromJoint = x; d.crease = 1; }
            }
            for (int f = 0; f < 5; f++) for (int k = 0 == f ? 1 : 0; k < 3; k++) { const float away = Length(d.at - J(f, k)); d.round = std::max(d.round, 1 - Ease(0.009f, 0.017f, away)); }
            points.push_back(d);
        }
        // Which way each looks, from the triangles round it.
        for (Dressed & d : points) d.out = V3(0, 0, 0);
        for (size_t i = 0; i < h.index.size(); i += 3) {
            Dressed & a = points[h.index[i]], & c = points[h.index[i + (s ? 1 : 2)]], & e = points[h.index[i + (s ? 2 : 1)]];
            const V3 f = Cross(c.at - a.at, e.at - a.at);
            a.out = a.out + f; c.out = c.out + f; e.out = e.out + f;
        }
        for (Dressed & d : points) {
            d.out = Unit(d.out);
            float mine = 0;
            for (int k = 0; k < 3; k++) mine += d.bone[Fig::Finger(s, 0, k)];
            const V3 way = Unit(J(0, 3) - J(0, 0)), t = n * 0.45f + thumb * 0.90f, top = Unit(Mix(n, Unit(t - way * Dot(t, way)), Ease(0.0f, 1.0f, mine)));
            d.back = Dot(d.out, top);
            // Where a finger bends its skin folds: one deep line inside, wrinkles over the knuckle.
            d.fold = 0;
            if (d.crease > 0) {
                const float x = d.fromJoint / 0.0011f, y2 = d.fromJoint / 0.0050f, in = Ease(0.1f, -0.5f, d.back), over = Ease(0.3f, 0.8f, d.back);
                d.fold = -0.0008f * in * expf(-x * x) - 0.00035f * over * expf(-y2 * y2) * (0.5f + 0.5f * cosf(d.fromJoint * 2 * kPi / 0.0032f));
            }
        }
    }

    static Dressed Between(const Dressed & a, const Dressed & c, float t) {
        Dressed d = t < 0.5f ? a : c;
        d.at = Mix(a.at, c.at, t); d.out = Unit(Mix(a.out, c.out, t));
        d.past = a.past + (c.past - a.past) * t; d.fold = a.fold + (c.fold - a.fold) * t; d.round = a.round + (c.round - a.round) * t; d.back = a.back + (c.back - a.back) * t;
        for (int k = 0; k < Fig::kBones; k++) d.bone[k] = a.bone[k] + (c.bone[k] - a.bone[k]) * t;
        return d;
    }
    typedef std::vector<Dressed> Tris;      // three for each
    Tris All() const {
        const HandShape & h = BareHand();
        Tris t;
        for (size_t i = 0; i < h.index.size(); i += 3) { t.push_back(points[h.index[i]]); t.push_back(points[h.index[i + (s ? 1 : 2)]]); t.push_back(points[h.index[i + (s ? 2 : 1)]]); }
        return t;
    }
    // Cuts where `much` goes through nothing, and keeps what is above; `edge` takes the cut, two for each.
    template <class T> static Tris Above(const Tris & in, T much, Tris * edge = nullptr) {
        Tris out;
        for (size_t i = 0; i < in.size(); i += 3) {
            float v[3];
            for (int k = 0; k < 3; k++) v[k] = much(in[i + (size_t)k]);
            Dressed ring[4], cut[2];
            int count = 0, cuts = 0;
            for (int k = 0; k < 3; k++) {
                const Dressed & a = in[i + (size_t)k], & c = in[i + (size_t)(k + 1) % 3];
                const float va = v[k], vc = v[(k + 1) % 3];
                if (va >= 0) ring[count++] = a;
                if ((va >= 0) != (vc >= 0)) { const Dressed m = Between(a, c, va / (va - vc)); ring[count++] = m; if (cuts < 2) cut[cuts++] = m; }
            }
            for (int k = 2; k < count; k++) { out.push_back(ring[0]); out.push_back(ring[k - 1]); out.push_back(ring[k]); }
            if (edge && 2 == cuts) { edge->push_back(cut[0]); edge->push_back(cut[1]); }
        }
        return out;
    }

    // From the middle of a finger outwards, where its skin is. False if there is none that way.
    bool Skin1(const Tris & t, int finger, const V3 & from, const V3 & way, V3 & at) const {
        float best = 0;
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            if (t[i].finger != finger) continue;
            const V3 a = t[i].at, u = t[i + 1].at - a, v = t[i + 2].at - a, h = Cross(way, v);
            const float det = Dot(u, h);
            if (fabsf(det) < 1e-12f) continue;
            const V3 o = from - a, q = Cross(o, u);
            const float p1 = Dot(o, h) / det, p2 = Dot(way, q) / det, far_ = Dot(v, q) / det;
            if (p1 >= -0.001f && p2 >= -0.001f && p1 + p2 <= 1.001f && far_ > best && far_ < 0.02f) best = far_;
        }
        at = from + way * best;
        return best > 0;
    }
};
