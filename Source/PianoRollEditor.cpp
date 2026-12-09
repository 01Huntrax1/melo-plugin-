#include "PianoRollEditor.h"
#include "Engine/MidiFile.h"

namespace ui
{
namespace
{
const juce::Colour kBg     { 0xff12141a };
const juce::Colour kPanel  { 0xff1c1f28 };
const juce::Colour kAccent { 0xff8b6cff };
const juce::Colour kText   { 0xffe6e8f0 };
const juce::Colour kDim    { 0xff8a90a6 };
const juce::Colour kNote   { 0xff35e0b0 };

bool isBlack (int pitch) { const int pc = melo::mod12 (pitch); return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
} // namespace

// =====================================================================================
PianoRollView::PianoRollView() { setWantsKeyboardFocus (true); }

void PianoRollView::setContent (const melo::Notes& n, int visibleBars)
{
    notes.clear();
    for (auto& x : n) notes.push_back ({ x, false });
    bars = std::clamp (visibleBars, 1, melo::kMaxBars);
    if (!n.empty()) lastLength = n.front().length;
    repaint();
}

melo::Notes PianoRollView::getNotes() const
{
    melo::Notes r;
    for (auto& x : notes) r.push_back (x.n);
    std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    return r;
}

void PianoRollView::setPixelsPerBar (float px)
{
    const float centreTick = (scrollX + (getWidth() - kGutter) * 0.5f) / pxPerTick();
    pxPerBar = juce::jlimit (60.0f, 1200.0f, px);
    scrollX = centreTick * pxPerTick() - (getWidth() - kGutter) * 0.5f;
    clampScroll(); repaint();
}

void PianoRollView::centreOnNotes()
{
    int lo = 127, hi = 0;
    for (auto& x : notes) { lo = std::min (lo, x.n.pitch); hi = std::max (hi, x.n.pitch); }
    const int mid = notes.empty() ? 66 : (lo + hi) / 2;
    scrollY = (kTopPitch - mid) * rowH - (getHeight() - kRuler) * 0.5f;
    scrollX = 0;
    clampScroll(); repaint();
}

void PianoRollView::clampScroll()
{
    const float contentW = maxTicks() * pxPerTick(), contentH = (kTopPitch - kBottomPitch + 1) * rowH;
    scrollX = juce::jlimit (0.0f, std::max (0.0f, contentW - (getWidth() - kGutter)), scrollX);
    scrollY = juce::jlimit (0.0f, std::max (0.0f, contentH - (getHeight() - kRuler)), scrollY);
}

int PianoRollView::hit (juce::Point<float> p, bool* edge) const
{
    for (int i = int (notes.size()) - 1; i >= 0; --i)
    {
        const auto& n = notes[size_t (i)].n;
        const float x = xOf (n.start), w = std::max (4.0f, n.length * pxPerTick()), y = yOf (n.pitch);
        if (p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + rowH)
        {
            if (edge) *edge = p.x > x + w - 6.0f;
            return i;
        }
    }
    return -1;
}

int PianoRollView::selectedCount() const { int c = 0; for (auto& x : notes) c += x.sel; return c; }
int PianoRollView::firstSelectedVelocity() const { for (auto& x : notes) if (x.sel) return x.n.velocity; return 100; }

void PianoRollView::selectAll() { for (auto& x : notes) x.sel = true; changed(); }

void PianoRollView::deleteSelected()
{
    notes.erase (std::remove_if (notes.begin(), notes.end(), [] (auto& x) { return x.sel; }), notes.end());
    changed();
}

void PianoRollView::transposeSelected (int semis)
{
    for (auto& x : notes) if (x.sel) x.n.pitch = std::clamp (x.n.pitch + semis, 0, 127);
    changed();
}

void PianoRollView::nudgeSelected (int ticks)
{
    for (auto& x : notes) if (x.sel) x.n.start = std::clamp (x.n.start + ticks, 0, maxTicks() - 1);
    changed();
}

void PianoRollView::quantizeSelected()
{
    const bool any = selectedCount() > 0;
    for (auto& x : notes)
        if (x.sel || !any)
        {
            x.n.start = std::clamp (snapTick (x.n.start), 0, maxTicks() - grid);
            x.n.length = std::max (grid, snapTick (x.n.length));
        }
    changed();
}

void PianoRollView::setSelectedVelocity (int v)
{
    for (auto& x : notes) if (x.sel) x.n.velocity = std::clamp (v, 1, 127);
    repaint();
}

// ---- painting --------------------------------------------------------------------
void PianoRollView::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    const auto grid_ = juce::Rectangle<float> (float (kGutter), float (kRuler), float (getWidth() - kGutter), float (getHeight() - kRuler));
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (grid_.toNearestInt());

