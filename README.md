# Melo

A MIDI-generator plugin for melody-driven producers (Hardstyle, Euphoric, Rawphoric, Rawstyle, Hardcore, Uptempo ...).
You load a MIDI file; Melo detects whether it is a **melody, chords or bass**, detects the **key**, and writes the
other parts around it. It never writes the melody for you. Melo makes no sound itself - drag the generated MIDI
into your DAW, or let it play the parts on MIDI channels 1-11 in sync with the host transport.

Independent re-implementation of the idea; not affiliated with any commercial product.

## Features

- Input: drag & drop or **Load MIDI**; auto-detects Melody / Chords / Bass and the key (or set the key manually).
- **4 progressions** that fit the input, bar by bar. Click any chord to swap it (*simple* diatonic or *special* borrowed chord).
- **Special** chords (modal interchange, e.g. the iv borrowed from Aeolian), **Enhanced** chords (add9 / add11 / sus2 / sus4),
  **Passing** chords in the last beat of a bar, **Randomize**.
- 11 tracks: the extracted Melody (melody, top voice of chords, or lifted bass line) plus Harmony, Chords per note, Chords harmonized, Chords pad, Arpeggio, Bass per note, Bass sustained,
  Bass up-down (1/8), Kick (root notes), Orchestra.
- Per part: **Solo / Mute / Randomize / Lock**.
- Settings: Double length, Triplets, Melody follows (melody chord tones follow swapped chords), Note length 35-100 %.
- **MIDI editor** (piano roll): *Edit...* next to the input, or double-click the input / any part row.
  Add notes (double-click), move, resize (right edge), delete (right-click / Delete), rubber-band select,
  transpose / nudge with the arrow keys, quantize, velocity, grid (1/4 ... 1/32, triplets), zoom, *Save MIDI...*.
  Editing the input regenerates all parts (you can also draw a melody from scratch); editing a part keeps your
  version until you randomize that part. Everything is undoable and stored with the project.
- Undo / Redo, factory presets with arrow stepping, a user **Library** (saved to your app-data folder).
- Export: whole pack to a folder, a single part, or everything via drag & drop. Export respects mute / solo.

## Build

Requires CMake >= 3.22 and a C++17 compiler. JUCE 8 is fetched automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build          # engine unit tests
```

Formats: VST3 + Standalone (Windows, Linux), plus AU on macOS. On Linux install the usual JUCE dependencies
(`libasound2-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`).
Only the engine + tests: `-DMELO_BUILD_PLUGIN=OFF`.

GitHub Actions builds Windows and macOS binaries on every push (artifacts on the run page). They are unsigned.

## Hardtekk mode

The **Style** box in the top bar switches between *Hardstyle* and *Hardtekk* (two Hardtekk factory presets are included).
Hardtekk is a straight 4/4 genre with a pounding pitched kick and a rolling bass, so Melo changes:

- *Bass up-down* becomes **Rolling bass**: 1/16 notes on the three steps after every kick (root / octave / fifth variants);
  the step under the kick stays empty so bass and kick do not collide.
- *Chords pad* becomes **Chords stabs**: short voice-led rave stabs (off-beat, 3-3-2 or 1-2&-3-4& via Randomize).
- Progressions prefer minor chords, notes are short (55 %) and the grid is straight (no triplets).
- Typical modern hardtek tempo is roughly 170-190 BPM; set it in your DAW, Melo only writes the notes.

## EBM and Industrial dance modes

Both are in the **Style** box (the sources treat "EBM" and "industrial dance" as the same family, so Melo makes them two flavours):

- **EBM** (classic electronic body music): *Bass up-down* becomes **Sequenced bass**, a staccato one-bar 16th-note sequence with
  octave jumps (octave pulse / syncopated / stomp). Straight 4/4 kick, minor chords preferred and repeated chords are welcome
  (single-chord vamps like i - i - i - bVII).
- **Industrial dance** (electro-industrial / dark electro): **Driving bass** (1/8 root-root-octave, 1/16 staccato or syncopated 1/8 with fifth),
  syncopated kick patterns on the chord root, and in minor keys the phrygian bII chord is available (bII -> i is rewarded).
- Typical tempos: EBM roughly 120-140 BPM, dark electro / aggrotech 130-150 BPM. Set it in your DAW.
- Four factory presets: *Hardtekk Rolling*, *Hardtekk Rave*, *EBM Sequence*, *Industrial Drive*.

## Theory rules used

- **Voice leading** (Pad, Orchestra, Chords per note): common tones stay in the same voice, other voices move as little as
  possible (a third at most where it can), the register does not drift.
- **Modal interchange**: major key borrows iv, bVI, bVII, bIII (a minor v is never borrowed); minor key uses the major tonic
  (Picardy third) only on the last bar, IV (Dorian) and bII (Neapolitan) as rarer colours. The harmonic-minor V is a normal candidate in minor.
- **Reverse bass**: *Bass up-down* plays on the off-beats between the kicks and alternates root / octave; the kick is pitched to the chord root.
- Minor keys get a small preference in key detection (euphoric / raw hardstyle are mostly minor).

## Layout

- `Source/Engine` - JUCE-free engine (MIDI I/O, analysis, chord search, part generators, session / undo / presets).
- `Source/PluginProcessor.*`, `Source/PluginEditor.*` - JUCE plugin.
- `Tests/EngineTests.cpp` - engine tests.

## Notes

- 4/4 only. Double length stretches everything x2; Triplets switches the grid of arpeggio, up-down bass and kick to triplets.
- Live playback uses one MIDI channel per part (1-10) in the order of the part list (Melody = channel 1).
