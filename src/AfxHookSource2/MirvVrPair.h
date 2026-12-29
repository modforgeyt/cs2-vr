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

class Rounds {
public:
    // Once a frame with the pair in the hand: which pair it is, what CS2 counts in it (-1: not
    // known), and which gun fired last.
    void See(unsigned weapon, int clip, int by) {
        m_Known = clip >= 0;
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
        p->used = ++m_Clock;
        // More than before is a fresh magazine in each.
        if (clip > p->has[0] + p->has[1]) Deal(*p, clip);
        for (int gone = p->has[0] + p->has[1] - clip; gone > 0; gone--) {
            const int from = (kLeft == by || kRight == by) && p->has[by] > 0 ? by : Turn(p->has[0], p->has[1]);
            p->has[from]--;
        }
        m_Has[0] = p->has[0];
        m_Has[1] = p->has[1];
    }
    bool Known() const { return m_Known; }
    int In(int gun) const { return m_Has[gun]; }
    // Empty, while the other one is not. With both empty the trigger is CS2's, which reloads.
    bool Empty(int gun) const { return m_Known && 0 == m_Has[gun] && m_Has[1 - gun] > 0; }
    // Whose turn it is with one trigger for both, when `waiting` shots of each are on their way.
    int Next(const int waiting[2]) const { return m_Known ? Turn(m_Has[0] - waiting[0], m_Has[1] - waiting[1]) : (waiting[0] > waiting[1] ? kRight : kLeft); }
    void Forget() { *this = Rounds(); }
private:
    struct Pair { unsigned weapon = 0, used = 0; int has[2] = { 0, 0 }; } m_Pairs[6];
    unsigned m_Clock = 0;
    bool m_Known = false;
    int m_Has[2] = { 0, 0 };
    static void Deal(Pair & p, int clip) { p.has[0] = clip / 2; p.has[1] = clip - clip / 2; }
    static int Turn(int left, int right) { return left >= right && left > 0 ? kLeft : kRight; }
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