        for (int p = kBottomPitch; p <= kTopPitch; ++p)
        {
            const float y = yOf (p);
            if (y + rowH < grid_.getY() || y > grid_.getBottom()) continue;
            g.setColour (isBlack (p) ? kPanel.darker (0.3f) : kPanel);
            g.fillRect (grid_.getX(), y, grid_.getWidth(), rowH);
            if (melo::mod12 (p) == 0) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (int (y + rowH), grid_.getX(), grid_.getRight()); }
        }
        const int total = maxTicks();
        for (int t = 0; t <= total; t += grid)
        {
            const float x = xOf (t);
            if (x < grid_.getX() - 1 || x > grid_.getRight()) continue;
            const bool bar = t % melo::kBar == 0, beat = t % melo::kPPQ == 0;
            g.setColour (juce::Colours::white.withAlpha (bar ? 0.30f : beat ? 0.14f : 0.05f));
            g.drawVerticalLine (int (x), grid_.getY(), grid_.getBottom());
        }
        for (auto& x : notes)
        {
            const float nx = xOf (x.n.start), nw = std::max (4.0f, x.n.length * pxPerTick() - 1.0f), ny = yOf (x.n.pitch);
            if (nx + nw < grid_.getX() || nx > grid_.getRight() || ny + rowH < grid_.getY() || ny > grid_.getBottom()) continue;
            const auto col = kNote.withMultipliedBrightness (0.55f + 0.45f * float (x.n.velocity) / 127.0f);
            g.setColour (x.sel ? kAccent : col);
            g.fillRoundedRectangle (nx, ny + 1.0f, nw, rowH - 2.0f, 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawRoundedRectangle (nx, ny + 1.0f, nw, rowH - 2.0f, 2.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.fillRect (nx + nw - 3.0f, ny + 3.0f, 2.0f, rowH - 6.0f);
        }
        if (drag == Drag::Band)
        {
            g.setColour (kAccent.withAlpha (0.2f)); g.fillRect (band);
            g.setColour (kAccent); g.drawRect (band, 1.0f);
        }
    }

    // keyboard gutter
    g.setColour (kPanel); g.fillRect (0, kRuler, kGutter, getHeight() - kRuler);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (0, kRuler, kGutter, getHeight() - kRuler);
        for (int p = kBottomPitch; p <= kTopPitch; ++p)
        {
            const float y = yOf (p);
            g.setColour (isBlack (p) ? juce::Colour (0xff22252e) : juce::Colour (0xffd9dbe3));
            g.fillRect (0.0f, y, float (kGutter - 1), rowH - 0.5f);
            if (melo::mod12 (p) == 0)
            {
                g.setColour (juce::Colours::black);
                g.setFont (juce::FontOptions (10.0f));
                g.drawText (juce::MidiMessage::getMidiNoteName (p, true, true, 3), 2, int (y), kGutter - 6, int (rowH), juce::Justification::centredRight);
            }
        }
    }

    // ruler
    g.setColour (kPanel); g.fillRect (0, 0, getWidth(), kRuler);
    g.setColour (kDim); g.setFont (juce::FontOptions (11.0f));
    for (int b = 0; b < bars; ++b)
    {
        const float x = xOf (b * melo::kBar);
        if (x < kGutter - 40 || x > getWidth()) continue;
        g.drawText (juce::String (b + 1), int (x) + 4, 0, 40, kRuler, juce::Justification::centredLeft);
        g.drawVerticalLine (int (x), 0.0f, float (kRuler));
    }
}

// ---- mouse -----------------------------------------------------------------------
void PianoRollView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    const auto p = e.position;
    if (p.x < kGutter || p.y < kRuler) return;
    bool edge = false;
    const int i = hit (p, &edge);

    if (e.mods.isPopupMenu())
    {
        if (i >= 0) { notes.erase (notes.begin() + i); changed(); }
        return;
    }
    movedDuringDrag = false;
    if (i >= 0)
    {
        if (!notes[size_t (i)].sel)
        {
            if (!e.mods.isShiftDown()) for (auto& x : notes) x.sel = false;
            notes[size_t (i)].sel = true;
        }
        else if (e.mods.isShiftDown()) { notes[size_t (i)].sel = false; changed(); return; }
        drag = edge ? Drag::Resize : Drag::Move;
        dragAnchor = i;
        dragIdx.clear(); dragOrig.clear();
        for (int k = 0; k < int (notes.size()); ++k) if (notes[size_t (k)].sel) { dragIdx.push_back (k); dragOrig.push_back (notes[size_t (k)].n); }
        dragStartTick = tickAt (p.x); dragStartPitch = pitchAt (p.y);
        changed();
    }
    else
    {
        if (!e.mods.isShiftDown()) for (auto& x : notes) x.sel = false;
        drag = Drag::Band;
        band = { p, p };
        changed();
    }
}

