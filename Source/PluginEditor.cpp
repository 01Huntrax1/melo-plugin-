#include "PluginEditor.h"

namespace
{
const juce::Colour kBg      { 0xff12141a };
const juce::Colour kPanel   { 0xff1c1f28 };
const juce::Colour kPanel2  { 0xff242836 };
const juce::Colour kAccent  { 0xff8b6cff };
const juce::Colour kText    { 0xffe6e8f0 };
const juce::Colour kDim     { 0xff8a90a6 };
const juce::Colour kInputCol { 0xff35e0b0 };

juce::Colour partColour (int p) { return juce::Colour::fromHSV (float (p) / float (melo::NumParts) * 0.85f, 0.55f, 0.95f, 1.0f); }

juce::String ticksToName (int pitch)
{
    return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3);
}
} // namespace

// =====================================================================================
// ui components
// =====================================================================================
namespace ui
{
MeloLookAndFeel::MeloLookAndFeel()
{
    setColour (juce::TextButton::buttonColourId, kPanel2);
    setColour (juce::TextButton::buttonOnColourId, kAccent);
    setColour (juce::TextButton::textColourOffId, kText);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kAccent);
    setColour (juce::ComboBox::backgroundColourId, kPanel2);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kAccent);
    setColour (juce::Slider::thumbColourId, kAccent);
    setColour (juce::Slider::trackColourId, kAccent.withAlpha (0.6f));
    setColour (juce::Slider::backgroundColourId, kPanel2);
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, kText);
}

void RollView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 4.0f);
    if (totalTicks <= 0) return;

    const int bars = std::max (1, totalTicks / melo::kBar);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    for (int b = 1; b < bars * 4; ++b)
    {
        const float x = r.getX() + r.getWidth() * float (b) / float (bars * 4);
        g.drawVerticalLine (int (x), r.getY(), r.getBottom());
    }
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    for (int b = 1; b < bars; ++b)
        g.drawVerticalLine (int (r.getX() + r.getWidth() * float (b) / float (bars)), r.getY(), r.getBottom());

    if (notes.empty()) return;
    int lo = 127, hi = 0;
    for (auto& n : notes) { lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
    lo -= 1; hi += 1;
    if (hi - lo < 12) { const int mid = (hi + lo) / 2; lo = mid - 6; hi = mid + 6; }
    const float rowH = (r.getHeight() - 4.0f) / float (hi - lo + 1);
    g.setColour (bright ? colour : colour.withAlpha (0.45f));
    for (auto& n : notes)
    {
        const float x = r.getX() + r.getWidth() * float (n.start) / float (totalTicks);
        const float w = std::max (2.0f, r.getWidth() * float (n.length) / float (totalTicks) - 1.0f);
        const float y = r.getY() + 2.0f + (hi - n.pitch) * rowH;
        g.fillRect (x, y, w, std::max (1.5f, rowH - 0.5f));
    }
}

void ChordRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 4.0f);
    for (auto& e : events)
    {
        const float x = r.getX() + r.getWidth() * float (e.start) / float (totalTicks);
        const float w = r.getWidth() * float (e.length) / float (totalTicks);
        auto box = juce::Rectangle<float> (x + 1.0f, r.getY() + 2.0f, w - 2.0f, r.getHeight() - 4.0f);
        juce::Colour c = e.passing ? kPanel2.brighter (0.15f) : e.chord.borrowed ? juce::Colour (0xff6a4a2a) : kPanel2;
        if (e.overridden) c = kAccent.withAlpha (0.55f);
        g.setColour (c);
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (kText);
        g.setFont (juce::FontOptions (e.passing ? 10.0f : 14.0f));
        g.drawText (juce::String (e.chord.name()), box.toNearestInt(), juce::Justification::centred, false);
    }
}

void ChordRow::mouseDown (const juce::MouseEvent& ev)
{
    if (!isInteractive || !onChordClicked) return;
    const int tick = int (double (ev.x) / std::max (1, getWidth()) * totalTicks);
    for (auto& e : events)
        if (!e.passing && tick >= e.start && tick < e.start + e.length)
        {
            onChordClicked (e.bar, ev.getScreenPosition());
            return;
        }
}

