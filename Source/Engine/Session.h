#pragma once
// Session: holds input + settings, regenerates output, undo/redo, presets, state (de)serialisation.
#include "Generator.h"
#include "MidiFile.h"
#include <memory>
#include <optional>

namespace melo
{
struct FactoryPreset
{
    const char* name;
    double noteLength;
    bool doubleLength, triplets, special, enhanced, passing;
    int progression;
    std::array<bool, NumParts> mute;
    int style = StyleHardstyle;
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    //                                   len   dbl    trip   spec   enh    pass  prog   mute: Mel Har CPN CHm Pad Arp BPN BSu BUD Kick Orch
    static const std::vector<FactoryPreset> p = {
        { "Init",              1.00, false, false, false, false, false, 0, { false, false, false, false, false, false, false, false, false, false, false } },
        { "Hardstyle Classic", 0.90, false, false, false, false, false, 0, { false, false, false, true,  false, false, true,  true,  false, false, true  } },
        { "Euphoric Lift",     0.95, false, false, false, true,  false, 1, { false, false, true,  false, false, false, true,  false, false, true,  false } },
        { "Rawphoric Drive",   0.75, false, false, true,  false, false, 2, { false, false, false, true,  true,  true,  false, true,  false, false, true  } },
        { "Rawstyle Gritty",   0.60, false, false, true,  true,  false, 3, { false, true,  true,  true,  false, true,  true,  true,  false, false, true  } },
        { "Hardcore Stab",     0.45, false, false, false, false, true,  0, { false, true,  false, true,  true,  true,  false, true,  false, false, true  } },
        { "Hardtekk Rolling",  0.55, false, false, false, false, false, 0, { false, true,  false, true,  false, true,  true,  false, false, false, true  }, StyleHardtekk },
        { "Hardtekk Rave",     0.50, false, false, false, true,  false, 1, { false, false, true,  true,  false, true,  true,  false, false, false, true  }, StyleHardtekk },
        { "EBM Sequence",      0.80, false, false, false, false, false, 0, { false, true,  true,  true,  false, true,  true,  false, false, false, true  }, StyleEBM },
        { "Industrial Drive",  0.85, false, false, false, true,  false, 1, { false, false, true,  true,  false, false, true,  false, false, false, false }, StyleIndustrial },
        { "Uptempo Rush",      0.50, false, true,  false, true,  true,  1, { false, true,  true,  true,  true,  false, true,  true,  false, false, true  } },
    };
    return p;
}

class Session
{
public:
    Session() { regenerate(); }

    // ---- input ------------------------------------------------------------------
    bool loadMidi (const std::vector<uint8_t>& bytes, const std::string& name, std::string* error = nullptr)
    {
        auto d = readMidi (bytes);
        if (!d.ok) { if (error) *error = d.error; return false; }
        setInput (d.notes, d.bpm, name);
        return true;
    }

    void setInput (const Notes& notes, double bpm, const std::string& name)
    {
        pushUndo();
        analysis_ = analyseInput (notes, bpm);
        inputName_ = name;
        for (auto& m : manual_) m.reset();
        settings_.overrides.clear();
        for (auto& p : settings_.parts) { p.lock = false; p.seed = 0; }
        settings_.seed = 0;
        regenerate();
    }

    bool hasInput() const { return analysis_.valid; }
    const InputAnalysis& analysis() const { return analysis_; }
    const std::string& inputName() const { return inputName_; }
    double bpm() const { return analysis_.bpm; }

    // ---- editing ----------------------------------------------------------------
    const Settings& settings() const { return settings_; }

    void edit (const std::function<void (Settings&)>& fn)
    {
        Snap snap = makeSnap();
        const std::string before = settings_.serialize();
        fn (settings_);
        settings_.noteLength = std::clamp (settings_.noteLength, 0.35, 1.0);
        if (settings_.serialize() == before) return;
        undo_.push_back (std::move (snap));
        redo_.clear();
        regenerate();
    }

