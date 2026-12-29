#pragma once

// The Dual Berettas: two guns, two triggers, one count.
//
// CS2 has one magazine for the pair, 30 rounds, one aim and one fire button. Here each gun has its
// own share of those rounds, and the two always come to exactly what CS2 says there is: nothing is
// added, and nothing is told to CS2. CS2 itself fires them in turn, the left one first, and with one
// round left it stands in the right one while the left one is open. Shares are dealt the same way.
//
// Nothing here touches the game or the headset. Tested in tests/test-pair.cpp.

namespace AfxVrPair {

enum { kLeft = 0, kRight = 1, kNeither = -1 };

const int kEach = 15;                // a magazine of one of them
const double kFillSeconds = 1.9;     // half of what CS2 takes for the two

// What became of asking for a reload.
enum Reload { kUnderWay, kPressReload, kFull, kNoneLeft };

// One gun can be reloaded without the other, though CS2 only knows the pair. CS2's own reload puts
// 30 in, for one of its magazines; the gun that was meant gets its 15 of them, the other keeps what
// it had, and what is left over waits: it fills that other gun without another magazine if it still
// covers a full one. So what the guns hold is never more than what CS2 says there is.
class Rounds {
public:
    // Once a frame with the pair in the hand: which pair it is, what CS2 counts in it (-1: not
    // known), whether CS2 is reloading, and which gun fired last.
    void See(double now, unsigned weapon, int clip, bool reloading, int by) {
        m_Known = clip >= 0;
        m_Filled = 0;
        if (!m_Known) return;
        Pair * p = nullptr;
        for (Pair & o : m_Pairs) if (o.used && o.weapon == weapon) p = &o;
        if (!p) {
            // One not seen before, in the place of the one that was seen longest ago.
            p = &m_Pairs[0];
            for (Pair & o : m_Pairs) if (o.used < p->used) p = &o;
            p->weapon = weapon;
            Deal(*p, clip);
        }
        if (weapon != m_Weapon || !m_Now) { m_Weapon = weapon; m_Asked = 0; m_Until[0] = m_Until[1] = 0.0; }
        m_Now = p;
        p->used = ++m_Clock;
        if (clip > p->clip) {
            // More than before: CS2 has reloaded. What was on its way without it is in there too.
            const int whole = m_Asked | (m_Until[0] > 0.0 ? 1 : 0) | (m_Until[1] > 0.0 ? 2 : 0);
            if (!m_Asked || 3 == whole) Deal(*p, clip);
            else Fill(*p, 2 == whole ? kRight : kLeft, clip);
            m_Filled = m_Asked ? whole : 3;
            m_Asked = 0;
            m_Until[0] = m_Until[1] = 0.0;
        }
        for (int gone = p->clip - clip; gone > 0; gone--) {
            const int from = (kLeft == by || kRight == by) && p->has[by] > 0 ? by : Turn(p->has[0], p->has[1]);
            if (p->has[from] > 0) p->has[from]--;
        }
        p->clip = clip;
        for (int gun = 0; gun < 2; gun++) if (m_Until[gun] > 0.0 && now >= m_Until[gun]) {
            m_Until[gun] = 0.0;
            Fill(*p, gun, clip);
            m_Filled |= 1 << gun;
        }
        // Never more than there is, whatever CS2 did in between.
        while (p->has[0] + p->has[1] > clip) p->has[Turn(p->has[0], p->has[1])]--;
        if (reloading) { m_Reloading = true; m_Since = now; }
        else if (m_Reloading ? now - m_Since > 0.3 : now - m_Since > 1.0) { m_Reloading = false; m_Asked = 0; }     // it was broken off, or never began
        m_InGame = reloading;
    }
    // Asks for a full magazine in `guns`: 1 the left one, 2 the right one, 3 both. `reserve`: whether
    // CS2 has another magazine. After kPressReload CS2's own reload has to be pressed.
    Reload Ask(double now, int guns, bool reserve) {
        if (!m_Known || !m_Now) return kPressReload;
        Pair & p = *m_Now;
        for (int gun = 0; gun < 2; gun++) if (p.has[gun] >= kEach || m_Until[gun] > 0.0) guns &= ~(1 << gun);
        if (0 == guns) return m_Until[0] > 0.0 || m_Until[1] > 0.0 ? kUnderWay : kFull;
        if (m_Asked) { m_Asked |= guns; return kUnderWay; }
        if (m_InGame) return kUnderWay;
        int want = 0;
        for (int gun = 0; gun < 2; gun++) want += (guns >> gun & 1) || m_Until[gun] > 0.0 ? kEach : p.has[gun];
        const int waiting = p.clip - p.has[0] - p.has[1];
        if (p.clip >= want || (!reserve && waiting > 0)) {
            for (int gun = 0; gun < 2; gun++) if (guns >> gun & 1) m_Until[gun] = now + kFillSeconds;
            return kUnderWay;
        }
        if (!reserve) return kNoneLeft;
        m_Asked = guns;
        m_Since = now;
        m_Reloading = false;
        return kPressReload;
    }
    // Another weapon is in the hand: a reload that was under way is broken off.
    void PutAway() { m_Asked = m_Filled = 0; m_Until[0] = m_Until[1] = 0.0; m_InGame = m_Reloading = false; }
    bool Known() const { return m_Known; }
    int In(int gun) const { return m_Known && m_Now ? m_Now->has[gun] : 0; }
    // Its magazine is out.
    bool Filling(int gun) const { return m_Known && (m_Until[gun] > 0.0 || (m_InGame && (0 == m_Asked || (m_Asked >> gun & 1)))); }
    // The ones that have just been filled, for one frame.
    int Filled() const { return m_Filled; }
    // Nothing in it, or in both, while CS2 still counts some: the trigger must not reach CS2.
    bool Empty(int gun) const { return m_Known && m_Now && m_Now->clip > 0 && 0 == m_Now->has[gun]; }
    bool BothEmpty() const { return m_Known && 0 == In(0) + In(1); }
    // Whose turn it is with one trigger for both, when `waiting` shots of each are on their way.
    int Next(const int waiting[2]) const { return m_Known ? Turn(In(0) - waiting[0], In(1) - waiting[1]) : (waiting[0] > waiting[1] ? kRight : kLeft); }
private:
    struct Pair { unsigned weapon = 0, used = 0; int clip = 0, has[2] = { 0, 0 }; } m_Pairs[6];
    Pair * m_Now = nullptr;
    unsigned m_Clock = 0, m_Weapon = 0;
    bool m_Known = false, m_Reloading = false, m_InGame = false;
    int m_Asked = 0, m_Filled = 0;
    double m_Until[2] = { 0.0, 0.0 }, m_Since = 0.0;
    static void Deal(Pair & p, int clip) { p.clip = clip; p.has[0] = clip / 2; p.has[1] = clip - clip / 2; }
    static void Fill(Pair & p, int gun, int clip) {
        const int room = clip - p.has[1 - gun], full = room < kEach ? room : kEach;
        if (full > p.has[gun]) p.has[gun] = full;
        p.clip = clip;
    }
    static int Turn(int left, int right) { return left >= right && left > 0 ? kLeft : kRight; }
};

// A hand that comes down to its hip and stays there for a moment. Once for each time: it has to have
// been away in between, so an arm that hangs there does nothing more.
class Hip {
public:
    bool Step(double now, float distance) {
        if (distance > 0.26f) { m_Away = true; m_Since = -1.0; }
        if (!m_Away) return false;
        if (!(distance < 0.17f)) { m_Since = -1.0; return false; }
        if (m_Since < 0.0) m_Since = now;
        if (now - m_Since < 0.12) return false;
        m_Away = false;
        return true;
    }
    bool Away() const { return m_Away; }
    void Reset() { *this = Hip(); m_Away = false; }     // a hand that is there already has to leave first
private:
    bool m_Away = true;
    double m_Since = -1.0;
};

// The two guns take turns at CS2's one aim and one button. A pull is remembered until the gun
// before it is done, so pulling both at once fires both, one right after the other.
class Turns {
public:
    // First in every frame: what was under way before a pause is forgotten, and not what is pulled now.
    void Begin(double now) { if (m_Last > 0.0 && now - m_Last > 0.3) Reset(); m_Last = now; }
    void Want(int gun, bool leftHand) {
        if (m_Count < 2) { m_Waiting[m_Count] = gun; m_ByLeft[m_Count++] = kLeft == gun && leftHand; }
    }
    // `atLeft`, `atRight`: CS2's aim is where that hand points. `late`: after so many frames it has
    // had time enough to get there. `shot`: CS2 has fired. True while the button is to be down.
    bool Step(double now, bool atLeft, bool atRight, int late, bool shot) {
        if (kDown == m_Phase && (shot || now - m_Since > 0.25)) { m_Phase = kUp; m_Since = now; m_Frames = 0; }
        else if (kUp == m_Phase && ++m_Frames >= 2 && now - m_Since > 0.02) m_Phase = kIdle;
        if (kIdle == m_Phase && m_AtLeft && ((atRight && now - m_Since > 0.05) || now - m_Since > 0.3)) m_AtLeft = false;
        if (kIdle == m_Phase && m_Count > 0) {
            m_Gun = m_Waiting[0];
            const bool left = m_ByLeft[0];
            // From one hand to the other the aim has a way to go. From the right to itself it has none.
            m_Travels = left || m_AtLeft;
            m_AtLeft = left;
            m_Waiting[0] = m_Waiting[1]; m_ByLeft[0] = m_ByLeft[1];
            m_Count--;
            m_Phase = kAiming;
            m_Since = now;
            m_Frames = 0;
            if (m_Travels) return false;
        }
        if (kAiming == m_Phase) {
            m_Frames++;
            if (!m_Travels || ((m_AtLeft ? atLeft : atRight) && m_Frames >= 3) || m_Frames >= late) { m_Phase = kDown; m_Since = now; }
        }
        return kDown == m_Phase;
    }
    // Whether CS2's aim belongs to the left hand now.
    bool AimsLeft() const { return m_AtLeft && kIdle != m_Phase; }
    // The gun that a shot seen now came from.
    int Gun() const { return m_Gun; }
    bool Busy() const { return kIdle != m_Phase; }
    void OnTheirWay(int out[2]) const {
        out[0] = out[1] = 0;
        for (int i = 0; i < m_Count; i++) out[m_Waiting[i]]++;
        if (kAiming == m_Phase || kDown == m_Phase) out[m_Gun]++;
    }
    void Reset() { *this = Turns(); }
private:
    enum Phase { kIdle, kAiming, kDown, kUp } m_Phase = kIdle;
    int m_Waiting[2] = { 0, 0 }, m_Count = 0, m_Gun = kNeither, m_Frames = 0;
    bool m_ByLeft[2] = { false, false }, m_AtLeft = false, m_Travels = false;
    double m_Since = 0.0, m_Last = 0.0;
};

} // namespace AfxVrPair
