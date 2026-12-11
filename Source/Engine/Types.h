#pragma once
// Melo engine - basic types. No JUCE dependency, so it can be unit tested anywhere.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace melo
{
constexpr int kPPQ = 480;       // ticks per quarter note
constexpr int kBar = kPPQ * 4;  // 4/4 only
constexpr int kMaxBars = 64;

struct Note
{
    int pitch = 60;
    int start = 0;
    int length = kPPQ;
    int velocity = 100;
    int end() const { return start + length; }
};
using Notes = std::vector<Note>;

inline int mod12 (int x) { return ((x % 12) + 12) % 12; }

enum class InputType { Melody, Chords, Bass };

inline const char* inputTypeName (InputType t)
{
    switch (t)
    {
        case InputType::Melody: return "MELODY";
        case InputType::Chords: return "CHORDS";
        case InputType::Bass:   return "BASS";
    }
    return "?";
}

enum PartId : int
{
    Melody = 0, Harmony, ChordsPerNote, ChordsHarmonized, ChordsPad, Arpeggio,
    BassPerNote, BassSustained, BassUpDown, Kick, Orchestra,
    NumParts
};

inline const char* partName (int p)
{
    static const char* n[] = { "Melody", "Harmony", "Chords per note", "Chords harmonized", "Chords pad",
                               "Arpeggio", "Bass per note", "Bass sustained", "Bass up-down",
                               "Kick", "Orchestra" };
    return n[p];
}

inline const char* partFileName (int p)
{
    static const char* n[] = { "Melody", "Harmony", "Chords-per-note", "Chords-harmonized", "Chords-pad",
                               "Arpeggio", "Bass-per-note", "Bass-sustained", "Bass-up-down",
                               "Kick", "Orchestra" };
    return n[p];
}

// Genre mode. Hardtekk: straight 4/4 kick, rolling 1/16 bass between the kicks, short minor rave stabs.
// EBM (a.k.a. industrial dance): sparse minor vamps, staccato 16th-note bass sequences, straight 4/4.
// Industrial: darker electro-industrial flavour, syncopated kicks, phrygian bII colour, driving 8th/16th bass.
enum Style : int { StyleHardstyle = 0, StyleHardtekk = 1, StyleEBM = 2, StyleIndustrial = 3, NumStyles };
inline const char* styleName (int s)
{
    static const char* n[] = { "Hardstyle", "Hardtekk", "EBM", "Industrial dance" };
    return n[s >= 0 && s < NumStyles ? s : 0];
}

inline const char* partNameFor (int p, int style)
{
    if (style == StyleHardtekk) { if (p == ChordsPad) return "Chords stabs"; if (p == BassUpDown) return "Rolling bass"; }
    if (style == StyleEBM && p == BassUpDown) return "Sequenced bass";
    if (style == StyleIndustrial && p == BassUpDown) return "Driving bass";
    return partName (p);
}
inline const char* partFileNameFor (int p, int style)
{
    if (style == StyleHardtekk) { if (p == ChordsPad) return "Chords-stabs"; if (p == BassUpDown) return "Rolling-bass"; }
    if (style == StyleEBM && p == BassUpDown) return "Sequenced-bass";
    if (style == StyleIndustrial && p == BassUpDown) return "Driving-bass";
    return partFileName (p);
}

// Small deterministic RNG (identical results on every platform / compiler).
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed * 2654435761u + 0x9E3779B9u) { if (s == 0) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int range (int n) { return n <= 1 ? 0 : int (next() % uint32_t (n)); }
    double unit() { return (next() >> 8) / 16777216.0; }
    bool chance (double p) { return unit() < p; }
};

} // namespace melo
