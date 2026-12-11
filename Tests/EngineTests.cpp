#include "Session.h"
#include <cstdio>
#include <cstdlib>

using namespace melo;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static Note N (int pitch, int beat16, int len16, int vel = 100) { return { pitch, beat16 * 120, len16 * 120, vel }; }

// 4 bars C major: C-E-G-E | A-C-E-C | F-A-C-A | G-B-D-B   (quarter notes) -> I vi IV V
static Notes cMajorMelody()
{
    Notes n;
    const int bars[4][4] = { { 72, 76, 79, 72 }, { 69, 72, 76, 72 }, { 65, 69, 72, 69 }, { 67, 71, 74, 72 } };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) n.push_back (N (bars[b][i], b * 16 + i * 4, 4));
    return n;
}

static void testMidiRoundTrip()
{
    Notes n = cMajorMelody();
    auto bytes = writeMidi (n, 150.0, "t");
    auto d = readMidi (bytes);
    CHECK (d.ok);
    CHECK (d.notes.size() == n.size());
    CHECK (std::abs (d.bpm - 150.0) < 0.01);
    for (size_t i = 0; i < n.size() && i < d.notes.size(); ++i)
        CHECK (d.notes[i].pitch == n[i].pitch && d.notes[i].start == n[i].start && d.notes[i].length == n[i].length);
    CHECK (! readMidi ({ 1, 2, 3 }).ok);
}

static void testDetection()
{
    auto m = cMajorMelody();
    CHECK (detectInputType (m) == InputType::Melody);
    auto k = detectKey (m);
    CHECK (k.tonic == 0 && !k.minor);

    Notes chords;  // Am F C G block chords, one per bar
    const int ch[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 3; ++i) chords.push_back ({ ch[b][i], b * kBar, kBar, 90 });
    CHECK (detectInputType (chords) == InputType::Chords);

    Notes bass;
    const int r[4] = { 33, 29, 36, 31 };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) bass.push_back ({ r[b], b * kBar + i * kPPQ, kPPQ, 100 });
    CHECK (detectInputType (bass) == InputType::Bass);

    CHECK (inputBars (m) == 4);
}

static void testChords()
{
    Scale c { 0, false };
    auto d = diatonicChords (c);
    CHECK (d.size() == 7);
    CHECK (d[0].name() == "C" && d[1].name() == "Dm" && d[4].name() == "G" && d[5].name() == "Am" && d[6].name() == "Bdim");
    Scale am { 9, true };
    auto m = diatonicChords (am);
    CHECK (m.size() == 8 && m[0].name() == "Am" && m[7].name() == "E");
    CHECK (borrowedChords (c)[0].name() == "Fm");
    Chord add9 = d[0]; add9.iv.push_back (14);
    CHECK (add9.name() == "Cadd9");
    auto v = voiceNear (d[0], 60);
    CHECK (v.size() == 3);
    for (int p : v) CHECK (d[0].hasPc (p));
}