void DragHandle::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (hover ? kAccent : kPanel2);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (hover ? juce::Colours::white : kDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (label, getLocalBounds(), juce::Justification::centred);
}

void DragHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6 || !makeFiles) return;
    auto files = makeFiles();
    if (files.isEmpty()) return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        container->performExternalDragDropOfFiles (files, false, this);
}
} // namespace ui

// =====================================================================================
// editor
// =====================================================================================
MeloEditor::MeloEditor (MeloProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    auto add = [this] (juce::Component& c) { addAndMakeVisible (c); };
    for (auto* b : { &undoBtn, &redoBtn, &prevPreset, &nextPreset, &presetBtn, &libraryBtn, &settingsBtn, &loadBtn, &randomizeBtn, &exportBtn, &editBtn })
        add (*b);

    for (int i = 0; i < melo::NumStyles; ++i) styleBox.addItem (melo::styleName (i), i + 1);
    styleBox.setTooltip ("Genre mode: Hardstyle, Hardtekk (rolling bass, stabs), EBM (staccato 16th bass sequence), Industrial dance (syncopated kick, driving bass, phrygian colour)");
    styleBox.onChange = [this] { proc.session.setStyle (styleBox.getSelectedId() - 1); proc.edit ([] (melo::Settings&) {}); proc.sendChangeMessage(); };
    addAndMakeVisible (styleBox);
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (1); };
    presetBtn.onClick = [this] { showPresetMenu(); };
    libraryBtn.onClick = [this] { showLibraryMenu(); };
    settingsBtn.setClickingTogglesState (true);
    settingsBtn.onClick = [this] { settingsOpen = settingsBtn.getToggleState(); resized(); repaint(); };
    loadBtn.onClick = [this] { chooseFile(); };
    editBtn.onClick = [this] { openInputRoll(); };
    editBtn.setTooltip ("Edit the input notes in a piano roll (or draw a melody from scratch)");
    inputRoll.onDoubleClick = [this] { openInputRoll(); };
    randomizeBtn.onClick = [this] { proc.session.randomizeProgression(); proc.edit ([] (melo::Settings&) {}); proc.sendChangeMessage(); };
    exportBtn.onClick = [this] { exportPack(); };
    exportBtn.setTooltip ("Exports all audible parts (respects mute / solo)");

    // settings panel
    for (auto* c : std::initializer_list<juce::Component*> { &keyAuto, &doubleLen, &triplets, &follow, &keyRoot, &keyMode, &noteLength, &noteLengthLabel })
        add (*c);
    for (int i = 0; i < 12; ++i) keyRoot.addItem (melo::noteName (i), i + 1);
    keyMode.addItem ("major", 1);
    keyMode.addItem ("minor", 2);
    noteLength.setSliderStyle (juce::Slider::LinearHorizontal);
    noteLength.setRange (35.0, 100.0, 1.0);
    noteLength.setTextValueSuffix (" %");
    noteLength.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    keyAuto.onClick = [this] { edit ([this] (melo::Settings& s) { s.keyAuto = keyAuto.getToggleState(); if (!s.keyAuto && out) { s.keyRoot = out->key.tonic; s.keyMinor = out->key.minor; } }); };
    keyRoot.onChange = [this] { edit ([this] (melo::Settings& s) { s.keyRoot = keyRoot.getSelectedId() - 1; }); };
    keyMode.onChange = [this] { edit ([this] (melo::Settings& s) { s.keyMinor = keyMode.getSelectedId() == 2; }); };
    doubleLen.onClick = [this] { edit ([this] (melo::Settings& s) { s.doubleLength = doubleLen.getToggleState(); }); };
    triplets.onClick = [this] { edit ([this] (melo::Settings& s) { s.triplets = triplets.getToggleState(); }); };
    follow.onClick = [this] { edit ([this] (melo::Settings& s) { s.melodyFollows = follow.getToggleState(); }); };
    auto applyLength = [this] { edit ([this] (melo::Settings& s) { s.noteLength = noteLength.getValue() / 100.0; }); };
    noteLength.onValueChange = [this, applyLength] { if (!noteLength.isMouseButtonDown()) applyLength(); };
    noteLength.onDragEnd = applyLength;

    // input
    add (inputRoll);
    add (inputChords);

    // chords
    for (size_t i = 0; i < progBtns.size(); ++i)
    {
        auto& b = progBtns[i];
        b.setButtonText (juce::String (int (i) + 1));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (77);
        b.onClick = [this, i] { edit ([i] (melo::Settings& s) { s.progression = int (i); }); };
        add (b);
    }
    for (auto* t : { &special, &enhanced, &passing }) add (*t);
    special.onClick = [this] { edit ([this] (melo::Settings& s) { s.special = special.getToggleState(); }); };
    enhanced.onClick = [this] { edit ([this] (melo::Settings& s) { s.enhanced = enhanced.getToggleState(); }); };
    passing.onClick = [this] { edit ([this] (melo::Settings& s) { s.passing = passing.getToggleState(); }); };

    // parts
    add (partChords);
    partChords.onChordClicked = [this] (int bar, juce::Point<int> pos) { showChordMenu (bar, pos); };
    for (int i = 0; i < melo::NumParts; ++i)
    {
        auto& r = rows[size_t (i)];
        add (r.roll);
        r.roll.onDoubleClick = [this, i] { openPartRoll (i); };
        for (auto* b : { &r.solo, &r.mute, &r.lock }) { b->setClickingTogglesState (true); }
        r.solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0c030));
        r.mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd04a4a));
        r.lock.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2fb36a));
        r.solo.setTooltip ("Solo"); r.mute.setTooltip ("Mute"); r.randomize.setTooltip ("Randomize this part"); r.lock.setTooltip ("Lock this part");
        for (auto* b : { &r.solo, &r.mute, &r.randomize, &r.lock }) add (*b);
        r.solo.onClick = [this, i] { edit ([this, i] (melo::Settings& s) { s.parts[size_t (i)].solo = rows[size_t (i)].solo.getToggleState(); }); };
        r.mute.onClick = [this, i] { edit ([this, i] (melo::Settings& s) { s.parts[size_t (i)].mute = rows[size_t (i)].mute.getToggleState(); }); };
        r.lock.onClick = [this, i] { edit ([this, i] (melo::Settings& s) { s.parts[size_t (i)].lock = rows[size_t (i)].lock.getToggleState(); }); };
        r.randomize.onClick = [this, i] { proc.session.randomizePart (i); proc.edit ([] (melo::Settings&) {}); proc.sendChangeMessage(); };
        r.drag = std::make_unique<ui::DragHandle> ("drag MIDI");
        r.drag->makeFiles = [this, i]
        {
            juce::StringArray f;
            if (out && out->valid) f.add (proc.writePart (proc.tempDirectory(), i).getFullPathName());
            return f;
        };
        add (*r.drag);
    }

    dragAll = std::make_unique<ui::DragHandle> ("drag all MIDI files");
    dragAll->makeFiles = [this]
    {
        juce::StringArray f;
        for (auto& file : proc.writePack (proc.tempDirectory())) f.add (file.getFullPathName());
        return f;
    };
    add (*dragAll);

    proc.addChangeListener (this);
    setSize (1000, 840);   // last: resized() needs every child to exist
    refresh();
}

