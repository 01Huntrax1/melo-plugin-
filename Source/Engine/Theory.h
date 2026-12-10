#pragma once
// Music theory helpers: scales, chords, voicings, key / input-type detection.
#include "Types.h"

namespace melo
{
using PcWeights = std::array<double, 12>;

struct KeyInfo
{
    int tonic = 0;
    bool minor = false;
    double confidence = 0.0;
};

inline const char* noteName (int pc)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[mod12 (pc)];
}
inline std::string keyName (const KeyInfo& k) { return std::string (noteName (k.tonic)) + (k.minor ? " minor" : " major"); }

struct Scale
{
    int tonic = 0;
    bool minor = false;

    static const std::array<int, 7>& steps (bool minor)
    {
        static const std::array<int, 7> maj { 0, 2, 4, 5, 7, 9, 11 };
        static const std::array<int, 7> min { 0, 2, 3, 5, 7, 8, 10 };
        return minor ? min : maj;
    }
    bool contains (int pc) const
    {
        const int r = mod12 (pc - tonic);
        for (int s : steps (minor)) if (s == r) return true;
        return false;
    }
    int snap (int pitch) const
    {
        for (int d = 0; d < 7; ++d)
        {
            if (contains (pitch - d)) return pitch - d;
            if (contains (pitch + d)) return pitch + d;
        }
        return pitch;
    }
    int step (int pitch, int n) const
    {
        int p = snap (pitch);
        const int dir = n < 0 ? -1 : 1;
        for (int i = 0; i < std::abs (n); ++i) { do { p += dir; } while (!contains (p)); }
        return p;
    }
};

struct Chord
{
    int root = 0;
    std::vector<int> iv { 0, 4, 7 };
    int degree = -1;
    bool borrowed = false;

    std::vector<int> pcs() const { std::vector<int> r; for (int i : iv) r.push_back (mod12 (root + i)); return r; }
    bool hasPc (int pc) const { for (int i : iv) if (mod12 (root + i) == mod12 (pc)) return true; return false; }
    bool sameAs (const Chord& o) const { return root == o.root && iv == o.iv; }
    int third() const { return iv.size() > 1 ? mod12 (iv[1]) : 4; }
    bool isTriad() const { return iv.size() == 3 && (third() == 3 || third() == 4) && mod12 (iv[2]) == 7; }

    std::string name() const
    {
        std::vector<int> p;
        for (int i : iv) p.push_back (mod12 (i));
        std::sort (p.begin(), p.end());
        p.erase (std::unique (p.begin(), p.end()), p.end());
        struct E { std::vector<int> p; const char* s; };
        static const E table[] = { { { 0, 4, 7 }, "" }, { { 0, 3, 7 }, "m" }, { { 0, 3, 6 }, "dim" }, { { 0, 4, 8 }, "aug" },
                                   { { 0, 2, 7 }, "sus2" }, { { 0, 5, 7 }, "sus4" }, { { 0, 2, 4, 7 }, "add9" },
                                   { { 0, 2, 3, 7 }, "m(add9)" }, { { 0, 4, 5, 7 }, "add11" }, { { 0, 3, 5, 7 }, "m(add11)" } };
        for (auto& e : table) if (e.p == p) return std::string (noteName (root)) + e.s;
        return std::string (noteName (root)) + "?";
    }
};

inline Chord makeChord (int root, std::vector<int> iv, int degree = -1, bool borrowed = false)
{
    Chord c; c.root = mod12 (root); c.iv = std::move (iv); c.degree = degree; c.borrowed = borrowed; return c;
}

// 7 diatonic triads (+ the harmonic-minor V as an 8th candidate in minor keys).
inline std::vector<Chord> diatonicChords (const Scale& sc)
{
    std::vector<Chord> r;
    const auto& s = Scale::steps (sc.minor);
    for (int d = 0; d < 7; ++d)
        r.push_back (makeChord (sc.tonic + s[d],
                                { 0, mod12 (s[(d + 2) % 7] - s[d]), mod12 (s[(d + 4) % 7] - s[d]) }, d));
    if (sc.minor) r.push_back (makeChord (sc.tonic + 7, { 0, 4, 7 }, 4));
    return r;
}

