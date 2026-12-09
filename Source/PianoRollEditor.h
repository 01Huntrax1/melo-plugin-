#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine/Types.h"

namespace ui
{
// Editable piano roll.
//   double-click empty space: add a note        drag a note: move (time + pitch)
//   drag a note's right edge: resize            right-click a note: delete
//   drag on empty space: rubber-band select     Delete: delete selection
//   arrows: transpose / nudge selection         Ctrl+A: select all
//   mouse wheel: scroll, Shift+wheel: horizontal, Ctrl+wheel: zoom
class PianoRollView : public juce::Component
{
public:
    PianoRollView();

    void setContent (const melo::Notes& n, int visibleBars);
    melo::Notes getNotes() const;
    void setGrid (int ticks) { grid = std::max (1, ticks); repaint(); }
    int getGrid() const { return grid; }
    void setPixelsPerBar (float px);
    float getPixelsPerBar() const { return pxPerBar; }
    void centreOnNotes();

    void selectAll();
    void deleteSelected();
    void transposeSelected (int semis);
    void nudgeSelected (int ticks);
    void quantizeSelected();            // selection, or everything when nothing is selected
    void setSelectedVelocity (int v);
    int selectedCount() const;
    int firstSelectedVelocity() const;

    std::function<void()> onChanged;    // notes or selection changed

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct RNote { melo::Note n; bool sel = false; };
    enum class Drag { None, Move, Resize, Band };

    static constexpr int kGutter = 52, kRuler = 22, kTopPitch = 119, kBottomPitch = 12;
    float rowH = 14.0f;

    float pxPerTick() const { return pxPerBar / float (melo::kBar); }
    float xOf (int tick) const { return kGutter + float (tick) * pxPerTick() - scrollX; }
    float yOf (int pitch) const { return kRuler + float (kTopPitch - pitch) * rowH - scrollY; }
    int tickAt (float x) const { return int ((x - kGutter + scrollX) / pxPerTick()); }
    int pitchAt (float y) const { return kTopPitch - int ((y - kRuler + scrollY) / rowH); }
    int snapTick (int t) const { return int (std::lround (double (t) / grid)) * grid; }
    int hit (juce::Point<float> p, bool* onRightEdge) const;
    int maxTicks() const { return bars * melo::kBar; }
    void clampScroll();
    void changed() { if (onChanged) onChanged(); repaint(); }

    std::vector<RNote> notes;
    int bars = 4;
    int grid = melo::kPPQ / 4;
    int lastLength = melo::kPPQ / 4;
    float pxPerBar = 240.0f;
    float scrollX = 0.0f, scrollY = 0.0f;

    Drag drag = Drag::None;
    std::vector<melo::Note> dragOrig;       // originals of the selection while dragging
    std::vector<int> dragIdx;
    int dragStartTick = 0, dragStartPitch = 0, dragAnchor = -1;
    juce::Rectangle<float> band;
    bool movedDuringDrag = false;
};

// Full-window overlay: toolbar + piano roll. Apply commits the notes, Cancel discards.
class PianoRollPanel : public juce::Component
{
public:
    PianoRollPanel (const juce::String& title, const melo::Notes& notes, int visibleBars, double bpm,
                    std::function<void (melo::Notes)> onApply, std::function<void()> onClose);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& k) override { return roll.keyPressed (k); }
    void grabFocus() { roll.grabKeyboardFocus(); }

private:
    void updateToolbar();
    void saveMidi();

    juce::String title;
    double bpm;
    std::function<void (melo::Notes)> onApply;
    std::function<void()> onClose;

    PianoRollView roll;
    juce::ComboBox gridBox;
    juce::TextButton selectAllBtn { "Select all" }, deleteBtn { "Delete" }, quantizeBtn { "Quantize" },
                     downBtn { "-1" }, upBtn { "+1" }, octDownBtn { "-12" }, octUpBtn { "+12" },
                     zoomOutBtn { "-" }, zoomInBtn { "+" }, saveBtn { "Save MIDI..." },
                     cancelBtn { "Cancel" }, applyBtn { "Apply" };
    juce::Slider velocity;
    juce::Label velocityLabel { {}, "Velocity" }, hint;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace ui
