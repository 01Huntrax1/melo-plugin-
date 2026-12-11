#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PianoRollEditor.h"

namespace ui
{
// Draws a note list as a piano roll; used for the input and for every part row.
class RollView : public juce::Component
{
public:
    void set (const melo::Notes& n, int ticks, juce::Colour c, bool bright = true)
    {
        notes = n; totalTicks = std::max (1, ticks); colour = c; this->bright = bright; repaint();
    }
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    std::function<void()> onDoubleClick;

private:
    melo::Notes notes;
    int totalTicks = melo::kBar;
    juce::Colour colour { juce::Colours::white };
    bool bright = true;
};

// Chord names bar by bar. Interactive rows open a swap menu on click.
class ChordRow : public juce::Component
{
public:
    explicit ChordRow (bool interactive) : isInteractive (interactive) {}
    void set (std::vector<melo::ChordEvent> e, int ticks) { events = std::move (e); totalTicks = std::max (1, ticks); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int bar, juce::Point<int> screenPos)> onChordClicked;

private:
    std::vector<melo::ChordEvent> events;
    int totalTicks = melo::kBar;
    bool isInteractive;
};

// Click-and-drag source for MIDI files.
class DragHandle : public juce::Component
{
public:
    DragHandle (juce::String text) : label (std::move (text)) {}
    std::function<juce::StringArray()> makeFiles;
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    juce::String label;
    bool hover = false;
};

class MeloLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MeloLookAndFeel();
};
} // namespace ui

class MeloEditor : public juce::AudioProcessorEditor,
                   public juce::ChangeListener,
                   public juce::FileDragAndDropTarget,
                   public juce::DragAndDropContainer
{
public:
    explicit MeloEditor (MeloProcessor&);
    ~MeloEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    struct PartRow
    {
        ui::RollView roll;
        juce::TextButton solo { "S" }, mute { "M" }, randomize { "R" }, lock { "L" };
        std::unique_ptr<ui::DragHandle> drag;
    };

    void refresh();
    void edit (const std::function<void (melo::Settings&)>& fn) { proc.edit (fn); }
    void loadFile (const juce::File& f);
    void chooseFile();
    void exportPack();
    void showPresetMenu();
    void showLibraryMenu();
    void stepPreset (int delta);
    void applyPresetIndex (int index);
    void savePresetDialog();
    void showChordMenu (int bar, juce::Point<int> pos);
    juce::StringArray userPresetNames() const;
    int presetCount() const { return int (melo::factoryPresets().size()) + userPresetNames().size(); }
    juce::String presetName() const;
    void openInputRoll();
    void openPartRoll (int part);
    void openRoll (const juce::String& title, const melo::Notes& notes, int bars, std::function<void (melo::Notes)> apply);
    void closeRoll();
    void setStatus (const juce::String& s) { status = s; repaint (statusArea); }

    MeloProcessor& proc;
    ui::MeloLookAndFeel laf;

    // top bar
    juce::ComboBox styleBox;
    juce::TextButton undoBtn { "Undo" }, redoBtn { "Redo" }, prevPreset { "<" }, nextPreset { ">" },
                     presetBtn, libraryBtn { "Library" }, settingsBtn { "Settings" };
    // settings panel
    bool settingsOpen = false;
    juce::ToggleButton keyAuto { "Auto key" }, doubleLen { "Double length" }, triplets { "Triplets" }, follow { "Melody follows" };
    juce::ComboBox keyRoot, keyMode;
    juce::Slider noteLength;
    juce::Label noteLengthLabel { {}, "Note length" };
    // input
    juce::TextButton loadBtn { "Load MIDI..." }, editBtn { "Edit..." };
    ui::RollView inputRoll;
    ui::ChordRow inputChords { false };
    // chords
    std::array<juce::TextButton, 4> progBtns;
    juce::ToggleButton special { "Special" }, enhanced { "Enhanced" }, passing { "Passing" };
    juce::TextButton randomizeBtn { "Randomize" };
    // parts
    ui::ChordRow partChords { true };
    std::array<PartRow, melo::NumParts> rows;
    // export
    juce::TextButton exportBtn { "Export pack..." };
    std::unique_ptr<ui::DragHandle> dragAll;

    std::shared_ptr<const melo::Output> out;
    std::array<std::string, 4> progLabels;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<ui::PianoRollPanel> panel;
    juce::String status;
    juce::Rectangle<int> statusArea, inputHeader, chordsHeader, partsHeader, settingsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeloEditor)
};