MeloEditor::~MeloEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

// ---- layout / painting -----------------------------------------------------------
void MeloEditor::resized()
{
    if (panel) panel->setBounds (getLocalBounds());
    auto area = getLocalBounds().reduced (14, 0);
    auto top = area.removeFromTop (48).reduced (0, 8);
    undoBtn.setBounds (top.removeFromLeft (60)); top.removeFromLeft (6);
    redoBtn.setBounds (top.removeFromLeft (60)); top.removeFromLeft (150);
    styleBox.setBounds (292, 10, 150, 28);
    settingsBtn.setBounds (top.removeFromRight (90)); top.removeFromRight (6);
    libraryBtn.setBounds (top.removeFromRight (90)); top.removeFromRight (20);
    nextPreset.setBounds (top.removeFromRight (30)); top.removeFromRight (4);
    presetBtn.setBounds (top.removeFromRight (230)); top.removeFromRight (4);
    prevPreset.setBounds (top.removeFromRight (30));

    const bool open = settingsOpen;
    for (auto* c : std::initializer_list<juce::Component*> { &keyAuto, &doubleLen, &triplets, &follow, &keyRoot, &keyMode, &noteLength, &noteLengthLabel })
        c->setVisible (open);
    settingsArea = {};
    if (open)
    {
        settingsArea = area.removeFromTop (56);
        auto s = settingsArea.reduced (10, 10);
        keyAuto.setBounds (s.removeFromLeft (90));
        keyRoot.setBounds (s.removeFromLeft (60)); s.removeFromLeft (4);
        keyMode.setBounds (s.removeFromLeft (80)); s.removeFromLeft (20);
        doubleLen.setBounds (s.removeFromLeft (120));
        triplets.setBounds (s.removeFromLeft (90));
        follow.setBounds (s.removeFromLeft (130)); s.removeFromLeft (10);
        noteLengthLabel.setBounds (s.removeFromLeft (80));
        noteLength.setBounds (s);
        area.removeFromTop (6);
    }

    inputHeader = area.removeFromTop (30);
    loadBtn.setBounds (inputHeader.removeFromRight (120).reduced (0, 3));
    editBtn.setBounds (inputHeader.removeFromRight (80).reduced (0, 3).translated (-6, 0));
    inputRoll.setBounds (area.removeFromTop (110));
    area.removeFromTop (4);
    inputChords.setBounds (area.removeFromTop (26));
    area.removeFromTop (8);

    chordsHeader = area.removeFromTop (34);
    {
        auto h = chordsHeader.reduced (0, 3);
        h.removeFromLeft (180);
        for (auto& b : progBtns) { b.setBounds (h.removeFromLeft (34)); h.removeFromLeft (4); }
        h.removeFromLeft (20);
        special.setBounds (h.removeFromLeft (90));
        enhanced.setBounds (h.removeFromLeft (100));
        passing.setBounds (h.removeFromLeft (90));
        randomizeBtn.setBounds (h.removeFromRight (110));
    }
    area.removeFromTop (20);   // progression text line

    partsHeader = area.removeFromTop (22);
    partChords.setBounds (area.removeFromTop (32));
    area.removeFromTop (4);
    for (int i = 0; i < melo::NumParts; ++i)
    {
        auto row = area.removeFromTop (34).reduced (0, 2);
        row.removeFromLeft (150);
        auto& r = rows[size_t (i)];
        auto drag = row.removeFromRight (84);
        r.drag->setBounds (drag); row.removeFromRight (8);
        r.lock.setBounds (row.removeFromRight (28)); row.removeFromRight (3);
        r.randomize.setBounds (row.removeFromRight (28)); row.removeFromRight (3);
        r.mute.setBounds (row.removeFromRight (28)); row.removeFromRight (3);
        r.solo.setBounds (row.removeFromRight (28)); row.removeFromRight (8);
        r.roll.setBounds (row);
    }
    area.removeFromTop (6);
    auto bottom = area.removeFromTop (38).reduced (0, 4);
    exportBtn.setBounds (bottom.removeFromLeft (130)); bottom.removeFromLeft (8);
    dragAll->setBounds (bottom.removeFromLeft (170)); bottom.removeFromLeft (14);
    statusArea = bottom;
}

void MeloEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kText);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("MELO", 14 + 160, 0, 150, 48, juce::Justification::centredLeft);

    if (!settingsArea.isEmpty())
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (settingsArea.toFloat(), 6.0f);
    }

    auto header = [&] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (kDim);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (t, r.removeFromLeft (170), juce::Justification::centredLeft);
    };
    header (inputHeader, "INPUT");
    header (chordsHeader, "CHORDS");
    header (partsHeader, "PARTS");

    // input info
    if (out && out->valid)
    {
        auto& a = proc.session.analysis();
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.setColour (kInputCol);
        g.drawText (melo::inputTypeName (a.type), inputHeader.getX() + 60, inputHeader.getY(), 90, inputHeader.getHeight(), juce::Justification::centredLeft);
        g.setColour (kText);
        const auto s = proc.session.settings();
        g.drawText (juce::String (melo::keyName (out->key)) + (s.keyAuto ? "  (auto)" : "  (manual)"),
                    inputHeader.getX() + 150, inputHeader.getY(), 200, inputHeader.getHeight(), juce::Justification::centredLeft);
        g.setColour (kDim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (juce::String (proc.session.inputName()) + "  -  " + juce::String (a.bpm, 1) + " bpm  -  " + juce::String (a.bars) + " bars",
                    inputHeader.getX() + 350, inputHeader.getY(), inputHeader.getWidth() - 350, inputHeader.getHeight(), juce::Justification::centredLeft);

        // progression text
        const int prog = proc.session.settings().progression;
        g.setColour (kText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (juce::String (progLabels[size_t (prog)]), chordsHeader.getX(), chordsHeader.getBottom() - 2, chordsHeader.getWidth(), 20, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (kDim);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText ("Drop a MIDI file here (melody, chords or bass) or press Load MIDI...", inputRoll.getBounds(), juce::Justification::centred);
    }

    for (int i = 0; i < melo::NumParts; ++i)
    {
        auto b = rows[size_t (i)].roll.getBounds();
        const bool audible = proc.session.audible (i);
        g.setColour (audible ? kText : kDim.withAlpha (0.6f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (juce::String (melo::partNameFor (i, proc.session.settings().style)) + (proc.session.partEdited (i) ? " *" : ""), 14, b.getY(), 140, b.getHeight(), juce::Justification::centredLeft);
    }
    g.setColour (kDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (status, statusArea, juce::Justification::centredLeft);
}

// ---- state sync ----------------------------------------------------------------
void MeloEditor::refresh()
{
    out = proc.session.output();
    const auto& s = proc.session.settings();
    progLabels = proc.session.progressionLabels();

    undoBtn.setEnabled (proc.session.canUndo());
    redoBtn.setEnabled (proc.session.canRedo());
    presetBtn.setButtonText (presetName());
    styleBox.setSelectedId (s.style + 1, juce::dontSendNotification);

    keyAuto.setToggleState (s.keyAuto, juce::dontSendNotification);
    keyRoot.setSelectedId ((out && out->valid && s.keyAuto ? out->key.tonic : s.keyRoot) + 1, juce::dontSendNotification);
    keyMode.setSelectedId ((out && out->valid && s.keyAuto ? out->key.minor : s.keyMinor) ? 2 : 1, juce::dontSendNotification);
    keyRoot.setEnabled (!s.keyAuto);
    keyMode.setEnabled (!s.keyAuto);
    doubleLen.setToggleState (s.doubleLength, juce::dontSendNotification);
    triplets.setToggleState (s.triplets, juce::dontSendNotification);
    follow.setToggleState (s.melodyFollows, juce::dontSendNotification);
    noteLength.setValue (s.noteLength * 100.0, juce::dontSendNotification);

    for (size_t i = 0; i < progBtns.size(); ++i)
    {
        progBtns[i].setToggleState (int (i) == s.progression, juce::dontSendNotification);
        progBtns[i].setTooltip (juce::String (progLabels[i]));
    }
    special.setToggleState (s.special, juce::dontSendNotification);
    enhanced.setToggleState (s.enhanced, juce::dontSendNotification);
    passing.setToggleState (s.passing, juce::dontSendNotification);

    const bool valid = out && out->valid;
    if (valid)
    {
        const auto& a = proc.session.analysis();
        inputRoll.set (a.type == melo::InputType::Melody ? out->melody : a.notes,
                       out->totalTicks, kInputCol);
        if (a.type != melo::InputType::Melody)   // keep input notes on the unscaled grid of the parts
        {
            melo::Notes scaled = a.notes;
            const int mul = s.doubleLength ? 2 : 1;
            for (auto& n : scaled) { n.start *= mul; n.length *= mul; }
            inputRoll.set (scaled, out->totalTicks, kInputCol);
        }
        inputChords.set (out->chords, out->totalTicks);
        partChords.set (out->chords, out->totalTicks);
    }
    else
    {
        inputRoll.set ({}, melo::kBar, kInputCol);
        inputChords.set ({}, melo::kBar);
        partChords.set ({}, melo::kBar);
    }

    for (int i = 0; i < melo::NumParts; ++i)
    {
        auto& r = rows[size_t (i)];
        const auto& ps = s.parts[size_t (i)];
        r.solo.setToggleState (ps.solo, juce::dontSendNotification);
        r.mute.setToggleState (ps.mute, juce::dontSendNotification);
        r.lock.setToggleState (ps.lock, juce::dontSendNotification);
        r.roll.set (valid ? out->parts[size_t (i)] : melo::Notes {}, valid ? out->totalTicks : melo::kBar,
                    partColour (i), proc.session.audible (i));
    }
    repaint();
}

// ---- file handling ---------------------------------------------------------------
bool MeloEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) return true;
    return false;
}

void MeloEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) { loadFile (juce::File (f)); return; }
}

void MeloEditor::loadFile (const juce::File& f)
{
    juce::String err;
    if (proc.loadMidiFile (f, err)) setStatus ("Loaded " + f.getFileName());
    else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Melo", "Could not load MIDI file:\n" + err);
}

void MeloEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a MIDI file", juce::File(), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadFile (fc.getResult()); });
}

