#pragma once
// Minimal Standard MIDI File reader / writer (format 0 and 1 in, format 0 out).
#include "Types.h"
#include <deque>

namespace melo
{
struct MidiData
{
    Notes notes;
    double bpm = 120.0;
    bool ok = false;
    std::string error;
};

inline MidiData readMidi (const std::vector<uint8_t>& d)
{
    MidiData out;
    size_t pos = 0;
    auto fail = [&] (const char* m) { out.ok = false; out.error = m; return out; };
    auto u16 = [&] (size_t p) { return int (d[p] << 8 | d[p + 1]); };
    auto u32 = [&] (size_t p) { return (uint32_t (d[p]) << 24) | (uint32_t (d[p + 1]) << 16) | (uint32_t (d[p + 2]) << 8) | d[p + 3]; };

    if (d.size() < 14 || d[0] != 'M' || d[1] != 'T' || d[2] != 'h' || d[3] != 'd')
        return fail ("Not a MIDI file");
    const int ntrks = u16 (10);
    const int division = u16 (12);
    if (division & 0x8000) return fail ("SMPTE time division is not supported");
    if (division == 0) return fail ("Invalid time division");
    pos = 8 + u32 (4);

    bool haveTempo = false;
    for (int t = 0; t < ntrks && pos + 8 <= d.size(); ++t)
    {
        if (!(d[pos] == 'M' && d[pos + 1] == 'T' && d[pos + 2] == 'r' && d[pos + 3] == 'k')) return fail ("Corrupt track header");
        size_t len = u32 (pos + 4);
        size_t p = pos + 8;
        const size_t end = std::min (d.size(), p + len);
        pos = p + len;

        int64_t tick = 0;
        uint8_t running = 0;
        std::map<int, std::deque<std::pair<int64_t, int>>> open; // key = ch*128+pitch
        auto vlq = [&] () -> int64_t
        {
            int64_t v = 0;
            for (int i = 0; i < 4 && p < end; ++i)
            {
                uint8_t b = d[p++];
                v = (v << 7) | (b & 0x7F);
                if (!(b & 0x80)) break;
            }
            return v;
        };
        auto scale = [&] (int64_t x) { return int (x * kPPQ / division); };
        auto closeNote = [&] (int key, int64_t at)
        {
            auto it = open.find (key);
            if (it == open.end() || it->second.empty()) return;
            auto st = it->second.front();
            it->second.pop_front();
            Note n;
            n.pitch = key % 128;
            n.start = scale (st.first);
            n.length = std::max (1, scale (at) - n.start);
            n.velocity = st.second;
            out.notes.push_back (n);
        };

        while (p < end)
        {
            tick += vlq();
            if (p >= end) break;
            uint8_t status = d[p];
            if (status < 0x80) status = running; else ++p;
            if (status == 0xFF)
            {
                if (p >= end) break;
                uint8_t type = d[p++];
                int64_t l = vlq();
                if (type == 0x51 && l == 3 && p + 3 <= end && !haveTempo)
                {
                    double us = (d[p] << 16) | (d[p + 1] << 8) | d[p + 2];
                    if (us > 0) { out.bpm = 60000000.0 / us; haveTempo = true; }
                }
                p += size_t (l);
                if (type == 0x2F) break;
            }
            else if (status == 0xF0 || status == 0xF7) { p += size_t (vlq()); }
            else
            {
                running = status;
                const int hi = status & 0xF0, ch = status & 0x0F;
                const int need = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
                if (p + size_t (need) > end) break;
                int a = d[p], b = need == 2 ? d[p + 1] : 0;
                p += size_t (need);
                if (hi == 0x90 && b > 0) open[ch * 128 + a].push_back ({ tick, b });
                else if (hi == 0x80 || (hi == 0x90 && b == 0)) closeNote (ch * 128 + a, tick);
            }
        }
        for (auto& kv : open)                       // close hanging notes
            while (!kv.second.empty()) closeNote (kv.first, tick);
    }
    std::stable_sort (out.notes.begin(), out.notes.end(), [] (const Note& a, const Note& b)
                      { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    out.ok = !out.notes.empty();
    if (!out.ok) out.error = "The MIDI file contains no notes";
    return out;
}

inline std::vector<uint8_t> writeMidi (const Notes& notes, double bpm, const std::string& trackName, int channel = 0)
{
    std::vector<uint8_t> trk;
    auto vlq = [&] (uint32_t v)
    {
        uint8_t buf[5]; int n = 0;
        buf[n++] = v & 0x7F;
        while ((v >>= 7) != 0) buf[n++] = uint8_t ((v & 0x7F) | 0x80);
        while (n > 0) trk.push_back (buf[--n]);
    };
    auto meta = [&] (uint8_t type, const std::vector<uint8_t>& data)
    {
        vlq (0); trk.push_back (0xFF); trk.push_back (type); vlq (uint32_t (data.size()));
        trk.insert (trk.end(), data.begin(), data.end());
    };
    const uint32_t us = uint32_t (60000000.0 / std::max (20.0, bpm));
    meta (0x51, { uint8_t (us >> 16), uint8_t (us >> 8), uint8_t (us) });
    meta (0x58, { 4, 2, 24, 8 });
    meta (0x03, std::vector<uint8_t> (trackName.begin(), trackName.end()));

    struct Ev { int t; int order; int pitch; int vel; };
    std::vector<Ev> evs;
    for (auto& n : notes)
    {
        evs.push_back ({ n.start, 1, n.pitch, std::clamp (n.velocity, 1, 127) });
        evs.push_back ({ n.start + std::max (1, n.length), 0, n.pitch, 0 });
    }
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b)
                      { return a.t != b.t ? a.t < b.t : a.order < b.order; });
    int last = 0;
    for (auto& e : evs)
    {
        vlq (uint32_t (e.t - last)); last = e.t;
        trk.push_back (uint8_t ((e.order ? 0x90 : 0x80) | (channel & 0x0F)));
        trk.push_back (uint8_t (std::clamp (e.pitch, 0, 127)));
        trk.push_back (uint8_t (e.vel));
    }
    vlq (0); trk.push_back (0xFF); trk.push_back (0x2F); trk.push_back (0);

    std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, uint8_t (kPPQ >> 8), uint8_t (kPPQ & 0xFF),
                               'M', 'T', 'r', 'k', uint8_t (trk.size() >> 24), uint8_t (trk.size() >> 16),
                               uint8_t (trk.size() >> 8), uint8_t (trk.size()) };
    f.insert (f.end(), trk.begin(), trk.end());
    return f;
}

} // namespace melo