void PianoRollView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::None) return;
    if (drag == Drag::Band)
    {
        band = juce::Rectangle<float> (e.getMouseDownPosition().toFloat(), e.position);
        for (auto& x : notes)
        {
            const juce::Rectangle<float> r (xOf (x.n.start), yOf (x.n.pitch), std::max (4.0f, x.n.length * pxPerTick()), rowH);
            x.sel = x.sel || band.intersects (r);
        }
        repaint();
        return;
    }
    movedDuringDrag = true;
    const int dTick = snapTick (tickAt (e.position.x) - dragStartTick);
    const int dPitch = pitchAt (e.position.y) - dragStartPitch;
    for (size_t k = 0; k < dragIdx.size(); ++k)
    {
        auto& n = notes[size_t (dragIdx[k])].n;
        const auto& o = dragOrig[k];
        if (drag == Drag::Move)
        {
            n.start = std::clamp (o.start + dTick, 0, maxTicks() - 1);
            n.pitch = std::clamp (o.pitch + dPitch, 0, 127);
        }
        else
            n.length = std::clamp (o.length + dTick, std::max (1, grid), std::max (grid, maxTicks() - o.start));
    }
    if (onChanged) onChanged();
    repaint();
}

void PianoRollView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::Resize && dragAnchor >= 0 && dragAnchor < int (notes.size())) lastLength = notes[size_t (dragAnchor)].n.length;
    drag = Drag::None;
    dragIdx.clear(); dragOrig.clear();
    changed();
}

void PianoRollView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (p.x < kGutter || p.y < kRuler || hit (p, nullptr) >= 0) return;
    const int pitch = pitchAt (p.y);
    if (pitch < 0 || pitch > 127) return;
    const int start = std::clamp (int (std::floor (double (tickAt (p.x)) / grid)) * grid, 0, maxTicks() - grid);
    for (auto& x : notes) x.sel = false;
    notes.push_back ({ { pitch, start, std::min (std::max (grid, lastLength), maxTicks() - start), 100 }, true });
    drag = Drag::None;
    changed();
}

void PianoRollView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown() || e.mods.isCommandDown()) { setPixelsPerBar (pxPerBar * (w.deltaY > 0 ? 1.15f : 1.0f / 1.15f)); return; }
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)) scrollX -= (e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 300.0f;
    else scrollY -= w.deltaY * 300.0f;
    clampScroll(); repaint();
}

bool PianoRollView::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
    const bool shift = k.getModifiers().isShiftDown();
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (cmd && k.getKeyCode() == 'A') { selectAll(); return true; }
    if (k == juce::KeyPress::upKey)    { transposeSelected (shift ? 12 : 1); return true; }
    if (k == juce::KeyPress::downKey)  { transposeSelected (shift ? -12 : -1); return true; }
    if (k == juce::KeyPress::rightKey) { nudgeSelected (grid); return true; }
    if (k == juce::KeyPress::leftKey)  { nudgeSelected (-grid); return true; }
    return false;
}

