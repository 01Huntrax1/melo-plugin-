#pragma once
// Melo generator: analysis -> progressions -> chord timeline -> 10 MIDI parts.
#include "Theory.h"
#include <functional>
#include <sstream>

namespace melo
{
// ===================================================================================
// Settings
// ===================================================================================
struct PartState
{
    bool mute = false, solo = false, lock = false;
    uint32_t seed = 0;   // 0 = default variation
};

struct Settings
{
    bool keyAuto = true;
    int keyRoot = 0;
    bool keyMinor = false;
    bool doubleLength = false, triplets = false, melodyFollows = true;
    double noteLength = 1.0;     // 0.35 .. 1.0
    int progression = 0;         // 0..3
    bool special = false, enhanced = false, passing = false;
    uint32_t seed = 0;           // progression randomisation
    int style = StyleHardstyle;
    std::array<PartState, NumParts> parts;
    std::map<int, Chord> overrides; // bar -> chord

    std::string serialize() const
    {
        std::ostringstream o;
        o << "keyAuto=" << keyAuto << "\nkeyRoot=" << keyRoot << "\nkeyMinor=" << keyMinor
          << "\ndouble=" << doubleLength << "\ntriplets=" << triplets << "\nfollow=" << melodyFollows
          << "\nnoteLength=" << noteLength << "\nprogression=" << progression
          << "\nspecial=" << special << "\nenhanced=" << enhanced << "\npassing=" << passing
          << "\nseed=" << seed << "\nstyle=" << style << "\n";
        for (int i = 0; i < NumParts; ++i)
            o << "p" << i << "=" << parts[size_t (i)].mute << "," << parts[size_t (i)].solo << ","
              << parts[size_t (i)].lock << "," << parts[size_t (i)].seed << "\n";
        o << "ov=";
        for (auto& kv : overrides)
        {
            o << kv.first << ":" << kv.second.root << ":";
            for (size_t i = 0; i < kv.second.iv.size(); ++i) o << (i ? "." : "") << kv.second.iv[i];
            o << ";";
        }
        o << "\n";
        return o.str();
    }