void MeloEditor::exportPack()
{
    if (!out || !out->valid) { setStatus ("Load a MIDI file first."); return; }
    juce::File start = proc.lastExportFolder.isNotEmpty() ? juce::File (proc.lastExportFolder)
                                                          : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Export folder", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto dir = fc.getResult();
                              if (dir == juce::File()) return;
                              proc.lastExportFolder = dir.getFullPathName();
                              const auto files = proc.writePack (dir);
                              setStatus ("Exported " + juce::String (files.size()) + " files to " + dir.getFullPathName());
                          });
}

// ---- presets / library -----------------------------------------------------------
juce::StringArray MeloEditor::userPresetNames() const
{
    juce::StringArray names;
    for (auto& f : proc.libraryDirectory().findChildFiles (juce::File::findFiles, false, "*.melopreset"))
        names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

juce::String MeloEditor::presetName() const
{
    const int nf = int (melo::factoryPresets().size());
    const int i = proc.presetIndex;
    if (i >= 0 && i < nf) return melo::factoryPresets()[size_t (i)].name;
    const auto users = userPresetNames();
    if (i - nf >= 0 && i - nf < users.size()) return users[i - nf];
    return "Presets";
}

void MeloEditor::applyPresetIndex (int index)
{
    const int nf = int (melo::factoryPresets().size());
    proc.presetIndex = index;
    if (index < nf) { proc.applyFactoryPreset (index); return; }
    const auto users = userPresetNames();
    if (index - nf < users.size())
        proc.applyUserPresetText (proc.libraryDirectory().getChildFile (users[index - nf] + ".melopreset").loadFileAsString());
}

void MeloEditor::stepPreset (int delta)
{
    const int n = presetCount();
    if (n == 0) return;
    applyPresetIndex ((proc.presetIndex + delta + n) % n);
}

void MeloEditor::showPresetMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Factory");
    const int nf = int (melo::factoryPresets().size());
    for (int i = 0; i < nf; ++i) m.addItem (i + 1, melo::factoryPresets()[size_t (i)].name, true, proc.presetIndex == i);
    const auto users = userPresetNames();
    if (users.size() > 0)
    {
        m.addSectionHeader ("Library");
        for (int i = 0; i < users.size(); ++i) m.addItem (nf + i + 1, users[i], true, proc.presetIndex == nf + i);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn),
                     [this] (int r) { if (r > 0) applyPresetIndex (r - 1); });
}