static void testProgressionAndParts()
{
    Session s;
    CHECK (s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid"));
    auto o = s.output();
    CHECK (o && o->valid && o->bars == 4);
    CHECK (o->type == InputType::Melody);
    CHECK (o->key.tonic == 0 && !o->key.minor);
    // progression 0 should be a sensible fit: C Am F G
    std::vector<std::string> names;
    for (auto& e : o->chords) names.push_back (e.chord.name());
    CHECK (names.size() == 4);
    CHECK (names[0] == "C" && names[1] == "Am" && names[2] == "F" && names[3] == "G");

    for (int p = 0; p < NumParts; ++p)
    {
        CHECK (!o->parts[size_t (p)].empty());
        for (auto& n : o->parts[size_t (p)]) { CHECK (n.pitch >= 0 && n.pitch <= 127); CHECK (n.length >= 1); CHECK (n.start >= 0 && n.start < o->totalTicks); }
    }
    CHECK (o->parts[Melody].size() == 16);
    CHECK (o->parts[BassSustained].size() == 4);
    CHECK (o->parts[ChordsPad].size() == 12);
    CHECK (o->parts[Kick].size() == 16);
    CHECK (o->parts[BassUpDown].size() == 16);   // off-beats only
    CHECK (o->parts[Arpeggio].size() == 64);
    CHECK (o->parts[BassPerNote].size() == 16);
    CHECK (o->parts[Kick][0].pitch == 24);

    auto labels = s.progressionLabels();
    for (auto& l : labels) CHECK (!l.empty());
    CHECK (labels[0] != labels[1]);
}

static void testSettingsEffects()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid");
    auto base = s.output();

    s.edit ([] (Settings& x) { x.doubleLength = true; });
    CHECK (s.output()->totalTicks == 2 * base->totalTicks);
    CHECK (s.output()->parts[Kick].size() == base->parts[Kick].size());
    s.edit ([] (Settings& x) { x.doubleLength = false; x.triplets = true; });
    CHECK (s.output()->parts[Kick].size() == 24);        // 6 per bar
    CHECK (s.output()->parts[BassUpDown].size() == 24);  // 6 per bar
    s.edit ([] (Settings& x) { x.triplets = false; x.noteLength = 0.5; });
    CHECK (s.output()->parts[Kick][0].length < base->parts[Kick][0].length);

    s.edit ([] (Settings& x) { x.noteLength = 1.0; x.passing = true; x.seed = 3; });
    CHECK (s.output()->chords.size() >= 4);
    int passing = 0; for (auto& e : s.output()->chords) passing += e.passing;
    CHECK (passing >= 1);

    s.edit ([] (Settings& x) { x.passing = false; x.special = true; x.enhanced = true; });
    bool anyBorrowedOrEnhanced = false;
    for (auto& e : s.output()->chords) anyBorrowedOrEnhanced = anyBorrowedOrEnhanced || e.chord.borrowed || e.chord.iv.size() != 3 || !e.chord.isTriad();
    CHECK (anyBorrowedOrEnhanced);

    // manual key
    s.edit ([] (Settings& x) { x.special = x.enhanced = false; x.keyAuto = false; x.keyRoot = 2; x.keyMinor = true; });
    CHECK (s.output()->key.tonic == 2 && s.output()->key.minor);
}

static void testOverridesAndFollow()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid");
    auto opts = s.swapOptions (0, false);
    CHECK (opts.size() == 6);
    CHECK (!s.swapOptions (0, true).empty());
    Chord am = makeChord (9, { 0, 3, 7 });
    s.setChordOverride (0, am);
    CHECK (s.output()->chords[0].chord.name() == "Am");
    CHECK (s.output()->chords[0].overridden);
    CHECK (s.output()->melodyChanged);  // C-E-G notes of bar 0 move to fit Am (G -> A / E stays)
    s.edit ([] (Settings& x) { x.melodyFollows = false; });
    CHECK (!s.output()->melodyChanged);
    s.clearChordOverride (0);
    CHECK (s.output()->chords[0].chord.name() == "C");
}

static void testLockRandomizeUndo()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid");
    auto before = s.output();

    s.randomizePart (Arpeggio);
    auto after = s.output();
    bool arpChanged = before->parts[Arpeggio].size() != after->parts[Arpeggio].size();
    for (size_t i = 0; !arpChanged && i < before->parts[Arpeggio].size(); ++i)
        arpChanged = before->parts[Arpeggio][i].pitch != after->parts[Arpeggio][i].pitch;
    // (variant may be identical for some seeds; try a few)
    for (int i = 0; i < 6 && !arpChanged; ++i)
    {
        s.randomizePart (Arpeggio);
        auto o = s.output();
        for (size_t j = 0; j < o->parts[Arpeggio].size(); ++j) arpChanged = arpChanged || o->parts[Arpeggio][j].pitch != before->parts[Arpeggio][j].pitch;
    }
    CHECK (arpChanged);
    CHECK (before->parts[Kick].size() == s.output()->parts[Kick].size());

    // lock keeps notes while the progression changes
    s.edit ([] (Settings& x) { x.parts[BassSustained].lock = true; });
    auto locked = s.output()->parts[BassSustained];
    s.edit ([] (Settings& x) { x.progression = 2; });
    auto o2 = s.output();
    CHECK (o2->parts[BassSustained].size() == locked.size());
    for (size_t i = 0; i < locked.size(); ++i) CHECK (o2->parts[BassSustained][i].pitch == locked[i].pitch);

    // undo / redo
    CHECK (s.canUndo());
    CHECK (s.settings().progression == 2);
    CHECK (s.undo());
    CHECK (s.settings().progression == 0);
    CHECK (s.canRedo());
    CHECK (s.redo());
    CHECK (s.settings().progression == 2);

    // mute / solo
    s.edit ([] (Settings& x) { x.parts[Kick].mute = true; });
    CHECK (!s.audible (Kick) && s.audible (Arpeggio));
    s.edit ([] (Settings& x) { x.parts[Harmony].solo = true; });
    CHECK (s.audible (Harmony) && !s.audible (Arpeggio));
}