    static Settings parse (const std::string& text)
    {
        Settings s;
        std::istringstream in (text);
        std::string line;
        while (std::getline (in, line))
        {
            const auto eq = line.find ('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr (0, eq), v = line.substr (eq + 1);
            try
            {
                if (k == "keyAuto") s.keyAuto = std::stoi (v) != 0;
                else if (k == "keyRoot") s.keyRoot = mod12 (std::stoi (v));
                else if (k == "keyMinor") s.keyMinor = std::stoi (v) != 0;
                else if (k == "double") s.doubleLength = std::stoi (v) != 0;
                else if (k == "triplets") s.triplets = std::stoi (v) != 0;
                else if (k == "follow") s.melodyFollows = std::stoi (v) != 0;
                else if (k == "noteLength") s.noteLength = std::clamp (std::stod (v), 0.35, 1.0);
                else if (k == "progression") s.progression = std::clamp (std::stoi (v), 0, 3);
                else if (k == "special") s.special = std::stoi (v) != 0;
                else if (k == "enhanced") s.enhanced = std::stoi (v) != 0;
                else if (k == "passing") s.passing = std::stoi (v) != 0;
                else if (k == "seed") s.seed = uint32_t (std::stoul (v));
                else if (k == "style") s.style = std::clamp (std::stoi (v), 0, int (NumStyles) - 1);
                else if (k.size() >= 2 && k[0] == 'p' && std::isdigit (uint8_t (k[1])))
                {
                    const int i = std::stoi (k.substr (1));
                    if (i >= 0 && i < NumParts)
                    {
                        int m, so, l; unsigned long sd; char c;
                        std::istringstream ps (v);
                        if (ps >> m >> c >> so >> c >> l >> c >> sd)
                            s.parts[size_t (i)] = { m != 0, so != 0, l != 0, uint32_t (sd) };
                    }
                }
                else if (k == "ov")
                {
                    std::istringstream os (v); std::string item;
                    while (std::getline (os, item, ';'))
                    {
                        const auto a = item.find (':'), b = item.find (':', a == std::string::npos ? 0 : a + 1);
                        if (a == std::string::npos || b == std::string::npos) continue;
                        Chord c; c.iv.clear();
                        const int bar = std::stoi (item.substr (0, a));
                        c.root = mod12 (std::stoi (item.substr (a + 1, b - a - 1)));
                        std::istringstream is (item.substr (b + 1)); std::string t;
                        while (std::getline (is, t, '.')) c.iv.push_back (std::stoi (t));
                        if (!c.iv.empty() && bar >= 0 && bar < kMaxBars) s.overrides[bar] = c;
                    }
                }
            }
            catch (...) {}
        }
        return s;
    }
};

// ===================================================================================
// Input analysis
// ===================================================================================
struct InputAnalysis
{
    bool valid = false;
    InputType type = InputType::Melody;
    KeyInfo detectedKey;
    int bars = 0;
    double bpm = 120.0;
    Notes notes;                    // original input
    Notes rhythm;                   // melody-like line used by the per-note parts
    std::vector<PcWeights> barWeights;
};

inline InputAnalysis analyseInput (Notes notes, double bpm)
{
    InputAnalysis a;
    if (notes.empty()) return a;
    std::sort (notes.begin(), notes.end(), [] (auto& x, auto& y) { return x.start != y.start ? x.start < y.start : x.pitch < y.pitch; });
    a.bars = inputBars (notes);
    const int limit = a.bars * kBar;
    Notes cut;
    for (auto& n : notes) if (n.start < limit) { Note c = n; c.length = std::min (c.length, limit - c.start); cut.push_back (c); }
    a.notes = cut;
    a.bpm = bpm;
    a.type = detectInputType (a.notes);
    a.detectedKey = detectKey (a.notes);
    a.valid = true;

    if (a.type == InputType::Melody) a.rhythm = a.notes;
    else if (a.type == InputType::Chords)
    {
        for (size_t i = 0; i < a.notes.size();)
        {
            size_t j = i; Note top = a.notes[i];
            while (j < a.notes.size() && a.notes[j].start - a.notes[i].start < 30) { if (a.notes[j].pitch > top.pitch) top = a.notes[j]; ++j; }
            top.start = a.notes[i].start;
            a.rhythm.push_back (top);
            i = j;
        }
    }
    else
    {
        std::vector<int> p; for (auto& n : a.notes) p.push_back (n.pitch);
        std::sort (p.begin(), p.end());
        const int med = p[p.size() / 2];
        const int lift = 12 * std::max (1, (62 - med + 11) / 12);
        for (auto n : a.notes) { n.pitch += lift; a.rhythm.push_back (n); }
    }
    for (int b = 0; b < a.bars; ++b) a.barWeights.push_back (pcWeights (a.notes, b * kBar, (b + 1) * kBar));
    return a;
}

inline Scale scaleFor (const InputAnalysis& a, const Settings& s)
{
    Scale sc;
    sc.tonic = s.keyAuto ? a.detectedKey.tonic : s.keyRoot;
    sc.minor = s.keyAuto ? a.detectedKey.minor : s.keyMinor;
    return sc;
}

// ===================================================================================
// Progressions
// ===================================================================================
namespace detail
{
inline int dist (int a, int b) { const int d = mod12 (a - b); return std::min (d, 12 - d); }

inline bool clashesWithMelody (int pc, const Chord& c, const PcWeights& w, double thr)
{
    for (int q = 0; q < 12; ++q)
        if (w[size_t (q)] > thr && !c.hasPc (q) && dist (q, pc) == 1) return true;
    return false;
}

inline double transition (const Chord& a, const Chord& b, bool allowBorrowed, int style = StyleHardstyle)
{
    double s = 0;
    switch (mod12 (b.root - a.root))
    {
        case 5: s += 0.12; break;
        case 7: s += 0.06; break;
        case 2: case 10: s += 0.05; break;   // stepwise root motion (e.g. VI -> V in minor)
        case 3: case 4: case 8: case 9: s += 0.05; break;
        case 0: s += style == StyleEBM ? 0.25 : style == StyleIndustrial ? 0.0 : -0.20; break;   // EBM likes single-chord vamps
        default: s -= 0.10; break;
    }
    if (style == StyleIndustrial && mod12 (b.root - a.root) == 11) s += 0.20;   // bII -> i (phrygian menace)
    if (a.degree == 4 && b.degree == 0) s += 0.15;
    if (a.degree == 4 && b.degree == 3) s -= 0.15;
    if (b.iv.size() == 3 && mod12 (b.iv[1]) == 3 && mod12 (b.iv[2]) == 6) s -= 0.35;
    if (b.borrowed && !allowBorrowed) s -= 0.12;
    return s;
}
inline double startBonus (const Chord& c) { return c.degree == 0 ? 0.25 : c.degree == 5 ? 0.10 : 0.0; }
inline double endBonus (const Chord& c) { return c.degree == 0 ? 0.35 : c.degree == 4 ? 0.15 : c.degree == 3 ? 0.05 : 0.0; }
} // namespace detail

using ProgressionSet = std::array<std::vector<Chord>, 4>;

inline ProgressionSet buildProgressions (const InputAnalysis& a, const Scale& sc, uint32_t seed, int style = StyleHardstyle)
{
    ProgressionSet out;
    if (!a.valid) return out;
    std::vector<Chord> cands = diatonicChords (sc);
    const bool chordsIn = a.type == InputType::Chords;
    if (chordsIn) for (auto& c : borrowedChords (sc)) cands.push_back (c);
    if (style == StyleIndustrial && sc.minor) cands.push_back (makeChord (sc.tonic + 1, { 0, 4, 7 }, -1, true));   // phrygian bII
    const bool allowBorrowed = chordsIn || (style == StyleIndustrial && sc.minor);
    const double rootBonus = a.type == InputType::Bass ? 0.6 : 0.0;

    Rng rng (seed + 101);
    std::vector<std::vector<double>> em (size_t (a.bars), std::vector<double> (cands.size()));
    for (int b = 0; b < a.bars; ++b)
        for (size_t c = 0; c < cands.size(); ++c)
            em[size_t (b)][c] = chordFit (cands[c], a.barWeights[size_t (b)], rootBonus) + (seed ? rng.unit() * 0.35 : 0.0)
                                + ((style == StyleHardtekk || style == StyleEBM || style == StyleIndustrial) && cands[c].third() == 3 && cands[c].isTriad() ? 0.06 : 0.0);   // techno-ish: minor chords preferred

    struct Beam { double score; std::vector<int> path; };
    std::vector<Beam> beams { { 0.0, {} } };
    for (int b = 0; b < a.bars; ++b)
    {
        std::vector<Beam> next;
        for (auto& bm : beams)
            for (size_t c = 0; c < cands.size(); ++c)
            {
                double s = bm.score + em[size_t (b)][c];
                s += b == 0 ? detail::startBonus (cands[c]) : detail::transition (cands[size_t (bm.path.back())], cands[c], allowBorrowed, style);
                if (b == a.bars - 1) s += detail::endBonus (cands[c]);
                Beam n { s, bm.path }; n.path.push_back (int (c));
                next.push_back (std::move (n));
            }
        std::stable_sort (next.begin(), next.end(), [] (auto& x, auto& y) { return x.score > y.score; });
        if (next.size() > 64) next.resize (64);
        beams = std::move (next);
    }

    std::vector<std::vector<int>> chosen { beams[0].path };
    auto diff = [] (const std::vector<int>& x, const std::vector<int>& y) { int d = 0; for (size_t i = 0; i < x.size(); ++i) d += x[i] != y[i]; return d; };
    for (int minDiff : { std::max (1, a.bars / 3), 1 })
        for (auto& bm : beams)
        {
            if (chosen.size() >= 4) break;
            bool ok = true;
            for (auto& c : chosen) if (diff (c, bm.path) < minDiff) { ok = false; break; }
            if (ok) chosen.push_back (bm.path);
        }
    while (chosen.size() < 4) chosen.push_back (chosen.back());
    for (size_t i = 0; i < 4; ++i)
        for (int idx : chosen[i]) out[i].push_back (cands[size_t (idx)]);
    return out;
}

// ===================================================================================
// Timeline
// ===================================================================================
struct ChordEvent
{
    Chord chord;
    int start = 0, length = 0;
    int bar = 0;
    bool passing = false, overridden = false;
};

struct Timeline
{
    std::vector<ChordEvent> events;
    std::vector<Chord> baseChords;   // before user overrides
    std::vector<Chord> finalChords;  // after overrides, without passing chords
};

inline Timeline buildTimeline (const InputAnalysis& a, const Scale& sc, const std::vector<Chord>& prog, const Settings& s)
{
    Timeline tl;
    const int bars = a.bars;
    std::vector<Chord> chords = prog;
    Rng rng (s.seed * 7u + 13u + uint32_t (s.progression));

    // special chords (modal interchange)
    if (s.special)
    {
        struct C { int bar; Chord ch; double loss; };
        std::vector<C> cs;
        const auto bor = borrowedChords (sc);
        for (int b = bars > 1 ? 1 : 0; b < bars; ++b)
        {
            const auto& w = a.barWeights[size_t (b)];
            const double cur = chordFit (chords[size_t (b)], w);
            for (size_t bi = 0; bi < bor.size(); ++bi)
            {
                const Chord& c = bor[bi];
                if (c.sameAs (chords[size_t (b)])) continue;
                if (sc.minor && c.root == sc.tonic && b != bars - 1) continue;   // Picardy third only closes a phrase
                const double loss = cur - chordFit (c, w) + 0.03 * double (bi) + rng.unit() * 0.1;
                if (loss < 0.45) cs.push_back ({ b, c, loss });
            }
        }
        std::sort (cs.begin(), cs.end(), [] (auto& x, auto& y) { return x.loss < y.loss; });
        std::vector<int> used;
        for (auto& c : cs)
        {
            if (int (used.size()) >= std::max (1, bars / 4)) break;
            if (std::find (used.begin(), used.end(), c.bar) != used.end()) continue;
            chords[size_t (c.bar)] = c.ch; used.push_back (c.bar);
        }
    }

    // enhanced chords (add9 / add11 / sus)
    if (s.enhanced)
    {
        for (int b = 0; b < bars; ++b)
        {
            Chord& c = chords[size_t (b)];
            if (!c.isTriad() || !rng.chance (0.65)) continue;
            const auto& w = a.barWeights[size_t (b)];
            std::vector<int> opts { 0, 1, 2, 3 };   // add9, add11(min), sus2, sus4
            for (int i = 3; i > 0; --i) std::swap (opts[size_t (i)], opts[size_t (rng.range (i + 1))]);
            for (int o : opts)
            {
                Chord n = c;
                const bool minor = c.third() == 3;
                if (o == 0) { n.iv.push_back (14); if (detail::clashesWithMelody (mod12 (c.root + 2), c, w, 0.08)) continue; }
                else if (o == 1) { if (!minor) continue; n.iv.push_back (17); if (detail::clashesWithMelody (mod12 (c.root + 5), c, w, 0.08)) continue; }
                else
                {
                    if (w[size_t (mod12 (c.root + c.third()))] > 0.10) continue;
                    n.iv[1] = o == 2 ? 2 : 5;
                }
                c = n;
                break;
            }
        }
    }

    tl.baseChords = chords;
    for (auto& kv : s.overrides) if (kv.first < bars) { chords[size_t (kv.first)] = kv.second; chords[size_t (kv.first)].degree = -1; }
    tl.finalChords = chords;

    // passing chords in the last beat of a bar
    std::vector<std::pair<bool, Chord>> pass (size_t (bars), { false, Chord() });
    if (s.passing && bars > 1)
    {
        for (int i = 0; i < bars; ++i)
        {
            const Chord& A = chords[size_t (i)];
            const Chord& B = chords[size_t ((i + 1) % bars)];
            if (A.root == B.root || !rng.chance (0.7)) continue;
            Chord p;
            const int d = mod12 (B.root - A.root);
            if (d == 2) p = makeChord (A.root + 1, { 0, 3, 6 });
            else if (d == 10) p = makeChord (A.root + 11, { 0, 3, 6 });
            else p = makeChord (B.root + 7, { 0, 4, 7 });
            if (p.sameAs (A) || p.sameAs (B)) continue;
            bool clash = false;
            for (auto& n : a.rhythm)
                if (n.start < (i + 1) * kBar && n.end() > (i + 1) * kBar - kPPQ && !p.hasPc (n.pitch))
                    for (int pc : p.pcs()) if (detail::dist (pc, n.pitch) == 1) clash = true;
            if (!clash) pass[size_t (i)] = { true, p };
        }
    }

    for (int i = 0; i < bars; ++i)
    {
        ChordEvent e;
        e.chord = chords[size_t (i)]; e.bar = i; e.start = i * kBar; e.length = kBar;
        e.overridden = s.overrides.count (i) > 0;
        if (pass[size_t (i)].first) e.length -= kPPQ;
        tl.events.push_back (e);
        if (pass[size_t (i)].first)
        {
            ChordEvent p;
            p.chord = pass[size_t (i)].second; p.bar = i; p.start = (i + 1) * kBar - kPPQ; p.length = kPPQ; p.passing = true;
            tl.events.push_back (p);
        }
    }
    return tl;
}

// ===================================================================================
// Melody following
// ===================================================================================
inline Notes followMelody (const InputAnalysis& a, const Timeline& tl, const Settings& s, const Scale& sc)
{
    Notes out = a.rhythm;
    if (a.type != InputType::Melody || !s.melodyFollows || s.overrides.empty()) return out;
    for (auto& n : out)
    {
        const int bar = std::min (n.start / kBar, a.bars - 1);
        if (!s.overrides.count (bar)) continue;
        const Chord& oldC = tl.baseChords[size_t (bar)];
        const Chord& newC = tl.finalChords[size_t (bar)];
        if (!oldC.hasPc (n.pitch) || newC.hasPc (n.pitch) || n.length < kPPQ / 2) continue;
        int best = n.pitch, bestScore = 1000;
        for (int d = -3; d <= 3; ++d)
        {
            if (d == 0 || !newC.hasPc (n.pitch + d)) continue;
            const int score = std::abs (d) * 2 + (sc.contains (n.pitch + d) ? 0 : 3);
            if (score < bestScore) { bestScore = score; best = n.pitch + d; }
        }
        n.pitch = best;
    }
    return out;
}

// ===================================================================================
// Parts
// ===================================================================================
struct Output
{
    bool valid = false;
    int bars = 0;
    int totalTicks = 0;
    KeyInfo key;
    InputType type = InputType::Melody;
    std::vector<ChordEvent> chords;     // already time-scaled
    Notes melody;                       // adjusted + time-scaled (Melody input only)
    bool melodyChanged = false;
    std::array<Notes, NumParts> parts;
};

namespace detail
{
struct Ctx
{
    const Timeline& tl;
    const Notes& rhythm;
    const Scale& sc;
    const Settings& s;
    int bars;

