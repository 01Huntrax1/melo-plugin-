#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/Session.h"

// Melo: a MIDI generator. It writes the other parts around a melody / chords / bass you load.
// The generated parts can be dragged into the DAW as MIDI files, or played live on MIDI
// channels 1-11 (one per part) in sync with the host transport.
class MeloProcessor : public juce::AudioProcessor,
                      public juce::ChangeBroadcaster
{
public:
    MeloProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Melo"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- API used by the editor (message thread) ----------------------------------
    bool loadMidiFile (const juce::File& file, juce::String& error);
    void edit (const std::function<void (melo::Settings&)>& fn);
    void applyFactoryPreset (int index);
    void applyUserPresetText (const juce::String& text);
    bool undo();
    bool redo();
    void editInputNotes (const melo::Notes& notes);
    void setPartNotes (int part, const melo::Notes& notes);
    void resetPartNotes (int part);

    juce::File libraryDirectory() const;
    juce::File tempDirectory() const;

    // Writes audible parts (and the adjusted melody if it changed) as .mid files; returns the files.
    juce::Array<juce::File> writePack (const juce::File& folder) const;
    juce::File writePart (const juce::File& folder, int part) const;

    melo::Session session;                 // edit only through the methods above
    juce::String lastExportFolder;
    int presetIndex = 0;                   // index into factory + user presets (UI convenience)

private:
    void updateShared();
    void allNotesOff (juce::MidiBuffer&, int samplePos);

    std::atomic<uint32_t> audibleMask { (1u << melo::NumParts) - 1u };
    double sampleRate_ = 44100.0;
    double lastEndPpq_ = -1.0;
    bool wasPlaying_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeloProcessor)
};