// Modal interchange: chords borrowed from the parallel mode, ordered by how common they are.
//  - major key: chords involving b6 first (iv, bVI), then bVII and bIII. A minor v is NOT borrowed: it undermines the tonic.
//  - minor key: the only really common one is the major tonic (Picardy third) at the end of a phrase;
//    IV (Dorian) and bII (Neapolitan) are rarer colours.
inline std::vector<Chord> borrowedChords (const Scale& sc)
{
    std::vector<Chord> r;
    const std::vector<int> M { 0, 4, 7 }, m { 0, 3, 7 };
    if (!sc.minor)
    {
        r.push_back (makeChord (sc.tonic + 5, m, -1, true));   // iv   (Aeolian)
        r.push_back (makeChord (sc.tonic + 8, M, -1, true));   // bVI
        r.push_back (makeChord (sc.tonic + 10, M, -1, true));  // bVII
        r.push_back (makeChord (sc.tonic + 3, M, -1, true));   // bIII
    }
    else
    {
        r.push_back (makeChord (sc.tonic + 0, M, -1, true));   // I    (Picardy third)
        r.push_back (makeChord (sc.tonic + 5, M, -1, true));   // IV   (Dorian)
        r.push_back (makeChord (sc.tonic + 1, M, -1, true));   // bII  (Neapolitan)
    }
    return r;
}

// ---- voicings ---------------------------------------------------------------------
inline int pitchAtOrBelow (int pc, int pitch) { return pitch - mod12 (pitch - pc); }
inline int pitchAtOrAbove (int pc, int pitch) { return pitch + mod12 (pc - pitch); }

// Root-position / inverted chord whose centre is closest to `center`.
inline std::vector<int> voiceNear (const Chord& c, int center)
{
    const int r0 = pitchAtOrBelow (c.root, center);
    std::vector<int> base;
    for (int i : c.iv) base.push_back (r0 + i);
    std::sort (base.begin(), base.end());
    std::vector<int> best;
    double bestDist = 1e9;
    for (size_t k = 0; k < base.size(); ++k)
    {
        std::vector<int> v = base;
        for (size_t j = 0; j < k; ++j) v[j] += 12;
        std::sort (v.begin(), v.end());
        double mean = 0; for (int p : v) mean += p; mean /= double (v.size());
        if (std::abs (mean - center) < bestDist) { bestDist = std::abs (mean - center); best = v; }
    }
    return best;
}

// `n` chord tones directly beneath `top` (never equal to top's pitch class).
inline std::vector<int> chordTonesBelow (const Chord& c, int top, int n)
{
    std::vector<int> v;
    for (int pc : c.pcs())
        if (pc != mod12 (top)) v.push_back (pitchAtOrBelow (pc, top - 1));
    std::sort (v.begin(), v.end(), std::greater<int>());
    if (int (v.size()) > n) v.resize (size_t (n));
    return v;
}

// Voice leading: keep common tones in the same voice, move the other voices as little as possible
// (ideally by step, never more than a third), and stay close to `center` so the register does not drift.
inline std::vector<int> voiceLead (const Chord& c, const std::vector<int>& prev, int center)
{
    if (prev.empty()) return voiceNear (c, center);
    const int r0 = pitchAtOrBelow (c.root, center);
    std::vector<int> base;
    for (int i : c.iv) base.push_back (r0 + i);
    std::sort (base.begin(), base.end());
    std::vector<int> best;
    double bestCost = 1e9;
    for (int shift = -12; shift <= 12; shift += 12)
        for (size_t k = 0; k < base.size(); ++k)
        {
            std::vector<int> v = base;
            for (size_t j = 0; j < k; ++j) v[j] += 12;
            for (auto& p : v) p += shift;
            std::sort (v.begin(), v.end());
            double cost = 0, mean = 0;
            for (size_t i = 0; i < v.size(); ++i)
            {
                int d;
                if (v.size() == prev.size()) d = std::abs (v[i] - prev[i]);
                else { d = 99; for (int p : prev) d = std::min (d, std::abs (v[i] - p)); }
                cost += d + (d > 4 ? 4.0 : 0.0);          // leaps larger than a third are penalised
                mean += v[i];
            }
            mean /= double (v.size());
            cost += 0.15 * std::abs (mean - center);
            if (cost < bestCost) { bestCost = cost; best = v; }
        }
    return best;
}

