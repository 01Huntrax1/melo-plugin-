#include "PluginProcessor.h"
#include "PluginEditor.h"

MeloProcessor::MeloProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void MeloProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRate_ = sampleRate;
    lastEndPpq_ = -1.0;
    wasPlaying_ = false;
}

bool MeloProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || l.getMainOutputChannelSet().isDisabled();
}

void MeloProcessor::allNotesOff (juce::MidiBuffer& midi, int samplePos)
{
    for (int ch = 1; ch <= melo::NumParts; ++ch)
        midi.addEvent (juce::MidiMessage::allNotesOff (ch), samplePos);
}

void MeloProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midi.clear();   // Melo is a generator: incoming MIDI is not passed through

    auto out = session.output();
    juce::Optional<juce::AudioPlayHead::PositionInfo> pos;
    if (auto* ph = getPlayHead()) pos = ph->getPosition();

    const bool playing = pos.hasValue() && pos->getIsPlaying() && pos->getPpqPosition().hasValue()
                         && out != nullptr && out->valid && out->totalTicks > 0;
    if (!playing)
    {
        if (wasPlaying_) allNotesOff (midi, 0);
        wasPlaying_ = false;
        lastEndPpq_ = -1.0;
        return;
    }

    const double bpm = pos->getBpm().orFallback (120.0);
    const double startPpq = *pos->getPpqPosition();
    const int n = buffer.getNumSamples();
    const double blockPpq = n / sampleRate_ * bpm / 60.0;
    const double endPpq = startPpq + blockPpq;
    if (startPpq < 0.0) return;

    // transport jumped (loop / locate) -> release hanging notes
    if (wasPlaying_ && std::abs (startPpq - lastEndPpq_) > blockPpq * 0.5 + 1.0e-3)
        allNotesOff (midi, 0);
    wasPlaying_ = true;
    lastEndPpq_ = endPpq;

    const double loopPpq = out->totalTicks / double (melo::kPPQ);
    const double base = std::floor (startPpq / loopPpq) * loopPpq;
    const uint32_t mask = audibleMask.load();
    auto toSample = [&] (double ppq) { return juce::jlimit (0, n - 1, int ((ppq - startPpq) / blockPpq * n)); };

    for (int pass = 0; pass < 2; ++pass)           // pass 0: note-offs, pass 1: note-ons
        for (int p = 0; p < melo::NumParts; ++p)
        {
            if (!(mask & (1u << p))) continue;
            for (int k = 0; k < 2; ++k)
            {
                const double offset = base + k * loopPpq;
                for (auto& note : out->parts[size_t (p)])
                {
                    const double on = offset + note.start / double (melo::kPPQ);
                    const double off = offset + note.end() / double (melo::kPPQ);
                    if (pass == 0 && off >= startPpq && off < endPpq)
                        midi.addEvent (juce::MidiMessage::noteOff (p + 1, note.pitch), toSample (off));
                    else if (pass == 1 && on >= startPpq && on < endPpq)
                        midi.addEvent (juce::MidiMessage::noteOn (p + 1, note.pitch, (juce::uint8) note.velocity), toSample (on));
                }
            }
        }
}

// ---- editor API ------------------------------------------------------------------
void MeloProcessor::updateShared()
{
    uint32_t m = 0;
    for (int p = 0; p < melo::NumParts; ++p) if (session.audible (p)) m |= 1u << p;
    audibleMask.store (m);
}

void MeloProcessor::edit (const std::function<void (melo::Settings&)>& fn)
{
    session.edit (fn);
    updateShared();
    sendChangeMessage();
}

bool MeloProcessor::undo() { const bool r = session.undo(); updateShared(); sendChangeMessage(); return r; }
bool MeloProcessor::redo() { const bool r = session.redo(); updateShared(); sendChangeMessage(); return r; }

void MeloProcessor::editInputNotes (const melo::Notes& notes) { session.editInput (notes); updateShared(); sendChangeMessage(); }
void MeloProcessor::setPartNotes (int part, const melo::Notes& notes) { session.setPartNotes (part, notes); updateShared(); sendChangeMessage(); }
void MeloProcessor::resetPartNotes (int part) { session.resetPart (part); updateShared(); sendChangeMessage(); }

void MeloProcessor::applyFactoryPreset (int index)
{
    const auto& fp = melo::factoryPresets();
    if (index < 0 || index >= int (fp.size())) return;
    session.applyPreset (fp[size_t (index)]);
    updateShared();
    sendChangeMessage();
}

void MeloProcessor::applyUserPresetText (const juce::String& text)
{
    session.applyPresetText (text.toStdString());
    updateShared();
    sendChangeMessage();
}

bool MeloProcessor::loadMidiFile (const juce::File& file, juce::String& error)
{
    juce::MemoryBlock mb;
    if (!file.loadFileAsData (mb)) { error = "Could not read the file."; return false; }
    const auto* p = static_cast<const uint8_t*> (mb.getData());
    std::string err;
    if (!session.loadMidi (std::vector<uint8_t> (p, p + mb.getSize()), file.getFileName().toStdString(), &err))
    {
        error = err;
        return false;
    }
    updateShared();
    sendChangeMessage();
    return true;
}

juce::File MeloProcessor::libraryDirectory() const
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Melo").getChildFile ("Library");
    d.createDirectory();
    return d;
}

juce::File MeloProcessor::tempDirectory() const
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Melo");
    d.createDirectory();
    return d;
}

static void writeBytes (const juce::File& f, const std::vector<uint8_t>& bytes)
{
    f.deleteFile();
    f.replaceWithData (bytes.data(), bytes.size());
}

juce::File MeloProcessor::writePart (const juce::File& folder, int part) const
{
    folder.createDirectory();
    auto f = folder.getChildFile (juce::String (session.fileStem()) + "_" + melo::partFileName (part) + ".mid");
    writeBytes (f, session.exportPart (part));
    return f;
}

juce::Array<juce::File> MeloProcessor::writePack (const juce::File& folder) const
{
    juce::Array<juce::File> files;
    auto out = session.output();
    if (!out || !out->valid) return files;
    for (int p = 0; p < melo::NumParts; ++p)
        if (session.audible (p)) files.add (writePart (folder, p));
    if (out->melodyChanged)
    {
        auto f = folder.getChildFile (juce::String (session.fileStem()) + "_Melody.mid");
        writeBytes (f, session.exportMelody());
        files.add (f);
    }
    return files;
}

// ---- state -----------------------------------------------------------------------
void MeloProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const auto s = session.saveState();
    dest.append (s.data(), s.size());
}

void MeloProcessor::setStateInformation (const void* data, int size)
{
    session.loadState (std::string (static_cast<const char*> (data), size_t (size)));
    updateShared();
    sendChangeMessage();
}

juce::AudioProcessorEditor* MeloProcessor::createEditor() { return new MeloEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MeloProcessor(); }