static void testStateAndPresets()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "my melody.mid");
    s.applyPreset (factoryPresets()[3]);
    s.setChordOverride (1, makeChord (2, { 0, 3, 7 }));
    s.randomizeProgression();
    const std::string st = s.saveState();

    Session t;
    CHECK (t.loadState (st));
    CHECK (t.settings().serialize() == s.settings().serialize());
    CHECK (t.inputName() == "my melody.mid");
    CHECK (t.output()->parts[Kick].size() == s.output()->parts[Kick].size());
    for (int p = 0; p < NumParts; ++p) CHECK (t.output()->parts[size_t (p)].size() == s.output()->parts[size_t (p)].size());
    CHECK (!t.loadState ("garbage"));

    Session u;
    u.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "x.mid");
    u.applyPresetText (s.presetText());
    CHECK (u.settings().noteLength == s.settings().noteLength);
    CHECK (u.settings().overrides.empty());   // overrides are not part of a preset
    CHECK (u.fileStem() == "x");
    CHECK (readMidi (u.exportPart (Kick)).ok);
}

static void testOtherInputs()
{
    Notes chords;  // Am F C G, each bar a block chord
    const int ch[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 3; ++i) chords.push_back ({ ch[b][i], b * kBar, kBar, 90 });
    Session s; s.setInput (chords, 140, "chords.mid");
    CHECK (s.output()->type == InputType::Chords);
    std::string seq; for (auto& e : s.output()->chords) seq += e.chord.name() + " ";
    CHECK (seq == "Am F C G ");
    CHECK (s.output()->parts[Melody].size() == 4);   // top voice of each block chord
    CHECK (s.output()->parts[Melody][0].pitch == 64);
    for (int p = 0; p < NumParts; ++p) CHECK (!s.output()->parts[size_t (p)].empty());

    Notes bass;
    const int r[4] = { 33, 29, 36, 31 };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) bass.push_back ({ r[b], b * kBar + i * kPPQ, kPPQ, 100 });
    Session t; t.setInput (bass, 140, "bass.mid");
    CHECK (t.output()->type == InputType::Bass);
    CHECK (t.output()->chords[0].chord.root == 9);
    for (int p = 0; p < NumParts; ++p) CHECK (!t.output()->parts[size_t (p)].empty());

    // single-note / short input must not crash
    Session u; u.setInput ({ N (60, 0, 2) }, 120, "one.mid");
    CHECK (u.output()->valid && u.output()->bars == 1);
    u.edit ([] (Settings& x) { x.passing = x.special = x.enhanced = true; });
}

static void testTheoryRules()
{
    // modal interchange: no borrowed minor v in major; Picardy third is the first borrowed chord in minor
    for (auto& c : borrowedChords ({ 0, false })) CHECK (c.name() != "Gm");
    CHECK (borrowedChords ({ 9, true })[0].name() == "A");

    // reverse bass: only off-beats, never on the beat where the kick plays
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid");
    for (auto& n : s.output()->parts[BassUpDown]) CHECK (n.start % kPPQ == kPPQ / 2);
    for (auto& n : s.output()->parts[Kick]) CHECK (n.start % kPPQ == 0);

    // voice leading: C -> Am -> F -> G keeps common tones and never leaps more than a fourth
    std::vector<Chord> prog = { diatonicChords ({ 0, false })[0], diatonicChords ({ 0, false })[5],
                                diatonicChords ({ 0, false })[3], diatonicChords ({ 0, false })[4] };
    std::vector<int> prev;
    for (auto& ch : prog)
    {
        auto v = voiceLead (ch, prev, 60);
        CHECK (v.size() == 3);
        for (int p : v) CHECK (ch.hasPc (p));
        if (!prev.empty()) for (size_t i = 0; i < 3; ++i) CHECK (std::abs (v[i] - prev[i]) <= 5);
        prev = v;
    }
    auto c1 = voiceLead (prog[0], {}, 60), c2 = voiceLead (prog[1], c1, 60);
    int common = 0; for (int p : c1) for (int q : c2) common += p == q;
    CHECK (common >= 2);   // C and E stay in place when C moves to Am

    // special chords in minor: Picardy third appears only on the last bar
    Notes am;  // a minor melody, 4 bars
    const int bars[4][4] = { { 69, 72, 76, 72 }, { 65, 69, 72, 69 }, { 67, 71, 74, 71 }, { 69, 72, 76, 69 } };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) am.push_back (N (bars[b][i], b * 16 + i * 4, 4));
    Session t; t.setInput (am, 150, "am.mid");
    CHECK (t.output()->key.tonic == 9 && t.output()->key.minor);
    for (int seed = 0; seed < 6; ++seed)
    {
        t.edit ([seed] (Settings& x) { x.special = true; x.seed = uint32_t (seed); });
        for (auto& e : t.output()->chords)
            if (e.chord.borrowed) CHECK (e.bar != 0 && (e.chord.root != 9 || e.bar == 3));
    }
}