// =====================================================================================
PianoRollPanel::PianoRollPanel (const juce::String& t, const melo::Notes& notes, int visibleBars, double bpm_,
                                std::function<void (melo::Notes)> apply, std::function<void()> close)
    : title (t), bpm (bpm_), onApply (std::move (apply)), onClose (std::move (close))
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (roll);
    roll.setContent (notes, visibleBars);
    roll.onChanged = [this] { updateToolbar(); };

    struct G { const char* name; int ticks; };
    static const G grids[] = { { "1/4", 480 }, { "1/8", 240 }, { "1/16", 120 }, { "1/32", 60 }, { "1/8 triplet", 160 }, { "1/16 triplet", 80 } };
    for (int i = 0; i < 6; ++i) gridBox.addItem (grids[i].name, i + 1);
    gridBox.setSelectedId (3, juce::dontSendNotification);
    roll.setGrid (120);
    gridBox.onChange = [this] { roll.setGrid (grids[std::max (0, gridBox.getSelectedId() - 1)].ticks); };
    addAndMakeVisible (gridBox);

    for (auto* b : { &selectAllBtn, &deleteBtn, &quantizeBtn, &downBtn, &upBtn, &octDownBtn, &octUpBtn, &zoomOutBtn, &zoomInBtn, &saveBtn, &cancelBtn, &applyBtn })
        addAndMakeVisible (*b);
    selectAllBtn.onClick = [this] { roll.selectAll(); roll.grabKeyboardFocus(); };
    deleteBtn.onClick = [this] { roll.deleteSelected(); };
    quantizeBtn.onClick = [this] { roll.quantizeSelected(); };
    quantizeBtn.setTooltip ("Snap start and length to the grid (selection, or all notes)");
    downBtn.onClick = [this] { roll.transposeSelected (-1); };
    upBtn.onClick = [this] { roll.transposeSelected (1); };
    octDownBtn.onClick = [this] { roll.transposeSelected (-12); };
    octUpBtn.onClick = [this] { roll.transposeSelected (12); };
    zoomOutBtn.onClick = [this] { roll.setPixelsPerBar (roll.getPixelsPerBar() / 1.25f); };
    zoomInBtn.onClick = [this] { roll.setPixelsPerBar (roll.getPixelsPerBar() * 1.25f); };
    saveBtn.onClick = [this] { saveMidi(); };
    cancelBtn.onClick = [this] { if (onClose) onClose(); };
    applyBtn.setColour (juce::TextButton::buttonColourId, kAccent);
    applyBtn.onClick = [this] { if (onApply) onApply (roll.getNotes()); if (onClose) onClose(); };

    velocity.setRange (1.0, 127.0, 1.0);
    velocity.setValue (100.0, juce::dontSendNotification);
    velocity.setSliderStyle (juce::Slider::LinearHorizontal);
    velocity.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
    velocity.onValueChange = [this] { roll.setSelectedVelocity (int (velocity.getValue())); };
    addAndMakeVisible (velocity);
    addAndMakeVisible (velocityLabel);
    hint.setText ("Double-click: add note  |  drag: move  |  drag right edge: resize  |  right-click: delete  |  arrows: transpose / nudge",
                  juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, kDim);
    hint.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (hint);
    updateToolbar();
}

void PianoRollPanel::updateToolbar()
{
    const bool any = roll.selectedCount() > 0;
    deleteBtn.setEnabled (any); downBtn.setEnabled (any); upBtn.setEnabled (any);
    octDownBtn.setEnabled (any); octUpBtn.setEnabled (any); velocity.setEnabled (any);
    if (any && !velocity.isMouseButtonDown()) velocity.setValue (roll.firstSelectedVelocity(), juce::dontSendNotification);
}

void PianoRollPanel::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kText);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (title, 14, 6, 300, 28, juce::Justification::centredLeft);
}

void PianoRollPanel::resized()
{
    auto a = getLocalBounds().reduced (10, 8);
    auto top = a.removeFromTop (30);
    top.removeFromLeft (200);
    applyBtn.setBounds (top.removeFromRight (80)); top.removeFromRight (6);
    cancelBtn.setBounds (top.removeFromRight (80)); top.removeFromRight (6);
    saveBtn.setBounds (top.removeFromRight (110));
    a.removeFromTop (6);
    auto tools = a.removeFromTop (28);
    gridBox.setBounds (tools.removeFromLeft (110)); tools.removeFromLeft (8);
    quantizeBtn.setBounds (tools.removeFromLeft (80)); tools.removeFromLeft (8);
    selectAllBtn.setBounds (tools.removeFromLeft (80));
    deleteBtn.setBounds (tools.removeFromLeft (64)); tools.removeFromLeft (14);
    octDownBtn.setBounds (tools.removeFromLeft (40)); downBtn.setBounds (tools.removeFromLeft (36));
    upBtn.setBounds (tools.removeFromLeft (36)); octUpBtn.setBounds (tools.removeFromLeft (40)); tools.removeFromLeft (14);
    velocityLabel.setBounds (tools.removeFromLeft (56));
    velocity.setBounds (tools.removeFromLeft (170)); tools.removeFromLeft (14);
    zoomInBtn.setBounds (tools.removeFromRight (34)); tools.removeFromRight (4);
    zoomOutBtn.setBounds (tools.removeFromRight (34));
    a.removeFromTop (6);
    hint.setBounds (a.removeFromBottom (20));
    roll.setBounds (a);
    roll.centreOnNotes();
}

void PianoRollPanel::saveMidi()
{
    chooser = std::make_unique<juce::FileChooser> ("Save MIDI", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                                  .getChildFile (juce::File::createLegalFileName (title) + ".mid"), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              if (!f.hasFileExtension ("mid")) f = f.withFileExtension ("mid");
                              const auto bytes = melo::writeMidi (roll.getNotes(), bpm, title.toStdString());
                              f.deleteFile();
                              f.replaceWithData (bytes.data(), bytes.size());
                          });
}
} // namespace ui