    const ChordEvent& at (int tick) const
    {
        for (auto& e : tl.events) if (tick >= e.start && tick < e.start + e.length) return e;
        return tl.events.back();
    }
    double gridMul() const { return s.triplets ? 2.0 / 3.0 : 1.0; }
    int grid (int base) const { return std::max (1, int (std::lround (base * gridMul()))); }
    void add (Notes& n, int pitch, int start, int len, int vel) const
    {
        Note x; x.pitch = std::clamp (pitch, 0, 127); x.start = start;
        x.length = std::max (1, int (len * s.noteLength)); x.velocity = std::clamp (vel, 1, 127);
        n.push_back (x);
    }
};

// The melody extracted from the input: the melody itself, the top voice of chords, or the (lifted) bass line.
inline Notes genMelody (const Ctx& c, int)
{
    Notes o = c.rhythm;
    for (auto& n : o) n.length = std::max (1, n.length);
    return o;
}

inline Notes genHarmony (const Ctx& c, int v)
{
    Notes o;
    for (auto& n : c.rhythm)
    {
        const Chord& ch = c.at (n.start).chord;
        int p;
        if (v == 1) p = c.sc.step (n.pitch, -5);
        else if (v == 2) p = c.sc.step (n.pitch, 2);
        else
        {
            p = c.sc.step (n.pitch, -2);
            if (!ch.hasPc (p)) { for (int steps : { -3, -1 }) { int q = c.sc.step (n.pitch, steps); if (ch.hasPc (q)) { p = q; break; } } }
        }
        c.add (o, p, n.start, n.length, int (n.velocity * 0.85));
    }
    return o;
}

inline Notes genChordsPerNote (const Ctx& c, int v)
{
    Notes o;
    const int center = v == 1 ? 52 : v == 2 ? 62 : 57;
    std::vector<std::vector<int>> led;                    // voice-led voicing per chord event
    for (auto& e : c.tl.events) led.push_back (voiceLead (e.chord, led.empty() ? std::vector<int>() : led.back(), center));
    for (auto& n : c.rhythm)
    {
        auto voice = led[size_t (&c.at (n.start) - &c.tl.events[0])];
        while (!voice.empty() && voice.back() >= n.pitch) for (auto& p : voice) p -= 12;
        for (int p : voice) c.add (o, p, n.start, n.length, 85);
    }
    return o;
}

inline Notes genChordsHarmonized (const Ctx& c, int v)
{
    Notes o;
    const int below = v == 1 ? 3 : v == 2 ? 1 : 2;
    for (auto& n : c.rhythm)
    {
        const Chord& ch = c.at (n.start).chord;
        std::vector<int> voice;
        if (ch.hasPc (n.pitch)) voice = chordTonesBelow (ch, n.pitch, below);
        else { voice.push_back (c.sc.step (n.pitch, -2)); if (below > 1) voice.push_back (c.sc.step (n.pitch, -4)); if (below > 2) voice.push_back (c.sc.step (n.pitch, -7)); }
        for (int p : voice) c.add (o, p, n.start, n.length, 85);
    }
    return o;
}

// Hardtekk: short minor "rave stabs" instead of a sustained pad. v0 off-beat 8ths, v1 3-3-2 (dotted), v2 beats 1, 2&, 3, 4&.
inline Notes genStabs (const Ctx& c, int v)
{
    Notes o;
    static const int offs[3][4] = { { 240, 720, 1200, 1680 }, { 0, 720, 1440, -1 }, { 0, 720, 960, 1680 } };
    std::vector<int> prev;
    for (auto& e : c.tl.events)
    {
        prev = voiceLead (e.chord, prev, 62);
        for (int bar = 0; bar * kBar < e.length || bar == 0; ++bar)
            for (int k = 0; k < 4; ++k)
            {
                const int off = offs[std::clamp (v, 0, 2)][k];
                const int t = e.start + bar * kBar + off;
                if (off < 0 || t >= e.start + e.length) continue;
                for (int p : prev) c.add (o, p, t, 160, off % kPPQ ? 105 : 95);
            }
    }
    return o;
}

inline Notes genPad (const Ctx& c, int v)
{
    if (c.s.style == StyleHardtekk) return genStabs (c, v);
    Notes o;
    const int center = v == 1 ? 55 : v == 2 ? 65 : 60;
    std::vector<int> prev;
    for (auto& e : c.tl.events)
    {
        prev = voiceLead (e.chord, prev, center);
        for (int p : prev) c.add (o, p, e.start, e.length, 80);
    }
    return o;
}

inline Notes genArp (const Ctx& c, int v)
{
    Notes o;
    const int step = c.grid (120);
    for (auto& e : c.tl.events)
    {
        auto lo = voiceNear (e.chord, 60);
        std::vector<int> tones = lo;
        for (int p : lo) tones.push_back (p + 12);
        const int m = int (tones.size());
        int k = 0;
        for (int t = e.start; t < e.start + e.length; t += step, ++k)
        {
            int idx;
            if (v == 1) { const int period = std::max (1, 2 * m - 2); const int q = k % period; idx = q < m ? q : period - q; }
            else if (v == 2) { static const int pat[4] = { 0, 2, 1, 2 }; idx = std::min (m - 1, pat[k % 4] + (k / 4 % 2) * 3); }
            else idx = k % m;
            const bool beat = (t - e.start) % kPPQ == 0;
            c.add (o, tones[size_t (idx)], t, step, beat ? 100 : 80);
        }
    }
    return o;
}

inline Notes genBassPerNote (const Ctx& c, int v)
{
    Notes o; int i = 0;
    for (auto& n : c.rhythm)
    {
        const Chord& ch = c.at (n.start).chord;
        int p = rootPitch (ch, 36);
        if (v == 1 && i % 2) p += 12;
        if (v == 2 && i % 2) p = pitchAtOrAbove (mod12 (ch.root + 7), 36);
        c.add (o, p, n.start, n.length, 105);
        ++i;
    }
    return o;
}

inline Notes genBassSustained (const Ctx& c, int v)
{
    Notes o;
    for (auto& e : c.tl.events)
    {
        const int r = rootPitch (e.chord, v == 1 ? 48 : 36);
        if (v == 2 && e.length >= kBar / 2)
        {
            c.add (o, r, e.start, e.length / 2, 105);
            c.add (o, pitchAtOrAbove (mod12 (e.chord.root + 7), 36), e.start + e.length / 2, e.length / 2, 100);
        }
        else c.add (o, r, e.start, e.length, 105);
    }
    return o;
}

// Hardstyle "reverse bass" feel: the bass sits on the off-beats between the kicks (so it never collides with
// the pitched kick) and jumps between the root and its octave. Variants: every 1/8, or root-octave-fifth-octave.
// Hardtekk: 1/16 rolling bass. The step under each kick stays empty (the kick-bass engine / sidechain gap),
// the three steps after it carry the bass: root-root-octave, root-octave-root or root-root-fifth.
inline Notes genRollingBass (const Ctx& c, int v)
{
    Notes o;
    const int step = c.grid (120);
    for (auto& e : c.tl.events)
    {
        const int r = rootPitch (e.chord, 36), f = pitchAtOrAbove (mod12 (e.chord.root + 7), 36);
        int k = 0;
        for (int t = e.start; t < e.start + e.length; t += step, ++k)
        {
            const int j = k % 4;
            if (j == 0) continue;
            static const int pat[3][3] = { { 0, 0, 12 }, { 0, 12, 0 }, { 0, 0, 99 } };
            const int q = pat[std::clamp (v, 0, 2)][j - 1];
            c.add (o, q == 99 ? f : r + q, t, step, j == 3 ? 105 : 92);
        }
    }
    return o;
}

// EBM: one bar-long staccato 16th-note sequence (-1 = rest, 12 = octave jump, 7 = fifth), the bass is the main source of momentum.
inline Notes genSequencedBass (const Ctx& c, int v)
{
    static const int pat[3][16] = {
        { 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12 },       // octave pulse
        { 0, -1, 0, 12, 0, -1, 12, 0, 0, -1, 0, 12, 0, 12, -1, 7 },       // syncopated
        { 0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 12, 0, 7 } };         // stomp
    Notes o;
    const int step = c.grid (120);
    for (auto& e : c.tl.events)
    {
        const int r = rootPitch (e.chord, 36);
        int k = 0;
        for (int t = e.start; t < e.start + e.length; t += step, ++k)
        {
            const int q = pat[std::clamp (v, 0, 2)][k % 16];
            if (q < 0) continue;
            c.add (o, q == 7 ? pitchAtOrAbove (mod12 (e.chord.root + 7), 36) : r + q, t, step * 3 / 5, (k % 4 == 0) ? 108 : 92);
        }
    }
    return o;
}

// Industrial dance: driving bass arp. v0 1/8 root-root-octave, v1 1/16 staccato, v2 syncopated 1/8 with fifth.
inline Notes genDrivingBass (const Ctx& c, int v)
{
    static const int p8a[8] = { 0, 0, 12, 0, 0, 0, 12, 7 };
    static const int p8b[8] = { 0, -1, 0, 12, -1, 0, 7, 12 };
    static const int p16[4] = { 0, 0, 12, 0 };
    Notes o;
    const int step = c.grid (v == 1 ? 120 : 240);
    for (auto& e : c.tl.events)
    {
        const int r = rootPitch (e.chord, 36);
        int k = 0;
        for (int t = e.start; t < e.start + e.length; t += step, ++k)
        {
            const int q = v == 1 ? p16[k % 4] : v == 2 ? p8b[k % 8] : p8a[k % 8];
            if (q < 0) continue;
            c.add (o, q == 7 ? pitchAtOrAbove (mod12 (e.chord.root + 7), 36) : r + q, t, v == 1 ? step * 3 / 5 : step * 4 / 5, (k % 2 == 0) ? 105 : 90);
        }
    }
    return o;
}

inline Notes genBassUpDown (const Ctx& c, int v)
{
    if (c.s.style == StyleHardtekk) return genRollingBass (c, v);
    if (c.s.style == StyleEBM) return genSequencedBass (c, v);
    if (c.s.style == StyleIndustrial) return genDrivingBass (c, v);
    Notes o;
    const int step = c.grid (240);
    for (auto& e : c.tl.events)
    {
        const int r = rootPitch (e.chord, 36), f = pitchAtOrAbove (mod12 (e.chord.root + 7), 36);
        int k = 0, n = 0;
        for (int t = e.start; t < e.start + e.length; t += step, ++k)
        {
            if (v != 1 && v != 2 && k % 2 == 0) continue;            // default: off-beats only
            int p;
            if (v == 1) p = (k % 2) ? r + 12 : r;
            else if (v == 2) { static const int pat[4] = { 0, 12, 99, 12 }; p = pat[k % 4] == 99 ? f : r + pat[k % 4]; }
            else p = (n++ % 2) ? r + 12 : r;
            c.add (o, p, t, step, (k % 2) ? 105 : 90);
        }
    }
    return o;
}

inline Notes genKick (const Ctx& c, int v)
{
    Notes o;
    if (c.s.style == StyleIndustrial)    // syncopated electro-industrial kick patterns (per bar, in ticks)
    {
        static const std::vector<std::vector<int>> pats = { { 0, 480, 960, 1440, 1800 }, { 0, 600, 960, 1560 }, { 0, 480, 840, 1440, 1680 } };
        const auto& pat = pats[size_t (std::clamp (v, 0, 2))];
        for (auto& e : c.tl.events)
            for (int t : pat)
            {
                const int tt = e.start + int (std::lround (t * c.gridMul())) ;
                if (tt >= e.start + e.length) continue;
                c.add (o, 24 + e.chord.root, tt, 240, t % kPPQ ? 100 : 118);
            }
        return o;
    }
    const int step = c.grid (480);
    for (auto& e : c.tl.events)
    {
        const int p = 24 + e.chord.root;
        for (int t = e.start; t < e.start + e.length; t += step)
        {
            c.add (o, p, t, step / 2, 115);
            if (v == 1 && t + step / 2 < e.start + e.length) c.add (o, p, t + step / 2, step / 4, 85);
        }
        if (v == 2 && e.length >= kBar) c.add (o, p, e.start + kBar - kPPQ / 4 - 0, kPPQ / 8, 80);
    }
    return o;
}

inline Notes genOrchestra (const Ctx& c, int v)
{
    Notes o;
    const int center = v == 1 ? 65 : v == 2 ? 57 : 60;
    std::vector<int> prev;
    for (auto& e : c.tl.events)
    {
        const int low = rootPitch (e.chord, v == 2 ? 24 : 36);
        if (v != 1) c.add (o, low, e.start, e.length, 80);
        if (v == 2) c.add (o, low + 12, e.start, e.length, 75);
        prev = voiceLead (e.chord, prev, center);
        for (int p : prev) c.add (o, p, e.start, e.length, 85);
        if (v != 1) c.add (o, rootPitch (e.chord, prev.back() + 1), e.start, e.length, 75);
    }
    return o;
}

} // namespace detail

inline Output generate (const InputAnalysis& a, const ProgressionSet& ps, const Settings& s, const Output* previous)
{
    Output out;
    if (!a.valid) return out;
    const Scale sc = scaleFor (a, s);
    const Timeline tl = buildTimeline (a, sc, ps[size_t (std::clamp (s.progression, 0, 3))], s);
    const Notes melody = followMelody (a, tl, s, sc);
    detail::Ctx ctx { tl, melody, sc, s, a.bars };

    using Gen = Notes (*) (const detail::Ctx&, int);
    static const Gen gens[NumParts] = { detail::genMelody, detail::genHarmony, detail::genChordsPerNote, detail::genChordsHarmonized,
                                        detail::genPad, detail::genArp, detail::genBassPerNote, detail::genBassSustained,
                                        detail::genBassUpDown, detail::genKick, detail::genOrchestra };
    const int mul = s.doubleLength ? 2 : 1;
    auto scaleTime = [mul] (Notes& n) { for (auto& x : n) { x.start *= mul; x.length *= mul; } };

    out.valid = true; out.bars = a.bars; out.totalTicks = a.bars * kBar * mul;
    out.key = { sc.tonic, sc.minor, a.detectedKey.confidence };
    out.type = a.type;
    for (int p = 0; p < NumParts; ++p)
    {
        if (s.parts[size_t (p)].lock && previous && previous->valid) { out.parts[size_t (p)] = previous->parts[size_t (p)]; continue; }
        const uint32_t seed = s.parts[size_t (p)].seed;
        const int variant = seed ? Rng (seed * 131u + uint32_t (p) * 17u + 1u).range (3) : 0;
        Notes n = gens[p] (ctx, variant);
        std::stable_sort (n.begin(), n.end(), [] (auto& x, auto& y) { return x.start != y.start ? x.start < y.start : x.pitch < y.pitch; });
        scaleTime (n);
        out.parts[size_t (p)] = std::move (n);
    }
    out.chords = tl.events;
    for (auto& e : out.chords) { e.start *= mul; e.length *= mul; }
    out.melody = melody;
    scaleTime (out.melody);
    if (a.type == InputType::Melody)
        for (size_t i = 0; i < melody.size(); ++i) if (melody[i].pitch != a.rhythm[i].pitch) out.melodyChanged = true;
    return out;
}

} // namespace melo