static void testHardtekk()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 175, "m"), "mel.mid");
    s.setStyle (StyleHardtekk);
    CHECK (s.settings().style == StyleHardtekk && s.settings().noteLength < 0.6);
    auto o = s.output();

    // rolling 1/16 bass: 3 notes per beat, never on the beat (that step belongs to the kick)
    CHECK (o->parts[BassUpDown].size() == 48);
    for (auto& n : o->parts[BassUpDown]) CHECK (n.start % kPPQ != 0 && n.start % (kPPQ / 4) == 0);
    CHECK (std::string (partNameFor (BassUpDown, StyleHardtekk)) == "Rolling bass");
    CHECK (std::string (partNameFor (ChordsPad, StyleHardtekk)) == "Chords stabs");
    CHECK (std::string (partNameFor (Kick, StyleHardtekk)) == "Kick");

    // kick stays straight 4/4 on the chord roots
    CHECK (o->parts[Kick].size() == 16);
    for (auto& n : o->parts[Kick]) CHECK (n.start % kPPQ == 0);

    // stabs: short, off-beat (variant 0), minor-or-diatonic chord tones, several notes per hit
    CHECK (o->parts[ChordsPad].size() == 4 * 4 * 3);
    for (auto& n : o->parts[ChordsPad]) { CHECK (n.start % kPPQ == kPPQ / 2); CHECK (n.length <= 160); }

    // progressions prefer minor chords in tekk mode
    int minorHard = 0, minorStyle = 0;
    for (auto& e : o->chords) minorHard += e.chord.third() == 3;
    Session t; t.loadMidi (writeMidi (cMajorMelody(), 175, "m"), "mel.mid");
    for (auto& e : t.output()->chords) minorStyle += e.chord.third() == 3;
    CHECK (minorHard >= minorStyle);

    // style is part of the settings / preset / state
    Session u; CHECK (u.loadState (s.saveState()));
    CHECK (u.settings().style == StyleHardtekk);
    u.applyPreset (factoryPresets()[1]);
    CHECK (u.settings().style == StyleHardstyle);
    bool haveTekkPreset = false;
    for (auto& p : factoryPresets()) haveTekkPreset = haveTekkPreset || p.style == StyleHardtekk;
    CHECK (haveTekkPreset);
    s.setStyle (StyleHardstyle);
    CHECK (s.settings().noteLength == 1.0 && s.output()->parts[BassUpDown].size() == 16);
}