    // ---- MIDI editing -----------------------------------------------------------
    // Replace the input notes (melody / chords / bass). Everything is regenerated; manual part edits are dropped.
    void editInput (Notes notes)
    {
        notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const Note& n) { return n.start < 0 || n.length < 1; }), notes.end());
        if (notes.empty()) return;
        pushUndo();
        const double bpm = analysis_.valid ? analysis_.bpm : 120.0;
        analysis_ = analyseInput (notes, bpm);
        if (inputName_.empty()) inputName_ = "Melody";
        for (auto it = settings_.overrides.begin(); it != settings_.overrides.end();)
            it = it->first >= analysis_.bars ? settings_.overrides.erase (it) : std::next (it);
        for (auto& m : manual_) m.reset();
        regenerate();
    }

    // Replace the notes of one generated part by hand. Survives progression / setting changes until the part is randomized.
    void setPartNotes (int p, Notes notes)
    {
        if (p < 0 || p >= NumParts || !analysis_.valid) return;
        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
        pushUndo();
        manual_[size_t (p)] = std::move (notes);
        regenerate();
    }
    bool partEdited (int p) const { return manual_[size_t (p)].has_value(); }
    void resetPart (int p) { if (!partEdited (p)) return; pushUndo(); manual_[size_t (p)].reset(); regenerate(); }

    // Genre mode (Hardstyle / Hardtekk / EBM / Industrial dance): sets matching default note length and a straight grid.
    void setStyle (int style)
    {
        style = std::clamp (style, 0, int (NumStyles) - 1);
        edit ([style] (Settings& s)
        {
            if (s.style == style) return;
            s.style = style;
            static const double len[NumStyles] = { 1.0, 0.55, 0.8, 0.85 };
            s.noteLength = len[style];
            if (style != StyleHardstyle) s.triplets = false;
        });
    }

    void randomizeProgression() { edit ([] (Settings& s) { ++s.seed; }); }
    void randomizePart (int p)
    {
        pushUndo();
        ++settings_.parts[size_t (p)].seed;
        manual_[size_t (p)].reset();
        regenerate();
    }
    void setChordOverride (int bar, const Chord& c) { edit ([&] (Settings& s) { s.overrides[bar] = c; }); }
    void clearChordOverride (int bar) { edit ([&] (Settings& s) { s.overrides.erase (bar); }); }

    void applyPreset (const FactoryPreset& fp)
    {
        edit ([&] (Settings& s)
        {
            s.noteLength = fp.noteLength; s.doubleLength = fp.doubleLength; s.triplets = fp.triplets;
            s.special = fp.special; s.enhanced = fp.enhanced; s.passing = fp.passing; s.progression = fp.progression;
            s.style = fp.style;
            for (int i = 0; i < NumParts; ++i) { s.parts[size_t (i)].mute = fp.mute[size_t (i)]; s.parts[size_t (i)].solo = false; }
        });
    }

    // settings text of a user preset (everything except key, locks and chord overrides)
    std::string presetText() const
    {
        Settings s = settings_;
        s.overrides.clear();
        for (auto& p : s.parts) p.lock = false;
        return s.serialize();
    }
    void applyPresetText (const std::string& text)
    {
        Settings n = Settings::parse (text);
        edit ([&] (Settings& s)
        {
            const bool ka = s.keyAuto; const int kr = s.keyRoot; const bool km = s.keyMinor;
            auto ov = s.overrides; auto parts = s.parts;
            s = n;
            s.keyAuto = ka; s.keyRoot = kr; s.keyMinor = km; s.overrides = ov;
            for (int i = 0; i < NumParts; ++i) s.parts[size_t (i)].lock = parts[size_t (i)].lock;
        });
    }

    // ---- undo / redo ------------------------------------------------------------
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo() { return step (undo_, redo_); }
    bool redo() { return step (redo_, undo_); }

    // ---- results ----------------------------------------------------------------
    std::shared_ptr<const Output> output() const { return std::atomic_load (&output_); }

    std::array<std::string, 4> progressionLabels() const
    {
        std::array<std::string, 4> r;
        for (size_t i = 0; i < 4; ++i)
        {
            for (size_t b = 0; b < progs_[i].size() && b < 8; ++b) r[i] += (b ? " - " : "") + progs_[i][b].name();
            if (progs_[i].size() > 8) r[i] += " ...";
        }
        return r;
    }

    // chord alternatives for a bar, best fitting the input first
    std::vector<Chord> swapOptions (int bar, bool special) const
    {
        std::vector<Chord> r;
        auto out = output();
        if (!analysis_.valid || !out || bar < 0 || bar >= analysis_.bars) return r;
        const Scale sc = scaleFor (analysis_, settings_);
        Chord cur; for (auto& e : out->chords) if (e.bar == bar && !e.passing) cur = e.chord;
        auto list = special ? borrowedChords (sc) : diatonicChords (sc);
        const auto& w = analysis_.barWeights[size_t (bar)];
        std::stable_sort (list.begin(), list.end(), [&] (auto& x, auto& y) { return chordFit (x, w) > chordFit (y, w); });
        for (auto& c : list) if (!c.sameAs (cur)) r.push_back (c);
        return r;
    }

    // audible = honours mute / solo
    bool audible (int p) const
    {
        bool anySolo = false;
        for (auto& s : settings_.parts) anySolo = anySolo || s.solo;
        const auto& s = settings_.parts[size_t (p)];
        return anySolo ? s.solo : !s.mute;
    }

    std::vector<uint8_t> exportPart (int p) const
    {
        auto o = output();
        return writeMidi (o ? o->parts[size_t (p)] : Notes {}, analysis_.bpm, partNameFor (p, settings_.style), p);
    }
    std::vector<uint8_t> exportMelody() const
    {
        auto o = output();
        return writeMidi (o ? o->melody : Notes {}, analysis_.bpm, "Melody", 0);
    }
    std::string fileStem() const
    {
        std::string s = inputName_.empty() ? "Melo" : inputName_;
        const auto dot = s.rfind ('.');
        if (dot != std::string::npos && dot > 0) s = s.substr (0, dot);
        for (auto& ch : s) if (!(std::isalnum (uint8_t (ch)) || ch == '-' || ch == '_' || ch == ' ')) ch = '_';
        return s;
    }

    // ---- persistence ------------------------------------------------------------
    std::string saveState() const
    {
        std::ostringstream o;
        o << "MELO1\nname=" << inputName_ << "\nbpm=" << analysis_.bpm << "\nnotes=";
        for (auto& n : analysis_.notes) o << n.pitch << "," << n.start << "," << n.length << "," << n.velocity << ";";
        o << "\n";
        for (int p = 0; p < NumParts; ++p)
            if (manual_[size_t (p)])
            {
                o << "m" << p << "=";
                for (auto& n : *manual_[size_t (p)]) o << n.pitch << "," << n.start << "," << n.length << "," << n.velocity << ";";
                o << "\n";
            }
        o << "[settings]\n" << settings_.serialize();
        return o.str();
    }

    bool loadState (const std::string& text)
    {
        if (text.rfind ("MELO1", 0) != 0) return false;
        const auto sp = text.find ("[settings]\n");
        std::istringstream in (text.substr (0, sp));
        std::string line, name; double bpm = 120; Notes notes;
        std::array<std::optional<Notes>, NumParts> manualLoaded;
        while (std::getline (in, line))
        {
            const auto eq = line.find ('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr (0, eq), v = line.substr (eq + 1);
            try
            {
                if (k.size() >= 2 && k[0] == 'm' && std::isdigit (uint8_t (k[1])))
                {
                    const int pi = std::stoi (k.substr (1));
                    if (pi >= 0 && pi < NumParts)
                    {
                        Notes mn; std::istringstream ns (v); std::string item;
                        while (std::getline (ns, item, ';'))
                        {
                            Note n; char c; std::istringstream is (item);
                            if (is >> n.pitch >> c >> n.start >> c >> n.length >> c >> n.velocity) mn.push_back (n);
                        }
                        manualLoaded[size_t (pi)] = std::move (mn);
                    }
                }
                else if (k == "name") name = v;
                else if (k == "bpm") bpm = std::stod (v);
                else if (k == "notes")
                {
                    std::istringstream ns (v); std::string item;
                    while (std::getline (ns, item, ';'))
                    {
                        Note n; char c; std::istringstream is (item);
                        if (is >> n.pitch >> c >> n.start >> c >> n.length >> c >> n.velocity) notes.push_back (n);
                    }
                }
            }
            catch (...) {}
        }
        inputName_ = name;
        analysis_ = analyseInput (notes, bpm);
        settings_ = sp == std::string::npos ? Settings() : Settings::parse (text.substr (sp + 11));
        manual_ = manualLoaded;
        undo_.clear(); redo_.clear();
        regenerate();
        return true;
    }

private:
    struct Snap
    {
        Settings s;
        Notes input;
        double bpm = 120.0;
        std::string name;
        std::array<std::optional<Notes>, NumParts> manual;
    };
    Snap makeSnap() const { return { settings_, analysis_.valid ? analysis_.notes : Notes {}, analysis_.bpm, inputName_, manual_ }; }
    void restore (const Snap& sn)
    {
        settings_ = sn.s;
        analysis_ = sn.input.empty() ? InputAnalysis() : analyseInput (sn.input, sn.bpm);
        inputName_ = sn.name;
        manual_ = sn.manual;
    }

    bool step (std::vector<Snap>& from, std::vector<Snap>& to)
    {
        if (from.empty()) return false;
        to.push_back (makeSnap());
        restore (from.back());
        from.pop_back();
        regenerate();
        return true;
    }
    void pushUndo() { undo_.push_back (makeSnap()); redo_.clear(); }

    void regenerate()
    {
        auto prev = std::atomic_load (&output_);
        if (!analysis_.valid) { std::atomic_store (&output_, std::make_shared<const Output>()); progs_ = {}; return; }
        progs_ = buildProgressions (analysis_, scaleFor (analysis_, settings_), settings_.seed, settings_.style);
        Output o = generate (analysis_, progs_, settings_, prev.get());
        for (int p = 0; p < NumParts; ++p) if (manual_[size_t (p)]) o.parts[size_t (p)] = *manual_[size_t (p)];
        std::atomic_store (&output_, std::make_shared<const Output> (std::move (o)));
    }

    InputAnalysis analysis_;
    Settings settings_;
    std::string inputName_;
    ProgressionSet progs_;
    std::array<std::optional<Notes>, NumParts> manual_;
    std::vector<Snap> undo_, redo_;
    std::shared_ptr<const Output> output_;
};

} // namespace melo