// Root of the chord inside [lo, lo+11].
inline int rootPitch (const Chord& c, int lo) { return pitchAtOrAbove (c.root, lo); }

// ---- analysis ---------------------------------------------------------------------
inline PcWeights pcWeights (const Notes& notes, int from, int to)
{
    PcWeights w {};
    double sum = 0;
    for (auto& n : notes)
    {
        const int s = std::max (n.start, from), e = std::min (n.end(), to);
        if (e <= s) continue;
        double d = e - s;
        if (n.start >= from && n.start < to && n.start % kPPQ == 0) d += 0.35 * std::min (e - s, kPPQ);
        w[size_t (mod12 (n.pitch))] += d;
        sum += d;
    }
    if (sum > 0) for (auto& x : w) x /= sum;
    return w;
}

inline double chordFit (const Chord& c, const PcWeights& w, double rootBonus = 0.0)
{
    double in = 0, out = 0;
    for (int pc = 0; pc < 12; ++pc) (c.hasPc (pc) ? in : out) += w[size_t (pc)];
    return in - 0.5 * out + rootBonus * w[size_t (c.root)];
}

inline KeyInfo detectKey (const Notes& notes)
{
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    KeyInfo best;
    PcWeights w = pcWeights (notes, 0, 1 << 30);
    double sum = 0; for (double x : w) sum += x;
    if (sum <= 0) return best;
    const double mw = sum / 12.0;
    double bestR = -2;
    for (int minor = 0; minor < 2; ++minor)
        for (int t = 0; t < 12; ++t)
        {
            const double* prof = minor ? min : maj;
            double mp = 0; for (int i = 0; i < 12; ++i) mp += prof[i]; mp /= 12.0;
            double num = 0, dw = 0, dp = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double a = w[size_t (mod12 (t + i))] - mw, b = prof[i] - mp;
                num += a * b; dw += a * a; dp += b * b;
            }
            double r = (dw > 0 && dp > 0) ? num / std::sqrt (dw * dp) : 0;
            if (minor) r += 0.02;   // the genres this is made for (euphoric / raw hardstyle) are mostly in minor keys
            if (r > bestR) { bestR = r; best.tonic = t; best.minor = minor == 1; best.confidence = r; }
        }
    return best;
}

inline InputType detectInputType (const Notes& notes)
{
    if (notes.empty()) return InputType::Melody;
    std::vector<std::pair<int, int>> ev;
    for (auto& n : notes) { ev.push_back ({ n.start, 1 }); ev.push_back ({ n.end(), -1 }); }
    std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.first != b.first ? a.first < b.first : a.second < b.second; });
    int active = 0, last = 0; double total = 0, poly = 0;
    for (auto& e : ev)
    {
        if (active >= 1) total += e.first - last;
        if (active >= 2) poly += e.first - last;
        active += e.second; last = e.first;
    }
    // onset groups with >= 3 simultaneous notes
    Notes sorted = notes;
    std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    int groups = 0, big = 0;
    for (size_t i = 0; i < sorted.size();)
    {
        size_t j = i;
        while (j < sorted.size() && sorted[j].start - sorted[i].start < 30) ++j;
        ++groups; if (j - i >= 3) ++big;
        i = j;
    }
    if ((total > 0 && poly / total > 0.5) || (groups > 0 && double (big) / groups >= 0.5)) return InputType::Chords;
    std::vector<int> p; for (auto& n : notes) p.push_back (n.pitch);
    std::sort (p.begin(), p.end());
    return p[p.size() / 2] < 55 ? InputType::Bass : InputType::Melody;
}

inline int inputBars (const Notes& notes)
{
    int e = 0; for (auto& n : notes) e = std::max (e, n.end());
    return std::clamp ((e - 60 + kBar - 1) / kBar, 1, kMaxBars);
}

} // namespace melo