void MeloEditor::showLibraryMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Save current settings as preset...");
    m.addItem (2, "Open library folder");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&libraryBtn),
                     [this] (int r)
                     {
                         if (r == 1) savePresetDialog();
                         else if (r == 2) proc.libraryDirectory().revealToUser();
                     });
}

void MeloEditor::savePresetDialog()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name of the preset:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "My preset");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
    {
        if (r == 1)
        {
            const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
            if (name.isNotEmpty())
            {
                proc.libraryDirectory().getChildFile (name + ".melopreset").replaceWithText (juce::String (proc.session.presetText()));
                const int nf = int (melo::factoryPresets().size());
                const auto users = userPresetNames();
                proc.presetIndex = nf + std::max (0, users.indexOf (name));
                setStatus ("Saved preset " + name);
                refresh();
            }
        }
        delete w;
    }), false);
}

// ---- chord swap menu -------------------------------------------------------------
void MeloEditor::showChordMenu (int bar, juce::Point<int> pos)
{
    const auto simple = proc.session.swapOptions (bar, false);
    const auto special_ = proc.session.swapOptions (bar, true);
    juce::PopupMenu m;
    m.addSectionHeader ("Simple swap");
    for (size_t i = 0; i < simple.size(); ++i) m.addItem (100 + int (i), juce::String (simple[i].name()));
    m.addSectionHeader ("Special swap");
    for (size_t i = 0; i < special_.size(); ++i) m.addItem (200 + int (i), juce::String (special_[i].name()));
    if (proc.session.settings().overrides.count (bar)) { m.addSeparator(); m.addItem (300, "Back to auto"); }

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (pos.x, pos.y, 1, 1)),
                     [this, bar, simple, special_] (int r)
                     {
                         if (r >= 100 && r < 200) edit ([&] (melo::Settings& s) { s.overrides[bar] = simple[size_t (r - 100)]; });
                         else if (r >= 200 && r < 300) edit ([&] (melo::Settings& s) { s.overrides[bar] = special_[size_t (r - 200)]; });
                         else if (r == 300) edit ([bar] (melo::Settings& s) { s.overrides.erase (bar); });
                     });
}