static void testEbmAndIndustrial()
{
    // EBM: 16th-note staccato sequence (octave pulse), straight 4/4 kick, minor / vamp-friendly progressions
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 130, "m"), "mel.mid");
    s.setStyle (StyleEBM);
    auto o = s.output();
    CHECK (std::string (partNameFor (BassUpDown, StyleEBM)) == "Sequenced bass");
    CHECK (o->parts[BassUpDown].size() == 64);
    for (auto& n : o->parts[BassUpDown]) { CHECK (n.start % (kPPQ / 4) == 0); CHECK (n.length < kPPQ / 4); }
    CHECK (o->parts[Kick].size() == 16);
    int repeatsEbm = 0, repeatsHard = 0;
    for (size_t i = 1; i < o->chords.size(); ++i) repeatsEbm += o->chords[i].chord.sameAs (o->chords[i - 1].chord);
    Session h; h.loadMidi (writeMidi (cMajorMelody(), 130, "m"), "mel.mid");
    for (size_t i = 1; i < h.output()->chords.size(); ++i) repeatsHard += h.output()->chords[i].chord.sameAs (h.output()->chords[i - 1].chord);
    CHECK (repeatsEbm >= repeatsHard);
    s.randomizePart (BassUpDown);
    for (int i = 0; i < 6; ++i) { s.randomizePart (BassUpDown); CHECK (!s.output()->parts[BassUpDown].empty()); }

    // Industrial dance: syncopated kick (5 hits per bar in variant 0), driving 1/8 bass, bII allowed in minor
    Notes am;
    const int bars[4][4] = { { 69, 72, 76, 72 }, { 65, 69, 72, 69 }, { 67, 71, 74, 71 }, { 69, 72, 76, 69 } };
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) am.push_back (N (bars[b][i], b * 16 + i * 4, 4));
    Session t; t.setInput (am, 130, "am.mid");
    t.setStyle (StyleIndustrial);
    auto oi = t.output();
    CHECK (std::string (partNameFor (BassUpDown, StyleIndustrial)) == "Driving bass");
    CHECK (oi->parts[Kick].size() == 20);
    bool offbeatKick = false; for (auto& n : oi->parts[Kick]) offbeatKick = offbeatKick || n.start % kPPQ != 0;
    CHECK (offbeatKick);
    CHECK (oi->parts[BassUpDown].size() == 32);
    CHECK (oi->key.tonic == 9 && oi->key.minor);

    // names / settings round trip
    CHECK (std::string (styleName (StyleEBM)) == "EBM" && std::string (styleName (StyleIndustrial)) == "Industrial dance");
    Session u; CHECK (u.loadState (t.saveState()));
    CHECK (u.settings().style == StyleIndustrial);
    int ebmPresets = 0, indPresets = 0;
    for (auto& p : factoryPresets()) { ebmPresets += p.style == StyleEBM; indPresets += p.style == StyleIndustrial; }
    CHECK (ebmPresets == 1 && indPresets == 1);
}

static void testMidiEditing()
{
    Session s;
    s.loadMidi (writeMidi (cMajorMelody(), 150, "m"), "mel.mid");
    s.setChordOverride (1, makeChord (2, { 0, 3, 7 }));

    // edit the input melody: remove the last bar, add a note
    Notes n = s.analysis().notes;
    n.resize (12);
    n.push_back (N (60, 48, 4));          // bar 4 (index 3)
    s.editInput (n);
    CHECK (s.analysis().notes.size() == 13);
    CHECK (s.output()->bars == 4);
    CHECK (s.settings().overrides.count (1) == 1);   // overrides inside the range survive

    // extend by drawing into a 5th bar
    n = s.analysis().notes; n.push_back (N (64, 64, 4));
    s.editInput (n);
    CHECK (s.output()->bars == 5);
    CHECK (s.undo());
    CHECK (s.output()->bars == 4);
    CHECK (s.redo());
    CHECK (s.output()->bars == 5);

    // manual part edit survives setting changes, randomize resets it
    Notes kick = { { 30, 0, 100, 120 } };
    s.setPartNotes (Kick, kick);
    CHECK (s.partEdited (Kick) && s.output()->parts[Kick].size() == 1);
    s.edit ([] (Settings& x) { x.progression = 1; });
    CHECK (s.output()->parts[Kick].size() == 1);
    CHECK (s.undo());                       // undo the settings change
    CHECK (s.partEdited (Kick));
    CHECK (s.undo());                       // undo the part edit
    CHECK (!s.partEdited (Kick) && s.output()->parts[Kick].size() > 1);
    s.setPartNotes (Kick, kick);
    s.randomizePart (Kick);
    CHECK (!s.partEdited (Kick));

    // persistence of manual edits
    s.setPartNotes (Arpeggio, { { 70, 0, 240, 90 }, { 72, 240, 240, 90 } });
    Session t; CHECK (t.loadState (s.saveState()));
    CHECK (t.partEdited (Arpeggio) && t.output()->parts[Arpeggio].size() == 2);
    CHECK (t.analysis().notes.size() == s.analysis().notes.size());

    // drawing a melody from scratch
    Session e;
    e.editInput ({ N (60, 0, 4), N (64, 4, 4), N (67, 8, 4) });
    CHECK (e.output() && e.output()->valid && e.hasInput());
    CHECK (e.undo() && !e.hasInput());
}

int main()
{
    testTheoryRules();
    testHardtekk();
    testEbmAndIndustrial();
    testMidiEditing();
    testMidiRoundTrip();
    testDetection();
    testChords();
    testProgressionAndParts();
    testSettingsEffects();
    testOverridesAndFollow();
    testLockRandomizeUndo();
    testStateAndPresets();
    testOtherInputs();
    if (failures == 0) std::printf ("All engine tests passed.\n");
    return failures == 0 ? 0 : 1;
}