// ---- MIDI editing ----------------------------------------------------------------
void MeloEditor::openRoll (const juce::String& title, const melo::Notes& notes, int bars, std::function<void (melo::Notes)> apply)
{
    if (panel) return;
    panel = std::make_unique<ui::PianoRollPanel> (title, notes, bars, proc.session.bpm(), std::move (apply), [this] { closeRoll(); });
    addAndMakeVisible (*panel);
    panel->setBounds (getLocalBounds());
    panel->toFront (true);
    panel->grabFocus();
}

void MeloEditor::closeRoll()
{
    // may be called from inside the panel's own button callback: delete asynchronously
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MeloEditor> (this)]
    {
        if (safe != nullptr) { safe->panel.reset(); safe->repaint(); }
    });
}

void MeloEditor::openInputRoll()
{
    const bool has = proc.session.hasInput();
    const melo::Notes notes = has ? proc.session.analysis().notes : melo::Notes {};
    const int bars = has ? std::min (melo::kMaxBars, proc.session.analysis().bars + 2) : 4;
    openRoll (has ? "Input: " + juce::String (proc.session.inputName()) : juce::String ("New melody"), notes, bars,
              [this] (melo::Notes n) { proc.editInputNotes (n); setStatus ("Input edited"); });
}

void MeloEditor::openPartRoll (int part)
{
    if (!out || !out->valid) { setStatus ("Load or draw a MIDI first."); return; }
    openRoll (melo::partNameFor (part, proc.session.settings().style), out->parts[size_t (part)], out->totalTicks / melo::kBar,
              [this, part] (melo::Notes n) { proc.setPartNotes (part, n); setStatus (juce::String (melo::partNameFor (part, proc.session.settings().style)) + " edited (randomize resets it)"); });
}
